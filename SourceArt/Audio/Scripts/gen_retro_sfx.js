// Retro (PS1-era feel) game SFX set, original synthesis only. No samples or third-party recordings.
// Usage: node gen_retro_sfx.js [outDir]   (default: ../Retro next to this Scripts folder)
// Writes 48 kHz / 16-bit mono WAVs into per-domain folders (Boar, Player, UI, Capture, Cage, Portal).
//
// Sound direction (taken from a reference gameplay recording's timbre, not its audio):
//  - foley is bright, grainy noise with comb-like resonance ("zak" steps), not low thuds
//  - actions get cartoon pitch slides (a rising "fuin" on swings and jumps)
//  - tones are soft sampled-instrument colours (FM bell, marimba, sine/triangle), not raw chip squares
//  - every sound goes through a clean output chain: gentle top roll-off (soft, slightly rounded highs) and a small-room reverb
'use strict';
const fs = require('fs');
const path = require('path');

const SR = 48000;
const TAU = Math.PI * 2;
const NYQ_SAFE = 11000;
const outRoot = process.argv[2] || path.join(__dirname, '..', 'Retro');

// ---------------------------------------------------------------- utilities

let seed = 7741;
const rand = () => ((seed = (seed * 1664525 + 1013904223) >>> 0) / 4294967296);
const noise = () => rand() * 2 - 1;
const reseed = (s) => { seed = s >>> 0; };

const buf = (sec) => new Float64Array(Math.max(1, Math.round(sec * SR)));
const lerp = (a, b, u) => a + (b - a) * u;
const clamp01 = (u) => Math.max(0, Math.min(1, u));
const expGlide = (a, b, u) => a * Math.pow(b / a, clamp01(u));

function mixAt(dst, src, atSec, gain = 1) {
  const o = Math.round(atSec * SR);
  for (let i = 0; i < src.length && o + i < dst.length; i++) if (o + i >= 0) dst[o + i] += src[i] * gain;
  return dst;
}
// New buffer of the given length holding src at time 0 (so later layers are not cut off).
const canvas = (sec, src, gain = 1) => mixAt(buf(sec), src, 0, gain);

// Attack / exponential-decay envelope with a short click-free tail.
const adEnv = (t, dur, atk, decayPerSec) =>
  Math.min(t / Math.max(atk, 1e-4), 1) * Math.exp(-t * decayPerSec) * clamp01((dur - t) / 0.006);
// Attack / hold / linear release.
const ahrEnv = (t, dur, atk, rel) => Math.min(t / Math.max(atk, 1e-4), 1) * clamp01((dur - t) / Math.max(rel, 1e-4));

// Band-limited oscillator by additive synthesis. wave: sine | tri | square | saw
function harmonics(wave) {
  switch (wave) {
    case 'square': return (k) => (k % 2 ? 1 / k : 0);
    case 'tri': return (k) => (k % 2 ? ((k - 1) / 2 % 2 ? -1 : 1) / (k * k) : 0);
    case 'saw': return (k) => 1 / k;
    default: return (k) => (k === 1 ? 1 : 0);
  }
}

// tone(sec, { f: (t,u)=>Hz, a: (t,u)=>gain, wave, vibHz, vibDepth, maxH })
function tone(sec, o) {
  const y = buf(sec);
  const h = harmonics(o.wave || 'sine');
  const maxH = o.maxH || 16;
  let ph = 0;
  for (let i = 0; i < y.length; i++) {
    const t = i / SR;
    let f = typeof o.f === 'function' ? o.f(t, t / sec) : o.f;
    if (o.vibHz) f *= 1 + (o.vibDepth || 0.01) * Math.sin(TAU * o.vibHz * t);
    ph += TAU * f / SR;
    let s = 0;
    for (let k = 1; k <= maxH && k * f < NYQ_SAFE; k++) {
      const g = h(k);
      if (g) s += g * Math.sin(ph * k);
    }
    y[i] = s * (o.a ? o.a(t, t / sec) : 1);
  }
  return y;
}

