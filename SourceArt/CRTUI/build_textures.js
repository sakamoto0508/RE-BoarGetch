// CRT UI（HUD代表画面）のTexture：各部品を透明PNGとしてheadless Chromeで描きます。
//   node SourceArt/CRTUI/build_textures.js [Texture名 ...]   （名前を渡すと、そのTextureだけを描き直します）
// 出力: SourceArt/CRTUI/Textures/*.png（SourceArt/CRTUI/Scripts/setup_crt_ui.py が /Game/REBoarGetch/UI/CRT/Textures へImport）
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

// ---- 携帯型研究端末のパネル（Pause・確認ダイアログ）。UMGではBox（9スライス、Margin 0.2）で任意の大きさへ伸ばします。 ----
// 厚みのある樹脂の外枠＋一段沈んだ画面。角の領域にだけ小さなLEDを置き、伸ばしても形が崩れないようにします。
const TP = 640;
const terminalPanel = page(TP, TP, `<svg width="${TP}" height="${TP}" xmlns="http://www.w3.org/2000/svg">
  <defs>
    <linearGradient id="shell" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#22355a"/><stop offset="0.5" stop-color="#16243f"/><stop offset="1" stop-color="#0d182c"/>
    </linearGradient>
    <linearGradient id="screen" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="rgba(8,24,44,0.95)"/><stop offset="1" stop-color="rgba(4,12,26,0.96)"/>
    </linearGradient>
    <filter id="soft" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="6"/></filter>
    <filter id="led" x="-100%" y="-100%" width="300%" height="300%"><feGaussianBlur stdDeviation="3" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>
  </defs>
  <rect x="10" y="10" width="${TP - 20}" height="${TP - 20}" rx="52" fill="#000" opacity="0.35" filter="url(#soft)"/>
  <rect x="8" y="8" width="${TP - 16}" height="${TP - 16}" rx="50" fill="url(#shell)"/>
  <rect x="10" y="10" width="${TP - 20}" height="${TP - 20}" rx="48" fill="none" stroke="#ffffff" stroke-opacity="0.14" stroke-width="3"/>
  <rect x="34" y="34" width="${TP - 68}" height="${TP - 68}" rx="30" fill="#050c18" opacity="0.9"/>
  <rect x="38" y="38" width="${TP - 76}" height="${TP - 76}" rx="27" fill="url(#screen)"/>
  <rect x="38" y="38" width="${TP - 76}" height="${TP - 76}" rx="27" fill="none" stroke="#3fd8f6" stroke-opacity="0.32" stroke-width="10" filter="url(#soft)"/>
  <rect x="38" y="38" width="${TP - 76}" height="${TP - 76}" rx="27" fill="none" stroke="#5fe2ff" stroke-opacity="0.75" stroke-width="2.5"/>
  <circle cx="${TP - 96}" cy="22" r="6" fill="#ffc933" filter="url(#led)"/>
  <circle cx="${TP - 72}" cy="22" r="6" fill="#3fd8f6" filter="url(#led)"/>
  <rect x="64" y="17" width="60" height="9" rx="4.5" fill="#0a1424" opacity="0.9"/>
</svg>`);

