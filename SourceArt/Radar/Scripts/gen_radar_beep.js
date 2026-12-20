// Boar Radar beep (provisional / 仮音源). Original synthesis only, no samples.
// Usage (project root): node SourceArt/Radar/Scripts/gen_radar_beep.js
// Writes SourceArt/Radar/Audio/SFX_Radar_Beep.wav (48 kHz / 16-bit mono).
//
// Direction: a short, soft electronic "pi". It repeats every 0.18-1.2 s for as long as the button is held, so it
// must not be piercing: a sine at 1.76 kHz with a quiet octave partial (no square/saw edges), a 3 ms attack so the
// start does not click, and a fast exponential decay (about 60 ms audible). No reverb, so fast repeats stay clean.
'use strict';
const fs = require('fs');
const path = require('path');

const SR = 48000;
const TAU = Math.PI * 2;
const P = {
  hz: 1760,          // fundamental
  octave: 0.12,      // level of the 2nd partial
  detune: 0.004,     // a second, slightly detuned fundamental for a softer, less "test tone" colour
  attack: 0.003,     // seconds
  decay: 55,         // exponential decay per second
  length: 0.085,     // seconds (incl. tail)
  peakDb: -6,
};

const n = Math.round(P.length * SR);
const y = new Float64Array(n);
for (let i = 0; i < n; i++) {
  const t = i / SR;
  const env = Math.min(t / P.attack, 1) * Math.exp(-t * P.decay) * Math.min(1, (P.length - t) / 0.006);
  const s = Math.sin(TAU * P.hz * t) * 0.6 + Math.sin(TAU * P.hz * (1 + P.detune) * t) * 0.4 +
    Math.sin(TAU * P.hz * 2 * t) * P.octave;
  y[i] = s * env;
}

let peak = 0;
for (const v of y) peak = Math.max(peak, Math.abs(v));
const g = Math.pow(10, P.peakDb / 20) / (peak || 1);
const data = Buffer.alloc(n * 2);
for (let i = 0; i < n; i++) data.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(y[i] * g * 32767))), i * 2);
const h = Buffer.alloc(44);
h.write('RIFF', 0); h.writeUInt32LE(36 + data.length, 4); h.write('WAVE', 8);
h.write('fmt ', 12); h.writeUInt32LE(16, 16); h.writeUInt16LE(1, 20); h.writeUInt16LE(1, 22);
h.writeUInt32LE(SR, 24); h.writeUInt32LE(SR * 2, 28); h.writeUInt16LE(2, 32); h.writeUInt16LE(16, 34);
h.write('data', 36); h.writeUInt32LE(data.length, 40);

const dir = path.join(__dirname, '..', 'Audio');
fs.mkdirSync(dir, { recursive: true });
const out = path.join(dir, 'SFX_Radar_Beep.wav');
fs.writeFileSync(out, Buffer.concat([h, data]));
console.log(`wrote ${out} (${(n / SR).toFixed(3)} s)`);