// Chamberlin state-variable filter over white noise. mode: lp | bp | hp ; fc: (t,u)=>Hz
function filteredNoise(sec, o) {
  const y = buf(sec);
  let lo = 0, bp = 0;
  const q = o.q || 0.8;
  for (let i = 0; i < y.length; i++) {
    const t = i / SR;
    const fc = Math.min(typeof o.fc === 'function' ? o.fc(t, t / sec) : o.fc, 12000);
    const f = 2 * Math.sin(Math.PI * fc / SR);
    const hi = noise() - lo - bp / q;
    bp += f * hi;
    lo += f * bp;
    const v = o.mode === 'lp' ? lo : o.mode === 'hp' ? hi : bp;
    y[i] = v * (o.a ? o.a(t, t / sec) : 1);
  }
  return y;
}

// Feedback comb: gives noise the pitched, striated "grain" heard in the reference foley.
function comb(x, hz, fb = 0.6) {
  const d = Math.max(1, Math.round(SR / hz));
  const y = new Float64Array(x.length);
  for (let i = 0; i < x.length; i++) y[i] = x[i] + (i >= d ? y[i - d] * fb : 0);
  return y;
}

// Flanger: short modulated delay mixed back, the swirling "whirr" on swings.
function flanger(x, { minMs = 0.6, maxMs = 4, rateHz = 29, mix = 0.7 } = {}) {
  const y = new Float64Array(x.length);
  for (let i = 0; i < x.length; i++) {
    const t = i / SR;
    const ms = minMs + (maxMs - minMs) * (0.5 + 0.5 * Math.sin(TAU * rateHz * t));
    const p = i - ms * SR / 1000;
    const j = Math.floor(p), fr = p - j;
    const d = j >= 0 ? x[j] * (1 - fr) + (x[j + 1] || 0) * fr : 0;
    y[i] = x[i] + d * mix;
  }
  return y;
}

// One-pole low-pass on an existing buffer (in place).
function lowpass(x, hz) {
  const a = 1 - Math.exp(-TAU * hz / SR);
  let s = 0;
  for (let i = 0; i < x.length; i++) { s += a * (x[i] - s); x[i] = s; }
  return x;
}

// Soft saturation.
const drive = (x, amt = 1.6) => x.map((v) => Math.tanh(v * amt) / Math.tanh(amt));

// ---------------------------------------------------------------- tone colours

// FM bell (clean, glassy UI/sparkle).
function bell(sec, hz, decay, index = 1.0, ratio = 3.5) {
  const y = buf(sec);
  for (let i = 0; i < y.length; i++) {
    const t = i / SR;
    const mod = index * Math.exp(-t * decay * 1.5) * Math.sin(TAU * hz * ratio * t);
    y[i] = Math.sin(TAU * hz * t + mod) * adEnv(t, sec, 0.002, decay);
  }
  return y;
}

// Marimba / wood block: short FM with 4:1 overtone, fast decay. Warm, toy-like.
function marimba(sec, hz, decay = 22) {
  const y = buf(sec);
  for (let i = 0; i < y.length; i++) {
    const t = i / SR;
    const mod = 2.2 * Math.exp(-t * 90) * Math.sin(TAU * hz * 4 * t);
    y[i] = (Math.sin(TAU * hz * t + mod) + 0.25 * Math.sin(TAU * hz * 4.01 * t) * Math.exp(-t * 60)) * adEnv(t, sec, 0.0015, decay);
  }
  return y;
}

// Note sequence: [[hz, startSec, gain?], ...] played with a voice(hz) => buffer.
function seq(notes, voice, tail = 0.4) {
  const end = Math.max(...notes.map(([, s]) => s)) + tail;
  const y = buf(end);
  for (const [hz, s, g = 1] of notes) mixAt(y, voice(hz), s, g);
  return y;
}

// Cartoon slide: smooth pitch glide with optional vibrato, soft triangle colour.
function slide(sec, f0, f1, { curve = 1, wave = 'tri', vibHz = 0, vibDepth = 0, atk = 0.006, rel = 0.05 } = {}) {
  return tone(sec, { f: (t, u) => expGlide(f0, f1, Math.pow(u, curve)), wave, maxH: 7, vibHz, vibDepth, a: (t) => ahrEnv(t, sec, atk, rel) });
}

// Grainy foley burst: noise -> band -> comb resonance (the "zak").
// gate > 0: near-flat level that cuts off sharply after gate seconds, like a short sample played and stopped.
function grain(sec, { fc = 3000, q = 0.6, combHz = 420, combFb = 0.55, decay = 12, atk = 0.003, am = 0, gate = 0 } = {}) {
  const env = gate > 0
    ? (t) => Math.min(t / atk, 1) * (1 - 0.35 * Math.min(t / gate, 1)) * clamp01((gate - t) / 0.015)
    : (t) => adEnv(t, sec, atk, decay);
  const n = filteredNoise(sec, { mode: 'bp', fc, q, a: (t) => env(t) * (am ? 0.75 + 0.25 * Math.sin(TAU * am * t) : 1) });
  return comb(n, combHz, combFb);
}