// ---- メニュー項目の枠（UMG上420x88、外側24pxは発光の余白で468x136）。2倍で描きます。 ----
const MW = 936, MH = 272, MP = 48, MC = 20;
const mpoly = (i) => {
  const x0 = MP + i, y0 = MP + i, x1 = MW - MP - i, y1 = MH - MP - i, c = MC - i * 0.41;
  return `${x0 + c},${y0} ${x1 - c},${y0} ${x1},${y0 + c} ${x1},${y1 - c} ${x1 - c},${y1} ${x0 + c},${y1} ${x0},${y1 - c} ${x0},${y0 + c}`;
};
function menuButton(selected) {
  return page(MW, MH, `<svg width="${MW}" height="${MH}" xmlns="http://www.w3.org/2000/svg">
  <defs>
    <linearGradient id="fill" x1="0" y1="0" x2="0" y2="1">
      ${selected
        ? '<stop offset="0" stop-color="rgba(22,50,84,0.95)"/><stop offset="1" stop-color="rgba(8,22,42,0.95)"/>'
        : '<stop offset="0" stop-color="rgba(16,40,68,0.90)"/><stop offset="1" stop-color="rgba(6,18,36,0.92)"/>'}
    </linearGradient>
    <filter id="soft" x="-10%" y="-40%" width="120%" height="180%"><feGaussianBlur stdDeviation="${selected ? 10 : 5}"/></filter>
    <radialGradient id="warm" cx="0.06" cy="0.5" r="0.34" gradientTransform="scale(1,3.4) translate(0,-0.353)"><stop offset="0" stop-color="#ffb21e" stop-opacity="0.26"/><stop offset="1" stop-color="#ffb21e" stop-opacity="0"/></radialGradient>
  </defs>
  <polygon points="${mpoly(0)}" fill="none" stroke="${selected ? '#ffa200' : '#19c4ff'}" stroke-width="${selected ? 14 : 6}" opacity="${selected ? 0.75 : 0.25}" filter="url(#soft)"/>
  <polygon points="${mpoly(0)}" fill="url(#fill)"/>
  ${selected ? '<polygon points="' + mpoly(0) + '" fill="url(#warm)"/>' : ''}
  <rect x="${MP + 26}" y="${MP + 6}" width="${MW - MP * 2 - 52}" height="2" fill="#ffffff" opacity="${selected ? 0.22 : 0.12}"/>
  <polygon points="${mpoly(0)}" fill="none" stroke="${selected ? '#ffc933' : '#3fd8f6'}" stroke-width="${selected ? 7 : 3}" opacity="${selected ? 1 : 0.7}" stroke-linejoin="miter"/>
  ${selected
    ? `<polygon points="${MP + 36},${MH / 2 - 22} ${MP + 64},${MH / 2} ${MP + 36},${MH / 2 + 22}" fill="#ffd65a"/>
       <rect x="${MW - MP - 52}" y="${MH / 2 - 26}" width="8" height="52" rx="3" fill="#ffd65a" opacity="0.9"/>`
    : `<rect x="${MP + 30}" y="${MH / 2 - 14}" width="8" height="28" rx="3" fill="#3fd8f6" opacity="0.55"/>`}
</svg>`);
}
const menuGlowMask = page(MW, MH, `<svg width="${MW}" height="${MH}" xmlns="http://www.w3.org/2000/svg">
  <defs><filter id="b" x="-10%" y="-40%" width="120%" height="180%"><feGaussianBlur stdDeviation="8"/></filter></defs>
  <polygon points="${mpoly(0)}" fill="none" stroke="#fff" stroke-width="18" filter="url(#b)" opacity="0.85"/>
  <polygon points="${mpoly(0)}" fill="none" stroke="#fff" stroke-width="6"/>
  <polygon points="${mpoly(8)}" fill="#fff" opacity="0.16"/>
</svg>`);

// ---- Resultの行（捕獲数など）を横切るデータ受信の光。横長の柔らかい帯（UMG上760x144）。 ----
const RW = 1520, RH = 288;
const rowGlowMask = page(RW, RH, `<svg width="${RW}" height="${RH}" xmlns="http://www.w3.org/2000/svg">
  <defs>
    <linearGradient id="h" x1="0" x2="1"><stop offset="0" stop-color="#fff" stop-opacity="0"/><stop offset="0.12" stop-color="#fff" stop-opacity="1"/><stop offset="0.88" stop-color="#fff" stop-opacity="1"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient>
    <filter id="b" x="-5%" y="-40%" width="110%" height="180%"><feGaussianBlur stdDeviation="14"/></filter>
  </defs>
  <rect x="40" y="70" width="${RW - 80}" height="${RH - 140}" rx="30" fill="url(#h)" opacity="0.45" filter="url(#b)"/>
  <rect x="40" y="${RH - 76}" width="${RW - 80}" height="4" fill="url(#h)" opacity="0.9"/>
</svg>`);

