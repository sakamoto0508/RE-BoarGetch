// ボア個体写真：capture_boar_photos.pyの原画（2048x2048）を512x512へ縮小し、UEへImportするPNGと比較シートを作ります（headless Chrome）。
//   node SourceArt/BoarPhoto/Scripts/make_boar_photos.js [raw_dir]
// 入力: Saved/Verification/BoarPhoto/raw/<BoarUniqueId>.png
// 出力: SourceArt/BoarPhoto/Textures/T_BoarPhoto_<BoarUniqueId>.png（512x512）
//       SourceArt/BoarPhoto/Preview/BoarPhoto_Comparison.png（7枚を並べた比較シート。各写真の下に174px・136pxの縮小表示も付けます）
// 縮小は1/2ずつ段階的に行い（2048→1024→512）、細い線のちらつきを抑えます。文字や枠は写真へ焼き込みません。
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const HERE = path.dirname(path.resolve(__filename));
const ROOT = path.resolve(HERE, '../../..');
const RAW = path.resolve(process.argv[2] || path.join(ROOT, 'Saved/Verification/BoarPhoto/raw'));
const TEX = path.join(HERE, '../Textures');
const PREVIEW = path.join(HERE, '../Preview');
const SIZE = 512;
const CHROME = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
const url = (p) => 'file:///' + path.resolve(p).replace(/\\/g, '/');
// 図鑑・展示・リザルトの表示順に合わせ、Stage順・個体番号順に並べます。
const IDS = ['Stage01_Boar_001', 'Stage01_Boar_002', 'Stage01_Boar_003',
  'Stage02_Boar_001', 'Stage02_Boar_002', 'Stage02_Boar_003', 'Stage02_Boar_004'];

function screenshot(html, w, h, out) {
  const tmp = path.join(path.dirname(out), `.${path.basename(out, '.png')}.html`);
  fs.writeFileSync(tmp, html);
  execFileSync(CHROME, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=1',
    '--allow-file-access-from-files', '--virtual-time-budget=3000', `--window-size=${w},${h}`,
    `--screenshot=${path.resolve(out)}`, url(tmp)], { stdio: 'ignore' });
  fs.unlinkSync(tmp);
}

fs.mkdirSync(TEX, { recursive: true });
fs.mkdirSync(PREVIEW, { recursive: true });
const missing = IDS.filter((id) => !fs.existsSync(path.join(RAW, `${id}.png`)));
if (missing.length) {
  console.error('raw image missing: ' + missing.join(', '));
  process.exit(1);
}

for (const id of IDS) {
  const out = path.join(TEX, `T_BoarPhoto_${id}.png`);
  const html = `<!doctype html><html><body style="margin:0;background:#000">
<canvas id="c" width="${SIZE}" height="${SIZE}" style="display:block"></canvas>
<script>
const img = new Image();
img.onload = () => {
  let src = img, w = img.width;
  while (w > ${SIZE}) {
    w = Math.max(${SIZE}, Math.round(w / 2));
    const t = document.createElement('canvas');
    t.width = t.height = w;
    const g = t.getContext('2d');
    g.imageSmoothingEnabled = true; g.imageSmoothingQuality = 'high';
    g.drawImage(src, 0, 0, w, w);
    src = t;
  }
  document.getElementById('c').getContext('2d').drawImage(src, 0, 0);
};
img.src = ${JSON.stringify(url(path.join(RAW, `${id}.png`)))};
</script></body></html>`;
  screenshot(html, SIZE, SIZE, out);
  console.log(out);
}

// 比較シート：上段に512px原寸を縮小した写真、下段にリザルト（174px）と展示詳細（136px）の実寸表示。
const cell = 300;
const cards = IDS.map((id) => {
  const src = url(path.join(TEX, `T_BoarPhoto_${id}.png`));
  return `<div class="c"><img class="big" src="${src}"><div class="l">${id}</div>
  <div class="s"><img src="${src}" style="width:174px;height:174px"><img src="${src}" style="width:136px;height:136px;margin-left:8px"></div></div>`;
}).join('');
const cols = 4;
const rows = Math.ceil(IDS.length / cols);
const w = cols * (cell + 24) + 24;
const h = rows * (cell + 230) + 70;
const sheet = `<!doctype html><html><head><style>
body{margin:0;background:#0e1420;font-family:'Segoe UI',sans-serif;color:#e8f4ff;width:${w}px;height:${h}px}
h1{font-size:22px;margin:16px 24px 8px} .g{display:flex;flex-wrap:wrap;padding:0 12px}
.c{width:${cell}px;margin:12px} .big{width:${cell}px;height:${cell}px;display:block}
.l{font-size:15px;margin:6px 0} .s{display:flex;align-items:flex-end}
</style></head><body><h1>Boar EncyclopediaPhoto (512x512) / 下段: 174px・136px 表示</h1><div class="g">${cards}</div></body></html>`;
const sheetOut = path.join(PREVIEW, 'BoarPhoto_Comparison.png');
screenshot(sheet, w, h, sheetOut);
console.log(sheetOut);
