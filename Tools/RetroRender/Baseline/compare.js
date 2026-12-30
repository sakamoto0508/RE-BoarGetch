// Usage: node compare.js <tagA> <tagB> [noiseTag]  同名PNGの差を画素ごとに比べる。noiseTag（tagAと同条件の2回目）があればその差を許容値の基準にする。
// 出力は 平均差(0-255) / 8を超えて違う画素の割合(%)。
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const ROOT = path.resolve(__dirname, '../../../Saved/RetroRender/Baseline');
function png(file) {
  const b = fs.readFileSync(file); let p = 8, w, h, ct, idat = [];
  while (p < b.length) { const n = b.readUInt32BE(p), t = b.toString('latin1', p + 4, p + 8), d = b.subarray(p + 8, p + 8 + n);
    if (t === 'IHDR') { w = d.readUInt32BE(0); h = d.readUInt32BE(4); ct = d[9]; if (d[8] !== 8) throw Error('8bit only: ' + file); }
    if (t === 'IDAT') idat.push(d); p += 12 + n; }
  const c = { 0: 1, 2: 3, 4: 2, 6: 4 }[ct], s = w * c, raw = zlib.inflateSync(Buffer.concat(idat)), o = Buffer.alloc(s * h);
  for (let y = 0, q = 0; y < h; y++) { const f = raw[q++];
    for (let x = 0; x < s; x++, q++) { const a = x >= c ? o[y * s + x - c] : 0, u = y ? o[(y - 1) * s + x] : 0, l = x >= c && y ? o[(y - 1) * s + x - c] : 0;
      let v = raw[q]; if (f === 1) v += a; else if (f === 2) v += u; else if (f === 3) v += (a + u) >> 1;
      else if (f === 4) { const e = a + u - l, A = Math.abs(e - a), B = Math.abs(e - u), C = Math.abs(e - l); v += A <= B && A <= C ? a : B <= C ? u : l; }
      o[y * s + x] = v; } }
  return { w, h, c, o };
}
function diff(fa, fb) { const a = png(fa), b = png(fb); if (a.w !== b.w || a.h !== b.h) return [255, 100]; let sum = 0, big = 0; const n = a.w * a.h;
  for (let i = 0; i < n; i++) { let m = 0; for (let k = 0; k < 3; k++) { const d = Math.abs(a.o[i * a.c + k] - b.o[i * b.c + k]); sum += d; if (d > m) m = d; } if (m > 8) big++; }
  return [sum / n / 3, big / n * 100]; }
module.exports = { png, diff };
if (require.main === module) {
  const [A, B, N] = process.argv.slice(2); let bad = 0, count = 0;
  for (const sub of ['views', 'game']) { const da = path.join(ROOT, A, sub); if (!fs.existsSync(da)) continue;
    for (const f of fs.readdirSync(da).filter(x => x.endsWith('.png')).sort()) { const fb = path.join(ROOT, B, sub, f);
      if (!fs.existsSync(fb)) { console.log('MISSING', f); bad++; continue; }
      const d = diff(path.join(da, f), fb); let note = '';
      if (N) { const fn = path.join(ROOT, N, sub, f); const n = fs.existsSync(fn) ? diff(path.join(da, f), fn) : [0, 0]; const ok = d[0] <= n[0] * 1.5 + 0.5 && d[1] <= n[1] * 1.5 + 1; note = `  noise ${n[0].toFixed(2)}/${n[1].toFixed(1)}% ${ok ? 'OK' : 'DIFF'}`; if (!ok) bad++; }
      count++; console.log(f.padEnd(40), d[0].toFixed(2).padStart(7), d[1].toFixed(2).padStart(7) + '%' + note); } }
  console.log(`${count} images, ${bad} flagged`); process.exit(bad ? 1 : 0);
}
