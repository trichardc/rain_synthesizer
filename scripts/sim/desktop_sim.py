import ctypes
import math
import os
import platform
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import ttk
import numpy as np
import sounddevice as sd

SAMPLE_RATE = 44100
BLOCK_SIZE = 512
NUM_PIEZOS = 8
NUM_PAD_VOICES = 3

#
# TO RUN
# cd into ./scripts/sim *this is necessary
# run in terminal:
# python desktop_sim.py
#

# ---- ctypes structs matching scripts/src/music_core.h ----
class SensorSnapshot(ctypes.Structure):
    _fields_ = [
        ("piezoVelocity", ctypes.c_float * NUM_PIEZOS),
        ("temperatureC", ctypes.c_float),
        ("humidityPct", ctypes.c_float),
        ("lightLux", ctypes.c_float),
        ("dtSec", ctypes.c_float),
    ]


class VoiceTrigger(ctypes.Structure):
    _fields_ = [
        ("trigger", ctypes.c_int32),
        ("frequencyHz", ctypes.c_float),
        ("velocity", ctypes.c_float),
        ("pan", ctypes.c_float),
        ("waveform", ctypes.c_int32),
        ("attackMs", ctypes.c_float),
        ("decayMs", ctypes.c_float),
    ]


class AudioControlFrame(ctypes.Structure):
    _fields_ = [
        ("drops", VoiceTrigger * NUM_PIEZOS),
        ("padFreqHz", ctypes.c_float * NUM_PAD_VOICES),
        ("padAmp", ctypes.c_float),
        ("bassTrigger", ctypes.c_int32),
        ("bassFreqHz", ctypes.c_float),
        ("bassAmp", ctypes.c_float),
        ("filterCutoffHz", ctypes.c_float),
        ("reverbRoom", ctypes.c_float),
        ("reverbWet", ctypes.c_float),
        ("rainDensity", ctypes.c_float),
        ("chordIndex", ctypes.c_int32),
    ]


def load_cpp_bridge():
    sim_dir = os.path.dirname(os.path.abspath(__file__))
    ext = ".dll" if platform.system() == "Windows" else (".dylib" if platform.system() == "Darwin" else ".so")
    lib_path = os.path.join(sim_dir, f"sim_bridge{ext}")
    src_path = os.path.join(sim_dir, "sim_bridge.cpp")

    if not os.path.exists(lib_path):
        print(f"Building {lib_path} from {src_path}...")
        cmd = ["g++", "-std=c++17", "-O2", "-shared"]
        if platform.system() != "Windows":
            cmd.append("-fPIC")
        cmd += [src_path, "-o", lib_path]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"g++ build failed:\n{res.stderr}")

    lib = ctypes.CDLL(lib_path)
    lib.sim_init.argtypes = []
    lib.sim_set_preset.argtypes = [ctypes.c_int32]
    lib.sim_update.argtypes = [ctypes.POINTER(SensorSnapshot), ctypes.POINTER(AudioControlFrame)]
    lib.sim_init()
    return lib


