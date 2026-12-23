// Tutorialの出現 → 表示中 → 終了の連番（render_tutorial.py の Saved/Verification/Tutorial/seq）からGIFを作ります。
//   node SourceArt/Tutorial/Scripts/make_tutorial_gifs.js            （Tutorial）
//   node SourceArt/Tutorial/Scripts/make_tutorial_gifs.js Controls   （操作一覧：render_controls.py の Saved/Verification/Controls/seq）
// 出力: Saved/Verification/Tutorial/<name>.gif（パネルの周りを切り出して縮小、約30fps）
// PNGの読み込みとGIFの書き出しはTitleMovieのcompose_preview.jsと同じ方式（外部ライブラリなし）。
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');

const SET = process.argv[2] === 'Controls' ? 'Controls' : 'Tutorial';
const DIR = path.join(__dirname, '..', '..', '..', 'Saved', 'Verification', SET);
// name: [x, y, w, h, 縮小率]
const CROPS = SET === 'Controls' ? {
  controls_open_switch_close: [320, 80, 1280, 920, 0.5],
} : {
  A_guide_kbm: [520, 680, 880, 260, 0.75],
  B_comm_stop_pad: [400, 600, 1120, 340, 0.6],
  C_focus_success: [620, 330, 1100, 320, 0.6],
};

function readPng(file) {
  const b = fs.readFileSync(file);
  let p = 8, w = 0, h = 0, ct = 0, depth = 0;
  const idat = [];
  while (p < b.length) {
    const len = b.readUInt32BE(p), type = b.toString('latin1', p + 4, p + 8), d = b.subarray(p + 8, p + 8 + len);
    if (type === 'IHDR') { w = d.readUInt32BE(0); h = d.readUInt32BE(4); depth = d[8]; ct = d[9]; }
    else if (type === 'IDAT') idat.push(d);
    else if (type === 'IEND') break;
    p += 12 + len;
  }
  if (depth !== 8 || (ct !== 2 && ct !== 6)) throw new Error(`${file}: 8bit RGB/RGBA のみ対応 (depth ${depth}, type ${ct})`);
  const ch = ct === 6 ? 4 : 3, stride = w * ch;
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const out = Buffer.alloc(w * h * 4);
  let prev = Buffer.alloc(stride), cur = Buffer.alloc(stride);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)], src = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1));
    for (let x = 0; x < stride; x++) {
      const a = x >= ch ? cur[x - ch] : 0, up = prev[x], c = x >= ch ? prev[x - ch] : 0;
      let v = src[x];
      if (f === 1) v += a; else if (f === 2) v += up; else if (f === 3) v += (a + up) >> 1;
      else if (f === 4) { const pa = Math.abs(up - c), pb = Math.abs(a - c), pc = Math.abs(a + up - 2 * c); v += pa <= pb && pa <= pc ? a : pb <= pc ? up : c; }
      cur[x] = v & 255;
    }
    for (let x = 0; x < w; x++) {
      const o = (y * w + x) * 4;
      out[o] = cur[x * ch]; out[o + 1] = cur[x * ch + 1]; out[o + 2] = cur[x * ch + 2]; out[o + 3] = ch === 4 ? cur[x * ch + 3] : 255;
    }
    [prev, cur] = [cur, prev];
  }
  return { w, h, px: out };
}

// ---------------------------------------------------------------- GIF（全フレーム共通のパレット、Median Cut）

function buildPalette(samples) {
  const hist = new Map();
  for (const img of samples) for (let i = 0; i < img.px.length; i += 4) {
    const k = ((img.px[i] >> 3) << 10) | ((img.px[i + 1] >> 3) << 5) | (img.px[i + 2] >> 3);
    hist.set(k, (hist.get(k) || 0) + 1);
  }
  let boxes = [[...hist.entries()].map(([k, n]) => [(k >> 10) & 31, (k >> 5) & 31, k & 31, n])];
  while (boxes.length < 256) {
    let bi = -1, best = -1, axis = 0;
    boxes.forEach((bx, i) => {
      if (bx.length < 2) return;
      for (let c = 0; c < 3; c++) {
        let lo = 31, hi = 0; for (const e of bx) { lo = Math.min(lo, e[c]); hi = Math.max(hi, e[c]); }
        const score = (hi - lo) * Math.log2(bx.reduce((s, e) => s + e[3], 0) + 1);
        if (score > best) { best = score; bi = i; axis = c; }
      }
    });
    if (bi < 0 || best <= 0) break;
    const bx = boxes[bi].sort((a, b) => a[axis] - b[axis]);
    const total = bx.reduce((s, e) => s + e[3], 0);
    let acc = 0, cut = 1;
    for (let i = 0; i < bx.length; i++) { acc += bx[i][3]; if (acc >= total / 2) { cut = Math.min(Math.max(i, 1), bx.length - 1); break; } }
    boxes.splice(bi, 1, bx.slice(0, cut), bx.slice(cut));
  }
  const pal = boxes.map(bx => {
    let r = 0, g = 0, b = 0, n = 0; for (const e of bx) { r += e[0] * e[3]; g += e[1] * e[3]; b += e[2] * e[3]; n += e[3]; }
    return [Math.round(r / n * 255 / 31), Math.round(g / n * 255 / 31), Math.round(b / n * 255 / 31)];
  });
  while (pal.length < 256) pal.push([0, 0, 0]);
  const lut = new Uint8Array(32768);
  for (let k = 0; k < 32768; k++) {
    const r = ((k >> 10) & 31) * 255 / 31, g = ((k >> 5) & 31) * 255 / 31, b = (k & 31) * 255 / 31;
    let bi = 0, bd = 1e9;
    for (let i = 0; i < pal.length; i++) { const d = (pal[i][0] - r) ** 2 + (pal[i][1] - g) ** 2 + (pal[i][2] - b) ** 2; if (d < bd) { bd = d; bi = i; } }
    lut[k] = bi;
  }
  return { pal, lut };
}

