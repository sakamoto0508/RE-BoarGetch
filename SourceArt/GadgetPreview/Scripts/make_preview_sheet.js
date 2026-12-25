// 撮影した連番PNG（Preview/<GadgetId>/<nn>.png）を、装備画面の試用プレビュー用の1枚の画像（コマを左上から横に並べたもの）にします。
//   node SourceArt/GadgetPreview/Scripts/make_preview_sheet.js Net
// 出力: SourceArt/GadgetPreview/Textures/T_GadgetPreview_<GadgetId>.png。縮小はheadless Chromeで行います。
// ここの列・行・コマ数・fpsを変えたら setup_gadget_preview.py の CLIPS も合わせてください。
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const CLIPS = { Net: { first: 5, columns: 7, rows: 7, count: 49, cell: [320, 180] },
  // 頭上の波形が読めるよう、プレイヤーとイノシシの周りだけを切り出す（crop：撮影画像での x, y, 幅, 高さ）。
  BoarRadar: { first: 6, columns: 7, rows: 7, count: 49, cell: [320, 180], crop: [295, 160, 880, 495] } };
const id = process.argv[2] || 'Net';
const { first, columns, rows, count, cell: [cw, ch], crop = [0, 0, 1280, 720] } = CLIPS[id];
const root = path.resolve(__dirname, '..');
const CHROME = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
const out = path.join(root, 'Textures', `T_GadgetPreview_${id}.png`);
const W = columns * cw, H = rows * ch;
let cells = '';
for (let i = 0; i < count; ++i) {
  const img = path.join(root, 'Preview', id, String(first + i).padStart(2, '0') + '.png');
  if (!fs.existsSync(img)) throw new Error('missing frame: ' + img);
  const s = cw / crop[2];
  cells += `<div style="position:absolute;overflow:hidden;left:${(i % columns) * cw}px;top:${Math.floor(i / columns) * ch}px;width:${cw}px;height:${ch}px"><img src="file:///${img.replace(/\\/g, '/')}" style="position:absolute;left:${-crop[0] * s}px;top:${-crop[1] * s}px;width:${1280 * s}px;height:${720 * s}px"></div>`;
}
const tmp = path.join(root, 'Preview', `.${id}.html`);
fs.mkdirSync(path.dirname(out), { recursive: true });
fs.writeFileSync(tmp, `<!doctype html><style>html,body{margin:0;width:${W}px;height:${H}px;overflow:hidden;background:#000}</style>${cells}`);
execFileSync(CHROME, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--allow-file-access-from-files', '--force-device-scale-factor=1',
  '--force-color-profile=srgb', `--window-size=${W},${H}`, `--screenshot=${out}`, 'file:///' + tmp.replace(/\\/g, '/')], { stdio: 'ignore' });
fs.unlinkSync(tmp);
const png = fs.readFileSync(out);
const size = [png.readUInt32BE(16), png.readUInt32BE(20)];
if (size[0] !== W || size[1] !== H) throw new Error(`sheet is ${size}, expected ${W}x${H}`);
console.log(out, size.join('x'));
