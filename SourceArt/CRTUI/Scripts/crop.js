// CRT UI: 比較用に画像の一部を拡大して切り出します（headless Chrome、最近傍拡大）。
//   node SourceArt/CRTUI/Scripts/crop.js <in.png> <out.png> <x> <y> <w> <h> <scale> [<in2.png> ...]
// 入力を複数渡すと、同じ範囲を縦に並べた1枚にします（OFF / Weak / Mediumの比較用）。
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const [inp, out, x, y, w, h, s, ...more] = process.argv.slice(2);
const inputs = [inp, ...more];
const W = Math.round(w * s), H = Math.round(h * s), GAP = 8;
const total = H * inputs.length + GAP * (inputs.length - 1);
const url = (p) => 'file:///' + path.resolve(p).split(path.sep).join('/');
const cells = inputs.map((p, i) => `<div style="position:absolute;left:0;top:${i * (H + GAP)}px;width:${W}px;height:${H}px;overflow:hidden">
  <img src="${url(p)}" style="position:absolute;transform-origin:0 0;transform:scale(${s}) translate(${-x}px,${-y}px);image-rendering:pixelated"></div>`).join('');
const html = `<html><body style="margin:0;overflow:hidden;width:${W}px;height:${total}px;background:#111">${cells}</body></html>`;
const tmp = path.resolve(out + '.html');
fs.writeFileSync(tmp, html);
const chrome = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
execFileSync(chrome, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--allow-file-access-from-files',
  `--window-size=${W},${total}`, `--screenshot=${path.resolve(out)}`, url(tmp)], { stdio: 'ignore' });
fs.unlinkSync(tmp);
console.log(out);
