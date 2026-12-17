// Git管理外（Content/REBoarGetch/Audio）の音声が、この環境にそろっているかを確かめます。Unreal Editorは不要です。
//   node SourceArt/Audio/Scripts/check_external_audio.js
// 確かめること
//   1. SourceArt/Audio/ExternalAudio.json に挙げた音声の .uasset が Content/REBoarGetch/Audio にあるか（status が asset / redirector のもの）。
//   2. Config/*.ini と、Gitで管理しているアセット（.uasset / .umap）が参照する /Game/REBoarGetch/Audio/... が、すべて一覧に載っているか。
//      載っていない参照は、新しい環境で再現できない音声です。一覧へ追加してください。
// 問題が1つでもあれば終了コード1で終わります。
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const ROOT = path.resolve(__dirname, '../../..');
const MANIFEST = path.join(ROOT, 'SourceArt/Audio/ExternalAudio.json');
const manifest = JSON.parse(fs.readFileSync(MANIFEST, 'utf8')).assets;
const listed = new Map(manifest.map(e => [e.asset, e]));
const problems = [];

// 1. 一覧の音声がこの環境にあるか
const toFile = asset => path.join(ROOT, 'Content', asset.slice('/Game/'.length) + '.uasset');
for (const e of manifest) {
  if (e.status === 'missing') {
    problems.push(`参照先が存在しない（どの環境にもありません）: ${e.asset}  ← ${e.usedBy.join(' / ')}`);
    continue;
  }
  if (!fs.existsSync(toFile(e.asset)))
    problems.push(`この環境にありません: ${e.asset}${e.originalFile ? `（元ファイル ${e.originalFile}）` : ''}${e.redirectsTo ? `（${e.redirectsTo} へのリダイレクタ）` : ''}`);
}

// 2. 一覧に無い参照が増えていないか。アセット名は日本語を含むので、UTF-8（ASCII）とUTF-16の両方で探します。
const found = new Map();
const note = (ref, from) => {
  const name = ref.replace(/[.\s].*$/, '');
  if (!found.has(name)) found.set(name, new Set());
  found.get(name).add(from);
};
const pathRe = /\/Game\/REBoarGetch\/Audio\/[^\s"'.,)\x00]+/g;

for (const f of fs.readdirSync(path.join(ROOT, 'Config')).filter(f => f.endsWith('.ini')))
  for (const m of fs.readFileSync(path.join(ROOT, 'Config', f), 'utf8').matchAll(pathRe))
    note(m[0], `Config/${f}`);

const tracked = execFileSync('git', ['-C', ROOT, 'ls-files', '--cached', '--others', '--exclude-standard', '-z', '--', 'Content/*.uasset', 'Content/*.umap'])
  .toString('utf8').split('\0').filter(Boolean);
for (const rel of tracked) {
  const file = path.join(ROOT, rel);
  if (!fs.existsSync(file))
    continue;
  const buf = fs.readFileSync(file);
  for (const m of buf.toString('utf8').matchAll(pathRe))
    note(m[0], rel);
  for (const offset of [0, 1]) {
    const text = buf.subarray(offset, buf.length - ((buf.length - offset) % 2)).toString('utf16le');
    for (const m of text.matchAll(pathRe))
      note(m[0], rel);
  }
}

// アセットの名前表では、末尾の「_数字」が名前から分けて保存されます（j_19 → j と 19）。一覧に「名前_数字」があれば同じものとみなします。
const isListed = name => listed.has(name) || manifest.some(e => e.asset.startsWith(name + '_') && /^\d+$/.test(e.asset.slice(name.length + 1)));
const localAudio = new Set(execFileSync('git', ['-C', ROOT, 'ls-files', '--others', '--ignored', '--exclude-standard', '-z', '--', 'Content/REBoarGetch/Audio']).toString('utf8').split('\0').filter(Boolean).map(p => '/Game/' + p.slice('Content/'.length, -'.uasset'.length)));
for (const [name, from] of found)
  if (!isListed(name) && (localAudio.has(name) || !fs.existsSync(toFile(name))))
    problems.push(`一覧に無い参照: ${name}  ← ${[...from].join(' / ')}`);

const present = manifest.filter(e => e.status !== 'missing' && fs.existsSync(toFile(e.asset))).length;
console.log(`外部音声：一覧 ${manifest.length} 件（この環境にある ${present} 件）、参照 ${found.size} 件を確認しました。`);
if (problems.length) {
  console.log(`問題 ${problems.length} 件：`);
  for (const p of problems)
    console.log('  - ' + p);
  process.exit(1);
}
console.log('問題はありません。');
