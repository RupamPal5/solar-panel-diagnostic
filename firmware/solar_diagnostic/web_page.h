#pragma once
#include <pgmspace.h>

// Single-page offline phone web app for Surya-Jal (zero external requests).
// Stored in PROGMEM, under 20 KB, mobile-first (360 px+), daylight-readable.
static const char WEB_PAGE_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Surya-Jal</title>
<style>
:root{--bg:#f4f6f8;--card:#fff;--ink:#111827;--muted:#526071;--line:#dce2e8;--pri:#0b57d0;--pri2:#0842a0;--pass:#137333;--passbg:#e6f4ea;--warn:#b06000;--warnbg:#fef7e0;--fail:#c5221f;--failbg:#fce8e6;--skip:#5f6368;--skipbg:#eef0f2}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--ink);line-height:1.35;-webkit-font-smoothing:antialiased}
.wrap{max-width:680px;margin:0 auto;padding:12px 12px 32px}
header{display:flex;align-items:center;justify-content:space-between;gap:8px;padding:10px 14px;background:var(--card);border:1px solid var(--line);border-radius:14px;margin-bottom:12px}
.brand{display:flex;align-items:center;gap:10px;min-width:0}
.dot{width:12px;height:12px;border-radius:50%;background:var(--skip);flex:0 0 auto;border:2px solid #fff;box-shadow:0 0 0 1px rgba(0,0,0,.15)}
.dot.ok{background:var(--pass)}
.dot.err{background:var(--fail)}
h1{font-size:1.12rem;margin:0;font-weight:800;letter-spacing:-.01em}
.ip{font-size:.78rem;color:var(--muted);font-family:ui-monospace,Consolas,monospace;white-space:nowrap}
.sec{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:12px;margin-bottom:12px}
.sec-h{display:flex;align-items:center;justify-content:space-between;gap:8px;margin:0 0 10px}
h2{font-size:.82rem;text-transform:uppercase;letter-spacing:.06em;color:var(--muted);margin:0;font-weight:700}
.badge{font-size:.7rem;font-weight:800;letter-spacing:.05em;padding:3px 7px;border-radius:99px;text-transform:uppercase;border:1px solid transparent}
.b-sim{background:var(--warnbg);color:var(--warn);border-color:#f2c97d}
.b-pass{background:var(--passbg);color:var(--pass);border-color:#a8dab5}
.b-warn{background:var(--warnbg);color:var(--warn);border-color:#f2c97d}
.b-fail{background:var(--failbg);color:var(--fail);border-color:#f2b8b5}
.b-skip{background:var(--skipbg);color:var(--skip);border-color:#d2d6dc}
.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}
@media(min-width:520px){.grid{grid-template-columns:repeat(3,minmax(0,1fr))}}
.tile{background:#f8fafc;border:1px solid var(--line);border-radius:10px;padding:10px}
.tile .k{font-size:.74rem;color:var(--muted);font-weight:600}
.tile .v{font-size:1.25rem;font-weight:800;margin-top:2px;font-variant-numeric:tabular-nums}
.tile .u{font-size:.78rem;font-weight:600;color:var(--muted);margin-left:2px}
button{font:inherit;cursor:pointer;border:1px solid var(--line);background:#fff;color:var(--ink);border-radius:10px;min-height:48px;padding:10px 12px;font-weight:700;touch-action:manipulation;transition:background .12s,border-color .12s,transform .06s}
button:active{transform:scale(.98)}
button:disabled{opacity:.6;cursor:wait}
.btn-pri{width:100%;background:var(--pri);border-color:var(--pri);color:#fff;font-size:1rem;min-height:54px;display:flex;align-items:center;justify-content:center;gap:8px}
.btn-pri:hover{background:var(--pri2)}
.fgrid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}
@media(min-width:520px){.fgrid{grid-template-columns:repeat(3,minmax(0,1fr))}}
.fbtn{font-size:.86rem;line-height:1.15;padding:8px 10px;text-align:center}
.fbtn.active{background:var(--failbg);border-color:var(--fail);color:var(--fail)}
.fbtn.clear{background:#f1f5f9;border-color:#cbd5e1}
.cgrid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}
.verdict{display:flex;align-items:center;justify-content:space-between;gap:8px;padding:10px 12px;border-radius:10px;margin:10px 0 8px;border:1px solid var(--line);font-weight:800}
.checks{display:flex;flex-direction:column;gap:6px}
.chk{border:1px solid var(--line);border-left:5px solid var(--skip);border-radius:10px;padding:9px 10px;background:#fff}
.chk.pass{border-left-color:var(--pass);background:#f6fbf7}
.chk.warn{border-left-color:var(--warn);background:#fffcf2}
.chk.fail{border-left-color:var(--fail);background:#fff6f5}
.chk.skip{border-left-color:var(--skip);background:#f7f8f9}
.chk-top{display:flex;align-items:center;justify-content:space-between;gap:8px}
.chk-name{font-weight:800;font-size:.92rem}
.chk-det{font-size:.84rem;color:var(--ink);margin-top:3px}
.chk-fix{font-size:.82rem;color:#374151;margin-top:4px;padding-top:4px;border-top:1px dashed rgba(0,0,0,.12)}
.log{font-family:ui-monospace,Consolas,monospace;font-size:.76rem;max-height:190px;overflow:auto;display:flex;flex-direction:column;gap:4px}
.log div{padding:4px 6px;border-radius:6px;background:#f8fafc;border:1px solid #ebeff3;word-break:break-word}
.spin{width:16px;height:16px;border:2.5px solid rgba(255,255,255,.35);border-top-color:#fff;border-radius:50%;animation:sp .7s linear infinite;display:none}
.busy .spin{display:inline-block}
@keyframes sp{to{transform:rotate(360deg)}}
.sweep-box{margin-top:8px;font-size:.82rem;color:var(--muted);display:none}
.sweep-box table{width:100%;border-collapse:collapse;margin-top:6px;font-variant-numeric:tabular-nums}
.sweep-box th,.sweep-box td{border-bottom:1px solid var(--line);padding:5px 4px;text-align:right}
.sweep-box th:first-child,.sweep-box td:first-child{text-align:left}
.chart{display:block;width:100%;margin-top:8px;background:#f8fafc;border:1px solid var(--line);border-radius:8px}
.muted{color:var(--muted);font-size:.8rem}
.tsrc{font-size:.62rem;font-weight:800;letter-spacing:.05em;padding:1px 5px;border-radius:99px;margin-left:5px;vertical-align:1px;text-transform:uppercase}
.tsrc.sim{background:var(--warnbg);color:var(--warn)}
.tsrc.real{background:var(--passbg);color:var(--pass)}
.temprow{display:flex;align-items:center;gap:10px}
.temprow input[type=range]{flex:1;min-width:0;height:36px;accent-color:var(--pri)}
.tempval{font-weight:800;font-variant-numeric:tabular-nums;min-width:66px;text-align:right;font-size:1.05rem}
.toast{position:fixed;left:50%;bottom:16px;transform:translateX(-50%);max-width:92vw;background:#111827;color:#fff;padding:10px 14px;border-radius:10px;font-size:.86rem;font-weight:600;box-shadow:0 6px 20px rgba(0,0,0,.28);opacity:0;pointer-events:none;transition:opacity .2s;z-index:9;text-align:center}
.toast.show{opacity:1}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div class="brand">
      <span class="dot" id="connDot" title="Connection status"></span>
      <h1>Surya-Jal</h1>
    </div>
    <span class="ip" id="boardIp">--</span>
  </header>

  <section class="sec">
    <div class="sec-h"><h2>Live readings</h2><span class="muted" id="pumpPill">Pump: --</span></div>
    <div class="grid">
      <div class="tile"><div class="k">Panel V</div><div class="v"><span id="tPv">--</span><span class="u">V</span></div></div>
      <div class="tile"><div class="k">Panel A</div><div class="v"><span id="tPa">--</span><span class="u">A</span></div></div>
      <div class="tile"><div class="k">Temperature<span class="tsrc" id="tTempTag"></span></div><div class="v"><span id="tTemp">--</span><span class="u">&deg;C</span></div></div>
      <div class="tile"><div class="k">Light</div><div class="v"><span id="tLight">--</span></div></div>
      <div class="tile"><div class="k">Soil</div><div class="v"><span id="tSoil">--</span></div></div>
      <div class="tile"><div class="k">Battery</div><div class="v"><span id="tBatt">--</span><span class="u">V</span></div></div>
    </div>
  </section>

  <section class="sec">
    <div class="sec-h"><h2>Self-diagnosis</h2><span class="muted" id="simHint"></span></div>
    <button type="button" class="btn-pri" id="btnDiag"><span class="spin"></span><span id="btnDiagTxt">WHAT'S WRONG?</span></button>
    <div id="diagOut"></div>
  </section>

  <section class="sec">
    <div class="sec-h"><h2>Break it (simulated)</h2><span class="badge b-sim">SIMULATED</span></div>
    <div class="fgrid" id="faultGrid">
      <button type="button" class="fbtn" data-f="panel_dark">Panel dark</button>
      <button type="button" class="fbtn" data-f="diode_rev">Diode reversed</button>
      <button type="button" class="fbtn" data-f="load_open_3">Load 3 open</button>
      <button type="button" class="fbtn" data-f="relay_dead">Relay board dead</button>
      <button type="button" class="fbtn" data-f="ldr_dead">LDR dead</button>
      <button type="button" class="fbtn" data-f="soil_open">Soil open</button>
      <button type="button" class="fbtn" data-f="temp_missing">Temp missing</button>
      <button type="button" class="fbtn" data-f="batt_low">Battery low</button>
      <button type="button" class="fbtn clear" id="btnClearFault">CLEAR</button>
    </div>
  </section>

  <section class="sec">
    <div class="sec-h"><h2>Temperature probe</h2><span class="badge b-skip" id="tempBadge">NO PROBE</span></div>
    <div class="temprow">
      <input type="range" id="tempSlider" min="10" max="90" step="1" value="45" aria-label="Simulated panel temperature">
      <span class="tempval" id="tempVal">45 &deg;C</span>
    </div>
    <div class="cgrid" style="margin-top:8px">
      <button type="button" id="btnTempSet">Set sim temp</button>
      <button type="button" id="btnTempClear">Clear sim temp</button>
    </div>
    <div class="muted" id="tempNote" style="margin-top:8px">No DS18B20 probe &mdash; drag the slider and tap Set sim temp.</div>
  </section>

  <section class="sec">
    <div class="sec-h"><h2>Controls</h2></div>
    <div class="cgrid">
      <button type="button" id="btnSweep">Sweep (I-V curve)</button>
      <button type="button" id="btnWipe">Wipe (servo)</button>
      <button type="button" id="btnPumpOn">Pump ON</button>
      <button type="button" id="btnPumpOff">Pump OFF</button>
      <button type="button" id="btnDance">Relay dance</button>
      <button type="button" id="btnCap">Capture light ref</button>
    </div>
    <div class="sweep-box" id="sweepBox"></div>
  </section>

  <section class="sec">
    <div class="sec-h"><h2>Log</h2><span class="muted">last 20</span></div>
    <div class="log" id="log"></div>
  </section>
</div>
<div class="toast" id="toast" role="status" aria-live="polite"></div>
<script>
(function(){
  const $=id=>document.getElementById(id);
  const logs=[];
  let activeFault='';
  let polling=false;
  let lastTempSrc=null;
  let toastTimer=null;

  function toast(msg){
    const el=$('toast');
    el.textContent=msg;el.classList.add('show');
    clearTimeout(toastTimer);
    toastTimer=setTimeout(()=>el.classList.remove('show'),4500);
  }
  function addLog(msg){
    const t=new Date().toTimeString().slice(0,8);
    logs.unshift(t+'  '+msg);
    if(logs.length>20)logs.length=20;
    const el=$('log');
    el.innerHTML=logs.map(s=>'<div>'+esc(s)+'</div>').join('');
  }
  function esc(s){return String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
  async function api(url,timeoutMs){
    const ac=new AbortController();
    const timer=setTimeout(()=>ac.abort(),timeoutMs||15000);
    try{
      const r=await fetch(url,{signal:ac.signal,cache:'no-store'});
      if(!r.ok)throw new Error('HTTP '+r.status);
      return await r.json();
    }finally{clearTimeout(timer)}
  }
  function fmt(v,d){return (v===null||v===undefined||Number.isNaN(Number(v)))?'--':Number(v).toFixed(d)}
  function fmtA(v){const a=Math.abs(Number(v));return a>=1?fmt(v,2):a>=0.01?fmt(v,3):a>=1e-4?fmt(v,5):fmt(v,6)}
  function setFaultUI(f){
    activeFault=f||'';
    document.querySelectorAll('.fbtn[data-f]').forEach(b=>{
      b.classList.toggle('active',b.dataset.f===activeFault);
    });
    $('simHint').textContent=activeFault?('SIMULATED: '+activeFault):'';
  }
  function setDot(ok){
    const d=$('connDot');
    d.className='dot '+(ok?'ok':'err');
  }
  async function poll(){
    if(polling)return;
    polling=true;
    try{
      const d=await api('/api/state',4000);
      setDot(true);
      $('boardIp').textContent=d.ip||location.host;
      $('tPv').textContent=fmt(d.panel_v,2);
      $('tPa').textContent=fmtA(d.panel_i);
      $('tTemp').textContent=fmt(d.temp_c,1);
      const tsrc=d.temp_src||'none';
      const tag=$('tTempTag');
      tag.textContent=tsrc==='real'?'real':tsrc==='fake'?'sim':'';
      tag.className='tsrc'+(tsrc==='real'?' real':tsrc==='fake'?' sim':'');
      $('tempBadge').textContent=tsrc==='real'?'REAL PROBE':tsrc==='fake'?'SIMULATED':'NO PROBE';
      $('tempBadge').className='badge '+(tsrc==='real'?'b-pass':tsrc==='fake'?'b-sim':'b-skip');
      const real=tsrc==='real';
      const sl=$('tempSlider');
      if(real){
        if(d.temp_c!==null&&d.temp_c!==undefined){
          sl.value=Math.max(10,Math.min(90,Math.round(Number(d.temp_c))));
          $('tempVal').textContent=fmt(d.temp_c,1)+' \u00b0C';
        }
        $('tempNote').textContent='DS18B20 probe detected \u2014 real temperature is in use. Simulated value is ignored.';
      }else if(tsrc==='fake'){
        if(document.activeElement!==sl&&d.fake_temp!==null&&d.fake_temp!==undefined){
          sl.value=Math.round(Number(d.fake_temp));
          $('tempVal').textContent=sl.value+' \u00b0C';
        }
        $('tempNote').textContent='Simulated value in use \u2014 no DS18B20 probe connected.';
      }else{
        $('tempNote').textContent='No DS18B20 probe \u2014 drag the slider and tap Set sim temp.';
      }
      sl.disabled=real;$('btnTempSet').disabled=real;
      if(lastTempSrc!==null&&lastTempSrc!=='real'&&real){
        toast('Real temperature probe detected \u2014 using real temperature');
        addLog('DS18B20 probe detected \u2014 real temperature');
      }
      lastTempSrc=tsrc;
      $('tLight').textContent=(d.light===null||d.light===undefined)?'--':d.light;
      $('tSoil').textContent=(d.soil_raw===null||d.soil_raw===undefined)?'--':d.soil_raw;
      $('tBatt').textContent=fmt(d.batt_v,2);
      $('pumpPill').textContent='Pump: '+(d.pump?'ON':'OFF');
      if(typeof d.active_fault==='string')setFaultUI(d.active_fault);
    }catch(e){
      setDot(false);
    }finally{polling=false}
  }
  function badge(st){
    const m={pass:'PASS',warn:'WARN',fail:'FAIL',skip:'SKIP'};
    return '<span class="badge b-'+esc(st)+'">'+(m[st]||esc(st))+'</span>';
  }
  function renderDiag(d){
    const v=d.verdict||'skip';
    const cls='b-'+v;
    let html='<div class="verdict"><span>Overall verdict</span><span class="badge '+cls+'">'+esc(v.toUpperCase())+'</span></div><div class="checks">';
    (d.checks||[]).forEach(c=>{
      html+='<div class="chk '+esc(c.status)+'">'
        +'<div class="chk-top"><span class="chk-name">'+esc(c.name)+'</span>'+badge(c.status)+'</div>'
        +'<div class="chk-det">'+esc(c.detail)+'</div>'
        +(c.fix?'<div class="chk-fix"><b>Fix:</b> '+esc(c.fix)+'</div>':'')
        +'</div>';
    });
    html+='</div>';
    $('diagOut').innerHTML=html;
  }
  function svgChart(pts,xl,yl,col,ring){
    const W=320,H=150,L=40,R=10,T=12,B=24;
    const xd=Math.max(1e-3,...pts.map(p=>p[0])),yd=Math.max(1e-9,...pts.map(p=>p[1]));
    const xm=xd*1.06,ym=yd*1.18;
    const X=v=>L+(v/xm)*(W-L-R),Y=v=>H-B-(v/ym)*(H-T-B);
    const P=a=>a.map(p=>X(p[0]).toFixed(1)+','+Y(p[1]).toFixed(1)).join(' ');
    let s='<svg class="chart" viewBox="0 0 '+W+' '+H+'" role="img" aria-label="'+xl+'-'+yl+' curve">';
    s+='<line x1="'+L+'" y1="'+(H-B)+'" x2="'+(W-R)+'" y2="'+(H-B)+'" stroke="#9aa4b2"/>';
    s+='<line x1="'+L+'" y1="'+T+'" x2="'+L+'" y2="'+(H-B)+'" stroke="#9aa4b2"/>';
    s+='<polyline points="'+P(pts)+'" fill="none" stroke="'+col+'" stroke-width="2.2" stroke-linejoin="round"/>';
    pts.forEach(p=>{s+='<circle cx="'+X(p[0]).toFixed(1)+'" cy="'+Y(p[1]).toFixed(1)+'" r="2.4" fill="'+col+'"/>'});
    if(ring)s+='<circle cx="'+X(ring[0]).toFixed(1)+'" cy="'+Y(ring[1]).toFixed(1)+'" r="5.5" fill="none" stroke="#c5221f" stroke-width="1.6"/>';
    s+='<text x="'+(L+4)+'" y="'+(T+9)+'" font-size="9" fill="#526071">'+yl+' max '+fmtA(yd)+'</text>';
    s+='<text x="'+(W-R)+'" y="'+(H-7)+'" text-anchor="end" font-size="9" fill="#526071">'+xl+' max '+fmtA(xd)+'</text>';
    return s+'</svg>';
  }
  async function runDiag(){
    const b=$('btnDiag');
    b.disabled=true;b.classList.add('busy');$('btnDiagTxt').textContent='Checking...';
    try{
      const d=await api('/api/diag',15000);
      renderDiag(d);
      addLog('Diag: '+String(d.verdict||'--').toUpperCase()+(activeFault?' [SIM '+activeFault+']':''));
      poll();
    }catch(e){
      addLog('Diag error: '+e.message);
      $('diagOut').innerHTML='<div class="verdict"><span>Request failed: '+esc(e.message)+'</span><span class="badge b-fail">ERR</span></div>';
    }finally{
      b.disabled=false;b.classList.remove('busy');$('btnDiagTxt').textContent="WHAT'S WRONG?";
    }
  }
  async function act(label,url,btn,cb,errCb){
    if(btn)btn.disabled=true;
    try{
      const d=await api(url,15000);
      addLog(label+(d.ok?' OK':' failed'));
      if(cb)cb(d);
      poll();
    }catch(e){
      addLog(label+' error: '+e.message);
      if(errCb)errCb(e);
    }finally{if(btn)btn.disabled=false}
  }
  $('btnDiag').onclick=runDiag;
  $('btnSweep').onclick=function(){
    const box=$('sweepBox');
    box.style.display='block';box.textContent='Sweeping... (~3 s)';
    act('Sweep (I-V)','/api/sweep',this,d=>{
      if(!d.ok){box.textContent='Sweep failed: '+(d.error||'check INA219');return;}
      const st=(d.steps||[]).map(s=>[Number(s.v)||0,Number(s.i)||0]);
      const iv=[[0,Number(d.isc)||0]].concat(st,[[Number(d.voc)||0,0]]);
      const pv=[[0,0]].concat(st.map(p=>[p[0],p[0]*p[1]]),[[Number(d.voc)||0,0]]);
      let pm=pv[0];pv.forEach(p=>{if(p[1]>pm[1])pm=p});
      let h='<b>Voc:</b> '+fmt(d.voc,2)+' V &nbsp; <b>Isc:</b> '+fmtA(d.isc)+' A &nbsp; <b>Pmax:</b> '+fmtA(d.pmax)+' W &nbsp; <b>FF:</b> '+fmt(d.ff,2);
      h+=svgChart(iv,'V','I','#0b57d0',null);
      h+=svgChart(pv,'V','P','#b06000',pm);
      h+='<div class="muted" style="margin-top:4px">I-V (blue) and P-V (orange). Red ring = max power point: '+fmt(pm[0],2)+' V, '+fmtA(pm[1])+' W.</div>';
      h+='<table><tr><th>Ch</th><th>Nom</th><th>V</th><th>A</th><th>Meas</th></tr>';
      (d.steps||[]).forEach(s=>{
        h+='<tr><td>K'+s.ch+'</td><td>'+fmt(s.ohm,1)+'&Omega;</td><td>'+fmt(s.v,2)+'</td><td>'+fmtA(s.i)+'</td><td>'+(s.r_meas>0?fmt(s.r_meas,1)+'&Omega;':'--')+'</td></tr>';
      });
      h+='</table>';
      box.innerHTML=h;box.style.display='block';
    },e=>{box.textContent='Sweep error: '+e.message});
  };
  $('btnWipe').onclick=function(){act('Wipe','/api/wipe',this)};
  $('btnPumpOn').onclick=function(){act('Pump ON','/api/pump?on=1',this)};
  $('btnPumpOff').onclick=function(){act('Pump OFF','/api/pump?on=0',this)};
  $('btnDance').onclick=function(){act('Relay dance','/api/dance',this)};
  $('btnCap').onclick=function(){act('Capture light ref','/api/capture',this,d=>{if(d.light_ref!==undefined)addLog('Light ref = '+d.light_ref)})};
  $('tempSlider').oninput=function(){$('tempVal').textContent=this.value+' \u00b0C'};
  $('btnTempSet').onclick=function(){
    const v=Math.round(Number($('tempSlider').value));
    act('Set sim temp '+v+' C','/api/temp?set='+v,this,d=>{
      if(d.ok){addLog('Simulated temperature = '+fmt(d.temp_c,1)+' \u00b0C');toast('Simulated temperature set to '+fmt(d.temp_c,1)+' \u00b0C');}
    });
  };
  $('btnTempClear').onclick=function(){
    act('Clear sim temp','/api/temp?clear=1',this,d=>{
      if(d.ok){addLog('Simulated temperature cleared');toast('Simulated temperature cleared');}
    });
  };
  document.querySelectorAll('.fbtn[data-f]').forEach(b=>{
    b.onclick=()=>act('Sim fault '+b.dataset.f,'/api/fault?set='+encodeURIComponent(b.dataset.f),b,d=>setFaultUI(d.active_fault));
  });
  $('btnClearFault').onclick=function(){act('Clear fault','/api/fault?clear=1',this,d=>setFaultUI(d.active_fault))};
  addLog('Ready');
  poll();
  setInterval(poll,2000);
})();
</script>
</body>
</html>
)rawliteral";
