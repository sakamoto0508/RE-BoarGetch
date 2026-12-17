// CRT UI Phase C-3：施設系画面（Lobby・Gadget Lab・Archive）の比較撮影用のjobを作ります。
//   node SourceArt/CRTUI/Scripts/make_c3_jobs.js <before|after> <out.json>
// Editor Worldには進行データ（GameInstance・SaveData）が無いので、文字と一覧は仮の値を入れて見た目だけを比べます（fill）。
// 仮の値は画面のレイアウト確認用で、ゲームの仕様・データではありません。
const fs = require('fs');
const [mode, out] = process.argv.slice(2);
const after = mode === 'after';
const W = '/Game/REBoarGetch/BP/Widget/';
const name = (base) => W + base + (after ? '_CRT' : '');
const entry = after ? W + 'WBP_CRTListEntry' : W + 'WBP_LoadoutEntry';
const bg = 'C:/UnrealGames/REBoarGetch/Saved/Screenshots/Retro/20261023_183456_plaza_mid_ps1.png';

const loadoutFill = {
  texts: {
    Text_DetailName: 'アミ', Text_DetailRole: '捕獲 / 近接',
    Text_DetailDescription: '前方へ網を振り下ろし、目の前のイノシシを捕まえる基本ガジェット。',
    Text_Status: '解放するガジェットを選んでください。',
  },
  lists: [
    { panel: 'SlotsList', entry, labels: ['装備を変更', 'ガジェットを解放', 'Test対象を選択'], selected: 1 },
    { panel: 'CandidatesList', entry, labels: ['アミ', '剣', 'スピードブーツ（Coin 2）', 'ジャンプブーツ（Coin 3）'], selected: 0,
      available: [true, true, true, false] },
  ],
};
const encyclopediaFill = {
  texts: {
    Text_Progress: '登録 3 / 7 体', Text_PhotoStatus: 'Stage01_Boar_001',
    Text_Details: '出現Stage：Stage 1\n\n名前：Stage01_Boar_001\n種類：ノーマル\n\n説明：研究所の近くで暮らす、おだやかなイノシシ。',
    Text_TypeProgress: 'ノーマル  2 / 3\nアグレッシブ  1 / 2\nレア  0 / 2',
  },
  lists: [{ panel: 'IndividualList', entry, labels: ['Stage01_Boar_001', 'Stage01_Boar_002', '???', 'Stage02_Boar_001', '???'], selected: 0,
    available: [true, true, false, true, false] }],
};
const archiveFill = {
  texts: { DetailText: 'Stage01_Boar_001\n種類：ノーマル\n初捕獲Stage：Stage 1', Status: '展示枠を選んでください' },
  lists: [{ panel: 'SlotsPanel', entry: W + 'WBP_ArchiveBoarCard' + (after ? '_CRT' : ''), labels: ['展示枠1', '展示枠2', '展示枠3'], selected: 0 },
    { panel: 'Grid', entry: W + 'WBP_ArchiveBoarCard' + (after ? '_CRT' : ''), labels: ['Boar_001', 'Boar_002', 'Boar_003'], selected: -1 }],
};

const shots = [];
const levels = after ? [[0, 'off'], [1, 'weak'], [2, 'medium']] : [[0, 'off']];
for (const [level, tag] of levels) {
  shots.push({ name: `lobbyhud_${tag}`, widget: name('WBP_LobbyHUD'), kind: 'hud', level, times: [1.5] });
  shots.push({ name: `lab_${tag}`, widget: name('WBP_GadgetLoadout'), level, fill: loadoutFill, select: 4, times: [1.5] });
  shots.push({ name: `book_${tag}`, widget: name('WBP_BoarEncyclopedia'), level, fill: encyclopediaFill, select: 1, times: [1.5] });
  shots.push({ name: `archive_${tag}`, widget: name('WBP_ArchiveDisplaySelection'), level, fill: archiveFill, times: [1.5] });
}
if (after) {
  shots.push({ name: 'lab_open', widget: name('WBP_GadgetLoadout'), level: 1, fill: loadoutFill, times: [0.05, 0.12, 0.25, 0.5] });
  shots.push({ name: 'lab_select', widget: name('WBP_GadgetLoadout'), level: 1, fill: loadoutFill, select: 4,
    actions: [[1.0, 'feedback:Select']], times: [1.03, 1.1, 1.2, 1.4] });
  shots.push({ name: 'lab_unlock', widget: name('WBP_GadgetLoadout'), level: 1, fill: loadoutFill, select: 5,
    actions: [[1.0, 'feedback:Unlock']], times: [1.05, 1.2, 1.45] });
  shots.push({ name: 'book_open', widget: name('WBP_BoarEncyclopedia'), level: 1, fill: encyclopediaFill, times: [0.05, 0.12, 0.25, 0.5] });
  shots.push({ name: 'book_select', widget: name('WBP_BoarEncyclopedia'), level: 1, fill: encyclopediaFill, select: 2,
    actions: [[1.0, 'feedback:Select']], times: [1.05, 1.15, 1.3] });
  shots.push({ name: 'archive_assign', widget: name('WBP_ArchiveDisplaySelection'), level: 1, fill: archiveFill,
    actions: [[1.0, 'feedback:Assign']], times: [1.05, 1.2, 1.4] });
  shots.push({ name: 'lobbyhud_open', widget: name('WBP_LobbyHUD'), kind: 'hud', level: 1, times: [0.05, 0.15, 0.5] });
  for (const [size, scale, tag] of [[[1280, 720], 0.6667, '720'], [[2560, 1440], 1.3333, '1440']]) {
    shots.push({ name: `lab_${tag}`, widget: name('WBP_GadgetLoadout'), level: 1, fill: loadoutFill, select: 4, size, scale, times: [1.5] });
    shots.push({ name: `book_${tag}`, widget: name('WBP_BoarEncyclopedia'), level: 1, fill: encyclopediaFill, select: 1, size, scale, times: [1.5] });
  }
}
fs.writeFileSync(out, JSON.stringify({ out_dir: `C:/UnrealGames/REBoarGetch/Saved/Verification/CRTUI/c3/${mode}`, background: bg, shots }, null, 1));
console.log(out, shots.length);
