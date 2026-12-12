#pragma once
#include <Arduino.h>

// Mobile-first Bender Control Panel (100% offline on Bender-WiFi!)
static const char WEB_UI_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="pt-BR">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>Bender Control</title>
<style>
:root{--bg:#0d1117;--card:#161b22;--bd:#2d333b;--tx:#e6edf3;--mu:#8b949e;--ac:#f5d94e;--warn:#f0883e;--ok:#3fb950}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;padding:12px;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--tx);max-width:520px;margin-inline:auto}
h1{font-size:1.15rem;margin:0;display:flex;align-items:center;gap:8px}
.hdr{display:flex;justify-content:space-between;align-items:center;margin-bottom:12px;padding-bottom:10px;border-bottom:1px solid var(--bd)}
.pill{font-size:.75rem;padding:3px 9px;border-radius:999px;background:var(--card);border:1px solid var(--bd);color:var(--mu);font-variant-numeric:tabular-nums}
.card{background:var(--card);border:1px solid var(--bd);border-radius:12px;padding:12px;margin-bottom:10px}
.ct{font-size:.78rem;text-transform:uppercase;letter-spacing:.05em;color:var(--mu);margin:0 0 9px;display:flex;justify-content:space-between;align-items:center}
.grid{display:grid;grid-template-columns:repeat(3,1fr);gap:7px}
button{font:inherit;font-size:.82rem;font-weight:600;color:var(--tx);background:#21262d;border:1px solid var(--bd);border-radius:9px;padding:10px 6px;cursor:pointer;transition:.12s}
button:active{transform:scale(.96)}
button.on{background:var(--ac);color:#0d1117;border-color:var(--ac)}
button.warn{border-color:rgba(240,136,62,.55);color:#ffb370}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.row>*{flex:1}
.pad-wrap{display:flex;flex-direction:column;align-items:center;gap:8px}
#pad{width:220px;height:140px;border-radius:16px;background:radial-gradient(circle,#1f2630 0%,#0f131a 100%);border:2px solid var(--bd);position:relative;touch-action:none;cursor:crosshair}
#dot{width:24px;height:24px;border-radius:50%;background:var(--ac);box-shadow:0 0 12px rgba(245,217,78,.7);position:absolute;left:50%;top:50%;transform:translate(-50%,-50%);pointer-events:none}
.ctrl{display:flex;justify-content:space-between;align-items:center;gap:10px;margin:7px 0;font-size:.85rem}
input[type=range]{flex:1;accent-color:var(--ac)}
input[type=text],input[type=password],select{background:#0d1117;color:var(--tx);border:1px solid var(--bd);border-radius:8px;padding:7px 9px;font:inherit;font-size:.84rem}
.sw{display:flex;align-items:center;gap:6px;cursor:pointer;font-size:.82rem}
.sw input{width:18px;height:18px;accent-color:var(--ac)}
.small{font-size:.74rem;color:var(--mu)}
</style>
</head>
<body>
<div class="hdr">
  <h1>🤖 BENDER</h1>
  <span class="pill" id="st">Conectando...</span>
</div>

<div class="card">
  <div class="ct"><span>Expressões &amp; Modos</span><span id="curMood" style="color:var(--ac)">Entediado</span></div>
  <div class="grid" id="moods">
    <button data-m="0">😒 Entediado</button>
    <button data-m="1">🤨 Desconfiado</button>
    <button data-m="2">😠 Bravo</button>
    <button data-m="3">🍺 Bêbado</button>
    <button data-m="4">🤑 Dinheiro $</button>
    <button data-m="5">🌀 Hipnotizado</button>
    <button data-m="6">🔴 Exterminador</button>
    <button data-m="7">🔥 Fogo/Charuto</button>
    <button data-m="8">🎵 Equalizador</button>
    <button data-m="9">😱 Assustado</button>
    <button data-m="10">😴 Dormindo</button>
  </div>
  <div class="row" style="margin-top:9px">
    <button onclick="api('/api/blink')">👁️ Piscar</button>
    <button class="warn" onclick="api('/api/shock')">⚡ Antena</button>
    <button id="btnAutoMood" onclick="toggleAutoMood()">🎲 Auto-Humor</button>
  </div>
</div>

<div class="card">
  <div class="ct">
    <span>Controle de Olhar</span>
    <label class="sw"><input type="checkbox" id="chkAutoGaze" checked onchange="setAutoGaze(this.checked)"> Autônomo</label>
  </div>
  <div class="pad-wrap">
    <div id="pad"><div id="dot"></div></div>
    <div class="small">Arraste para mirar os olhos • Duplo toque volta ao modo autônomo</div>
  </div>
  <div class="ctrl" style="margin-top:10px">
    <span>🎵 BPM Equalizador</span>
    <input type="range" id="bpm" min="70" max="180" value="122" oninput="bpmVal.textContent=this.value" onchange="api('/api/eq?bpm='+this.value)">
    <span id="bpmVal" style="width:36px;text-align:right">122</span>
  </div>
</div>

<div class="card">
  <div class="ct"><span>🔊 Áudio (MAX98357A + MicroSD)</span><span id="audSt" class="small">Verificando...</span></div>
  <div class="ctrl">
    <label class="sw"><input type="checkbox" id="audEn" checked onchange="saveAud()"> Som Ativo</label>
    <label class="sw"><input type="checkbox" id="autoTalk" onchange="saveAud()"> 🗣️ Tagarela</label>
  </div>
  <div class="ctrl">
    <span>Volume</span>
    <input type="range" id="vol" min="0" max="100" value="90" oninput="volVal.textContent=this.value+'%'" onchange="saveAud()">
    <span id="volVal" style="width:42px;text-align:right">90%</span>
  </div>
  <div class="row" style="margin-top:8px">
    <button onclick="api('/api/audio?rand=1')">🎲 Falar</button>
    <button onclick="api('/api/audio?test=1')">🎵 Testar</button>
    <button onclick="rescanSd()">🔄 Reler SD</button>
    <button onclick="api('/api/audio?stop=1')">⏹️ Parar</button>
  </div>
  <div id="wavBox" class="row" style="margin-top:8px"></div>
  <div class="small" style="margin-top:6px">Múltiplas frases aleatórias por modo: <code>angry.wav</code>, <code>angry_1.wav</code>, <code>angry_2.wav</code>... em <code>/bender/</code>!</div>
</div>

<div class="card">
  <div class="ct"><span>Telas &amp; Antena Touch (GPIO 32)</span><span id="touchRead" class="small">Touch: Livre</span></div>
  <div class="ctrl">
    <span>Rotação Esq / Dir</span>
    <div style="display:flex;gap:6px">
      <select id="rotL" onchange="saveDisp()"><option value="0">Esq 0°</option><option value="1">Esq 90°</option><option value="2">Esq 180°</option><option value="3">Esq 270°</option></select>
      <select id="rotR" onchange="saveDisp()"><option value="0">Dir 0°</option><option value="1">Dir 90°</option><option value="2">Dir 180°</option><option value="3">Dir 270°</option></select>
    </div>
  </div>
  <div class="ctrl">
    <label class="sw"><input type="checkbox" id="invCol" checked onchange="saveDisp()"> Inverter IPS</label>
    <label class="sw"><input type="checkbox" id="swapEye" onchange="saveDisp()"> Trocar Esq/Dir</label>
    <label class="sw"><input type="checkbox" id="fastSpi" checked onchange="saveDisp()"> Turbo 40MHz</label>
  </div>
  <div class="ctrl">
    <span>Sensor Antena</span>
    <select id="tCap" onchange="saveTouch()">
      <option value="1">Fio Capacitivo Direto (ESP32)</option>
      <option value="0">Módulo TTP223 (Digital)</option>
    </select>
  </div>
  <div class="ctrl">
    <span>Ação do Toque</span>
    <select id="tMode" onchange="saveTouch()">
      <option value="0">Toque: Próximo | Segurar: Choque</option>
      <option value="1">Sempre Próxima Animação</option>
      <option value="2">Sempre Choque + Bravo</option>
    </select>
  </div>
  <div class="ctrl" id="capRow">
    <span>Sensibilidade</span>
    <input type="range" id="tSens" min="55" max="92" value="78" oninput="tSensVal.textContent=this.value+'%'" onchange="saveTouch()">
    <span id="tSensVal" style="width:38px;text-align:right">78%</span>
    <button style="padding:6px 9px;font-size:.75rem" onclick="api('/api/touch?cal=1')">🎯 Calibrar</button>
  </div>
  <div class="ctrl">
    <label class="sw"><input type="checkbox" id="touchEn" checked onchange="saveTouch()"> Ativar Antena</label>
    <label class="sw" id="lowWrap"><input type="checkbox" id="touchLow" onchange="saveTouch()"> TTP223 Invertido</label>
  </div>
</div>

<div class="card">
  <div class="ct"><span>Wi-Fi da Casa (Opcional)</span><span id="staIp" class="small">AP: 192.168.4.1</span></div>
  <div class="row" style="margin-bottom:7px">
    <input type="text" id="wSsid" placeholder="Nome da rede Wi-Fi">
    <input type="password" id="wPass" placeholder="Senha">
  </div>
  <button style="width:100%" onclick="saveWifi()">Salvar Wi-Fi e Reiniciar</button>
  <div class="small" style="margin-top:6px">O ponto de acesso <b>Bender-WiFi</b> sempre fica ativo como reserva.</div>
</div>

<script>
const $=id=>document.getElementById(id);
let autoMood=false, lastGazeSent=0;

async function api(url){
  try{ const r=await fetch(url); if(r.ok) return await r.json(); }catch(e){}
  return null;
}

$('moods').addEventListener('click',e=>{
  const b=e.target.closest('button[data-m]');
  if(!b) return;
  const m=b.dataset.m;
  highlightMood(+m);
  api('/api/mood?m='+m);
});

function highlightMood(m){
  document.querySelectorAll('#moods button').forEach(b=>b.classList.toggle('on',+b.dataset.m===m));
}

function toggleAutoMood(){
  autoMood=!autoMood;
  $('btnAutoMood').classList.toggle('on',autoMood);
  api('/api/automood?en='+(autoMood?1:0));
}

function setAutoGaze(en){ api('/api/gaze?auto='+(en?1:0)); }

function saveDisp(){
  api(`/api/display?rotL=${$('rotL').value}&rotR=${$('rotR').value}&inv=${$('invCol').checked?1:0}&swap=${$('swapEye').checked?1:0}&fast=${$('fastSpi').checked?1:0}`);
}

function saveTouch(){
  const cap=$('tCap').value==='1';
  $('capRow').style.display=cap?'flex':'none';
  $('lowWrap').style.display=cap?'none':'flex';
  api(`/api/touch?en=${$('touchEn').checked?1:0}&cap=${cap?1:0}&low=${$('touchLow').checked?1:0}&mode=${$('tMode').value}&sens=${$('tSens').value}`);
}

function saveAud(){
  api(`/api/audio?en=${$('audEn').checked?1:0}&talk=${$('autoTalk').checked?1:0}&vol=${$('vol').value}`);
}

async function rescanSd(){
  await api('/api/audio?rescan=1');
  await loadWavs();
  pollStatus();
}

async function runDiag(){
  await api('/api/audio?diag=1');
  setTimeout(()=>{loadWavs();pollStatus();},1800);
}

async function loadWavs(){
  const list=await api('/api/wavs');
  const box=$('wavBox');
  if(!list || !list.length){ box.innerHTML=''; return; }
  box.innerHTML=list.map(p=>`<button style="flex:0 1 auto;padding:6px 9px;font-size:.75rem" onclick="api('/api/audio?play='+encodeURIComponent('${p}'))">▶ ${p.split('/').pop()}</button>`).join('');
}

async function saveWifi(){
  const s=encodeURIComponent($('wSsid').value.trim());
  const p=encodeURIComponent($('wPass').value);
  if(!s){alert('Digite o nome da rede Wi-Fi');return;}
  await api(`/api/wifi?ssid=${s}&pass=${p}`);
  alert('Wi-Fi salvo! O Bender vai reiniciar para conectar.');
}

const pad=$('pad'), dot=$('dot');
let dragging=false;
function sendPad(cx,cy){
  const r=pad.getBoundingClientRect();
  let nx=Math.max(-1,Math.min(1,((cx-r.left)/r.width)*2-1));
  let ny=Math.max(-1,Math.min(1,((cy-r.top)/r.height)*2-1));
  dot.style.left=((nx+1)*50)+'%';
  dot.style.top=((ny+1)*50)+'%';
  $('chkAutoGaze').checked=false;
  const now=Date.now();
  if(now-lastGazeSent>50){
    lastGazeSent=now;
    api(`/api/gaze?auto=0&x=${nx.toFixed(2)}&y=${ny.toFixed(2)}`);
  }
}
pad.addEventListener('pointerdown',e=>{dragging=true;pad.setPointerCapture(e.pointerId);sendPad(e.clientX,e.clientY);});
pad.addEventListener('pointermove',e=>{if(dragging)sendPad(e.clientX,e.clientY);});
pad.addEventListener('pointerup',()=>{dragging=false;});
pad.addEventListener('dblclick',()=>{dot.style.left='50%';dot.style.top='50%';$('chkAutoGaze').checked=true;setAutoGaze(true);});

async function pollStatus(){
  const d=await api('/api/status');
  if(!d) return;
  $('st').textContent=`${d.fps.toFixed(1)} FPS • ${d.heap} KB`;
  $('curMood').textContent=d.moodName;
  highlightMood(d.mood);
  autoMood=!!d.autoMood;
  $('btnAutoMood').classList.toggle('on',autoMood);
  if(!dragging) $('chkAutoGaze').checked=!!d.autoGaze;
  $('bpm').value=d.bpm; $('bpmVal').textContent=d.bpm;
  $('rotL').value=d.rotL; $('rotR').value=d.rotR;
  $('invCol').checked=!!d.inv; $('swapEye').checked=!!d.swap; $('fastSpi').checked=!!d.fast;
  $('touchEn').checked=!!d.touchEn; $('touchLow').checked=!!d.touchLow; $('tMode').value=d.touchMode;
  $('tCap').value=d.touchCap?'1':'0'; $('tSens').value=d.touchSens; $('tSensVal').textContent=d.touchSens+'%';
  $('capRow').style.display=d.touchCap?'flex':'none';
  $('lowWrap').style.display=d.touchCap?'none':'flex';
  $('touchRead').textContent=d.touchCap
    ?(d.touchNow?`FIO TOCADO! (${d.capRaw}/${d.capBase})`:`Fio: ${d.capRaw} / Base ${d.capBase}`)
    :(d.touchNow?'TTP223: TOCADO!':'TTP223: Livre');
  $('audEn').checked=!!d.audEn; $('autoTalk').checked=!!d.talk; $('vol').value=d.vol; $('volVal').textContent=d.vol+'%';
  $('audSt').textContent=(d.i2sOk?'I2S OK':'I2S OFF')+' • '+(d.sdOk?`SD ${d.sdMb}MB (${d.wavCnt} WAV)`:'Sem SD');
  if(d.staIp && d.staIp.length>3) $('staIp').textContent=`Rede: ${d.staIp}`;
}
pollStatus();
loadWavs();
setInterval(pollStatus,1500);
</script>
</body>
</html>)rawliteral";
