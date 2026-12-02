// CRT UI（HUD代表画面）のTexture：各部品を透明PNGとしてheadless Chromeで描きます。
//   node SourceArt/CRTUI/build_textures.js
// 出力: SourceArt/CRTUI/Textures/*.png（SourceArt/CRTUI/Scripts/setup_crt_ui.py が /Game/UI/CRT/Textures へImport）
// 走査線・ノイズはMaterial（プロシージャル）で描くため、Textureには焼き込みません。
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

// ---- ガジェット枠（UMG上96x96を2倍の192x192で描く）。外側14pxは発光の余白。 ----
const S = 192, IN = 14, CUT = 40;
const oct = (i, c) => {
  const a = IN + i, b = S - IN - i, k = c - i * 0.41;
  return `${a + k},${a} ${b - k},${a} ${b},${a + k} ${b},${b - k} ${b - k},${b} ${a + k},${b} ${a},${b - k} ${a},${a + k}`;
};

function slot(selected) {
  const edge = selected ? '#ffc933' : '#3fd8f6';
  const glow = selected ? '#ffa200' : '#19c4ff';
  const edgeW = selected ? 6 : 3.5;
  const inner = selected ? 'rgba(255,214,110,0.30)' : 'rgba(110,228,255,0.20)';
  const tab = selected ? '#ffd65a' : '#3fd8f6';
  return page(S, S, `<svg width="${S}" height="${S}" xmlns="http://www.w3.org/2000/svg">
  <defs>
    <linearGradient id="fill" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="${selected ? 'rgba(20,40,64,0.94)' : 'rgba(10,30,54,0.92)'}"/>
      <stop offset="1" stop-color="${selected ? 'rgba(8,18,34,0.95)' : 'rgba(4,14,30,0.93)'}"/>
    </linearGradient>
    <radialGradient id="warm" cx="0.5" cy="0.5" r="0.62">
      <stop offset="0.62" stop-color="${glow}" stop-opacity="0"/>
      <stop offset="1" stop-color="${glow}" stop-opacity="${selected ? 0.32 : 0.10}"/>
    </radialGradient>
    <linearGradient id="bevel" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0" stop-color="#ffffff" stop-opacity="0.16"/>
      <stop offset="0.45" stop-color="#ffffff" stop-opacity="0"/>
    </linearGradient>
    <filter id="soft" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="${selected ? 7 : 4}"/></filter>
  </defs>
  <polygon points="${oct(0, CUT)}" fill="none" stroke="${glow}" stroke-width="${selected ? 12 : 6}" opacity="${selected ? 0.75 : 0.40}" filter="url(#soft)"/>
  <polygon points="${oct(0, CUT)}" fill="url(#fill)"/>
  <polygon points="${oct(0, CUT)}" fill="url(#warm)"/>
  <polygon points="${oct(4, CUT)}" fill="url(#bevel)"/>
  <polygon points="${oct(9, CUT)}" fill="none" stroke="${inner}" stroke-width="2"/>
  <polygon points="${oct(0, CUT)}" fill="none" stroke="${edge}" stroke-width="${edgeW}" stroke-linejoin="miter"/>
  <rect x="${S / 2 - 26}" y="${IN - 7}" width="52" height="7" rx="1.5" fill="${tab}" opacity="${selected ? 1 : 0.85}"/>
  <path d="M ${IN + 18} ${IN + CUT + 14} L ${IN + CUT + 14} ${IN + 18}" stroke="${edge}" stroke-width="3" opacity="0.65"/>
  <path d="M ${S - IN - 18} ${S - IN - CUT - 14} L ${S - IN - CUT - 14} ${S - IN - 18}" stroke="${edge}" stroke-width="3" opacity="0.65"/>
</svg>`);
}

// ---- 選択時の光の走査に使う形のMask（白、Alphaで形を持つ）。発光Materialの "Mask" に渡します。 ----
const slotGlowMask = page(S, S, `<svg width="${S}" height="${S}" xmlns="http://www.w3.org/2000/svg">
  <defs><filter id="b" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="5"/></filter></defs>
  <polygon points="${oct(0, CUT)}" fill="none" stroke="#fff" stroke-width="14" filter="url(#b)" opacity="0.8"/>
  <polygon points="${oct(0, CUT)}" fill="none" stroke="#fff" stroke-width="5"/>
  <polygon points="${oct(6, CUT)}" fill="#fff" opacity="0.22"/>
</svg>`);

// ---- 横長Panel（体力・捕獲数）の縁だけを光らせるMask。既存Panel Textureと同じ縦横比の外形に合わせ、Stretchで使います。 ----
const PW = 800, PH = 200;
const panelGlowMask = page(PW, PH, `<svg width="${PW}" height="${PH}" xmlns="http://www.w3.org/2000/svg">
  <defs><filter id="b" x="-10%" y="-40%" width="120%" height="180%"><feGaussianBlur stdDeviation="9"/></filter>
    <linearGradient id="v" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity="0.12"/><stop offset="0.5" stop-color="#fff" stop-opacity="0.0"/><stop offset="1" stop-color="#fff" stop-opacity="0.08"/></linearGradient></defs>
  <rect x="26" y="26" width="${PW - 52}" height="${PH - 52}" rx="10" fill="url(#v)"/>
  <rect x="26" y="26" width="${PW - 52}" height="${PH - 52}" rx="10" fill="none" stroke="#fff" stroke-width="22" filter="url(#b)" opacity="0.9"/>
  <rect x="26" y="26" width="${PW - 52}" height="${PH - 52}" rx="10" fill="none" stroke="#fff" stroke-width="5"/>
</svg>`);

const parts = {
  T_CRT_Slot: [S, S, slot(false)],
  T_CRT_SlotSelected: [S, S, slot(true)],
  T_CRT_SlotGlowMask: [S, S, slotGlowMask],
  T_CRT_PanelGlowMask: [PW, PH, panelGlowMask],
};

for (const [name, [w, h, html]] of Object.entries(parts)) {
  const file = path.join(TMP, `${name}.html`);
  fs.writeFileSync(file, html);
  const out = path.join(OUT, `${name}.png`);
  execFileSync(CHROME, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000',
    `--window-size=${w},${h}`, `--screenshot=${out}`, 'file:///' + file.split(path.sep).join('/')], { stdio: 'ignore' });
  console.log(out);
}
fs.rmSync(TMP, { recursive: true, force: true });