// ---- 施設系の一覧行（Gadget Lab・図鑑・Archive）。UMGではBox（9スライス、Margin 0.4）で任意の長さへ伸ばします。 ----
// 192x192（UMG上96x96）、外側24px（UMG上12px）は発光の余白。角の切り欠きを左上・右下だけにして、メニューボタンと兄弟の形にします。
const LF = 192, LP = 24, LC = 22;
const lpoly = (i) => {
  const a = LP + i, b = LF - LP - i, c = LC - i * 0.41;
  return `${a + c},${a} ${b},${a} ${b},${b - c} ${b - c},${b} ${a},${b} ${a},${a + c}`;
};
function listFrame(selected) {
  return page(LF, LF, `<svg width="${LF}" height="${LF}" xmlns="http://www.w3.org/2000/svg">
  <defs>
    <linearGradient id="f" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="${selected ? 'rgba(26,56,92,0.95)' : 'rgba(12,32,58,0.88)'}"/>
      <stop offset="1" stop-color="${selected ? 'rgba(10,26,48,0.95)' : 'rgba(5,16,34,0.90)'}"/>
    </linearGradient>
    <filter id="soft" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="${selected ? 7 : 3}"/></filter>
  </defs>
  <polygon points="${lpoly(0)}" fill="none" stroke="${selected ? '#ffa200' : '#19c4ff'}" stroke-width="${selected ? 10 : 4}" opacity="${selected ? 0.7 : 0.25}" filter="url(#soft)"/>
  <polygon points="${lpoly(0)}" fill="url(#f)"/>
  <rect x="${LP + 26}" y="${LP + 5}" width="${LF - LP * 2 - 52}" height="2" fill="#fff" opacity="${selected ? 0.2 : 0.1}"/>
  <polygon points="${lpoly(0)}" fill="none" stroke="${selected ? '#ffc933' : '#3fd8f6'}" stroke-width="${selected ? 5 : 2.5}" opacity="${selected ? 1 : 0.65}"/>
  <rect x="${LP + 8}" y="${LF / 2 - 18}" width="${selected ? 7 : 5}" height="36" rx="2" fill="${selected ? '#ffd65a' : '#3fd8f6'}" opacity="${selected ? 1 : 0.5}"/>
</svg>`);
}
const listGlowMask = page(LF, LF, `<svg width="${LF}" height="${LF}" xmlns="http://www.w3.org/2000/svg">
  <defs><filter id="b" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="6"/></filter></defs>
  <polygon points="${lpoly(0)}" fill="none" stroke="#fff" stroke-width="14" filter="url(#b)" opacity="0.85"/>
  <polygon points="${lpoly(0)}" fill="none" stroke="#fff" stroke-width="5"/>
  <polygon points="${lpoly(6)}" fill="#fff" opacity="0.16"/>
</svg>`);

// ---- 一段沈んだデータ表示面（詳細・写真・説明）。Box（Margin 0.3）。四隅のブラケットで「計測中の画面」らしさを出します。 ----
const DP = 192;
const dataPanel = page(DP, DP, `<svg width="${DP}" height="${DP}" xmlns="http://www.w3.org/2000/svg">
  <defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="rgba(3,10,22,0.86)"/><stop offset="1" stop-color="rgba(6,18,36,0.80)"/></linearGradient></defs>
  <rect x="4" y="4" width="${DP - 8}" height="${DP - 8}" rx="10" fill="url(#g)"/>
  <rect x="4" y="4" width="${DP - 8}" height="${DP - 8}" rx="10" fill="none" stroke="#000" stroke-opacity="0.55" stroke-width="3"/>
  <rect x="6" y="6" width="${DP - 12}" height="${DP - 12}" rx="9" fill="none" stroke="#3fd8f6" stroke-opacity="0.28" stroke-width="1.5"/>
  ${[[14, 14, 1, 1], [DP - 14, 14, -1, 1], [14, DP - 14, 1, -1], [DP - 14, DP - 14, -1, -1]].map(([x, y, sx, sy]) =>
    `<path d="M ${x} ${y + sy * 22} L ${x} ${y} L ${x + sx * 22} ${y}" fill="none" stroke="#5fe2ff" stroke-width="3" opacity="0.85"/>`).join('')}
</svg>`);

