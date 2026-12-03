// Retro (PS1-era feel) capture SFX, original synthesis only. No samples or third-party recordings.
// Shape: rising "pyuin" + bright noise wash -> short chirp -> triangle-LFO zigzag warp-out.
// Usage: node gen_capture_retro_sfx.js <outDir>
'use strict';
const fs = require('fs');
const path = require('path');

const SR = 48000;
const TAU = Math.PI * 2;
const outDir = process.argv[2] || path.join(__dirname, '..', 'Audio', 'Retro');
fs.mkdirSync(outDir, { recursive: true });

// Deterministic RNG so the files are reproducible.
let seed = 20261202;
const rand = () => ((seed = (seed * 1664525 + 1013904223) >>> 0) / 4294967296);
const gauss = () => Math.sqrt(-2 * Math.log(rand() + 1e-12)) * Math.cos(TAU * rand());

const buf = (sec) => new Float64Array(Math.round(sec * SR));
const mixAt = (dst, src, atSec, gain = 1) => {
  const o = Math.round(atSec * SR);
  for (let i = 0; i < src.length && o + i < dst.length; i++) dst[o + i] += src[i] * gain;
};
const env = (t, dur, atk, rel) => Math.min(t / atk, 1) * Math.max(0, Math.min((dur - t) / rel, 1));

// Soft square: odd harmonics with rolloff (avoids harsh aliasing, keeps the chip-ish tone).
const softSquare = (ph, n = 7) => {
  let s = 0;
  for (let k = 1; k <= n; k += 2) s += Math.sin(ph * k) / k * Math.exp(-k * 0.12);
  return s;
};

// Chamberlin state-variable band-pass, swept.
function bandNoise(sec, fFrom, fTo, q, atk, decay) {
  const y = buf(sec);
  let lo = 0, bp = 0;
  for (let i = 0; i < y.length; i++) {
    const t = i / SR, u = t / sec;
    const fc = fFrom * Math.pow(fTo / fFrom, u);
    const f = 2 * Math.sin(Math.PI * fc / SR);
    const hi = gauss() - lo - bp / q;
    bp += f * hi; lo += f * bp;
    y[i] = bp * Math.min(t / atk, 1) * Math.exp(-t * decay);
  }
  return y;
}

// Rising "pyuin": chip tone gliding up with a light vibrato, plus an octave shimmer.
function rise(sec = 0.36, f0 = 1000, f1 = 1560) {
  const y = buf(sec);
  let ph = 0, ph2 = 0;
  for (let i = 0; i < y.length; i++) {
    const t = i / SR, u = t / sec;
    const glide = 1 - Math.pow(1 - u, 2.2);
    const f = f0 * Math.pow(f1 / f0, glide) * (1 + 0.012 * Math.sin(TAU * 9 * t));
    ph += TAU * f / SR; ph2 += TAU * f * 2.003 / SR;
    const a = env(t, sec, 0.012, 0.12) * (0.75 + 0.25 * u);
    y[i] = (Math.sin(ph) * 0.7 + softSquare(ph, 3) * 0.15 + Math.sin(ph2) * 0.06) * a;
  }
  return y;
}

// PS1-ish colour: sample-and-hold to ~24 kHz, 12-bit steps, gentle low-pass, short echo.
function retro(x, { hold = 2, bits = 12, lpHz = 9000, echoSec = 0.085, fb = 0.22, wet = 0.22 } = {}) {
  const y = new Float64Array(x.length + Math.round(SR * 0.35));
  let peak = 0;
  for (const v of x) peak = Math.max(peak, Math.abs(v));
  const steps = Math.pow(2, bits - 1);
  let held = 0, lp = 0;
  const a = 1 - Math.exp(-TAU * lpHz / SR);
  for (let i = 0; i < y.length; i++) {
    if (i % hold === 0) held = i < x.length ? Math.round((x[i] / peak) * steps) / steps : 0;
    lp += a * (held - lp);
    y[i] = lp;
  }
  const d = Math.round(echoSec * SR);
  const out = new Float64Array(y.length);
  for (let i = 0; i < y.length; i++) {
    const e = i >= d ? out[i - d] : 0;
    out[i] = y[i] + e * fb;
  }
  for (let i = 0; i < out.length; i++) out[i] = y[i] * (1 - wet) + out[i] * wet;
  // Trim trailing silence.
  let end = out.length;
  while (end > 1 && Math.abs(out[end - 1]) < 1e-4) end--;
  return out.subarray(0, end);
}

