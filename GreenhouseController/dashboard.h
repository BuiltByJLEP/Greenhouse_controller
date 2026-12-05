#pragma once
#include <pgmspace.h>

// Mobile-friendly status and settings page served by the ESP32.
const char DASHBOARD_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="apple-mobile-web-app-capable" content="yes">
<title>Greenhouse</title>
<style>
  :root { --bg:#132017; --card:#1d2e23; --ink:#f3f7f3; --muted:#b4c4b7; --line:#2d4534; --ok:#3dbe6a; --off:#8a9a8d; --warn:#e0b03a; --bad:#e05a4f; --btn:#2a6b45; }
  * { box-sizing:border-box; }
  body { margin:0; font-family:-apple-system,BlinkMacSystemFont,Segoe UI,Roboto,sans-serif; background:var(--bg); color:var(--ink); }
  header { padding:18px 16px 8px; }
  h1 { margin:0; font-size:1.4rem; }
  .sub { color:var(--muted); font-size:0.9rem; margin-top:4px; }
  main { padding:8px 12px 40px; display:flex; flex-direction:column; gap:12px; max-width:720px; margin:0 auto; }
  .grid { display:grid; grid-template-columns:1fr 1fr; gap:10px; }
  .card { background:var(--card); border:1px solid var(--line); border-radius:14px; padding:14px; }
  .card.wide { grid-column:1 / -1; }
  .label { color:var(--muted); font-size:0.75rem; text-transform:uppercase; letter-spacing:.04em; }
  .value { font-size:1.8rem; font-weight:650; margin-top:4px; }
  .unit { font-size:1rem; font-weight:500; color:var(--muted); }
  .status-ok { color:var(--ok); }
  .status-bad { color:var(--bad); }
  .status-warn { color:var(--warn); }
  table { width:100%; border-collapse:collapse; }
  td { padding:8px 0; border-bottom:1px solid var(--line); vertical-align:middle; }
  tr:last-child td { border-bottom:0; }
  .dot { width:10px; height:10px; border-radius:50%; display:inline-block; margin-right:8px; background:var(--off); }
  .dot.on { background:var(--ok); }
  .row-btns { display:flex; gap:6px; flex-wrap:wrap; justify-content:flex-end; }
  button, .btn { appearance:none; border:0; border-radius:10px; padding:8px 10px; background:#2c3c32; color:var(--ink); font-size:0.85rem; font-weight:600; }
  button.active, .btn.active { background:var(--btn); }
  button.danger { background:#6b2a2a; }
  form .field { display:flex; justify-content:space-between; align-items:center; gap:12px; padding:8px 0; border-bottom:1px solid var(--line); }
  form label { color:var(--muted); font-size:0.95rem; }
  input[type=number], input[type=time], input[type=text] { width:110px; padding:8px; border-radius:8px; border:1px solid var(--line); background:#122017; color:var(--ink); font-size:1rem; }
  .save { width:100%; margin-top:12px; padding:14px; background:var(--btn); font-size:1rem; }
  .msg { margin-top:8px; color:var(--ok); min-height:1.2em; }
  .banner { background:#5a2a2a; border-radius:12px; padding:12px 14px; display:none; }
  .banner.show { display:block; }
</style>
</head>
<body>
<header>
  <h1>Greenhouse</h1>
  <div class="sub" id="clock">Connecting…</div>
</header>
<main>
  <div class="banner" id="banner"></div>
  <section class="grid">
    <div class="card"><div class="label">Temperature</div><div class="value" id="temp">--<span class="unit"> °F</span></div></div>
    <div class="card"><div class="label">Humidity</div><div class="value" id="hum">--<span class="unit"> %</span></div></div>
    <div class="card"><div class="label">Soil 1</div><div class="value" id="s1">--<span class="unit"> %</span></div><div class="sub" id="s1r"></div></div>
    <div class="card"><div class="label">Soil 2</div><div class="value" id="s2">--<span class="unit"> %</span></div><div class="sub" id="s2r"></div></div>
    <div class="card"><div class="label">Light</div><div class="value" id="lux">--<span class="unit"> lux</span></div></div>
    <div class="card"><div class="label">Reservoir</div><div class="value" id="water">--</div></div>
  </section>
  <section class="card">
    <div class="label">Equipment</div>
    <table>
      <tr><td><span class="dot" id="d-fan"></span>Fan</td><td class="row-btns" id="m-fan"></td></tr>
      <tr><td><span class="dot" id="d-heater"></span>Heater</td><td class="row-btns" id="m-heater"></td></tr>
      <tr><td><span class="dot" id="d-pump"></span>Water pump</td><td class="row-btns" id="m-pump"></td></tr>
      <tr><td><span class="dot" id="d-lights"></span>Grow lights</td><td class="row-btns" id="m-lights"></td></tr>
      <tr><td><span class="dot" id="d-vent"></span>Vent <span class="sub" id="vent-state"></span></td><td class="row-btns" id="m-vent"></td></tr>
    </table>
    <div class="sub" id="safeties" style="margin-top:8px"></div>
    <div class="row-btns" style="margin-top:10px; justify-content:flex-start">
      <button onclick="action('water_now')">Water one cycle now</button>
      <button onclick="action('open_vent')">Open vent</button>
      <button onclick="action('close_vent')">Close vent</button>
    </div>
  </section>
  <section class="card">
    <div class="label">Setpoints</div>
    <form onsubmit="return saveSettings(event)">
      <div class="field"><label>Heater on at (°F)</label><input type="number" step="0.5" id="heatOnF"></div>
      <div class="field"><label>Heater off at (°F)</label><input type="number" step="0.5" id="heatOffF"></div>
      <div class="field"><label>Fan on at (°F)</label><input type="number" step="0.5" id="fanOnF"></div>
      <div class="field"><label>Fan off at (°F)</label><input type="number" step="0.5" id="fanOffF"></div>
      <div class="field"><label>Vent opens at (°F)</label><input type="number" step="0.5" id="ventOpenF"></div>
      <div class="field"><label>Vent closes at (°F)</label><input type="number" step="0.5" id="ventCloseF"></div>
      <div class="field"><label>Water if soil below (%)</label><input type="number" step="1" id="soilOn"></div>
      <div class="field"><label>Stop watering at (%)</label><input type="number" step="1" id="soilOff"></div>
      <div class="field"><label>Lights on</label><input type="time" id="lightOn"></div>
      <div class="field"><label>Lights off</label><input type="time" id="lightOff"></div>
      <button class="save" type="submit">Save settings</button>
      <div class="msg" id="saveMsg"></div>
    </form>
  </section>
</main>
<script>
const keys = ['fan','heater','pump','lights','vent'];
function modeBtns(id, mode) {
  const el = document.getElementById('m-'+id);
  el.innerHTML = ['auto','on','off'].map(m =>
    `<button class="${mode===m?'active':''}" onclick="setMode('${id}','${m}')">${m[0].toUpperCase()+m.slice(1)}</button>`
  ).join('');
}
function fmt(n, d){ return (n===null || n===undefined || Number.isNaN(n)) ? '--' : Number(n).toFixed(d); }
function pad(n){ return String(n).padStart(2,'0'); }
function minsToTime(m){ return pad(Math.floor(m/60))+':'+pad(m%60); }
function timeToMins(s){ const [h,mi]=s.split(':'); return (+h)*60+(+mi); }
async function refresh(){
  try {
    const r = await fetch('/api/status');
    const s = await r.json();
    document.getElementById('clock').textContent =
      (s.time || '--') + (s.ip ? '  ·  '+s.ip : '') + (s.wifi ? '' : '  ·  Wi-Fi down') + (s.ntp ? '' : '  ·  clock not set');
    document.getElementById('temp').innerHTML = fmt(s.tempF,1)+'<span class="unit"> °F</span>';
    document.getElementById('hum').innerHTML = fmt(s.humidity,0)+'<span class="unit"> %</span>';
    document.getElementById('s1').innerHTML = fmt(s.soil1,0)+'<span class="unit"> %</span>';
    document.getElementById('s2').innerHTML = fmt(s.soil2,0)+'<span class="unit"> %</span>';
    document.getElementById('s1r').textContent = s.soil1Raw!=null ? 'raw '+s.soil1Raw : '';
    document.getElementById('s2r').textContent = s.soil2Raw!=null ? 'raw '+s.soil2Raw : '';
    document.getElementById('lux').innerHTML = s.lux==null ? 'not used' : fmt(s.lux,0)+'<span class="unit"> lux</span>';
    const water = document.getElementById('water');
    if (s.floatEnabled) {
      water.textContent = s.waterOk ? 'OK' : 'Low';
      water.className = 'value ' + (s.waterOk ? 'status-ok' : 'status-bad');
    } else { water.textContent = 'not used'; water.className='value'; }
    const banner = document.getElementById('banner');
    if (!s.sensorOk) { banner.textContent = 'Temperature sensor failed. Heater and watering are off until it is fixed.'; banner.className='banner show'; }
    else { banner.className='banner'; }
    keys.forEach(k => {
      const dev = s.devices[k];
      const dot = document.getElementById('d-'+k);
      const on = k==='vent' ? (dev.state==='open' || dev.state==='opening') : !!dev.state;
      dot.className = 'dot' + (on ? ' on' : '');
      modeBtns(k, dev.mode);
    });
    document.getElementById('vent-state').textContent = '('+s.devices.vent.state+')';
    const notes = [];
    if (s.heaterLockout) notes.push('Heater is in a mandatory rest period.');
    if (s.pumpCooldown) notes.push('Pump is in its cooldown period.');
    document.getElementById('safeties').textContent = notes.join(' ');
    const st = s.settings;
    if (st && !document.activeElement.matches('input')) {
      heatOnF.value=st.heatOnF; heatOffF.value=st.heatOffF;
      fanOnF.value=st.fanOnF; fanOffF.value=st.fanOffF;
      ventOpenF.value=st.ventOpenF; ventCloseF.value=st.ventCloseF;
      soilOn.value=st.soilOn; soilOff.value=st.soilOff;
      lightOn.value=minsToTime(st.lightOnMin); lightOff.value=minsToTime(st.lightOffMin);
    }
  } catch(e) {
    document.getElementById('clock').textContent = 'Cannot reach the controller.';
  }
}
async function setMode(id, mode){
  await fetch('/api/mode', {method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify({id, mode})});
  refresh();
}
async function action(name){
  await fetch('/api/action', {method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify({action:name})});
  refresh();
}
async function saveSettings(ev){
  ev.preventDefault();
  const body = {
    heatOnF:+heatOnF.value, heatOffF:+heatOffF.value,
    fanOnF:+fanOnF.value, fanOffF:+fanOffF.value,
    ventOpenF:+ventOpenF.value, ventCloseF:+ventCloseF.value,
    soilOn:+soilOn.value, soilOff:+soilOff.value,
    lightOnMin:timeToMins(lightOn.value), lightOffMin:timeToMins(lightOff.value)
  };
  const r = await fetch('/api/settings', {method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(body)});
  const j = await r.json();
  document.getElementById('saveMsg').textContent = j.ok ? 'Saved. The controller is using the new values now.' : (j.error || 'Could not save.');
  refresh();
  return false;
}
refresh();
setInterval(refresh, 3000);
</script>
</body>
</html>
)rawliteral";
