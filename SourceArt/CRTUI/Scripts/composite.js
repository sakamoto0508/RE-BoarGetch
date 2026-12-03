// CRT UI: render_hud.pyで描いた透明PNGをゲーム画面の背景へ重ね、比較用の1920x1080 PNGを作ります（headless Chrome）。
//   node SourceArt/CRTUI/Scripts/composite.js <background.png> <out_dir> <hud1.png> [hud2.png ...]
// 出力: <out_dir>/<hud名>_composite.png。crop指定（環境変数 CRT_CROP="x,y,w,h,scale"）で一部を拡大した画像も作れます。
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const [bg, outDir, ...huds] = process.argv.slice(2);
const CHROME = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
const crop = (process.env.CRT_CROP || '').split(',').map(Number);
fs.mkdirSync(outDir, { recursive: true });
const url = (p) => 'file:///' + path.resolve(p).replace(/\\/g, '/');

for (const hud of huds) {
  const name = path.basename(hud, '.png');
  let w = 1920, h = 1080, style = '';
  if (crop.length === 5) {
    const [x, y, cw, ch, s] = crop;
    w = Math.round(cw * s); h = Math.round(ch * s);
    style = `transform-origin:0 0;transform:scale(${s}) translate(${-x}px,${-y}px);image-rendering:pixelated`;
  }
  const html = `<!doctype html><html><head><style>html,body{margin:0;width:${w}px;height:${h}px;overflow:hidden;background:#000}
  .s{position:absolute;left:0;top:0;width:1920px;height:1080px;${style}} img{position:absolute;left:0;top:0;width:1920px;height:1080px}</style></head>
  <body><div class="s"><img src="${url(bg)}"><img src="${url(hud)}"></div></body></html>`;
  const tmp = path.join(outDir, `.${name}.html`);
  fs.writeFileSync(tmp, html);
  const out = path.join(outDir, `${name}${crop.length === 5 ? '_crop' : '_composite'}.png`);
  execFileSync(CHROME, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--allow-file-access-from-files',
    `--window-size=${w},${h}`, `--screenshot=${path.resolve(out)}`, url(tmp)], { stdio: 'ignore' });
  fs.unlinkSync(tmp);
  console.log(out);
}
