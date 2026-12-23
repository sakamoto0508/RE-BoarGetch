// 紹介画像が未設定のガジェットに出す共通のPlaceholder（512x512、背景透過）を作ります（headless Chrome）。
//   node SourceArt/GadgetPortrait/Scripts/make_placeholder.js
// 出力: SourceArt/GadgetPortrait/Textures/T_GadgetPortrait_Placeholder.png
// 形は「歯車と？」の簡単な図形で、特定のガジェットに見えないようにします。シルエット・ホログラム・カラーは画像の形から作られます。
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const HERE = path.dirname(path.resolve(__filename));
const OUT = path.resolve(HERE, '../Textures/T_GadgetPortrait_Placeholder.png');
const CHROME = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
const S = 512;

const teeth = [];
for (let i = 0; i < 10; ++i)
  teeth.push(`<rect x="238" y="62" width="36" height="58" rx="6" transform="rotate(${i * 36} 256 256)"/>`);
const html = `<!doctype html><html><body style="margin:0;background:transparent">
<svg width="${S}" height="${S}" viewBox="0 0 ${S} ${S}" xmlns="http://www.w3.org/2000/svg">
  <g fill="#8fa3b5">${teeth.join('')}<circle cx="256" cy="256" r="160"/></g>
  <circle cx="256" cy="256" r="122" fill="#dfe8ef"/>
  <text x="256" y="322" text-anchor="middle" font-family="Arial Black, Arial, sans-serif" font-weight="900" font-size="190" fill="#4a6278">?</text>
</svg></body></html>`;

fs.mkdirSync(path.dirname(OUT), { recursive: true });
const tmp = path.join(path.dirname(OUT), '.placeholder.html');
fs.writeFileSync(tmp, html);
execFileSync(CHROME, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=1',
  '--default-background-color=00000000', `--window-size=${S},${S}`, `--screenshot=${OUT}`,
  'file:///' + tmp.replace(/\\/g, '/')], { stdio: 'ignore' });
fs.unlinkSync(tmp);
console.log(OUT);
