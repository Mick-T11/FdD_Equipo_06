#pragma once
#include <pgmspace.h>
const char DASHBOARD_HTML[] PROGMEM = R"PULSERA(<!doctype html>
<html lang="es">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="color-scheme" content="dark">
  <title>Pulsera v2 · Sensores y motores</title>
  <style>
    :root { color-scheme: dark; font: 16px/1.5 system-ui, sans-serif; color: #eff6f7; background: #0c1519; }
    * { box-sizing: border-box; }
    body { margin: 0; }
    main { max-width: 1100px; margin: auto; padding: clamp(1rem, 4vw, 3rem); }
    h1, h2, p { margin: 0; }
    h1 { font-size: clamp(2rem, 5vw, 3rem); letter-spacing: -.05em; }
    h2 { font-size: 1.05rem; }
    .row { display: flex; align-items: center; justify-content: space-between; gap: 1rem; flex-wrap: wrap; }
    header, .controls { margin-bottom: 1rem; }
    .panel { background: #142228; border: 1px solid #2b4048; border-radius: 1rem; padding: 1.2rem; margin-bottom: 1rem; }
    .metrics { display: grid; grid-template-columns: repeat(3, 1fr); gap: 1rem; }
    .value { margin: .7rem 0; color: #85ecc6; font-size: clamp(2rem, 5vw, 3.4rem); line-height: 1; font-variant-numeric: tabular-nums; }
    .unit { font-size: 1rem; color: #adc3ca; margin-left: .35rem; }
    .muted, .axes { color: #adc3ca; font-size: .88rem; }
    .axes { margin-top: .6rem; font-variant-numeric: tabular-nums; }
    select, button { font: inherit; padding: .6rem .8rem; color: inherit; background: #23353c; border: 1px solid #49606a; border-radius: .5rem; }
    button { cursor: pointer; font-weight: 650; }
    button:disabled { opacity: .45; cursor: default; }
    button:hover:enabled { border-color: #85ecc6; }
    label { display: flex; gap: .5rem; align-items: center; }
    input { accent-color: #85ecc6; }
    .status { color: #adc3ca; font-size: .9rem; }
    .status[data-tone="ok"] { color: #85ecc6; }
    .status[data-tone="warn"] { color: #ffd291; }
    .motor-actions { display: flex; gap: .6rem; align-items: center; margin: 1rem 0 .65rem; flex-wrap: wrap; }
    #motorButton { background: #23493f; }
    canvas { display: block; width: 100%; height: 230px; margin-top: .7rem; }
    :focus-visible { outline: 2px solid #85ecc6; outline-offset: 3px; }
    [hidden] { display: none !important; }
    @media (max-width: 720px) { .metrics { grid-template-columns: 1fr; gap: 0; } canvas { height: 180px; } }
  </style>
</head>
<body>
<main>
  <header class="row">
    <h1>Pulsera v2</h1>
    <span id="connection" class="status" role="status">Conectando al ESP8266</span>
  </header>
  <p id="previewNotice" class="panel status" hidden>Vista previa local con datos simulados. El control físico estará disponible en el panel del ESP8266.</p>
  <section class="controls row" aria-label="Medición">
    <label>Frecuencia
      <select id="mode">
        <option value="movement">Movimiento · 2–12 Hz</option>
        <option value="bench">Motor en banco · 35–220 Hz</option>
      </select>
    </label>
    <label><input id="simulation" type="checkbox"> Datos simulados</label>
  </section>
  <div class="metrics">
    <section class="panel">
      <h2>Frecuencia estimada</h2>
      <p class="value"><span id="frequency">—</span><span class="unit">Hz</span></p>
      <p class="muted" id="quality">Esperando muestras del MPU6050.</p>
    </section>
    <section class="panel">
      <h2>Acelerómetro</h2>
      <p class="value"><span id="acceleration">—</span><span class="unit">m/s²</span></p>
      <p class="muted">Magnitud RMS total. Incluye gravedad.</p>
      <p class="axes" id="accelAxes">Medias X — · Y — · Z —</p>
    </section>
    <section class="panel">
      <h2>Giroscopio</h2>
      <p class="value"><span id="angularSpeed">—</span><span class="unit">°/s</span></p>
      <p class="muted">Magnitud RMS de la velocidad angular.</p>
      <p class="axes" id="gyroAxes">Medias X — · Y — · Z —</p>
    </section>
  </div>
  <section class="panel" aria-labelledby="historyTitle">
    <div class="row">
      <div><h2 id="historyTitle">Registro de sensores</h2><p id="readingCount" class="muted">0 intervalos</p></div>
      <button id="download" disabled>Descargar CSV</button>
    </div>
    <canvas id="plot" role="img" aria-label="Historial de frecuencia"></canvas>
    <p class="muted">Cada fila contiene unos 2 segundos de medición, con Hz, aceleración, velocidad angular y medias de los seis ejes.</p>
  </section>
  <section class="panel" aria-labelledby="motorTitle">
    <h2 id="motorTitle">Prueba manual de los ERM</h2>
    <p class="muted">Con la pulsera en la mesa y VM verificado, descarga el CSV de datos reales para habilitar el botón.</p>
    <div class="motor-actions">
      <label>Motor <select id="motorChannel"><option value="A">ERM A</option><option value="B">ERM B</option></select></label>
      <button id="motorButton" disabled>Dar pulso de 300 ms</button>
    </div>
    <p id="motorStatus" class="status" role="status">Recolecta datos reales y descarga el CSV.</p>
    <p class="muted">Cada clic acciona un motor. La adquisición se reanuda con una ventana nueva después del pulso.</p>
  </section>
</main>
<script src="/spectrum.js"></script>
<script>
'use strict';
const byId = id => document.getElementById(id);
const preview = location.protocol === 'file:';
const simulation = byId('simulation');
const mode = byId('mode');
const download = byId('download');
const motorButton = byId('motorButton');
const FRAME_SAMPLES = 2048;
const HISTORY_LIMIT = 720;
const bands = {
  movement: {minHz: 2, maxHz: 12, demoHz: 4.8},
  bench: {minHz: 35, maxHz: 220, demoHz: 145}
};
const number = new Intl.NumberFormat('es', {maximumFractionDigits: 2});
const reasonText = {
  ok: 'Pico periódico en el acelerómetro.', weak: 'Señal insuficiente para estimar Hz.',
  unstable: 'Sin un pico estable.', clipped: 'Acelerómetro saturado.', invalid: 'Intervalo inválido.'
};
const histories = new Map();
let activeBoot = null;
let lastSequence = null;
let lastFrameAt = 0;
let state = null;
let stateAt = 0;
let exportedBoot = null;
let generation = 0;
let pollTimer;
let busy = false;
let demoSequence = 0;
let demoTime = 0;

function history() {
  const source = simulation.checked ? 'demo' : String(activeBoot);
  const key = source + '/' + mode.value;
  if (!histories.has(key)) histories.set(key, []);
  return histories.get(key);
}

function connection(text, tone = '') {
  byId('connection').textContent = text;
  byId('connection').dataset.tone = tone;
}

function clearMetrics() {
  for (const id of ['frequency', 'acceleration', 'angularSpeed']) byId(id).textContent = '—';
  byId('accelAxes').textContent = 'Medias X — · Y — · Z —';
  byId('gyroAxes').textContent = 'Medias X — · Y — · Z —';
  byId('quality').textContent = 'Esperando un intervalo completo.';
}

function controls() {
  const count = history().length;
  byId('readingCount').textContent = `${count} intervalos · ${simulation.checked ? 'simulados' : 'MPU6050'}`;
  download.disabled = busy || count === 0;
  mode.disabled = busy;
  simulation.disabled = preview || busy;
  byId('motorChannel').disabled = busy;
  const fresh = performance.now() - lastFrameAt < 4500 && performance.now() - stateAt < 4500;
  const permitted = !preview && !simulation.checked && state && state.boot === activeBoot &&
    exportedBoot === activeBoot && state.csvReady && state.fresh && !state.fault &&
    state.cooldownMs === 0 && fresh;
  motorButton.disabled = busy || !permitted;
}

function unpack(buffer) {
  const view = new DataView(buffer);
  if (buffer.byteLength !== 56 + FRAME_SAMPLES * 6 || view.getUint32(0, true) !== 0x32564C50) throw new Error('version');
  const sampleRate = view.getUint32(12, true) / 1000;
  if (view.getUint32(16, true) !== FRAME_SAMPLES || sampleRate !== 1000) throw new Error('frame');
  const summary = Array.from({length: 8}, (_, i) => view.getFloat32(24 + i * 4, true));
  if (!summary.every(Number.isFinite) || summary[6] < 0 || summary[7] < 0) throw new Error('frame');
  const samples = new Int16Array(FRAME_SAMPLES * 3);
  for (let i = 0; i < samples.length; i++) samples[i] = view.getInt16(56 + i * 2, true);
  return {boot: view.getUint32(4, true), sequence: view.getUint32(8, true),
    uptime: view.getUint32(20, true), sampleRate, summary, samples};
}

function record(frame) {
  const band = bands[mode.value];
  const result = estimateVibration(frame.samples, frame.sampleRate, band);
  const hz = Number.isFinite(result.hz) ? result.hz : null;
  const summary = frame.summary;
  byId('frequency').textContent = hz === null ? '—' : number.format(hz);
  byId('quality').textContent = reasonText[result.reason] || reasonText.invalid;
  byId('acceleration').textContent = number.format(summary[6]);
  byId('angularSpeed').textContent = number.format(summary[7]);
  byId('accelAxes').textContent = `Medias X ${number.format(summary[0])} · Y ${number.format(summary[1])} · Z ${number.format(summary[2])} m/s²`;
  byId('gyroAxes').textContent = `Medias X ${number.format(summary[3])} · Y ${number.format(summary[4])} · Z ${number.format(summary[5])} °/s`;
  const point = {time: Date.now(), boot: frame.boot, sequence: frame.sequence, uptime: frame.uptime,
    hz, summary, reason: result.reason, sampleRate: frame.sampleRate};
  if (history().at(-1)?.sequence === frame.sequence) history()[history().length - 1] = point;
  else history().push(point);
  if (history().length > HISTORY_LIMIT) history().shift();
  controls();
  draw();
}

function draw() {
  const canvas = byId('plot');
  const ctx = canvas.getContext('2d');
  if (!ctx || canvas.clientWidth < 20) return;
  const width = canvas.clientWidth, height = canvas.clientHeight;
  const ratio = Math.min(window.devicePixelRatio || 1, 2);
  canvas.width = width * ratio;
  canvas.height = height * ratio;
  ctx.scale(ratio, ratio);
  const {minHz, maxHz} = bands[mode.value];
  const points = history().slice(-32);
  const y = hz => height - 28 - (hz - minHz) / (maxHz - minHz) * (height - 44);
  const x = i => 40 + i * (width - 55) / Math.max(1, points.length - 1);
  ctx.font = '12px system-ui';
  ctx.strokeStyle = '#2b4048';
  ctx.fillStyle = '#adc3ca';
  for (let i = 0; i <= 4; i++) {
    const hz = minHz + (maxHz - minHz) * i / 4;
    ctx.beginPath(); ctx.moveTo(38, y(hz)); ctx.lineTo(width - 10, y(hz)); ctx.stroke();
    ctx.fillText(Math.round(hz), 0, y(hz) + 4);
  }
  ctx.fillText('Hz', 0, height - 5);
  ctx.strokeStyle = simulation.checked ? '#ffd291' : '#85ecc6';
  ctx.lineWidth = 2;
  ctx.beginPath();
  let previous = null;
  points.forEach((point, i) => {
    if (point.hz === null) { previous = null; return; }
    if (previous && point.sequence === previous.sequence + 1) ctx.lineTo(x(i), y(point.hz));
    else ctx.moveTo(x(i), y(point.hz));
    previous = point;
  });
  ctx.stroke();
  if (!points.length) ctx.fillText('Esperando datos de los sensores', 50, height / 2);
}

function simulatedFrame() {
  const samples = new Int16Array(FRAME_SAMPLES * 3);
  const sums = Array(6).fill(0);
  const squares = [0, 0];
  const hz = bands[mode.value].demoHz;
  for (let i = 0; i < FRAME_SAMPLES; i++) {
    const phase = 2 * Math.PI * hz * (demoTime + i / 1000);
    const raw = [Math.round(700 * Math.sin(phase)), Math.round(230 * Math.cos(phase)), 8192];
    samples.set(raw, i * 3);
    const values = [...raw.map(value => value * 9.80665 / 8192), 12 * Math.cos(phase), 4 * Math.sin(phase), 0];
    values.forEach((value, axis) => { sums[axis] += value; squares[Math.floor(axis / 3)] += value * value; });
  }
  demoTime += FRAME_SAMPLES / 1000;
  return {samples, sampleRate: 1000, sequence: ++demoSequence, boot: 0, uptime: Math.round(demoTime * 1000),
    summary: [...sums.map(sum => sum / FRAME_SAMPLES), ...squares.map(sum => Math.sqrt(sum / FRAME_SAMPLES))]};
}

async function request(path, options = {}) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 4000);
  try {
    const response = await fetch(path, {...options, cache: 'no-store', signal: controller.signal});
    if (!response.ok) {
      const failure = await response.json().catch(() => ({}));
      throw new Error(failure.error || failure.status || 'connection');
    }
    return path === '/api/frame' ? await response.arrayBuffer() : await response.json();
  } finally { clearTimeout(timeout); }
}

function acceptState(next) {
  if (!Number.isInteger(next.boot) || typeof next.token !== 'string' || !Number.isInteger(next.nonce)) throw new Error('version');
  if (activeBoot !== next.boot) {
    activeBoot = next.boot;
    exportedBoot = null;
    lastSequence = null;
    lastFrameAt = 0;
  }
  state = next;
  stateAt = performance.now();
}

async function poll(token) {
  if (token !== generation || busy) return;
  try {
    if (simulation.checked) {
      record(simulatedFrame());
      connection('Datos simulados', 'warn');
    } else {
      const next = await request('/api/state');
      if (token !== generation || busy) return;
      acceptState(next);
      const frame = unpack(await request('/api/frame'));
      if (token !== generation || busy) return;
      if (frame.boot !== activeBoot) throw new Error('restart');
      if (frame.sequence !== lastSequence) {
        lastSequence = frame.sequence;
        lastFrameAt = performance.now();
        record(frame);
      }
      if (performance.now() - lastFrameAt > 4500) throw new Error('waiting');
      connection('MPU6050 conectado', 'ok');
      if (state.fault) byId('motorStatus').textContent = 'nFAULT activo. Revisa el montaje antes de reiniciar.';
      else if (exportedBoot === activeBoot) byId('motorStatus').textContent = 'CSV solicitado. Motor listo cuando termine la pausa de adquisición.';
    }
  } catch (error) {
    if (token !== generation || busy) return;
    if (state) state.fresh = false;
    clearMetrics();
    const waiting = ['waiting', 'interrupted'].includes(error.message);
    connection(waiting ? 'Recogiendo un intervalo nuevo' : error.message === 'version' ? 'Instala el firmware pulsera.v2 en el ESP8266' : 'Esperando conexión y datos del MPU6050', 'warn');
  } finally {
    if (token === generation && !busy) {
      controls();
      pollTimer = setTimeout(() => poll(token), simulation.checked ? 2048 : 850);
    }
  }
}

function start() {
  generation++;
  clearTimeout(pollTimer);
  clearMetrics();
  lastSequence = null;
  lastFrameAt = 0;
  state = null;
  byId('motorStatus').textContent = simulation.checked ? 'La demostración usa señales simuladas.' : 'Recolecta datos reales y descarga el CSV.';
  controls();
  draw();
  poll(generation);
}

function csvText(points, simulated, measurement) {
  const rows = ['fecha_utc,origen,medicion,arranque,ventana,tiempo_esp_ms,hz_estimados,aceleracion_rms_m_s2,giro_rms_deg_s,ax_media_m_s2,ay_media_m_s2,az_media_m_s2,gx_media_deg_s,gy_media_deg_s,gz_media_deg_s,calidad,muestras_s'];
  for (const point of points) {
    const s = point.summary;
    rows.push([new Date(point.time).toISOString(), simulated ? 'simulado' : 'MPU6050', measurement,
      point.boot, point.sequence, point.uptime, point.hz === null ? '' : point.hz.toFixed(3),
      s[6].toFixed(4), s[7].toFixed(4), ...s.slice(0, 6).map(value => value.toFixed(4)), point.reason, point.sampleRate].join(','));
  }
  return rows.join('\r\n') + '\r\n';
}

function saveCsv(text, simulated) {
  const url = URL.createObjectURL(new Blob([text], {type: 'text/csv;charset=utf-8'}));
  const link = document.createElement('a');
  link.href = url;
  link.download = `pulsera.v2-${simulated ? 'simulado' : 'medido'}-${new Date().toISOString().replace(/[:.]/g, '-')}.csv`;
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

async function command(path, fields) {
  return request(path, {method: 'POST', headers: {'X-Pulsera-Token': state.token,
    'Content-Type': 'application/x-www-form-urlencoded'}, body: new URLSearchParams(fields)});
}

download.addEventListener('click', async () => {
  if (busy || !history().length) return;
  const points = history().slice();
  const simulated = simulation.checked;
  busy = true;
  generation++;
  clearTimeout(pollTimer);
  controls();
  try {
    saveCsv(csvText(points, simulated, mode.value), simulated);
    if (!simulated && !preview && state && points.at(-1).boot === state.boot) {
      acceptState(await command('/api/export', {sequence: String(points.at(-1).sequence)}));
      exportedBoot = activeBoot;
      byId('motorStatus').textContent = 'CSV solicitado. Puedes probar un ERM con el montaje preparado.';
    }
  } catch (error) {
    exportedBoot = null;
    byId('motorStatus').textContent = 'La habilitación requiere conexión y datos reales actuales. Vuelve a descargar el CSV.';
  } finally {
    busy = false;
    controls();
    poll(generation);
  }
});

motorButton.addEventListener('click', async () => {
  controls();
  if (motorButton.disabled) return;
  busy = true;
  generation++;
  clearTimeout(pollTimer);
  controls();
  byId('motorStatus').textContent = 'Enviando el pulso de prueba…';
  try {
    acceptState(await command('/api/motor', {channel: byId('motorChannel').value, nonce: String(state.nonce)}));
    byId('motorStatus').textContent = 'Pulso enviado. Comprueba si el motor vibró.';
  } catch (error) {
    state = null;
    byId('motorStatus').textContent = error.message === 'fault' ? 'El DRV8833 indicó nFAULT. Salidas apagadas.' : 'La respuesta del motor no se pudo confirmar. Comprueba el montaje antes de otro intento.';
  } finally {
    busy = false;
    lastFrameAt = 0;
    clearMetrics();
    controls();
    poll(generation);
  }
});

mode.addEventListener('change', start);
simulation.addEventListener('change', () => { exportedBoot = null; start(); });
window.addEventListener('resize', draw);
setInterval(controls, 500);
if (preview) {
  simulation.checked = true;
  simulation.disabled = true;
  byId('previewNotice').hidden = false;
}
start();
</script>
</body>
</html>
)PULSERA";

