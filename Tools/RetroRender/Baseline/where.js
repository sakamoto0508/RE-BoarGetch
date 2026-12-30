// Usage: node where.js <tagA> <tagB> <sub/file.png>  差が8を超える画素の割合を、画面を16x9に区切った表で出す（差の場所を調べる）。
const { png } = require('./compare.js'), path = require('path');
const R = path.resolve(__dirname, '../../../Saved/RetroRender/Baseline'), [A, B, F] = process.argv.slice(2);
const a = png(path.join(R, A, F)), b = png(path.join(R, B, F)), g = Array.from({ length: 9 }, () => Array(16).fill(0));
for (let y = 0; y < a.h; y++) for (let x = 0; x < a.w; x++) { const i = y * a.w + x; for (let k = 0; k < 3; k++) if (Math.abs(a.o[i * a.c + k] - b.o[i * b.c + k]) > 8) { g[Math.floor(y * 9 / a.h)][Math.floor(x * 16 / a.w)]++; break; } }
const n = a.w * a.h / 144; console.log(F, A, B); for (const r of g) console.log(r.map(v => String(Math.round(v / n * 100)).padStart(4)).join(''));