// ---- 展示カードの枠（白い線で描き、UMGの色で通常＝シアン／選択＝アンバーに染めます）。Box（Margin 0.3）。 ----
const cardFrame = page(DP, DP, `<svg width="${DP}" height="${DP}" xmlns="http://www.w3.org/2000/svg">
  <polygon points="${[[6 + 18, 6], [DP - 6, 6], [DP - 6, DP - 6 - 18], [DP - 6 - 18, DP - 6], [6, DP - 6], [6, 6 + 18]].map(p => p.join(',')).join(' ')}" fill="rgba(4,14,30,0.55)"/>
  <polygon points="${[[6 + 18, 6], [DP - 6, 6], [DP - 6, DP - 6 - 18], [DP - 6 - 18, DP - 6], [6, DP - 6], [6, 6 + 18]].map(p => p.join(',')).join(' ')}" fill="none" stroke="#fff" stroke-width="4"/>
  <rect x="30" y="12" width="${DP - 60}" height="2" fill="#fff" opacity="0.35"/>
</svg>`);

// ---- 未解放・未登録を示すLockアイコン（白、UMGで色付け）。色だけに頼らず形で状態を区別します。 ----
const lockIcon = page(64, 64, `<svg width="64" height="64" viewBox="0 0 64 64" xmlns="http://www.w3.org/2000/svg">
  <path d="M 20 28 L 20 20 A 12 12 0 0 1 44 20 L 44 28" fill="none" stroke="#fff" stroke-width="6" stroke-linecap="round"/>
  <rect x="13" y="27" width="38" height="29" rx="6" fill="#fff"/>
  <rect x="29" y="36" width="6" height="11" rx="3" fill="#000" opacity="0.55"/>
</svg>`);

// ---- 設定画面の音量スライダー。白で描き、UMGの色で染めます（量＝シアン、空き＝暗いシアン、つまみ＝非選択シアン／選択アンバー）。 ----
// 目盛り1つ分（UMG上12x22）。Progress Barの背景・中身に横方向の繰り返しで使い、量を区切りのある計器として見せます。
const sliderSegment = page(24, 44, `<svg width="24" height="44" xmlns="http://www.w3.org/2000/svg">
  <rect x="2" y="2" width="16" height="40" rx="2" fill="#fff"/>
  <rect x="2" y="2" width="16" height="6" rx="2" fill="#fff" opacity="0.6"/>
</svg>`);
// つまみ（UMG上18x40）。縦長の指針と上下の切り欠きで、色以外（形）でも位置が読めるようにします。
const sliderThumb = page(36, 80, `<svg width="36" height="80" xmlns="http://www.w3.org/2000/svg">
  <defs><filter id="b" x="-50%" y="-20%" width="200%" height="140%"><feGaussianBlur stdDeviation="3"/></filter></defs>
  <rect x="9" y="6" width="18" height="68" rx="3" fill="#fff" opacity="0.55" filter="url(#b)"/>
  <polygon points="6,6 30,6 30,66 18,76 6,66" fill="#000" opacity="0.6"/>
  <polygon points="9,9 27,9 27,64 18,72 9,64" fill="#fff"/>
  <rect x="16" y="16" width="4" height="40" fill="#000" opacity="0.35"/>
</svg>`);

// ---- タイトルのオプション：右上の三本線ボタン（UMG上72x72、外側6pxは発光の余白）。暗い背景でも明るい背景でも読めるよう、不透明に近い紺で塗ります。 ----
const OB = 144;
function optionsButton(selected) {
  const edge = selected ? '#ffc933' : '#3fd8f6', glow = selected ? '#ffa200' : '#19c4ff', line = selected ? '#ffd65a' : '#dff8ff';
  return page(OB, OB, `<svg width="${OB}" height="${OB}" xmlns="http://www.w3.org/2000/svg">
  <defs>
    <linearGradient id="f" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="rgba(18,44,78,0.96)"/><stop offset="1" stop-color="rgba(6,18,38,0.97)"/></linearGradient>
    <filter id="soft" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="${selected ? 5 : 3.5}"/></filter>
  </defs>
  <rect x="13" y="13" width="118" height="118" rx="26" fill="none" stroke="${glow}" stroke-width="${selected ? 10 : 7}" opacity="${selected ? 0.75 : 0.45}" filter="url(#soft)"/>
  <rect x="13" y="13" width="118" height="118" rx="26" fill="url(#f)" stroke="${edge}" stroke-width="${selected ? 6 : 4.5}"/>
  ${[46, 72, 98].map(y => `<rect x="40" y="${y - 5}" width="64" height="10" rx="5" fill="${line}"/>`).join('')}
</svg>`);
}