function save(name, x, peakDb = -3) {
  let peak = 0;
  for (const v of x) peak = Math.max(peak, Math.abs(v));
  const g = Math.pow(10, peakDb / 20) / peak;
  const fade = Math.round(SR * 0.01);
  const data = Buffer.alloc(x.length * 2);
  for (let i = 0; i < x.length; i++) {
    const f = Math.min(1, (x.length - i) / fade);
    data.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(x[i] * g * f * 32767))), i * 2);
  }
  const h = Buffer.alloc(44);
  h.write('RIFF', 0); h.writeUInt32LE(36 + data.length, 4); h.write('WAVE', 8);
  h.write('fmt ', 12); h.writeUInt32LE(16, 16); h.writeUInt16LE(1, 20); h.writeUInt16LE(1, 22);
  h.writeUInt32LE(SR, 24); h.writeUInt32LE(SR * 2, 28); h.writeUInt16LE(2, 32); h.writeUInt16LE(16, 34);
  h.write('data', 36); h.writeUInt32LE(data.length, 40);
  const file = path.join(outDir, name + '.wav');
  fs.writeFileSync(file, Buffer.concat([h, data]));
  console.log(name, (x.length / SR).toFixed(2) + 's', '->', file);
}

// Chirp: short tone gliding through the given points (Hz) over its length.
function chirp(sec, pts, gain = 1) {
  const y = buf(sec);
  let ph = 0;
  for (let i = 0; i < y.length; i++) {
    const t = i / SR, u = t / sec * (pts.length - 1);
    const k = Math.min(pts.length - 2, Math.floor(u));
    const f = pts[k] + (pts[k + 1] - pts[k]) * (u - k);
    ph += TAU * f / SR;
    y[i] = Math.sin(ph) * env(t, sec, 0.01, sec * 0.35) * gain;
  }
  return y;
}

// High whistle: thin sine creeping upward under the noise wash.
function whistle(sec, f0, f1) {
  const y = buf(sec);
  let ph = 0;
  for (let i = 0; i < y.length; i++) {
    const t = i / SR, u = t / sec;
    ph += TAU * f0 * Math.pow(f1 / f0, u) / SR;
    y[i] = Math.sin(ph) * env(t, sec, sec * 0.25, sec * 0.3);
  }
  return y;
}

// Noise wash: bright "shaaa" that rides over the catch.
function wash(sec) {
  const a = bandNoise(sec, 5200, 3000, 0.9, 0.03, 2.6);
  const b = bandNoise(sec, 1800, 1500, 1.1, 0.03, 3.4);
  const y = buf(sec);
  for (let i = 0; i < y.length; i++) y[i] = (a[i] + b[i] * 0.6) * env(i / SR, sec, 0.03, sec * 0.5);
  return y;
}

// Zigzag warp: pitch bounces on a triangle LFO between a low floor and a rising ceiling.
function zigzag(sec, { lo = 600, hiStart = 3600, hiDip = 2700, hiEnd = 4300, rate0 = 17, rate1 = 19 } = {}) {
  const y = buf(sec);
  let ph = 0, lfo = 0.25; // start on the way up
  for (let i = 0; i < y.length; i++) {
    const t = i / SR, u = t / sec;
    lfo += (rate0 + (rate1 - rate0) * u) / SR;
    const p = lfo % 1;
    const tri = p < 0.5 ? p * 2 : 2 - p * 2;
    const hi = u < 0.35 ? hiStart + (hiDip - hiStart) * (u / 0.35) : hiDip + (hiEnd - hiDip) * ((u - 0.35) / 0.65);
    const f = lo + (hi - lo) * tri;
    ph += TAU * f / SR;
    const tone = Math.sin(ph);
    y[i] = tone * env(t, sec, 0.015, 0.12);
  }
  return y;
}

// A: full sequence (catch + warp-out), follows the reference recording's timeline.
{
  const y = buf(1.95);
  mixAt(y, rise(0.32, 1000, 1550), 0.04, 0.75);
  mixAt(y, wash(1.0), 0.1, 0.32);
  mixAt(y, chirp(0.16, [4700, 5200, 4000]), 0.40, 0.22);
  mixAt(y, chirp(0.18, [5300, 3700]), 0.47, 0.2);
  mixAt(y, chirp(0.16, [4900, 3800]), 0.56, 0.16);
  mixAt(y, whistle(0.6, 7000, 8600), 0.42, 0.06);
  mixAt(y, zigzag(1.18), 0.6, 0.6);
  save('SFX_CaptureRetro_Full', retro(y, { hold: 1, lpHz: 11000, wet: 0.15 }));
}

// B: catch only (rise + wash + chirp), for the moment the net lands.
{
  const y = buf(0.8);
  mixAt(y, rise(0.32, 1000, 1550), 0.02, 0.75);
  mixAt(y, wash(0.65), 0.07, 0.32);
  mixAt(y, chirp(0.16, [4700, 5200, 4000]), 0.36, 0.22);
  mixAt(y, chirp(0.18, [5300, 3700]), 0.43, 0.2);
  mixAt(y, chirp(0.16, [4900, 3800]), 0.52, 0.16);
  save('SFX_CaptureRetro_Catch', retro(y, { hold: 1, lpHz: 11000, wet: 0.15 }));
}

// C: warp-out only, for when the captured boar is sent away.
{
  const y = buf(1.3);
  mixAt(y, whistle(0.8, 6600, 9000), 0.0, 0.06);
  mixAt(y, zigzag(1.18), 0.02, 0.7);
  save('SFX_CaptureRetro_Warp', retro(y, { hold: 1, lpHz: 11000, wet: 0.15 }));
}