function lzw(indices) {
  const MIN = 8, CLEAR = 256, EOI = 257;
  const out = []; let cur = 0, bits = 0, size = MIN + 1;
  const emit = c => { cur |= c << bits; bits += size; while (bits >= 8) { out.push(cur & 255); cur >>>= 8; bits -= 8; } };
  let dict = new Map(), next = EOI + 1;
  emit(CLEAR);
  let prefix = indices[0];
  for (let i = 1; i < indices.length; i++) {
    const k = indices[i], key = prefix * 256 + k;
    if (dict.has(key)) { prefix = dict.get(key); continue; }
    emit(prefix);
    if (next < 4096) { dict.set(key, next++); if (next > (1 << size) && size < 12) size++; }
    else { emit(CLEAR); dict = new Map(); next = EOI + 1; size = MIN + 1; }
    prefix = k;
  }
  emit(prefix); emit(EOI);
  if (bits > 0) out.push(cur & 255);
  return Buffer.from(out);
}

function downscale(img, s) {
  const w = Math.round(img.w * s), h = Math.round(img.h * s), px = Buffer.alloc(w * h * 4), k = 1 / s;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    let r = 0, g = 0, b = 0, n = 0;
    for (let v = Math.floor(y * k); v < Math.min(img.h, Math.floor((y + 1) * k)); v++) for (let u = Math.floor(x * k); u < Math.min(img.w, Math.floor((x + 1) * k)); u++) {
      const o = (v * img.w + u) * 4; r += img.px[o]; g += img.px[o + 1]; b += img.px[o + 2]; n++;
    }
    const d = (y * w + x) * 4; px[d] = r / n; px[d + 1] = g / n; px[d + 2] = b / n; px[d + 3] = 255;
  }
  return { w, h, px };
}

function writeGif(file, frames, delayCs) {
  const { pal, lut } = buildPalette(frames.filter((_, i) => i % 10 === 0));
  const w = frames[0].w, h = frames[0].h, parts = [];
  const hdr = Buffer.alloc(13); hdr.write('GIF89a', 0, 'latin1'); hdr.writeUInt16LE(w, 6); hdr.writeUInt16LE(h, 8); hdr[10] = 0xf7; hdr[11] = 0; hdr[12] = 0;
  parts.push(hdr, Buffer.from(pal.flat()));
  parts.push(Buffer.from([0x21, 0xff, 0x0b, ...Buffer.from('NETSCAPE2.0', 'latin1'), 0x03, 0x01, 0x00, 0x00, 0x00]));
  for (const img of frames) {
    const idx = new Uint8Array(w * h);
    for (let i = 0; i < w * h; i++) idx[i] = lut[((img.px[i * 4] >> 3) << 10) | ((img.px[i * 4 + 1] >> 3) << 5) | (img.px[i * 4 + 2] >> 3)];
    parts.push(Buffer.from([0x21, 0xf9, 0x04, 0x00, delayCs & 255, delayCs >> 8, 0x00, 0x00]));
    const desc = Buffer.alloc(10); desc[0] = 0x2c; desc.writeUInt16LE(w, 5); desc.writeUInt16LE(h, 7); desc[9] = 0;
    parts.push(desc, Buffer.from([8]));
    const data = lzw(idx);
    for (let p = 0; p < data.length; p += 255) { const n = Math.min(255, data.length - p); parts.push(Buffer.from([n]), data.subarray(p, p + n)); }
    parts.push(Buffer.from([0]));
  }
  parts.push(Buffer.from([0x3b]));
  fs.writeFileSync(file, Buffer.concat(parts));
}


function crop(img, x0, y0, w, h) {
  const px = Buffer.alloc(w * h * 4);
  for (let y = 0; y < h; y++) img.px.copy(px, y * w * 4, ((y0 + y) * img.w + x0) * 4, ((y0 + y) * img.w + x0 + w) * 4);
  return { w, h, px };
}

for (const [name, [x, y, w, h, s]] of Object.entries(CROPS)) {
  const seq = path.join(DIR, 'seq', name);
  if (!fs.existsSync(seq)) { console.log('skip', name); continue; }
  const files = fs.readdirSync(seq).filter(f => f.endsWith('.png')).sort();
  const frames = files.map(f => downscale(crop(readPng(path.join(seq, f)), x, y, w, h), s));
  writeGif(path.join(DIR, name + '.gif'), frames, 3);
  console.log(name, frames.length, 'frames');
}
