// タイトルムービーの確認用プレビューを作る（Node.js、追加パッケージ不要）。
//
//   node SourceArt/TitleMovie/Scripts/compose_preview.js
//
// capture_title_movie.py が撮った連番PNG（Preview/frames/intro, loop）に、正式ロゴ（SourceArt/TitleLogo/Textures/T_TitleLogo.png）の
// 登場アニメーション（拡大→行き過ぎ→跳ね返り→静止）を重ね、次を書き出す。ロゴは本番ではUMGで出すため、ここでの合成は確認用。
//   Preview/composite/full/f0000.png …  イントロ→背景ループ1周（Blenderで動画にする）
//   Preview/composite/loop/f0000.png …  背景ループ2周（継ぎ目の確認用）
//   Preview/TitleMovie_full.gif         イントロ→背景ループ1周の縮小GIF
// 出力先の Preview/ はGit管理外。
'use strict';
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');

const ROOT = path.resolve(__dirname, '../../..');
const PREVIEW = path.join(ROOT, 'SourceArt/TitleMovie/Preview');
const FRAMES = path.join(PREVIEW, 'frames');
const LOGO = path.join(ROOT, 'SourceArt/TitleLogo/Textures/T_TitleLogo.png');

const FPS = 30;
const INTRO_FRAMES = 450;   // LS_Title_Intro 15秒
const LOOP_FRAMES = 600;    // LS_Title_IdleLoop 20秒
const LOGO_IN_FRAME = 387;  // LS_Title_Intro の Marked Frame "LogoIn"（12.9秒、CUT06の開始）
const LOGO_WIDTH = 0.50;    // 静止時のロゴの幅（画面幅に対する割合）
const LOGO_CENTER_Y = 0.25; // ロゴの中心の高さ（画面の上からの割合）。下側はPRESS STARTの場所として空けておく
// ロゴの登場：(秒, 拡大率) の通過点。拡大→行き過ぎ→跳ね返り→静止。
const LOGO_SCALE_KEYS = [[0.0, 0.0], [0.22, 1.12], [0.36, 0.94], [0.48, 1.03], [0.6, 1.0]];
const LOGO_FADE_IN = 0.1;   // ロゴの不透明度が0→1になる時間（秒）
const GIF_STEP = 3;         // GIFは3フレームに1枚（10fps）
const GIF_SCALE = 0.5;      // GIFの大きさ（撮影サイズに対する割合）

// ---------------------------------------------------------------- PNG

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

const CRC = (() => { const t = []; for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
function crc(buf) { let c = 0xffffffff; for (const v of buf) c = CRC[(c ^ v) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; }
function chunk(type, data) {
  const l = Buffer.alloc(4); l.writeUInt32BE(data.length);
  const td = Buffer.concat([Buffer.from(type, 'latin1'), data]);
  const c = Buffer.alloc(4); c.writeUInt32BE(crc(td));
  return Buffer.concat([l, td, c]);
}
function writePng(file, img) {
  const { w, h, px } = img, raw = Buffer.alloc(h * (w * 3 + 1));
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const s = (y * w + x) * 4, d = y * (w * 3 + 1) + 1 + x * 3;
    raw[d] = px[s]; raw[d + 1] = px[s + 1]; raw[d + 2] = px[s + 2];
  }
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 2;
  fs.writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw, { level: 3 })), chunk('IEND', Buffer.alloc(0))]));
}

// ---------------------------------------------------------------- ロゴ

function smooth(x) { x = Math.min(Math.max(x, 0), 1); return x * x * (3 - 2 * x); }
function logoScale(t) {
  if (t <= 0) return 0;
  const k = LOGO_SCALE_KEYS;
  for (let i = 1; i < k.length; i++) if (t <= k[i][0]) return k[i - 1][1] + (k[i][1] - k[i - 1][1]) * smooth((t - k[i - 1][0]) / (k[i][0] - k[i - 1][0]));
  return k[k.length - 1][1];
}

function overlayLogo(img, logo, scale, opacity) {
  if (scale <= 0 || opacity <= 0) return;
  const lw = img.w * LOGO_WIDTH * scale, lh = lw * logo.h / logo.w;
  const cx = img.w / 2, cy = img.h * LOGO_CENTER_Y;
  const x0 = Math.max(0, Math.floor(cx - lw / 2)), x1 = Math.min(img.w, Math.ceil(cx + lw / 2));
  const y0 = Math.max(0, Math.floor(cy - lh / 2)), y1 = Math.min(img.h, Math.ceil(cy + lh / 2));
  for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
    // 縮小なので、出力1画素に入るロゴの範囲を平均する（ボックスフィルター）。
    const u0 = (x - (cx - lw / 2)) / lw * logo.w, u1 = (x + 1 - (cx - lw / 2)) / lw * logo.w;
    const v0 = (y - (cy - lh / 2)) / lh * logo.h, v1 = (y + 1 - (cy - lh / 2)) / lh * logo.h;
    let r = 0, g = 0, b = 0, a = 0, n = 0;
    for (let v = Math.max(0, Math.floor(v0)); v < Math.min(logo.h, Math.ceil(v1)); v++) for (let u = Math.max(0, Math.floor(u0)); u < Math.min(logo.w, Math.ceil(u1)); u++) {
      const o = (v * logo.w + u) * 4, la = logo.px[o + 3] / 255;
      r += logo.px[o] * la; g += logo.px[o + 1] * la; b += logo.px[o + 2] * la; a += la; n++;
    }
    if (!n || a <= 0) continue;
    const al = a / n * opacity, d = (y * img.w + x) * 4;
    img.px[d] = Math.round(img.px[d] * (1 - al) + r / a * al);
    img.px[d + 1] = Math.round(img.px[d + 1] * (1 - al) + g / a * al);
    img.px[d + 2] = Math.round(img.px[d + 2] * (1 - al) + b / a * al);
  }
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

// ---------------------------------------------------------------- 本体

function frame(seq, f) { return readPng(path.join(FRAMES, seq, `f${String(f).padStart(4, '0')}.png`)); }

function main() {
  const logo = readPng(LOGO);
  const full = [...Array(INTRO_FRAMES).keys()].map(f => ['intro', f]).concat([...Array(LOOP_FRAMES).keys()].map(f => ['loop', f]));
  const loop2 = [...Array(LOOP_FRAMES * 2).keys()].map(f => ['loop', f % LOOP_FRAMES]);
  for (const [name, list] of [['full', full], ['loop', loop2]]) {
    const dir = path.join(PREVIEW, 'composite', name);
    fs.mkdirSync(dir, { recursive: true });
    const gif = [];
    list.forEach(([seq, f], i) => {
      const img = frame(seq, f);
      // ロゴはイントロのLogoInから出て、ループ中は出たまま。ループ単体のプレビューでは最初から静止。
      const t = name === 'full' ? (i - LOGO_IN_FRAME) / FPS : 10;
      overlayLogo(img, logo, logoScale(t), Math.min(1, t / LOGO_FADE_IN));
      writePng(path.join(dir, `f${String(i).padStart(4, '0')}.png`), img);
      if (name === 'full' && i % GIF_STEP === 0) gif.push(downscale(img, GIF_SCALE));
      if (i % 150 === 0) console.log(name, i, '/', list.length);
    });
    if (gif.length) writeGif(path.join(PREVIEW, 'TitleMovie_full.gif'), gif, Math.round(100 * GIF_STEP / FPS));
  }
  console.log('done');
}

main();