// Clean contact "tok": a very short pitched knock (toy-like footstep core, no hiss).
function tok(hz, decay = 70) {
  const sec = 0.06;
  const y = buf(sec);
  for (let i = 0; i < y.length; i++) {
    const t = i / SR;
    const f = hz * (1 + 0.6 * Math.exp(-t * 120));
    y[i] = Math.sin(TAU * f * t + 1.2 * Math.exp(-t * 150) * Math.sin(TAU * f * 2.3 * t)) * adEnv(t, sec, 0.0008, decay);
  }
  return y;
}

// Soft air puff: smooth low-passed noise, short, no comb ringing.
function puff(sec, fc, decay) {
  return filteredNoise(sec, { mode: 'lp', fc, a: (t) => adEnv(t, sec, 0.002, decay) });
}

// Low body thump under foley.
function thump(sec, f0, f1, decay) {
  return tone(sec, { f: (t) => f1 + (f0 - f1) * Math.exp(-t * 70), a: (t) => adEnv(t, sec, 0.002, decay) });
}

// ---------------------------------------------------------------- PS1-style output chain

// Small-room Schroeder reverb (4 combs + 2 allpasses), damped.
function reverb(x, { wet = 0.18, size = 1, damp = 0.35, tail = 0.6 } = {}) {
  const n = x.length + Math.round(tail * SR);
  const dry = new Float64Array(n); dry.set(x);
  const combs = [29.7, 37.1, 41.1, 43.7].map((ms) => ({ d: Math.round(ms * size * SR / 1000), b: null, i: 0, lp: 0 }));
  for (const c of combs) c.b = new Float64Array(c.d);
  const aps = [5.0, 1.7].map((ms) => ({ d: Math.round(ms * SR / 1000), b: null, i: 0 }));
  for (const a of aps) a.b = new Float64Array(a.d);
  const y = new Float64Array(n);
  const fb = 0.72;
  for (let i = 0; i < n; i++) {
    const v = dry[i];
    let s = 0;
    for (const c of combs) {
      const o = c.b[c.i];
      c.lp = o * (1 - damp) + c.lp * damp;
      c.b[c.i] = v + c.lp * fb;
      c.i = (c.i + 1) % c.d;
      s += o;
    }
    s *= 0.25;
    for (const a of aps) {
      const o = a.b[a.i];
      const w = s + o * 0.5;
      a.b[a.i] = w;
      a.i = (a.i + 1) % a.d;
      s = o - w * 0.5;
    }
    y[i] = v * (1 - wet * 0.5) + s * wet;
  }
  return y;
}

// Gentle top roll-off: rounds off harsh highs without adding noise or aliasing.
function softTop(x) {
  return lowpass(lowpass(Float64Array.from(x), 12000), 14000);
}

function trim(x, floor = 2e-3) {
  let peak = 0;
  for (const v of x) peak = Math.max(peak, Math.abs(v));
  let end = x.length;
  while (end > 1 && Math.abs(x[end - 1]) < floor * peak) end--;
  return x.subarray(0, end);
}

const written = [];
// fx: { wet, size, tail } for reverb (wet 0 = dry); loop sounds skip reverb and trim.
function save(folder, name, x, { peakDb = -3, loop = false, note = '', wet = 0.16, size = 1, tail = 0.6 } = {}) {
  let y = loop ? x : wet > 0 ? reverb(x, { wet, size, tail }) : x;
  y = softTop(y);
  if (!loop) y = trim(y);
  let peak = 0;
  for (const v of y) peak = Math.max(peak, Math.abs(v));
  const g = Math.pow(10, peakDb / 20) / (peak || 1);
  const fade = loop ? 0 : Math.round(SR * 0.004);
  const data = Buffer.alloc(y.length * 2);
  for (let i = 0; i < y.length; i++) {
    const f = fade ? Math.min(1, (y.length - i) / fade) : 1;
    data.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(y[i] * g * f * 32767))), i * 2);
  }
  const h = Buffer.alloc(44);
  h.write('RIFF', 0); h.writeUInt32LE(36 + data.length, 4); h.write('WAVE', 8);
  h.write('fmt ', 12); h.writeUInt32LE(16, 16); h.writeUInt16LE(1, 20); h.writeUInt16LE(1, 22);
  h.writeUInt32LE(SR, 24); h.writeUInt32LE(SR * 2, 28); h.writeUInt16LE(2, 32); h.writeUInt16LE(16, 34);
  h.write('data', 36); h.writeUInt32LE(data.length, 40);
  const dir = path.join(outRoot, folder);
  fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(path.join(dir, name + '.wav'), Buffer.concat([h, data]));
  written.push({ folder, name, sec: y.length / SR, loop, note });
}