// ---- オプションと確認ダイアログのアイコン（白で描き、UMGで色付け）。 ----
const icon = (body) => page(96, 96, `<svg width="96" height="96" viewBox="0 0 48 48" xmlns="http://www.w3.org/2000/svg">${body}</svg>`);
const musicIcon = icon(`<path d="M 18 35 L 18 11 L 38 7 L 38 31" fill="none" stroke="#fff" stroke-width="4" stroke-linejoin="round"/>
  <path d="M 18 18 L 38 14" stroke="#fff" stroke-width="4"/>
  <ellipse cx="13" cy="36" rx="7" ry="5.5" fill="#fff"/><ellipse cx="33" cy="32" rx="7" ry="5.5" fill="#fff"/>`);
const speakerIcon = icon(`<path d="M 6 18 L 14 18 L 25 8 L 25 40 L 14 30 L 6 30 Z" fill="#fff" stroke="#fff" stroke-width="2" stroke-linejoin="round"/>
  <path d="M 31 17 A 10 10 0 0 1 31 31" fill="none" stroke="#fff" stroke-width="4" stroke-linecap="round"/>
  <path d="M 36.5 10.5 A 18 18 0 0 1 36.5 37.5" fill="none" stroke="#fff" stroke-width="4" stroke-linecap="round"/>`);
const trashIcon = icon(`<path d="M 8 13 L 40 13" stroke="#fff" stroke-width="4.5" stroke-linecap="round"/>
  <path d="M 18 12 L 18 7 L 30 7 L 30 12" fill="none" stroke="#fff" stroke-width="4" stroke-linejoin="round"/>
  <path d="M 12 18 L 36 18 L 34 42 L 14 42 Z" fill="#fff" stroke="#fff" stroke-width="2" stroke-linejoin="round"/>
  <path d="M 20 24 L 20.5 36 M 28 24 L 27.5 36" stroke="#000" stroke-opacity="0.6" stroke-width="3" stroke-linecap="round"/>`);
const warningIcon = icon(`<path d="M 24 6 L 44 41 L 4 41 Z" fill="#fff" stroke="#fff" stroke-width="4" stroke-linejoin="round"/>
  <path d="M 24 17 L 24 28" stroke="#000" stroke-opacity="0.75" stroke-width="5" stroke-linecap="round"/><circle cx="24" cy="35.5" r="2.9" fill="#000" fill-opacity="0.75"/>`);
const checkIcon = icon(`<circle cx="24" cy="24" r="18" fill="none" stroke="#fff" stroke-width="4.5"/>
  <path d="M 15 25 L 22 32 L 34 17" fill="none" stroke="#fff" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"/>`);

