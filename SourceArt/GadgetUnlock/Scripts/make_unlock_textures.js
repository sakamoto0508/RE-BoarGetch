// ガジェットギア解放演出のUI部品テクスチャを作ります（headless Chrome、背景透過）。
//   node SourceArt/GadgetUnlock/Scripts/make_unlock_textures.js
// 出力: SourceArt/GadgetUnlock/Textures/T_UI_Unlock_*.png
// どれも白で描き、色（シアン・黄色）はWidgetのTintで付けます（色を変えても作り直さなくてよいように）。
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const HERE = path.dirname(path.resolve(__filename));
const OUT_DIR = path.resolve(HERE, '../Textures');
const CHROME = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);

const glow = (id, sd) => `<filter id="${id}" x="-50%" y="-50%" width="200%" height="200%">
  <feGaussianBlur stdDeviation="${sd}" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>`;

const SHAPES = {
  // ウィンドウ枠（9スライス用、角は64px）：細い外枠と、角の太いL字。
  T_UI_Unlock_Frame: [256, 256, `
    <defs>${glow('g', 2)}</defs>
    <g filter="url(#g)" fill="none" stroke="#fff">
      <rect x="10" y="10" width="236" height="236" rx="10" stroke-width="2.5" stroke-opacity="0.75"/>
      <path d="M8 58 V8 H58 M198 8 H248 V58 M248 198 V248 H198 M58 248 H8 V198" stroke-width="6" stroke-linecap="square"/>
    </g>`],
  // 解放成功のリング（外へ広がる）。
  T_UI_Unlock_Ring: [256, 256, `
    <defs>${glow('g', 5)}</defs>
    <circle cx="128" cy="128" r="104" fill="none" stroke="#fff" stroke-width="7" filter="url(#g)"/>
    <circle cx="128" cy="128" r="88" fill="none" stroke="#fff" stroke-width="2" stroke-opacity="0.6" stroke-dasharray="10 8"/>`],
  // 円形の投影台（斜め上から見た楕円）。
  T_UI_Unlock_Projector: [512, 160, `
    <defs>${glow('g', 3)}
      <radialGradient id="d" cx="50%" cy="50%" r="50%"><stop offset="0" stop-color="#fff" stop-opacity="0.55"/>
      <stop offset="0.7" stop-color="#fff" stop-opacity="0.18"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></radialGradient></defs>
    <ellipse cx="256" cy="80" rx="240" ry="64" fill="url(#d)"/>
    <g fill="none" stroke="#fff" filter="url(#g)">
      <ellipse cx="256" cy="80" rx="226" ry="58" stroke-width="4"/>
      <ellipse cx="256" cy="80" rx="170" ry="42" stroke-width="2" stroke-opacity="0.7" stroke-dasharray="18 10"/>
      <ellipse cx="256" cy="80" rx="96" ry="22" stroke-width="3" stroke-opacity="0.85"/>
    </g>`],
  // 投影台から上へ伸びる光（下が明るく、上へ向かって薄く広がる）。
  T_UI_Unlock_Beam: [256, 512, `
    <defs><linearGradient id="v" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#fff" stop-opacity="0.9"/>
      <stop offset="0.55" stop-color="#fff" stop-opacity="0.25"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient>
      <filter id="s"><feGaussianBlur stdDeviation="6"/></filter></defs>
    <path d="M78 512 L178 512 L250 0 L6 0 Z" fill="url(#v)" filter="url(#s)"/>
    <g stroke="#fff" stroke-opacity="0.35" stroke-width="2"><line x1="100" y1="512" x2="60" y2="0"/><line x1="156" y1="512" x2="196" y2="0"/></g>`],
  // 控えめな光の粒（4方向の星）。
  T_UI_Unlock_Spark: [64, 64, `
    <defs>${glow('g', 2.5)}</defs>
    <path d="M32 4 L37 27 L60 32 L37 37 L32 60 L27 37 L4 32 L27 27 Z" fill="#fff" filter="url(#g)"/>`],
};

fs.mkdirSync(OUT_DIR, { recursive: true });
for (const [name, [w, h, body]] of Object.entries(SHAPES)) {
  const out = path.join(OUT_DIR, name + '.png');
  const tmp = path.join(OUT_DIR, '.' + name + '.html');
  fs.writeFileSync(tmp, `<!doctype html><html><body style="margin:0;background:transparent">
<svg width="${w}" height="${h}" viewBox="0 0 ${w} ${h}" xmlns="http://www.w3.org/2000/svg">${body}</svg></body></html>`);
  execFileSync(CHROME, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=1',
    '--default-background-color=00000000', `--window-size=${w},${h}`, `--screenshot=${out}`,
    'file:///' + tmp.replace(/\\/g, '/')], { stdio: 'ignore' });
  fs.unlinkSync(tmp);
  console.log(out);
}