// ---------------------------------------------------------------- UI

{
  // Cursor move: tiny wood-block "pok".
  save('UI', 'SFX_UI_Select', marimba(0.09, 1568, 40), { peakDb: -7, wet: 0.08, tail: 0.2, note: 'UI Select（カーソル移動）' });

  // Confirm: marimba up-third then a bright bell "po-kiin".
  const c = seq([[1047, 0], [1568, 0.055]], (hz) => marimba(0.2, hz, 20), 0.25);
  mixAt(c, bell(0.5, 3136, 7, 0.9), 0.055, 0.35);
  save('UI', 'SFX_UI_Confirm', c, { peakDb: -3, wet: 0.2, note: 'UI Confirm（決定）' });

  // Cancel: two soft notes falling.
  save('UI', 'SFX_UI_Cancel', seq([[1175, 0], [784, 0.07]], (hz) => marimba(0.18, hz, 24), 0.2), { peakDb: -4, wet: 0.12, note: 'UI Cancel（キャンセル・戻る）' });

  // Reject: dull low double "bu-bu" (muted, rounded square).
  const rej = seq([[196, 0], [185, 0.11]], (hz) => tone(0.09, { f: hz, wave: 'square', maxH: 5, a: (t) => ahrEnv(t, 0.09, 0.004, 0.02) }), 0.12);
  save('UI', 'SFX_UI_Reject', lowpass(rej, 1800), { peakDb: -5, wet: 0.08, note: 'UI Reject（操作不可・未解放）' });

  // Open: rising "fuin" + two bells.
  const open = canvas(0.6, slide(0.14, 420, 1900, { curve: 0.7, wave: 'sine', rel: 0.04 }), 0.7);
  mixAt(open, bell(0.45, 2637, 9, 0.7), 0.1, 0.35);
  mixAt(open, bell(0.45, 3951, 9, 0.7), 0.16, 0.25);
  save('UI', 'SFX_UI_Open', open, { peakDb: -3, wet: 0.2, note: 'UI Open（画面を開く）' });

  // Close: falling "hyun".
  save('UI', 'SFX_UI_Close', slide(0.15, 1700, 380, { curve: 1, wave: 'sine', rel: 0.06 }), { peakDb: -4, wet: 0.14, note: 'UI Close（画面を閉じる）' });
}

// ---------------------------------------------------------------- Player

