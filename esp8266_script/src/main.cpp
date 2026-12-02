#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WebSocketsServer.h>

const char *AP_SSID = "RainUmbrella";
const char *AP_PASS = "rain1234";

ESP8266WebServer server(80);
WebSocketsServer webSocket(81);
String uartLine;

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Rain Synthesizer</title>
<style>
  body{font-family:system-ui,sans-serif;background:#11161f;color:#e6eef8;text-align:center;padding:20px;margin:0}
  button{background:#2d6cdf;color:#fff;border:0;border-radius:10px;padding:14px 22px;font-size:16px;margin:6px;cursor:pointer}
  button.active{background:#19a974}
  .card{background:#1b2332;border-radius:14px;padding:16px;margin:14px auto;max-width:420px}
  .pads{display:grid;grid-template-columns:repeat(4,1fr);gap:8px;margin-top:10px}
  .pad{padding:14px 0;background:#273247;border-radius:8px;transition:background .15s}
  .pad.hit{background:#52c7a4;color:#0b1215}
  input[type=range]{width:85%}
</style></head><body>
<h2>Rain Synthesizer</h2>
<button id="startBtn">Tap to Start Audio</button>
<div class="card">
  <div>Preset</div>
  <button class="pbtn active" onclick="setPreset(0,this)">Lo-Fi Rhodes</button>
  <button class="pbtn" onclick="setPreset(1,this)">Kalimba</button>
  <button class="pbtn" onclick="setPreset(2,this)">Chimes</button>
  <div style="margin-top:10px">Volume<br><input id="vol" type="range" min="0" max="1" step="0.02" value="0.8"></div>
</div>
<div class="card">
  <div id="env">Connecting to umbrella...</div>
  <div class="pads" id="pads"></div>
</div>
<script>
let ctx, master, lpf, padGain, revGain, delayL, delayR, padOscs=[];
let preset=0, tempC=18, humPct=75, lux=200, chordIdx=0, rainDensity=0;
const WARM_PADS=[[174.61,220,329.63],[196,246.94,329.63],[164.81,246.94,293.66],[220,261.63,329.63]];
const COOL_PADS=[[146.83,220,329.63],[116.54,174.61,220],[196,233.08,293.66],[110,164.81,293.66]];
const WARM_SCALE=[261.63,293.66,329.63,392,440,523.25,587.33,659.25];
const COOL_SCALE=[220,261.63,293.66,329.63,349.23,440,523.25,587.33];
const PANS=[-0.85,-0.6,-0.35,-0.1,0.1,0.35,0.6,0.85];

const padsEl=document.getElementById('pads');
for(let i=0;i<8;i++){
  const d=document.createElement('div'); d.className='pad'; d.id='p'+i; d.textContent='P'+(i+1);
  d.onclick=()=>triggerDrop(i,0.8); padsEl.appendChild(d);
}

function setPreset(p,el){
  preset=p; document.querySelectorAll('.pbtn').forEach(b=>b.classList.remove('active')); el.classList.add('active');
}

function initAudio(){
  if(ctx){ ctx.resume(); return; }
  ctx=new (window.AudioContext||window.webkitAudioContext)();
  master=ctx.createGain(); master.gain.value=0.8;
  lpf=ctx.createBiquadFilter(); lpf.type='lowpass'; lpf.frequency.value=1400;

  // Simple stereo ambient delay/reverb tail
  revGain=ctx.createGain(); revGain.gain.value=0.3;
  delayL=ctx.createDelay(); delayL.delayTime.value=0.28;
  delayR=ctx.createDelay(); delayR.delayTime.value=0.37;
  const fbL=ctx.createGain(), fbR=ctx.createGain(); fbL.gain.value=0.45; fbR.gain.value=0.45;
  lpf.connect(master);
  lpf.connect(delayL); delayL.connect(fbL); fbL.connect(delayR); delayR.connect(fbR); fbR.connect(delayL);
  delayL.connect(revGain); delayR.connect(revGain); revGain.connect(master);
  master.connect(ctx.destination);

  // 3-voice warm ambient chord pad
  padGain=ctx.createGain(); padGain.gain.value=0.07; padGain.connect(lpf);
  for(let i=0;i<3;i++){
    const o=ctx.createOscillator(); o.type='sine'; o.frequency.value=WARM_PADS[0][i];
    o.connect(padGain); o.start(); padOscs.push(o);
  }
  setInterval(()=>{
    chordIdx=(chordIdx+1)%4;
    const ch=(tempC>=18?WARM_PADS:COOL_PADS)[chordIdx];
    padOscs.forEach((o,i)=>o.frequency.setTargetAtTime(ch[i],ctx.currentTime,0.6));
  },8000);
  setInterval(()=>{
    rainDensity*=0.85;
    if(padGain) padGain.gain.setTargetAtTime(0.08 - Math.min(0.04, rainDensity*0.008), ctx.currentTime, 0.4);
  },400);
  document.getElementById('vol').oninput=e=>master.gain.setTargetAtTime(+e.target.value,ctx.currentTime,0.05);
  document.getElementById('startBtn').textContent='Audio Running (Pair Bluetooth Headphones)';
  document.getElementById('startBtn').classList.add('active');
}
document.getElementById('startBtn').onclick=initAudio;

function triggerDrop(sec,vel){
  const el=document.getElementById('p'+sec);
  if(el){ el.classList.add('hit'); setTimeout(()=>el.classList.remove('hit'),180); }
  if(!ctx) return;
  rainDensity+=1;
  const t=ctx.currentTime;
  const scale=(tempC>=18)?WARM_SCALE:COOL_SCALE;
  const freq=scale[sec%8]*(preset===2?2:1);
  const o=ctx.createOscillator(), g=ctx.createGain(), p=ctx.createStereoPanner();
  o.type=preset===1?'triangle':'sine';
  o.frequency.setValueAtTime(freq,t);
  p.pan.value=PANS[sec%8];
  const atk=preset===1?0.006:0.022, dec=preset===1?0.7:(preset===2?2.0:1.4);
  g.gain.setValueAtTime(0.0001,t);
  g.gain.linearRampToValueAtTime(0.32*Math.max(0.2,vel),t+atk);
  g.gain.exponentialRampToValueAtTime(0.0001,t+atk+dec);
  o.connect(g); g.connect(p); p.connect(lpf);
  o.start(t); o.stop(t+atk+dec+0.05);
}

function updateEnv(t,h,l){
  tempC=t; humPct=h; lux=l;
  document.getElementById('env').textContent=`Temp: ${t.toFixed(1)}°C | Hum: ${h.toFixed(0)}% | Light: ${l.toFixed(0)} lux`;
  if(!ctx) return;
  const luxNorm=Math.min(1,Math.max(0,Math.log10(Math.max(1,l))/Math.log10(5000)));
  lpf.frequency.setTargetAtTime(650 + luxNorm*2200, ctx.currentTime, 0.3);
  revGain.gain.setTargetAtTime(0.15 + (Math.min(100,Math.max(0,h))/100)*0.35, ctx.currentTime, 0.3);
}

const ws=new WebSocket('ws://'+location.hostname+':81/');
ws.onopen=()=>document.getElementById('env').textContent='Connected! Tap Start Audio.';
ws.onmessage=e=>{
  const parts=e.data.trim().split(',');
  if(parts[0]==='H') triggerDrop(parseInt(parts[1]),parseFloat(parts[2]));
  else if(parts[0]==='E') updateEnv(parseFloat(parts[1]),parseFloat(parts[2]),parseFloat(parts[3]));
};
</script></body></html>
)rawliteral";

void setup()
{
    Serial.begin(115200);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    server.on("/", []()
              { server.send_P(200, "text/html", INDEX_HTML); });
    server.begin();
    webSocket.begin();
}

void loop()
{
    server.handleClient();
    webSocket.loop();
    while (Serial.available())
    {
        char c = Serial.read();
        if (c == '\n')
        {
            uartLine.trim();
            if (uartLine.length() > 0)
                webSocket.broadcastTXT(uartLine);
            uartLine = "";
        }
        else if (uartLine.length() < 64)
        {
            uartLine += c;
        }
    }
}