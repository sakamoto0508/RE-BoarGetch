// CRT UI：撮影したPNGの一部を切り出し、ラベル付きで並べた比較シートを作ります（headless Chrome）。
//   node SourceArt/CRTUI/Scripts/sheet.js <sheet.json>
// sheet.json: { "out": "<png>", "columns": 2, "cell": [w, h], "title": "...",
//               "items": [{ "img": "<png>", "crop": [x, y, w, h], "label": "..." }, ...] }
// cropを省くと画像全体を縮小して入れます。拡大はimage-rendering:pixelatedで、ピクセルを補間しません。
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const spec = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const CHROME = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
const url = (p) => 'file:///' + path.resolve(p).replace(/\\/g, '/');
const cols = spec.columns || 2;
const [cw, ch] = spec.cell || [640, 360];
const labelH = 26, titleH = spec.title ? 40 : 0, gap = 8;
const rows = Math.ceil(spec.items.length / cols);
const W = cols * cw + (cols + 1) * gap, H = titleH + rows * (ch + labelH + gap) + gap;

const cells = spec.items.map((it, i) => {
  const x = gap + (i % cols) * (cw + gap), y = titleH + gap + Math.floor(i / cols) * (ch + labelH + gap);
  let img;
  if (it.crop) {
    const [sx, sy, sw, sh] = it.crop;
    const s = Math.min(cw / sw, ch / sh);
    img = `<div style="position:absolute;left:${x}px;top:${y}px;width:${cw}px;height:${ch}px;overflow:hidden;background:#000">
      <img src="${url(it.img)}" style="position:absolute;left:${-sx * s}px;top:${-sy * s}px;transform-origin:0 0;transform:scale(${s});image-rendering:pixelated"></div>`;
  } else {
    img = `<img src="${url(it.img)}" style="position:absolute;left:${x}px;top:${y}px;width:${cw}px;height:${ch}px;object-fit:contain;background:#000">`;
  }
  return img + `<div style="position:absolute;left:${x}px;top:${y + ch}px;width:${cw}px;height:${labelH}px;line-height:${labelH}px;color:#dfe8f0;font:14px sans-serif">${it.label || ''}</div>`;
}).join('\n');

const html = `<!doctype html><html><head><meta charset="utf-8"><style>html,body{margin:0;width:${W}px;height:${H}px;overflow:hidden;background:#14181f}</style></head>
<body>${spec.title ? `<div style="position:absolute;left:${gap}px;top:6px;color:#fff;font:bold 20px sans-serif">${spec.title}</div>` : ''}${cells}</body></html>`;
const tmp = path.join(path.dirname(spec.out), '.' + path.basename(spec.out, '.png') + '.html');
fs.mkdirSync(path.dirname(spec.out), { recursive: true });
fs.writeFileSync(tmp, html);
execFileSync(CHROME, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--allow-file-access-from-files',
  `--window-size=${W},${H}`, `--screenshot=${path.resolve(spec.out)}`, url(tmp)], { stdio: 'ignore' });
fs.unlinkSync(tmp);
console.log(spec.out);