{
  // Footsteps: light toy-like "tata" — a clean pitched tok with a soft puff of air. Run is brighter and snappier.
  for (let v = 1; v <= 3; v++) {
    const p = 1 + (v - 2) * 0.08;
    reseed(200 + v);
    const run = canvas(0.12, tok(560 * p, 60));
    mixAt(run, puff(0.07, 3200, 45), 0, 0.3);
    mixAt(run, thump(0.06, 260, 130, 60), 0, 0.3);
    save('Player', `SFX_Player_Footstep_Run_0${v}`, run, { peakDb: -6, wet: 0.06, tail: 0.12, note: 'Player走り足音（Randomで3種）' });

    reseed(100 + v);
    const walk = canvas(0.1, tok(430 * p, 85));
    mixAt(walk, puff(0.05, 2200, 60), 0, 0.22);
    mixAt(walk, thump(0.05, 220, 110, 70), 0, 0.3);
    save('Player', `SFX_Player_Footstep_Walk_0${v}`, walk, { peakDb: -9, wet: 0.05, tail: 0.12, note: 'Player歩き足音（Randomで3種）' });
  }

  // Jump: quick rising "pyu" (0.3k -> 2.4k in ~70 ms) with a puff.
  reseed(301);
  const jump = canvas(0.16, slide(0.08, 300, 2400, { curve: 0.8, wave: 'sine', atk: 0.003, rel: 0.02 }));
  mixAt(jump, puff(0.06, 2600, 50), 0, 0.2);
  save('Player', 'SFX_Player_Jump', jump, { peakDb: -5, wet: 0.12, note: 'Player地上ジャンプ' });

  // Double jump: higher spring with a twirl wobble and a bell glint.
  const dj = canvas(0.5, slide(0.17, 600, 2600, { curve: 0.6, wave: 'sine', vibHz: 30, vibDepth: 0.04, rel: 0.05 }));
  mixAt(dj, bell(0.35, 3520, 12, 0.6), 0.09, 0.25);
  save('Player', 'SFX_Player_DoubleJump', dj, { peakDb: -5, wet: 0.18, note: 'Player二段ジャンプ' });

  // Land: short "zasa" + small thump.
  reseed(311);
  const land = canvas(0.22, thump(0.14, 180, 70, 28));
  mixAt(land, tok(380, 60), 0, 0.5);
  mixAt(land, puff(0.12, 1800, 30), 0, 0.3);
  save('Player', 'SFX_Player_Land', land, { peakDb: -5, wet: 0.1, note: 'Player通常着地' });

  // Hard land: heavier "dosa" with a cartoon boing-down.
  reseed(312);
  const hard = canvas(0.5, puff(0.28, 1600, 13), 0.5);
  mixAt(hard, thump(0.3, 150, 50, 12), 0, 0.9);
  mixAt(hard, slide(0.18, 520, 220, { wave: 'tri', vibHz: 22, vibDepth: 0.05 }), 0.02, 0.25);
  save('Player', 'SFX_Player_HardLand', drive(hard, 1.5), { peakDb: -3, wet: 0.14, note: 'Player高所からの強い着地' });

  // Dash start: flanged whoosh + short rising zip.
  reseed(321);
  const dashN = filteredNoise(0.3, { mode: 'bp', fc: (t, u) => expGlide(1200, 3600, Math.sin(u * Math.PI / 2)), q: 0.6, a: (t) => ahrEnv(t, 0.3, 0.02, 0.2) });
  const dash = canvas(0.34, flanger(dashN, { rateHz: 18, mix: 0.35 }), 0.6);
  mixAt(dash, slide(0.12, 450, 1700, { wave: 'sine', rel: 0.04 }), 0, 0.6);
  save('Player', 'SFX_Player_DashStart', dash, { peakDb: -4, wet: 0.1, note: 'Playerダッシュ開始' });

  // Net swing: rising "fuin" (0.3k -> 2k over 0.12 s) over a 29 Hz flanged whoosh.
  reseed(331);
  const swN = filteredNoise(0.28, { mode: 'bp', fc: (t, u) => 1500 + 3000 * Math.sin(u * Math.PI), q: 0.6, a: (t, u) => Math.sin(Math.PI * Math.pow(u, 0.7)) * (0.85 + 0.15 * Math.sin(TAU * 29 * t)) });
  const swing = canvas(0.32, flanger(swN, { rateHz: 29, mix: 0.4 }), 0.55);
  mixAt(swing, slide(0.13, 300, 2000, { curve: 1.2, wave: 'sine', rel: 0.03 }), 0.05, 0.7);
  save('Player', 'SFX_Player_NetSwing', swing, { peakDb: -4, wet: 0.1, note: 'アミの振り（今のMotion-Swishの代替候補）' });
}

// ---------------------------------------------------------------- Boar