// ---- 目的地マーカー：黄色のピン（先端が目的地を指す）と、画面外の方向を示す右向きの矢印。 ----
const PNW = 176, PNH = 208;
const markerPin = (() => {
  const cx = 88, cy = 84, R = 62;
  const shape = `M ${cx} ${PNH - 14} L ${cx - 47} ${cy + 41} A ${R} ${R} 0 1 1 ${cx + 47} ${cy + 41} Z`;
  // 工具（歯車とレンチ）でガジェットの施設を示す。文字に頼らず他の目印と見分けられる形にする。
  const teeth = Array.from({ length: 8 }, (_, i) => `<rect x="${cx - 7}" y="${cy - 36}" width="14" height="14" rx="2" transform="rotate(${i * 45} ${cx} ${cy})"/>`).join('');
  return page(PNW, PNH, `<svg width="${PNW}" height="${PNH}" xmlns="http://www.w3.org/2000/svg">
  <defs>
    <linearGradient id="f" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffe27a"/><stop offset="1" stop-color="#ffb01e"/></linearGradient>
    <filter id="g" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="7"/></filter>
  </defs>
  <path d="${shape}" fill="none" stroke="#ffa200" stroke-width="12" opacity="0.7" filter="url(#g)"/>
  <path d="${shape}" fill="url(#f)" stroke="#071627" stroke-width="7" stroke-linejoin="round"/>
  <circle cx="${cx}" cy="${cy}" r="47" fill="#071a30" stroke="#3fd8f6" stroke-width="3"/>
  <g fill="#ffd65a">${teeth}<circle cx="${cx}" cy="${cy}" r="26"/></g>
  <circle cx="${cx}" cy="${cy}" r="11" fill="#071a30"/>
</svg>`);
})();
const markerArrow = page(96, 96, `<svg width="96" height="96" xmlns="http://www.w3.org/2000/svg">
  <defs><filter id="g" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="5"/></filter></defs>
  <path d="M 24 14 L 80 48 L 24 82 L 38 48 Z" fill="#ffa200" opacity="0.7" filter="url(#g)"/>
  <path d="M 24 14 L 80 48 L 24 82 L 38 48 Z" fill="#ffd040" stroke="#071627" stroke-width="6" stroke-linejoin="round"/>
</svg>`);

const parts = {
  T_CRT_MarkerPin: [PNW, PNH, markerPin],
  T_CRT_MarkerArrow: [96, 96, markerArrow],
  T_CRT_IconCheck: [96, 96, checkIcon],
  T_CRT_OptionsButton: [OB, OB, optionsButton(false)],
  T_CRT_OptionsButtonSelected: [OB, OB, optionsButton(true)],
  T_CRT_IconMusic: [96, 96, musicIcon],
  T_CRT_IconSpeaker: [96, 96, speakerIcon],
  T_CRT_IconTrash: [96, 96, trashIcon],
  T_CRT_IconWarning: [96, 96, warningIcon],
  T_CRT_SliderSegment: [24, 44, sliderSegment],
  T_CRT_SliderThumb: [36, 80, sliderThumb],
  T_CRT_ListFrame: [LF, LF, listFrame(false)],
  T_CRT_ListFrameSelected: [LF, LF, listFrame(true)],
  T_CRT_ListGlowMask: [LF, LF, listGlowMask],
  T_CRT_DataPanel: [DP, DP, dataPanel],
  T_CRT_CardFrame: [DP, DP, cardFrame],
  T_CRT_IconLock: [64, 64, lockIcon],
  T_CRT_Slot: [S, S, slot(false)],
  T_CRT_SlotSelected: [S, S, slot(true)],
  T_CRT_SlotGlowMask: [S, S, slotGlowMask],
  T_CRT_PanelGlowMask: [PW, PH, panelGlowMask],
  T_CRT_TerminalPanel: [TP, TP, terminalPanel],
  T_CRT_MenuButton: [MW, MH, menuButton(false)],
  T_CRT_MenuButtonSelected: [MW, MH, menuButton(true)],
  T_CRT_MenuButtonGlowMask: [MW, MH, menuGlowMask],
  T_CRT_RowGlowMask: [RW, RH, rowGlowMask],
};

const requested = process.argv.slice(2);
const unknown = requested.filter(name => !parts[name]);
if (unknown.length) throw new Error('未定義のTexture: ' + unknown.join(', '));
for (const [name, [w, h, html]] of Object.entries(parts)) {
  if (requested.length && !requested.includes(name)) continue;
  const file = path.join(TMP, `${name}.html`);
  fs.writeFileSync(file, html);
  const out = path.join(OUT, `${name}.png`);
  execFileSync(CHROME, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000',
    `--window-size=${w},${h}`, `--screenshot=${out}`, 'file:///' + file.split(path.sep).join('/')], { stdio: 'ignore' });
  console.log(out);
}
fs.rmSync(TMP, { recursive: true, force: true });
