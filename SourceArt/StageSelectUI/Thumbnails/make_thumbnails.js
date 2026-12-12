// capture_stage_thumbnails.py が書き出したRender Target（float32 RGBA）をStage選択の静止画PNGへ変換する。
//   node SourceArt/StageSelectUI/Thumbnails/make_thumbnails.js sheet            … 候補一覧（Saved/Verification/StageThumbnail/sheet_Stage0N.png）
//   node SourceArt/StageSelectUI/Thumbnails/make_thumbnails.js export Stage01=a120 Stage02=a210
//        … SourceArt/StageSelectUI/Thumbnails/T_StageThumbnail_Stage0N.png（1024×768, RGBA）
// 色と透過は M_UI_Diorama と同じ: RGB = Render TargetのRGB（リニア→sRGB）, 不透明度 = 1 − Render Targetのα。
// ジオラマ表示と同じ合成結果になるよう、RGBはアルファで割り戻さない。
'use strict';
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');

const ROOT = path.resolve(__dirname, '../../..');
const IN = path.join(ROOT, 'Saved/Verification/StageThumbnail');
const W = 1024, H = 768;

function crc32(buf) {
  let c, crc = 0xffffffff;
  for (let n = 0; n < buf.length; n++) {
    c = (crc ^ buf[n]) & 0xff;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    crc = (crc >>> 8) ^ c;
  }
  return (crc ^ 0xffffffff) >>> 0;
}

function writePng(file, w, h, rgba) {
  const chunk = (type, data) => {
    const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
    const td = Buffer.concat([Buffer.from(type), data]);
    const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td));
    return Buffer.concat([len, td, crc]);
  };
  const raw = Buffer.alloc((w * 4 + 1) * h);
  for (let y = 0; y < h; y++) rgba.copy(raw, y * (w * 4 + 1) + 1, y * w * 4, (y + 1) * w * 4);
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 6;
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]));
}

const srgb = (v) => {
  v = Math.min(1, Math.max(0, v));
  return v <= 0.0031308 ? 12.92 * v : 1.055 * Math.pow(v, 1 / 2.4) - 0.055;
};

/** Render Target 1枚を 8bit sRGB RGBA へ。統計（はみ出し・占有矩形）も返す。 */
function convert(name) {
  const buf = fs.readFileSync(path.join(IN, name + '.bin'));
  const f = new Float32Array(buf.buffer, buf.byteOffset, buf.length / 4);
  if (f.length !== W * H * 4) throw new Error(`${name}: size ${f.length}`);
  const out = Buffer.alloc(W * H * 4);
  let over = 0, x0 = W, y0 = H, x1 = -1, y1 = -1;
  for (let i = 0; i < W * H; i++) {
    const a = 1 - Math.min(1, Math.max(0, f[i * 4 + 3]));
    for (let c = 0; c < 3; c++) {
      if (f[i * 4 + c] > 1) over++;
      out[i * 4 + c] = Math.round(srgb(f[i * 4 + c]) * 255);
    }
    out[i * 4 + 3] = Math.round(a * 255);
    if (out[i * 4 + 3] > 0) {
      const x = i % W, y = (i / W) | 0;
      x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y);
    }
  }
  return { rgba: out, overOne: over, bbox: [x0, y0, x1, y1] };
}

function sheet(stage) {
  const names = fs.readdirSync(IN).filter((n) => n.startsWith(stage + '_a') && n.endsWith('.bin')).map((n) => n.slice(0, -4)).sort();
  const cw = 341, ch = 256, cols = 4, rows = Math.ceil(names.length / cols);
  const out = Buffer.alloc(cw * cols * ch * rows * 4);
  const bg = [8, 24, 44];
  for (let i = 0; i < out.length; i += 4) { out[i] = bg[0]; out[i + 1] = bg[1]; out[i + 2] = bg[2]; out[i + 3] = 255; }
  const stats = {};
  names.forEach((name, k) => {
    const { rgba, overOne, bbox } = convert(name);
    stats[name] = { overOne, bbox };
    const ox = (k % cols) * cw, oy = ((k / cols) | 0) * ch;
    for (let y = 0; y < ch; y++) for (let x = 0; x < cw; x++) {
      const sx = Math.min(W - 1, Math.floor(x * W / cw)), sy = Math.min(H - 1, Math.floor(y * H / ch));
      const s = (sy * W + sx) * 4, d = ((oy + y) * cw * cols + ox + x) * 4, a = rgba[s + 3] / 255;
      for (let c = 0; c < 3; c++) out[d + c] = Math.round(rgba[s + c] * a + out[d + c] * (1 - a));
    }
  });
  writePng(path.join(IN, `sheet_${stage}.png`), cw * cols, ch * rows, out);
  return stats;
}

const [mode, ...args] = process.argv.slice(2);
if (mode === 'sheet') {
  console.log(JSON.stringify({ Stage01: sheet('Stage01'), Stage02: sheet('Stage02') }, null, 1));
} else if (mode === 'export') {
  for (const pick of args) {
    const [stage, angle] = pick.split('=');
    const { rgba, overOne, bbox } = convert(`${stage}_${angle}`);
    const file = path.join(__dirname, `T_StageThumbnail_${stage}.png`);
    writePng(file, W, H, rgba);
    console.log(JSON.stringify({ file, source: `${stage}_${angle}`, overOne, bbox }));
  }
} else {
  console.error('usage: make_thumbnails.js sheet | export Stage01=aNNN Stage02=aNNN');
  process.exit(1);
}