{
  // Alert "!": cartoon siren whoop twice (wee-oo wee-oo) with a glint, like a warning lamp.
  const L = 0.62;
  const siren = tone(L, {
    f: (t) => { const p = (t / 0.15) % 1; return p < 0.5 ? lerp(900, 1900, p * 2) : lerp(1900, 900, (p - 0.5) * 2); },
    wave: 'tri', maxH: 7, a: (t) => ahrEnv(t, L, 0.01, 0.15),
  });
  const alert = canvas(0.8, bell(0.4, 4186, 12, 0.6), 0.3);
  mixAt(alert, siren, 0.02, 0.8);
  save('Boar', 'SFX_Boar_Alert', alert, { peakDb: -3, wet: 0.2, note: 'Boarがプレイヤーを見つけた（警戒）' });

  // Hoof steps: low thump + wooden hoof tok. Walk = soft "dosu", run = sharper "doka".
  for (let v = 1; v <= 3; v++) {
    const p = 1 + (v - 2) * 0.08;
    reseed(400 + v);
    const walk = canvas(0.16, thump(0.12, 170 * p, 75 * p, 35));
    mixAt(walk, tok(300 * p, 70), 0, 0.45);
    mixAt(walk, puff(0.06, 1500, 50), 0, 0.15);
    save('Boar', `SFX_Boar_Footstep_Walk_0${v}`, walk, { peakDb: -9, wet: 0.05, tail: 0.12, note: 'Boar歩き足音（Randomで3種）' });

    reseed(500 + v);
    const run = canvas(0.18, thump(0.12, 220 * p, 90 * p, 40));
    mixAt(run, tok(380 * p, 55), 0, 0.6);
    mixAt(run, puff(0.08, 2200, 40), 0, 0.22);
    save('Boar', `SFX_Boar_Footstep_Run_0${v}`, drive(run, 1.4), { peakDb: -6, wet: 0.05, tail: 0.12, note: 'Boar走り足音（Randomで3種）' });
  }

  // Escape start: "pyuuu~n" slide-whistle up + kicked dust.
  reseed(601);
  const esc = canvas(0.42, slide(0.34, 450, 1900, { curve: 0.6, vibHz: 10, vibDepth: 0.025, rel: 0.1 }), 0.8);
  mixAt(esc, puff(0.16, 2400, 18), 0, 0.35);
  save('Boar', 'SFX_Boar_EscapeStart', esc, { peakDb: -4, wet: 0.14, note: 'Boar逃走開始' });

  // Pivot: hoof skid "zuza".
  reseed(611);
  const pivot = canvas(0.28, grain(0.24, { fc: 1800, q: 0.5, combHz: 180, combFb: 0.2, decay: 8, am: 38 }), 0.7);
  mixAt(pivot, slide(0.18, 900, 600, { wave: 'tri', rel: 0.06 }), 0, 0.25);
  mixAt(pivot, thump(0.1, 150, 80, 40), 0, 0.5);
  save('Boar', 'SFX_Boar_PivotStart', pivot, { peakDb: -5, wet: 0.08, note: 'Boar逃走中の切り返し' });

  // Attack telegraph: wobbling rising "wawawawa" charge-up (important, clear).
  const tele = tone(0.7, { f: (t, u) => expGlide(260, 780, u), wave: 'tri', maxH: 9, vibHz: 13, vibDepth: 0.07, a: (t, u) => ahrEnv(t, 0.7, 0.05, 0.04) * (0.4 + 0.6 * u) * (0.75 + 0.25 * Math.sin(TAU * 13 * t)) });
  save('Boar', 'SFX_Boar_AttackTelegraph', lowpass(tele, 4500), { peakDb: -3, wet: 0.12, note: 'Boar突進・檻攻撃の予兆（ため）' });

  // Charge start: "dooon" + flanged rush.
  reseed(621);
  const rushN = filteredNoise(0.42, { mode: 'bp', fc: (t, u) => expGlide(500, 2800, u), q: 0.9, a: (t) => ahrEnv(t, 0.42, 0.03, 0.2) });
  const charge = canvas(0.46, thump(0.35, 130, 45, 9), 1.0);
  mixAt(charge, flanger(rushN, { rateHz: 22, mix: 0.35 }), 0.02, 0.45);
  save('Boar', 'SFX_Boar_ChargeStart', drive(charge, 1.5), { peakDb: -3, wet: 0.12, note: 'Boar突進開始' });

  // Charge end: long skid that settles.
  reseed(631);
  const cend = canvas(0.5, grain(0.42, { fc: 1600, q: 0.5, combHz: 170, combFb: 0.2, decay: 6, am: 30 }), 0.7);
  mixAt(cend, slide(0.3, 800, 420, { wave: 'tri', rel: 0.1 }), 0, 0.2);
  mixAt(cend, thump(0.15, 130, 60, 25), 0.33, 0.5);
  save('Boar', 'SFX_Boar_ChargeEnd', cend, { peakDb: -5, wet: 0.1, note: 'Boar突進の終了（停止・衝突・後退開始）' });

  // Stamina exhausted: "hyuruuu~" slide down with wobble + flop.
  reseed(641);
  const ex = canvas(0.8, slide(0.55, 1500, 260, { curve: 1.2, vibHz: 8, vibDepth: 0.04, rel: 0.1 }), 0.85);
  mixAt(ex, thump(0.2, 150, 60, 20), 0.52, 0.8);
  mixAt(ex, puff(0.14, 1600, 22), 0.52, 0.3);
  save('Boar', 'SFX_Boar_StaminaExhausted', ex, { peakDb: -4, wet: 0.16, note: 'Boarスタミナ切れ（捕獲チャンス）' });

  // Tired loop: dizzy "piyo-piyo" over breathy puffs. Seamless 1.2 s loop, built dry with an in-loop echo.
  {
    const L = 1.2;
    const loop = buf(L);
    for (const [hz, s] of [[2637, 0], [2093, 0.15], [2637, 0.6], [2093, 0.75]]) mixAt(loop, bell(0.14, hz, 22, 0.5, 2), s, 0.35);
    reseed(651);
    for (const s of [0.3, 0.9]) mixAt(loop, filteredNoise(0.24, { mode: 'bp', fc: 900, q: 1.2, a: (t) => Math.sin(Math.PI * t / 0.24) }), s, 0.25);
    // Circular echo so the tail wraps around the loop point.
    const d = Math.round(0.11 * SR), wrapped = Float64Array.from(loop);
    for (let i = 0; i < wrapped.length; i++) wrapped[i] += loop[(i - d + loop.length) % loop.length] * 0.25;
    save('Boar', 'SFX_Boar_TiredLoop', wrapped, { peakDb: -7, loop: true, note: 'Boar疲労停止中のループ（Loopingを有効に）' });
  }

  // Stamina recovered: marimba up-run "po-po-po-pin!".
  const rec = seq([[1047, 0], [1319, 0.05], [1568, 0.1]], (hz) => marimba(0.12, hz, 28), 0.15);
  mixAt(rec, bell(0.35, 2093, 9, 0.8), 0.15, 0.6);
  save('Boar', 'SFX_Boar_StaminaRecovered', canvas(0.55, rec), { peakDb: -5, wet: 0.16, note: 'Boarスタミナ回復（逃走再開）' });
}

