// CRT UI（World Space UI）のTexture：透明PNGをheadless Chromeで描きます。
//   node SourceArt/CRTUI/build_world_textures.js
// 出力: SourceArt/CRTUI/Textures/T_WorldUI_*.png（SourceArt/CRTUI/Scripts/setup_world_ui.py が /Game/REBoarGetch/UI/World/Textures へImport）
// 色はWidgetのTintで付けるため白で描きます。走査線・ノイズは焼き込みません（ゲーム中はRetroRenderのCRT Overlayが画面全体に掛かるため）。
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const HERE = __dirname;
const OUT = path.join(HERE, 'Textures');
const TMP = path.join(HERE, '.build');
fs.mkdirSync(OUT, { recursive: true });
fs.mkdirSync(TMP, { recursive: true });
const CHROME = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);

const page = (w, h, body) => `<!doctype html><html><head><meta charset="utf-8">
<style>html,body{margin:0;padding:0;width:${w}px;height:${h}px;overflow:hidden;background:transparent}</style>
</head><body>${body}</body></html>`;

// ---- 檻HPゲージの低HP警告：パネル（T_StageHUD_StatusPanel、692x175）の外形に沿った縁取り ----
// 細い線は遠景・PS1の画素化で消えるため、線を太くし、内側へ広がる光で「枠全体が赤く光る」見た目にします。
function gaugeAlertRim() {
  const W = 692, H = 175;
  const pts = '44,25 650,25 672,47 672,130 650,152 44,152 20,130 20,47';
  return page(W, H, `<svg width="${W}" height="${H}" xmlns="http://www.w3.org/2000/svg">
  <defs>
    <filter id="glow" x="-10%" y="-30%" width="120%" height="160%"><feGaussianBlur stdDeviation="7"/></filter>
    <clipPath id="inside"><polygon points="${pts}"/></clipPath>
  </defs>
  <polygon points="${pts}" fill="none" stroke="#fff" stroke-opacity="0.55" stroke-width="22" filter="url(#glow)"/>
  <g clip-path="url(#inside)"><polygon points="${pts}" fill="none" stroke="#fff" stroke-opacity="0.35" stroke-width="34" filter="url(#glow)"/></g>
  <polygon points="${pts}" fill="none" stroke="#fff" stroke-width="8" stroke-linejoin="miter"/>
</svg>`);
}

const jobs = [['T_WorldUI_GaugeAlertRim', 692, 175, gaugeAlertRim()]];
for (const [name, w, h, html] of jobs) {
  const tmp = path.join(TMP, name + '.html');
  fs.writeFileSync(tmp, html);
  const out = path.join(OUT, name + '.png');
  execFileSync(CHROME, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000',
    `--window-size=${w},${h}`, `--screenshot=${out}`, 'file:///' + tmp.replace(/\\/g, '/')], { stdio: 'ignore' });
  console.log(out);
}
fs.rmSync(TMP, { recursive: true, force: true });
