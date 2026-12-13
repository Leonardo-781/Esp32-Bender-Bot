#pragma once
#include <Arduino.h>

// Mobile-first Bender Control Panel (100% offline on Bender-WiFi!)
// Includes built-in browser MP3/M4A/OGG/WAV -> WAV 22050Hz 16-bit Mono converter,
// Wi-Fi MicroSD Audio Manager (upload/play/delete), and Wi-Fi Firmware OTA!
static const char WEB_UI_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="pt-BR">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>Bender Control</title>
<style>
:root{--bg:#0d1117;--card:#161b22;--bd:#2d333b;--tx:#e6edf3;--mu:#8b949e;--ac:#f5d94e;--warn:#f0883e;--ok:#3fb950;--err:#f85149}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;padding:12px;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--tx);max-width:520px;margin-inline:auto}
h1{font-size:1.15rem;margin:0;display:flex;align-items:center;gap:8px}
.hdr{display:flex;justify-content:space-between;align-items:center;margin-bottom:12px;padding-bottom:10px;border-bottom:1px solid var(--bd)}
.pill{font-size:.75rem;padding:3px 9px;border-radius:999px;background:var(--card);border:1px solid var(--bd);color:var(--mu);font-variant-numeric:tabular-nums}
.card{background:var(--card);border:1px solid var(--bd);border-radius:12px;padding:12px;margin-bottom:10px}
.ct{font-size:.78rem;text-transform:uppercase;letter-spacing:.05em;color:var(--mu);margin:0 0 9px;display:flex;justify-content:space-between;align-items:center;gap:6px}
.grid{display:grid;grid-template-columns:repeat(3,1fr);gap:7px}
button{font:inherit;font-size:.82rem;font-weight:600;color:var(--tx);background:#21262d;border:1px solid var(--bd);border-radius:9px;padding:10px 6px;cursor:pointer;transition:.12s}
button:active{transform:scale(.96)}
button:disabled{opacity:.45;cursor:not-allowed}
button.on{background:var(--ac);color:#0d1117;border-color:var(--ac)}
button.warn{border-color:rgba(240,136,62,.55);color:#ffb370}
button.pri{background:var(--ac);color:#0d1117;border-color:var(--ac)}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.row>*{flex:1}
.pad-wrap{display:flex;flex-direction:column;align-items:center;gap:8px}
#pad{width:220px;height:140px;border-radius:16px;background:radial-gradient(circle,#1f2630 0%,#0f131a 100%);border:2px solid var(--bd);position:relative;touch-action:none;cursor:crosshair}
#dot{width:24px;height:24px;border-radius:50%;background:var(--ac);box-shadow:0 0 12px rgba(245,217,78,.7);position:absolute;left:50%;top:50%;transform:translate(-50%,-50%);pointer-events:none}
.ctrl{display:flex;justify-content:space-between;align-items:center;gap:10px;margin:7px 0;font-size:.85rem}
input[type=range]{flex:1;accent-color:var(--ac)}
input[type=text],input[type=password],select{background:#0d1117;color:var(--tx);border:1px solid var(--bd);border-radius:8px;padding:7px 9px;font:inherit;font-size:.84rem}
input[type=file]{width:100%;font-size:.8rem;color:var(--mu);background:#0d1117;border:1px dashed var(--bd);border-radius:8px;padding:8px}
.sw{display:flex;align-items:center;gap:6px;cursor:pointer;font-size:.82rem}
.sw input{width:18px;height:18px;accent-color:var(--ac)}
.small{font-size:.74rem;color:var(--mu)}
.upbox{margin-top:10px;padding:10px;border-radius:10px;background:#0d1117;border:1px solid var(--bd)}
.bar{height:8px;border-radius:99px;background:#21262d;overflow:hidden;margin-top:7px;display:none}
.bar>div{height:100%;width:0%;background:var(--ok);transition:width .12s}
.wlist{display:flex;flex-wrap:wrap;gap:6px;margin-top:9px;max-height:210px;overflow-y:auto;padding-right:2px}
.wchip{display:inline-flex;align-items:center;background:#21262d;border:1px solid var(--bd);border-radius:8px;overflow:hidden;font-size:.75rem}
.wchip .wp{background:none;border:none;padding:6px 8px;font-size:.75rem;color:var(--tx);border-radius:0}
.wchip .wd{background:none;border:none;border-left:1px solid var(--bd);padding:6px 7px;font-size:.72rem;color:var(--err);border-radius:0}
.wchip .wk{color:var(--mu);font-size:.68rem;margin-left:3px}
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
    <button data-m="11">😄 Feliz</button>
    <button data-m="12">😍 Apaixonado</button>
    <button data-m="13">😎 Deal With It</button>
    <button data-m="14">😏 Piscadela</button>
    <button data-m="15">😵 Tonto X X</button>
    <button data-m="16">💻 Matrix</button>
    <button data-m="17">⏳ Carregando</button>
    <button data-m="18">⚠️ Glitch</button>
    <button data-m="19" style="grid-column:span 2;border-color:rgba(245,217,78,.65);color:#ffe47a">💡 Agora eu Entendi! (Show 22s)</button>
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
  <div class="ct"><span>🔊 Áudio &amp; MicroSD (Wi-Fi)</span><span id="audSt" class="small">Verificando...</span></div>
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

  <div class="upbox">
    <div class="ct" style="margin-bottom:7px"><span>📤 Enviar Áudios p/ SD (MP3 / WAV / M4A / OGG)</span></div>
    <div class="ctrl" style="margin-top:0">
      <span>Expressão</span>
      <select id="upMode" style="flex:1">
        <option value="normal">😒 Entediado (normal)</option>
        <option value="suspicious">🤨 Desconfiado (suspicious)</option>
        <option value="angry">😠 Bravo (angry)</option>
        <option value="drunk">🍺 Bêbado (drunk)</option>
        <option value="money">🤑 Dinheiro (money)</option>
        <option value="hypno">🌀 Hipnotizado (hypno)</option>
        <option value="terminator">🔴 Exterminador (terminator)</option>
        <option value="fire">🔥 Fogo / Charuto (fire)</option>
        <option value="equalizer">🎵 Música / EQ (equalizer)</option>
        <option value="shocked">😱 Assustado (shocked)</option>
        <option value="sleep">😴 Dormindo (sleep)</option>
        <option value="happy">😄 Feliz / Rindo (happy)</option>
        <option value="love">😍 Apaixonado (love)</option>
        <option value="cool">😎 Deal With It (cool)</option>
        <option value="wink">😏 Piscadela (wink)</option>
        <option value="dizzy">😵 Tonto / X X (dizzy)</option>
        <option value="matrix">💻 Matrix (matrix)</option>
        <option value="loading">⏳ Carregando (loading)</option>
        <option value="glitch">⚠️ Erro / Glitch (glitch)</option>
        <option value="eureka">💡 Agora Entendi! (eureka)</option>
        <option value="antenna_shock">⚡ Choque Antena (antenna_shock)</option>
        <option value="boot">🚀 Ao Ligar (boot)</option>
        <option value="custom">📁 Manter nome do arquivo</option>
      </select>
    </div>
    <input type="file" id="upFiles" accept="audio/*,.mp3,.wav,.m4a,.ogg,.flac,.aac,.webm" multiple>
    <div class="ctrl" style="flex-wrap:wrap;gap:8px;margin-top:8px">
      <label class="sw"><input type="checkbox" id="upNorm" checked> Normalizar</label>
      <label class="sw"><input type="checkbox" id="upRobo"> 🤖 Voz Robô</label>
      <label class="sw"><input type="checkbox" id="upPlay" checked> ▶ Tocar</label>
    </div>
    <button id="btnUp" class="pri" style="width:100%;margin-top:4px" onclick="uploadAudios()">⬆️ Converter &amp; Gravar no SD</button>
    <div class="bar" id="upBar"><div id="upFill"></div></div>
    <div id="upMsg" class="small" style="margin-top:6px">Converte MP3/M4A/OGG direto no navegador (sem internet) e salva em <code>/bender/</code> numerando automático!</div>
  </div>

  <div id="wavBox" class="wlist"></div>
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

<div class="card">
  <div class="ct"><span>🚀 Atualizar Firmware sem Fio (OTA)</span><span class="small">v3.0</span></div>
  <input type="file" id="otaFile" accept=".bin">
  <button id="btnOta" style="width:100%;margin-top:7px" onclick="uploadOta()">Atualizar Firmware (.bin)</button>
  <div class="bar" id="otaBar"><div id="otaFill"></div></div>
  <div id="otaMsg" class="small" style="margin-top:6px">Permite atualizar o ESP32 por Wi-Fi mesmo com a cabeça do Bender fechada.</div>
</div>

<script>
const $=id=>document.getElementById(id);
let autoMood=false, lastGazeSent=0, busyUpload=false;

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

async function delWav(path){
  const name=path.split('/').pop();
  if(!confirm(`Apagar "${name}" do cartão SD?`)) return;
  const r=await api('/api/sd/delete?f='+encodeURIComponent(path));
  if(r && r.ok){
    await loadWavs();
    pollStatus();
  } else {
    alert('Não foi possível apagar o arquivo.');
  }
}

async function loadWavs(){
  const list=await api('/api/wavs?detail=1');
  const box=$('wavBox');
  if(!list || !list.length){
    box.innerHTML='<span class="small">Nenhum arquivo .wav no cartão SD ainda.</span>';
    return;
  }
  box.innerHTML=list.map(it=>{
    const p=typeof it==='string'?it:it.p;
    const kb=typeof it==='string'?'':`<span class="wk">${it.kb}K</span>`;
    const n=p.split('/').pop().replace(/</g,'&lt;');
    const ep=encodeURIComponent(p);
    return `<span class="wchip"><button class="wp" onclick="api('/api/audio?play=${ep}')">▶ ${n}${kb}</button><button class="wd" title="Apagar" onclick="delWav(decodeURIComponent('${ep}'))">✕</button></span>`;
  }).join('');
}

async function convertToBenderWav(file, normalize, robotFx){
  const arr=await file.arrayBuffer();
  const AC=window.AudioContext||window.webkitAudioContext;
  const OAC=window.OfflineAudioContext||window.webkitOfflineAudioContext;
  if(!AC || !OAC){
    if(file.name.toLowerCase().endsWith('.wav')) return file;
    throw new Error('Navegador sem suporte a conversão WebAudio');
  }
  const ctx=new AC();
  let decoded;
  try{ decoded=await ctx.decodeAudioData(arr.slice(0)); }
  finally{ if(ctx.close) ctx.close().catch(()=>{}); }

  const SR=22050;
  const dur=Math.min(decoded.duration, 120);
  const len=Math.max(1, Math.ceil(dur*SR));
  const off=new OAC(1, len, SR);
  const src=off.createBufferSource();
  src.buffer=decoded;
  src.connect(off.destination);
  src.start(0);
  const rendered=await off.startRendering();
  const ch=rendered.getChannelData(0);
  const smp=new Float32Array(ch.length);
  smp.set(ch);

  if(robotFx){
    const d1=Math.round(SR*0.0031), d2=Math.round(SR*0.0047);
    const b1=new Float32Array(smp.length), b2=new Float32Array(smp.length);
    for(let i=0;i<smp.length;i++){
      b1[i]=smp[i]+(i>=d1?b1[i-d1]*0.36:0);
      b2[i]=smp[i]+(i>=d2?b2[i-d2]*0.25:0);
      const y=smp[i]*0.72+(b1[i]*0.16+b2[i]*0.12);
      smp[i]=y*(0.93+0.07*Math.cos(6.2831853*58*i/SR));
    }
  }

  let mean=0;
  for(let i=0;i<smp.length;i++) mean+=smp[i];
  mean/=smp.length;
  let peak=1e-6;
  for(let i=0;i<smp.length;i++){
    smp[i]-=mean;
    const a=Math.abs(smp[i]);
    if(a>peak) peak=a;
  }
  const gain=normalize?(0.89/peak):Math.min(1.0, 0.98/peak);

  const dataBytes=smp.length*2;
  const buf=new ArrayBuffer(44+dataBytes);
  const v=new DataView(buf);
  const ws=(o,s)=>{for(let i=0;i<s.length;i++)v.setUint8(o+i,s.charCodeAt(i));};
  ws(0,'RIFF'); v.setUint32(4,36+dataBytes,true); ws(8,'WAVE');
  ws(12,'fmt '); v.setUint32(16,16,true); v.setUint16(20,1,true); v.setUint16(22,1,true);
  v.setUint32(24,SR,true); v.setUint32(28,SR*2,true);
  v.setUint16(32,2,true); v.setUint16(34,16,true);
  ws(36,'data'); v.setUint32(40,dataBytes,true);
  let p=44;
  for(let i=0;i<smp.length;i++){
    let s=Math.max(-1,Math.min(1,smp[i]*gain));
    v.setInt16(p, s<0?s*32768:s*32767, true);
    p+=2;
  }
  return new Blob([buf], {type:'audio/wav'});
}

function xhrUpload(url, blob, filename, onProg){
  return new Promise((resolve,reject)=>{
    const fd=new FormData();
    fd.append('file', blob, filename);
    const x=new XMLHttpRequest();
    x.open('POST', url, true);
    x.upload.onprogress=e=>{ if(e.lengthComputable && onProg) onProg(e.loaded/e.total); };
    x.onload=()=>{
      try{ resolve({status:x.status, data:JSON.parse(x.responseText||'{}')}); }
      catch(e){ resolve({status:x.status, data:{ok:0,err:'Resposta inválida'}}); }
    };
    x.onerror=()=>reject(new Error('Falha de conexão Wi-Fi'));
    x.send(fd);
  });
}

async function uploadAudios(){
  const files=$('upFiles').files;
  if(!files || !files.length){ alert('Escolha um ou mais arquivos MP3/WAV primeiro!'); return; }
  const mode=$('upMode').value;
  const norm=$('upNorm').checked;
  const robo=$('upRobo').checked;
  const play=$('upPlay').checked;
  const msg=$('upMsg'), bar=$('upBar'), fill=$('upFill'), btn=$('btnUp');

  busyUpload=true;
  btn.disabled=true;
  bar.style.display='block';
  fill.style.background='var(--ok)';
  let okCount=0, lastSaved='';

  try{
    for(let i=0;i<files.length;i++){
      const f=files[i];
      const tag=`[${i+1}/${files.length}]`;
      fill.style.width='10%';
      msg.textContent=`${tag} Convertendo "${f.name}" → WAV 22kHz...`;

      let wavBlob;
      try{
        wavBlob=await convertToBenderWav(f, norm, robo);
      }catch(convErr){
        if(f.name.toLowerCase().endsWith('.wav')){
          wavBlob=f;
        } else {
          throw new Error(`Erro ao decodificar ${f.name}: ${convErr.message}`);
        }
      }

      const kb=Math.round(wavBlob.size/1024);
      const outName=f.name.replace(/\.[^.]+$/,'')+'.wav';
      const shouldPlay=(play && i===files.length-1)?1:0;
      const url=`/api/sd/upload?mode=${encodeURIComponent(mode)}&play=${shouldPlay}`;

      msg.textContent=`${tag} Gravando no SD (${kb} KB)...`;
      const res=await xhrUpload(url, wavBlob, outName, p=>{
        fill.style.width=Math.round(15+p*85)+'%';
      });
      if(!res.data || !res.data.ok){
        throw new Error((res.data && res.data.err) || `Erro HTTP ${res.status}`);
      }
      okCount++;
      lastSaved=res.data.path;
    }
    fill.style.width='100%';
    msg.innerHTML=`✅ <b>${okCount} áudio(s) gravado(s) no SD!</b> Último: <code>${lastSaved}</code>`;
    $('upFiles').value='';
    await loadWavs();
    pollStatus();
  }catch(e){
    fill.style.background='var(--err)';
    msg.textContent='❌ '+(e.message||e);
  }finally{
    busyUpload=false;
    btn.disabled=false;
  }
}

async function uploadOta(){
  const f=$('otaFile').files[0];
  if(!f){ alert('Selecione um arquivo .bin primeiro!'); return; }
  if(!confirm(`Gravar firmware "${f.name}" via Wi-Fi? O Bender vai reiniciar ao terminar.`)) return;
  const msg=$('otaMsg'), bar=$('otaBar'), fill=$('otaFill'), btn=$('btnOta');
  busyUpload=true; btn.disabled=true; bar.style.display='block'; fill.style.width='5%'; fill.style.background='var(--ac)';
  msg.textContent='Enviando firmware via OTA... não desligue o Bender!';
  try{
    const res=await xhrUpload('/api/ota', f, f.name, p=>{
      const pct=Math.round(p*100);
      fill.style.width=pct+'%';
      msg.textContent=`Gravando firmware: ${pct}%...`;
    });
    if(res.data && res.data.ok){
      fill.style.width='100%'; fill.style.background='var(--ok)';
      msg.textContent='✅ Firmware atualizado! Reiniciando Bender... recarregue em 5 segundos.';
      setTimeout(()=>location.reload(), 6000);
    } else {
      throw new Error((res.data && res.data.err)||'Falha no OTA');
    }
  }catch(e){
    fill.style.background='var(--err)';
    msg.textContent='❌ '+(e.message||e);
    busyUpload=false; btn.disabled=false;
  }
}

async function saveWifi(){
  const s=$('wSsid').value.trim();
  const p=$('wPass').value;
  if(!s){alert('Digite o nome da rede Wi-Fi');return;}
  try{
    await fetch('/api/wifi',{
      method:'POST',
      headers:{'Content-Type':'application/x-www-form-urlencoded'},
      body:`ssid=${encodeURIComponent(s)}&pass=${encodeURIComponent(p)}`
    });
  }catch(e){}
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
  if(busyUpload) return;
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