# ---- Real-time Stereo Audio Engine ----
class StereoSynthEngine:
    def __init__(self):
        self.lock = threading.Lock()
        self.master_vol = 0.80

        # 8 raindrop voices
        self.drop_phase = np.zeros(NUM_PIEZOS, dtype=np.float64)
        self.drop_freq = np.full(NUM_PIEZOS, 440.0, dtype=np.float64)
        self.drop_env = np.zeros(NUM_PIEZOS, dtype=np.float64)
        self.drop_vel = np.zeros(NUM_PIEZOS, dtype=np.float64)
        self.drop_pan = np.linspace(-0.85, 0.85, NUM_PIEZOS)
        self.drop_wave = np.full(NUM_PIEZOS, 2, dtype=np.int32)
        self.drop_decay_coeff = np.full(NUM_PIEZOS, 0.9999, dtype=np.float64)

        # 3-voice detuned chord pad (2 oscillators per voice)
        self.pad_phase_a = np.zeros(NUM_PAD_VOICES, dtype=np.float64)
        self.pad_phase_b = np.zeros(NUM_PAD_VOICES, dtype=np.float64)
        self.pad_freq = np.array([174.61, 220.0, 329.63], dtype=np.float64)
        self.pad_target_freq = self.pad_freq.copy()
        self.pad_amp = 0.25

        # Breathing sub-bass
        self.bass_phase = 0.0
        self.bass_freq = 87.31
        self.bass_env = 0.0
        self.bass_amp = 0.35

        # Master LPF state (1-pole per channel for glitch-free modulation)
        self.cutoff_hz = 1600.0
        self.lpf_l = 0.0
        self.lpf_r = 0.0

        # Stereo feedback delay reverb (4 primes per channel)
        self.reverb_room = 0.65
        self.reverb_wet = 0.30
        delays_l = [1553, 1987, 2341, 2713]
        delays_r = [1601, 2029, 2389, 2767]
        self.comb_l = [np.zeros(d, dtype=np.float32) for d in delays_l]
        self.comb_r = [np.zeros(d, dtype=np.float32) for d in delays_r]
        self.comb_idx_l = [0] * len(delays_l)
        self.comb_idx_r = [0] * len(delays_r)

    def apply_control_frame(self, frame: AudioControlFrame):
        with self.lock:
            for i in range(NUM_PIEZOS):
                d = frame.drops[i]
                if d.trigger:
                    self.drop_freq[i] = max(40.0, d.frequencyHz)
                    self.drop_vel[i] = d.velocity
                    self.drop_env[i] = 1.0
                    self.drop_pan[i] = d.pan
                    self.drop_wave[i] = d.waveform
                    decay_sec = max(0.05, d.decayMs / 1000.0)
                    self.drop_decay_coeff[i] = math.exp(-1.0 / (SAMPLE_RATE * decay_sec * 0.4))

            for v in range(NUM_PAD_VOICES):
                self.pad_target_freq[v] = frame.padFreqHz[v]
            self.pad_amp = frame.padAmp

            if frame.bassTrigger:
                self.bass_freq = max(40.0, frame.bassFreqHz)
                self.bass_amp = frame.bassAmp
                self.bass_env = 1.0

            self.cutoff_hz = frame.filterCutoffHz
            self.reverb_room = frame.reverbRoom
            self.reverb_wet = frame.reverbWet

    def _osc(self, phase, wave_type):
        if wave_type == 1:  # Triangle
            return (2.0 / math.pi) * np.arcsin(np.sin(phase))
        if wave_type == 2:  # Lo-Fi Rhodes
            return (np.sin(phase) + 0.22 * np.sin(2.0 * phase) + 0.08 * np.sin(3.0 * phase)) / 1.30
        if wave_type == 3:  # Soft Rain Chime / Bell
            return (np.sin(phase) + 0.30 * np.sin(2.756 * phase)) / 1.30
        return np.sin(phase)

    def callback(self, outdata, frames, _time_info, _status):
        t = np.arange(frames, dtype=np.float64)
        mix_l = np.zeros(frames, dtype=np.float64)
        mix_r = np.zeros(frames, dtype=np.float64)

        with self.lock:
            # 1. Raindrop voices
            for i in range(NUM_PIEZOS):
                if self.drop_env[i] < 1e-4:
                    continue
                inc = 2.0 * math.pi * self.drop_freq[i] / SAMPLE_RATE
                phases = self.drop_phase[i] + inc * t
                self.drop_phase[i] = (phases[-1] + inc) % (2.0 * math.pi)

                env = self.drop_env[i] * (self.drop_decay_coeff[i] ** t)
                self.drop_env[i] = float(env[-1] * self.drop_decay_coeff[i])

                sig = self._osc(phases, self.drop_wave[i]) * env * self.drop_vel[i] * 0.42
                angle = (self.drop_pan[i] + 1.0) * 0.25 * math.pi
                mix_l += sig * math.cos(angle)
                mix_r += sig * math.sin(angle)

            # 2. Detuned 3-voice ambient chord pad
            self.pad_freq += (self.pad_target_freq - self.pad_freq) * 0.04
            for v in range(NUM_PAD_VOICES):
                inc_a = 2.0 * math.pi * (self.pad_freq[v] * 0.997) / SAMPLE_RATE
                inc_b = 2.0 * math.pi * (self.pad_freq[v] * 1.003) / SAMPLE_RATE
                pa = self.pad_phase_a[v] + inc_a * t
                pb = self.pad_phase_b[v] + inc_b * t
                self.pad_phase_a[v] = (pa[-1] + inc_a) % (2.0 * math.pi)
                self.pad_phase_b[v] = (pb[-1] + inc_b) % (2.0 * math.pi)
                pad_l = np.sin(pa) * self.pad_amp * 0.22
                pad_r = np.sin(pb) * self.pad_amp * 0.22
                mix_l += pad_l
                mix_r += pad_r

            # 3. Breathing sub-bass
            if self.bass_env > 1e-4:
                b_inc = 2.0 * math.pi * self.bass_freq / SAMPLE_RATE
                bp = self.bass_phase + b_inc * t
                self.bass_phase = (bp[-1] + b_inc) % (2.0 * math.pi)
                b_decay = math.exp(-1.0 / (SAMPLE_RATE * 1.6))
                b_env = self.bass_env * (b_decay ** t)
                self.bass_env = float(b_env[-1] * b_decay)
                bass = (np.sin(bp) + 0.12 * np.sin(2.0 * bp)) * b_env * self.bass_amp * 0.45
                mix_l += bass
                mix_r += bass

            cutoff = self.cutoff_hz
            room = self.reverb_room
            wet = self.reverb_wet
            vol = self.master_vol

        # 4. Master stereo low-pass filter (vectorized block smoothing)
        rc = 1.0 / (2.0 * math.pi * max(100.0, cutoff))
        dt = 1.0 / SAMPLE_RATE
        alpha = dt / (rc + dt)
        fl = np.empty(frames, dtype=np.float64)
        fr = np.empty(frames, dtype=np.float64)
        yl, yr = self.lpf_l, self.lpf_r
        for n in range(frames):
            yl += alpha * (mix_l[n] - yl)
            yr += alpha * (mix_r[n] - yr)
            fl[n], fr[n] = yl, yr
        self.lpf_l, self.lpf_r = yl, yr

        # 5. Lightweight stereo comb reverb
        fb = 0.35 + 0.48 * room
        rev_l = np.zeros(frames, dtype=np.float64)
        rev_r = np.zeros(frames, dtype=np.float64)
        for idx_list, bufs, inp, outp in (
            (self.comb_idx_l, self.comb_l, fl, rev_l),
            (self.comb_idx_r, self.comb_r, fr, rev_r),
        ):
            for c, buf in enumerate(bufs):
                L = len(buf)
                p = idx_list[c]
                end = p + frames
                if end <= L:
                    delayed = buf[p:end].copy()
                    buf[p:end] = (inp + fb * delayed).astype(np.float32)
                    idx_list[c] = end % L
                else:
                    n1 = L - p
                    n2 = frames - n1
                    delayed = np.concatenate((buf[p:], buf[:n2]))
                    written = (inp + fb * delayed).astype(np.float32)
                    buf[p:] = written[:n1]
                    buf[:n2] = written[n1:]
                    idx_list[c] = n2
                outp += delayed * 0.25

        out_l = np.tanh(((1.0 - wet) * fl + wet * rev_l) * vol)
        out_r = np.tanh(((1.0 - wet) * fr + wet * rev_r) * vol)
        outdata[:, 0] = out_l.astype(np.float32)
        outdata[:, 1] = out_r.astype(np.float32)


