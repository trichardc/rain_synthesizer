import argparse
import ctypes
import threading
import time
import tkinter as tk
from tkinter import ttk
import serial
import serial.tools.list_ports
import sounddevice as sd

from desktop_sim import (
    AudioControlFrame,
    BLOCK_SIZE,
    NUM_PIEZOS,
    SAMPLE_RATE,
    SensorSnapshot,
    StereoSynthEngine,
    load_cpp_bridge,
)


def find_teensy_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == 0x16C0 or "Teensy" in (p.description or ""):
            return p.device
    ports = list(serial.tools.list_ports.comports())
    return ports[0].device if ports else None


class LiveRainApp:
    WARM_CHORDS = ["Fmaj7", "G6", "Em7", "Am9"]
    COOL_CHORDS = ["Dm9", "Bbmaj7", "Gm7", "A7sus4"]

    def __init__(self, root: tk.Tk, lib, synth: StereoSynthEngine, port: str, baud: int):
        self.root = root
        self.lib = lib
        self.synth = synth
        self.port = port
        self.baud = baud
        self.running = True

        self.lock = threading.Lock()
        self.pending_hits = [0.0] * NUM_PIEZOS
        self.flash_until = [0.0] * NUM_PIEZOS
        self.temp_c = 18.0
        self.hum_pct = 75.0
        self.light_lux = 200.0
        self.conn_status = f"Connecting to {port}..."

        root.title("Rain Synthesizer — Live Teensy USB Audio")
        root.geometry("600x340")

        # Preset selector
        top = ttk.Frame(root, padding=10)
        top.pack(fill="x")
        ttk.Label(top, text="Preset:").pack(side="left")
        self.preset_var = tk.IntVar(value=0)
        for idx, name in enumerate(["Lo-Fi Rhodes", "Warm Kalimba", "Rain Chimes"]):
            ttk.Radiobutton(
                top, text=name, variable=self.preset_var, value=idx,
                command=lambda: self.lib.sim_set_preset(self.preset_var.get()),
            ).pack(side="left", padx=8)

        # 8 live piezo indicators (also clickable for quick audio tests)
        pad_frame = ttk.LabelFrame(root, text="Live Umbrella Sectors (Physical Piezos or Click to Test)", padding=10)
        pad_frame.pack(fill="x", padx=10, pady=5)
        self.pad_labels = []
        for i in range(NUM_PIEZOS):
            lbl = tk.Label(pad_frame, text=f"P{i+1}", width=6, pady=12, bg="#2b3340", fg="#e6eef8", relief="raised")
            lbl.pack(side="left", expand=True, padx=3)
            lbl.bind("<Button-1>", lambda _e, idx=i: self._trigger_hit(idx, 0.85))
            self.pad_labels.append(lbl)

        # Volume slider
        vol_frame = ttk.Frame(root, padding=10)
        vol_frame.pack(fill="x")
        ttk.Label(vol_frame, text="Master Volume:", width=16).pack(side="left")
        self.vol_var = tk.DoubleVar(value=0.80)
        ttk.Scale(vol_frame, from_=0.0, to=1.0, variable=self.vol_var, orient="horizontal").pack(side="left", fill="x", expand=True)

        # Status readout
        self.conn_var = tk.StringVar(value=self.conn_status)
        self.status_var = tk.StringVar(value="Waiting for Teensy sensor data...")
        ttk.Label(root, textvariable=self.conn_var, padding=(10, 4)).pack(fill="x")
        ttk.Label(root, textvariable=self.status_var, padding=(10, 4), font=("Consolas", 10)).pack(fill="x")

        self.serial_thread = threading.Thread(target=self._serial_loop, daemon=True)
        self.serial_thread.start()
        root.protocol("WM_DELETE_WINDOW", self._on_close)
        self.tick()

    def _trigger_hit(self, idx: int, vel: float):
        if 0 <= idx < NUM_PIEZOS:
            with self.lock:
                self.pending_hits[idx] = max(self.pending_hits[idx], vel)
                self.flash_until[idx] = time.monotonic() + 0.18

    def _serial_loop(self):
        while self.running:
            try:
                with serial.Serial(self.port, self.baud, timeout=0.5) as ser:
                    with self.lock:
                        self.conn_status = f"Connected to Teensy on {self.port}"
                    while self.running:
                        raw = ser.readline().decode("utf-8", errors="ignore").strip()
                        if not raw or raw.startswith("#"):
                            continue
                        parts = raw.split(",")
                        if parts[0] == "H" and len(parts) == 3:
                            self._trigger_hit(int(parts[1]), float(parts[2]))
                        elif parts[0] == "E" and len(parts) == 4:
                            with self.lock:
                                self.temp_c = float(parts[1])
                                self.hum_pct = float(parts[2])
                                self.light_lux = float(parts[3])
            except Exception as exc:
                with self.lock:
                    self.conn_status = f"Waiting for {self.port} ({exc})"
                time.sleep(1.5)

    def tick(self):
        if not self.running:
            return
        now = time.monotonic()
        snap = SensorSnapshot()
        snap.dtSec = 0.02

        with self.lock:
            snap.temperatureC = self.temp_c
            snap.humidityPct = self.hum_pct
            snap.lightLux = self.light_lux
            for i in range(NUM_PIEZOS):
                snap.piezoVelocity[i] = self.pending_hits[i]
                self.pending_hits[i] = 0.0
                active = now < self.flash_until[i]
                self.pad_labels[i].config(bg="#44c79a" if active else "#2b3340",
                                          fg="#0b1215" if active else "#e6eef8")
            self.conn_var.set(self.conn_status)

        frame = AudioControlFrame()
        self.lib.sim_update(ctypes.byref(snap), ctypes.byref(frame))
        self.synth.master_vol = self.vol_var.get()
        self.synth.apply_control_frame(frame)

        chords = self.WARM_CHORDS if snap.temperatureC >= 18.0 else self.COOL_CHORDS
        self.status_var.set(
            f"Chord: {chords[frame.chordIndex % 4]:<6} | T:{snap.temperatureC:4.1f}C "
            f"H:{snap.humidityPct:3.0f}% L:{snap.lightLux:5.0f}lux | LPF:{frame.filterCutoffHz:4.0f}Hz"
        )
        self.root.after(20, self.tick)

    def _on_close(self):
        self.running = False
        self.root.destroy()


def main():
    parser = argparse.ArgumentParser(description="Live Teensy USB -> Laptop Audio Player")
    parser.add_argument("--port", default=None, help="Teensy COM port (auto-detected if omitted)")
    parser.add_argument("--baud", type=int, default=115200)
    args = parser.parse_args()

    port = args.port or find_teensy_port()
    if not port:
        raise SystemExit("No COM port found. Plug in the Teensy or pass --port COMx.")

    lib = load_cpp_bridge()
    synth = StereoSynthEngine()
    root = tk.Tk()
    LiveRainApp(root, lib, synth, port, args.baud)

    with sd.OutputStream(channels=2, samplerate=SAMPLE_RATE, blocksize=BLOCK_SIZE, callback=synth.callback):
        root.mainloop()


if __name__ == "__main__":
    main()