// ---------------------------------------------------------------- Capture / Cage / Portal

{
  // Transfer to cage: zigzag "pyururu" (triangle-LFO pitch, as in the reference capture) that climbs, then "pon".
  const L = 1.0;
  const zig = buf(L);
  let ph = 0, lfo = 0.25;
  for (let i = 0; i < zig.length; i++) {
    const t = i / SR, u = t / L;
    lfo += lerp(17, 22, u) / SR;
    const p = lfo % 1;
    const tri = p < 0.5 ? p * 2 : 2 - p * 2;
    const f = lerp(lerp(600, 1200, u), lerp(3600, 5000, u), tri);
    ph += TAU * f / SR;
    zig[i] = Math.sin(ph) * ahrEnv(t, L, 0.01, 0.06);
  }
  reseed(701);
  const tr = buf(1.4);
  mixAt(tr, zig, 0, 0.7);
  mixAt(tr, filteredNoise(L, { mode: 'hp', fc: 3500, a: (t) => 0.35 * ahrEnv(t, L, 0.08, 0.3) }), 0, 0.5);
  mixAt(tr, marimba(0.3, 1568, 14), 0.98, 0.8);
  mixAt(tr, bell(0.4, 3136, 8, 0.7), 1.0, 0.35);
  save('Capture', 'SFX_Capture_TransferToCage', tr, { peakDb: -3, wet: 0.18, note: '捕獲したBoarが檻へ転送される' });

  // Same transfer without the closing "pon" chime: the zigzag and shimmer only, ending as the beam fades.
  const trNoChime = buf(1.1);
  mixAt(trNoChime, zig, 0, 0.7);
  mixAt(trNoChime, filteredNoise(L, { mode: 'hp', fc: 3500, a: (t) => 0.35 * ahrEnv(t, L, 0.08, 0.3) }), 0, 0.5);
  save('Capture', 'SFX_Capture_TransferToCage_NoChime', trNoChime, { peakDb: -3, wet: 0.18, note: '捕獲したBoarが檻へ転送される（最後のポン音なし）' });

  // Cage receive: three bell notes "kin-kon-kaan".
  const recv = seq([[1568, 0], [2349, 0.07], [3136, 0.14]], (hz) => bell(0.6, hz, 6, 1.0, 2), 0.6);
  save('Cage', 'SFX_Cage_BoarReceived', recv, { peakDb: -3, wet: 0.22, note: '檻にBoarが入った（収容確定）' });

  // Boar released: lock "gachan" + escaping slide down.
  reseed(711);
  const rel = canvas(0.5, tok(1200, 50), 0.7);
  mixAt(rel, tok(900, 50), 0.04, 0.6);
  mixAt(rel, thump(0.1, 300, 150, 40), 0, 0.5);
  mixAt(rel, slide(0.32, 1800, 600, { wave: 'tri', rel: 0.1 }), 0.07, 0.5);
  save('Cage', 'SFX_Cage_BoarReleased', rel, { peakDb: -4, wet: 0.14, note: '檻からBoarが逃げた' });

  // Cage restored: rising bell arpeggio + shimmer.
  const rest = buf(0.9);
  [1047, 1319, 1568, 2093, 2637].forEach((hz, k) => mixAt(rest, bell(0.45, hz, 9, 0.7), k * 0.06, 0.4));
  reseed(721);
  mixAt(rest, filteredNoise(0.5, { mode: 'hp', fc: (t, u) => lerp(3000, 7000, u), a: (t) => ahrEnv(t, 0.5, 0.05, 0.3) }), 0, 0.1);
  save('Cage', 'SFX_Cage_Restored', rest, { peakDb: -4, wet: 0.18, note: '檻の復旧' });

  // Portal interact accepted: "pi-pon" marimba + bell.
  const pp = seq([[1760, 0], [2349, 0.08]], (hz) => marimba(0.22, hz, 16), 0.3);
  save('Portal', 'SFX_Portal_InteractAccepted', pp, { peakDb: -5, wet: 0.18, note: 'Portalのインタラクト受付' });
}