# ---- Interactive Tkinter GUI ----
class RainSimApp:
    WARM_CHORDS = ["Fmaj7", "G6", "Em7", "Am9"]
    COOL_CHORDS = ["Dm9", "Bbmaj7", "Gm7", "A7sus4"]

    def __init__(self, root: tk.Tk, lib, synth: StereoSynthEngine):
        self.root = root
        self.lib = lib
        self.synth = synth
        self.pending_hits = [0.0] * NUM_PIEZOS
        self.rng = np.random.default_rng()

        root.title("Rain Synthesizer — Live C++ Desktop Simulator")
        root.geometry("620x460")

        # Preset selector
        top = ttk.Frame(root, padding=10)
        top.pack(fill="x")
        ttk.Label(top, text="Instrument Preset:").pack(side="left")
        self.preset_var = tk.IntVar(value=0)
        for idx, name in enumerate(["Lo-Fi Rhodes", "Warm Kalimba", "Rain Chimes"]):
            ttk.Radiobutton(
                top, text=name, variable=self.preset_var, value=idx,
                command=lambda: self.lib.sim_set_preset(self.preset_var.get())
            ).pack(side="left", padx=8)

        # 8 clickable piezo pads
        pad_frame = ttk.LabelFrame(root, text="Umbrella Sectors (Click or Press Keys 1–8)", padding=10)
        pad_frame.pack(fill="x", padx=10, pady=5)
        self.pad_buttons = []
        for i in range(NUM_PIEZOS):
            btn = ttk.Button(pad_frame, text=f"P{i+1}", width=6, command=lambda idx=i: self.trigger_piezo(idx, 0.85))
            btn.pack(side="left", expand=True, padx=3)
            self.pad_buttons.append(btn)
            root.bind(str(i + 1), lambda _e, idx=i: self.trigger_piezo(idx, 0.85))

        # Environmental & rain sliders
        sliders = ttk.LabelFrame(root, text="Environment & Auto-Rain Controls", padding=10)
        sliders.pack(fill="x", padx=10, pady=5)

        self.rain_var = tk.DoubleVar(value=2.0)
        self.temp_var = tk.DoubleVar(value=21.0)
        self.hum_var = tk.DoubleVar(value=70.0)
        self.lux_var = tk.DoubleVar(value=250.0)
        self.vol_var = tk.DoubleVar(value=0.80)

        self._add_slider(sliders, "Auto-Rain (drops/sec)", self.rain_var, 0.0, 12.0)
        self._add_slider(sliders, "Temperature (°C) [Cool <18 | Warm >=18]", self.temp_var, 0.0, 38.0)
        self._add_slider(sliders, "Humidity (%) -> Reverb", self.hum_var, 10.0, 100.0)
        self._add_slider(sliders, "Light (Lux) -> LPF Cutoff", self.lux_var, 1.0, 5000.0)
        self._add_slider(sliders, "Master Volume", self.vol_var, 0.0, 1.0)

        # Telemetry readout from C++
        self.status_var = tk.StringVar(value="Starting C++ engine...")
        ttk.Label(root, textvariable=self.status_var, padding=10, font=("Consolas", 10)).pack(fill="x")

        self.tick()

    def _add_slider(self, parent, label, var, lo, hi):
        row = ttk.Frame(parent)
        row.pack(fill="x", pady=3)
        ttk.Label(row, text=label, width=36).pack(side="left")
        ttk.Scale(row, from_=lo, to=hi, variable=var, orient="horizontal").pack(side="left", fill="x", expand=True)
        val_lbl = ttk.Label(row, width=7)
        val_lbl.pack(side="right")

        def update_lbl(*_):
            val_lbl.config(text=f"{var.get():.1f}")
        var.trace_add("write", update_lbl)
        update_lbl()

    def trigger_piezo(self, idx, vel):
        self.pending_hits[idx] = max(self.pending_hits[idx], vel)

    def tick(self):
        dt = 0.02  # 50 Hz control loop
        snap = SensorSnapshot()
        snap.temperatureC = self.temp_var.get()
        snap.humidityPct = self.hum_var.get()
        snap.lightLux = self.lux_var.get()
        snap.dtSec = dt

        # Poisson auto-rain generator
        rate = self.rain_var.get()
        if rate > 0.0:
            n_drops = self.rng.poisson(rate * dt)
            for _ in range(n_drops):
                sector = int(self.rng.integers(0, NUM_PIEZOS))
                vel = float(np.clip(self.rng.uniform(0.35, 0.95), 0.1, 1.0))
                self.pending_hits[sector] = max(self.pending_hits[sector], vel)

        for i in range(NUM_PIEZOS):
            snap.piezoVelocity[i] = self.pending_hits[i]
            self.pending_hits[i] = 0.0

        # Call real C++ engine!
        frame = AudioControlFrame()
        self.lib.sim_update(ctypes.byref(snap), ctypes.byref(frame))

        self.synth.master_vol = self.vol_var.get()
        self.synth.apply_control_frame(frame)

        chords = self.WARM_CHORDS if snap.temperatureC >= 18.0 else self.COOL_CHORDS
        chord_name = chords[frame.chordIndex % 4]
        self.status_var.set(
            f"C++ Engine | Chord: {chord_name:<6} | LPF: {frame.filterCutoffHz:6.0f} Hz | "
            f"Reverb Wet: {frame.reverbWet*100:4.0f}% | Rain: {frame.rainDensity:4.1f}/s | Pad: {frame.padAmp:.2f}"
        )
        self.root.after(20, self.tick)


def main():
    lib = load_cpp_bridge()
    synth = StereoSynthEngine()
    root = tk.Tk()
    RainSimApp(root, lib, synth)

    with sd.OutputStream(channels=2, samplerate=SAMPLE_RATE, blocksize=BLOCK_SIZE, callback=synth.callback):
        root.mainloop()


if __name__ == "__main__":
    main()