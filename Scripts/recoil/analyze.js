// Lee un log de run_burst.ps1 y resume cada ráfaga: tiros, ADS, subida por bala (°), pico, vuelta y parte que queda.
// Uso: node analyze.js <log> [carpeta_para_partir_en_un_log_por_rafaga]
const fs = require('fs');
const path = require('path');
const [, , file, splitDir] = process.argv;
const lines = fs.readFileSync(file, 'utf8').split(/\r?\n/);

const shots = [];   // {t, line}
const frames = [];  // {t, ads, pitch, yaw, line}
const sights = [];  // {idx, y}
lines.forEach((l, i) => {
  let m = l.match(/\[FIRELOG\] SHOT \d+ t=([\d.]+)/);
  if (m) { shots.push({ t: +m[1], i }); return; }
  m = l.match(/\[FIRELOG\] F t=([\d.]+).*?ads=([\d.]+) pitch=(-?[\d.]+) yaw=(-?[\d.]+).*?kick=\((-?[\d.]+),/);
  if (m) { frames.push({ t: +m[1], ads: +m[2], pitch: +m[3], yaw: +m[4], kick: +m[5], i }); return; }
  m = l.match(/\[SIGHTPX\] mira x=(-?[\d.]+) y=(-?[\d.]+)/);
  if (m) sights.push({ i, x: +m[1], y: +m[2] });
});

// Ráfagas: tiros separados por más de 0,3 s.
const bursts = [];
for (const s of shots) {
  const b = bursts[bursts.length - 1];
  if (b && s.t - b.shots[b.shots.length - 1].t < 0.3) b.shots.push(s); else bursts.push({ shots: [s] });
}

const pitchAt = (t) => { // pitch del último cuadro con tiempo <= t
  let p = null; for (const f of frames) { if (f.t <= t + 1e-6) p = f; else break; } return p;
};
const norm = (a) => { while (a > 180) a -= 360; while (a < -180) a += 360; return a; };

const out = [];
bursts.forEach((b, k) => {
  const t0 = b.shots[0].t, tl = b.shots[b.shots.length - 1].t;
  const tNext = k + 1 < bursts.length ? bursts[k + 1].shots[0].t : Infinity;
  const fr = frames.filter(f => f.t >= t0 - 1e-6 && f.t < tNext);
  if (!fr.length) return;
  const startPitch = fr[0].pitch - 0; // el cuadro del primer tiro ya trae parte del kick: tomamos el anterior si hay
  const before = frames.filter(f => f.t < t0 - 1e-6).pop();
  const p0 = before && t0 - before.t < 0.1 ? before.pitch : startPitch;
  const y0 = before && t0 - before.t < 0.1 ? before.yaw : fr[0].yaw;
  // Subida por bala: pitch justo antes del tiro siguiente menos justo antes de este.
  const per = [];
  for (let j = 0; j < b.shots.length; j++) {
    const tA = b.shots[j].t, tB = j + 1 < b.shots.length ? b.shots[j + 1].t : tA + (b.shots.length > 1 ? b.shots[1].t - b.shots[0].t : 0.075);
    const a = j === 0 ? { pitch: p0 } : pitchAt(tA - 1e-4), c = pitchAt(tB - 1e-4);
    if (a && c) per.push(+(c.pitch - a.pitch).toFixed(3));
  }
  const peak = Math.max(...fr.map(f => f.pitch));
  const last = fr[fr.length - 1];
  const rise = peak - p0;
  const keep = rise > 1e-4 ? (last.pitch - p0) / rise : 0;
  const recovered = peak - last.pitch;
  // Vuelta: desde el último tiro hasta que recuperó el 95 % de lo que recupera.
  let tRet = null;
  if (recovered > 1e-3) for (const f of fr) if (f.t > tl && peak - f.pitch >= 0.95 * recovered) { tRet = f.t - tl; break; }
  const lat = norm(fr.reduce((m, f) => (Math.abs(norm(f.yaw - y0)) > Math.abs(m) ? norm(f.yaw - y0) : m), 0));
  const sg = sights.filter(s => s.i > b.shots[0].i && (k + 1 < bursts.length ? s.i < bursts[k + 1].shots[0].i : true));
  const sagMax = sg.length ? Math.max(...sg.map(s => s.y)) : null;
  // Máximo del kick en un cuadro / kick del tiro (escalones).
  out.push({
    rafaga: k + 1, tiros: b.shots.length, ads: fr[0].ads > 0.5 ? 'ADS' : 'cadera',
    subidaTotal: +rise.toFixed(3), lateralMax: +lat.toFixed(3),
    porBala: per.slice(0, 6).join(' ') + (per.length > 6 ? ' ...' : ''),
    mediaDesde3: per.length > 3 ? +(per.slice(2, -1).reduce((a, c) => a + c, 0) / Math.max(per.length - 3, 1)).toFixed(3) : null,
    vueltaS: tRet === null ? null : +tRet.toFixed(3), queda: +(keep * 100).toFixed(1) + '%',
    posteBajaMaxPx: sagMax === null ? null : +sagMax.toFixed(1),
    // Mayor kick aplicado en un solo cuadro, como fracción del kick medio por bala (escalones: cerca de 1).
    maxCuadro: per.length ? +(Math.max(...fr.filter(f => f.t <= tl + 0.2).map(f => f.kick)) / (rise / b.shots.length)).toFixed(2) : null,
  });
  if (splitDir) {
    const end = k + 1 < bursts.length ? bursts[k + 1].shots[0].i : lines.length;
    const name = `${path.basename(file, '.log')}_r${k + 1}_${out[out.length - 1].ads}_${b.shots.length}tiros.log`;
    fs.mkdirSync(splitDir, { recursive: true });
    fs.writeFileSync(path.join(splitDir, name), lines.slice(Math.max(b.shots[0].i - 5, 0), end).join('\n'));
  }
});
console.table(out);
