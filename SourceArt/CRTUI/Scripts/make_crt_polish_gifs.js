// render_crt_polish.py の連番から、変更前後を並べたGIFと、フレームごとの差の一覧を作ります（外部ライブラリ不要）。
//   node SourceArt/CRTUI/Scripts/make_crt_polish_gifs.js [before] [after] [scene ...]
// 出力: Saved/Verification/CRTPolish/gif/<scene>_<tag>.gif、<scene>_compare.gif（左=変更前、右=変更後）
const fs = require('fs'), path = require('path'), zlib = require('zlib'), vm = require('vm');
const ROOT = path.resolve(__dirname, '../../..'), DIR = path.join(ROOT, 'Saved/Verification/CRTPolish');
const args = process.argv.slice(2), [A = 'before', B = 'after', ...ONLY] = args;

// PNGの読み込み・GIFの書き出しは既存の make_tutorial_gifs.js の関数をそのまま使う（実行部分は読み込まない）。
const src = fs.readFileSync(path.join(ROOT, 'SourceArt/Tutorial/Scripts/make_tutorial_gifs.js'), 'utf8').split('\nfor (const [name')[0];
const lib = new Function('require', '__dirname', 'process', src + '\nreturn { readPng, downscale, writeGif, crop };')(require, path.join(ROOT, 'SourceArt/Tutorial/Scripts'), process);

// [x, y, w, h, 縮小率]。走査線の見え方を変えないため、等倍（1）で切り出す画面を中心にする。
const CROPS = {
  lab: [410, 150, 700, 420, 1], pause: [640, 155, 640, 480, 1], comm: [440, 655, 1040, 270, 1], hud: [30, 30, 400, 110, 1],
  reveal: [400, 220, 1120, 640, 2],
};

function frames(tag, name) {
  const dir = path.join(DIR, tag, name);
  if (!fs.existsSync(dir)) return null;
  const [x, y, w, h, s] = CROPS[name];
  return fs.readdirSync(dir).filter(f => f.endsWith('.png')).sort().map(f => {
    const c = lib.crop(lib.readPng(path.join(dir, f)), x, y, w, h);
    return s === 1 ? c : lib.downscale(c, s);
  });
}

function beside(a, b) {
  const w = a.w + b.w + 8, px = Buffer.alloc(w * a.h * 4, 255);
  for (let y = 0; y < a.h; y++) { a.px.copy(px, y * w * 4, y * a.w * 4, (y + 1) * a.w * 4); b.px.copy(px, (y * w + a.w + 8) * 4, y * b.w * 4, (y + 1) * b.w * 4); }
  return { w, h: a.h, px };
}

fs.mkdirSync(path.join(DIR, 'gif'), { recursive: true });
for (const name of Object.keys(CROPS)) {
  if (ONLY.length && !ONLY.includes(name)) continue;
  const b = frames(B, name);
  if (!b) continue;
  lib.writeGif(path.join(DIR, 'gif', `${name}_${B}.gif`), b, 3);
  const a = A === '-' ? null : frames(A, name);
  if (a && name !== 'reveal') lib.writeGif(path.join(DIR, 'gif', `${name}_compare.gif`), b.map((f, i) => beside(a[Math.min(i, a.length - 1)], f)), 3);
  // 隣り合うフレームの平均差（0〜255）。演出の開始・継続時間と、切り替えの瞬間の段差を数値で確かめる。
  const diff = b.slice(1).map((f, i) => { let s = 0; for (let k = 0; k < f.px.length; k += 4) s += Math.abs(f.px[k + 1] - b[i].px[k + 1]); return s / (f.px.length / 4); });
  console.log(name, b.length, 'frames  diff:', diff.map(d => d.toFixed(1)).join(' '));
}