// ---------------------------------------------------------------- Gadget Lab

{
  // Hologram build (gadget-gear unlock): digital boot "pipipi" climbing like a scan, over a soft rising sweep and hum.
  // Plays only while the hologram forms (about 1.1 s); the UI stops it early on skip.
  const L = 1.15;
  const hb = buf(L + 0.1);
  for (let k = 0; k < 9; k++) {
    const hz = 880 * Math.pow(2, k / 7);
    mixAt(hb, tone(0.05, { f: hz, wave: 'square', maxH: 5, a: (t) => ahrEnv(t, 0.05, 0.003, 0.025) }), 0.04 + k * 0.11, 0.32);
  }
  reseed(901);
  mixAt(hb, filteredNoise(L, { mode: 'bp', q: 1.4, fc: (t, u) => expGlide(700, 4200, u), a: (t) => 0.5 * ahrEnv(t, L, 0.15, 0.2) }), 0, 0.35);
  mixAt(hb, tone(L, { f: (t, u) => lerp(220, 330, u), wave: 'tri', maxH: 4, a: (t) => 0.5 * ahrEnv(t, L, 0.2, 0.25) }), 0, 0.4);
  save('GadgetLab', 'SFX_GadgetLab_HologramBuild', hb, { peakDb: -8, wet: 0.12, tail: 0.3, note: 'ガジェットギア解放演出：ホログラム形成（形成中だけ）' });

  // Unlock success: rising marimba + bell arpeggio into a bright held chord and a high sparkle ("kiran").
  const us = buf(1.3);
  [1047, 1319, 1568, 2093].forEach((hz, k) => {
    mixAt(us, marimba(0.25, hz, 16), k * 0.06, 0.55);
    mixAt(us, bell(0.7, hz * 2, 6, 0.8), k * 0.06, 0.25);
  });
  [2093, 2637, 3136].forEach((hz) => mixAt(us, bell(0.9, hz, 4.5, 0.6, 2), 0.26, 0.22));
  reseed(911);
  mixAt(us, filteredNoise(0.6, { mode: 'hp', fc: (t, u) => lerp(5000, 9000, u), a: (t) => ahrEnv(t, 0.6, 0.02, 0.45) }), 0.24, 0.12);
  save('GadgetLab', 'SFX_GadgetLab_UnlockSuccess', us, { peakDb: -3, wet: 0.22, note: 'ガジェットギア解放演出：解放成功（カラーになった瞬間）' });
}

// ---------------------------------------------------------------- manifest

const manifest = written.map((w) => `${w.folder}/${w.name}.wav\t${w.sec.toFixed(2)}s${w.loop ? '\tLOOP' : ''}\t${w.note}`).join('\n');
fs.writeFileSync(path.join(outRoot, 'manifest.tsv'), manifest + '\n');
console.log(manifest);
console.log(`\n${written.length} files -> ${outRoot}`);
