// CRT UI Phase C-4：設定画面・ステージ中Pauseの装備画面・展示カードの比較撮影用のjobを作ります。
//   node SourceArt/CRTUI/Scripts/make_c4_jobs.js <before|after> <out.json>
// Editor Worldには進行データ（GameInstance・AudioSubsystem・SaveData）が無いので、文字・量のバー・一覧は仮の値を入れて見た目だけを比べます（fill）。
// 仮の値は画面のレイアウト確認用で、ゲームの仕様・データではありません（長い文字列は、はみ出しの確認用にわざと長くしたもの）。
const fs = require('fs');
const [mode, out] = process.argv.slice(2);
const after = mode === 'after';
const W = '/Game/REBoarGetch/BP/Widget/';
const name = (base) => W + base + (after ? '_CRT' : '');
const entry = after ? W + 'WBP_CRTListEntry' : W + 'WBP_LoadoutEntry';
const card = W + 'WBP_ArchiveBoarCard' + (after ? '_CRT' : '');
const plaza = 'C:/UnrealGames/REBoarGetch/Saved/Screenshots/Retro/20261023_183456_plaza_mid_ps1.png';

const settingsFill = { texts: { Text_BGMValue: '80', Text_SEValue: '45' }, percents: { BGMFill: 0.8, SEFill: 0.45, Slider_BGM: 0.8, Slider_SE: 0.45 } };

// ステージ中のPause：モード行（装備変更・解放・Test）は無く、4つのSlotと装備候補だけ。
const stageSlots = ['Slot 1 ↑  /  アミ', 'Slot 2 ←  /  剣', 'Slot 3 →  /  空き', 'Slot 4 ↓  /  空き'];
const stageFill = (long) => ({
  texts: {
    Text_DetailName: long ? 'ハイパーロングレンジ・トラッキングネット改' : 'アミ',
    Text_DetailRole: long ? '捕獲 / 遠距離 / 範囲 / 追尾 / 拘束時間延長' : '捕獲 / 近接',
    Text_DetailDescription: long
      ? '前方の広い範囲へ追尾する網を発射し、逃げるイノシシを遠くから捕まえる試作ガジェット。研究端末の表示幅を超える説明文で、折り返しと省略の確認に使います。'
      : '前方へ網を振り下ろし、目の前のイノシシを捕まえる基本ガジェット。',
    Text_Status: long ? '装備を変更・保存しました。装備は変更されましたが保存に失敗した場合は同じ候補を選ぶと再試行します。' : 'Slotを選び、装備候補を決定してください。',
  },
  lists: [
    { panel: 'SlotsList', entry, labels: long ? ['Slot 1 ↑  /  ハイパーロングレンジ・トラッキングネット改', ...stageSlots.slice(1)] : stageSlots, selected: 0 },
    { panel: 'CandidatesList', entry, labels: long
      ? ['スロットを空にする', 'ハイパーロングレンジ・トラッキングネット改', '剣', 'LOCKED  ジャンプブーツ  /  Coin 1 / 3']
      : ['スロットを空にする', 'アミ', '剣', 'LOCKED  ジャンプブーツ  /  Coin 1 / 3'], selected: 1, available: [true, true, true, false] },
  ],
});
const archiveFill = (long) => ({
  texts: { DetailText: long ? 'Stage02_Boar_0012_とても長い名前の個体\n種類：アグレッシブ\n初捕獲Stage：Stage 2' : 'Stage01_Boar_001\n種類：ノーマル\n初捕獲Stage：Stage 1', Status: '展示枠を選んでください' },
  lists: [{ panel: 'SlotsPanel', entry: card, labels: long ? ['Stage02_Boar_0012_とても長い名前の個体', 'EMPTY', 'Stage01_Boar_001'] : ['Stage01_Boar_001', 'EMPTY', 'EMPTY'], selected: 0 },
    { panel: 'Grid', entry: card, labels: long ? ['Stage02_Boar_0012_とても長い名前の個体', 'Boar_002', 'Boar_003'] : ['Boar_001', 'Boar_002', 'Boar_003'], selected: -1 }],
});

const shots = [];
const levels = after ? [[0, 'off'], [1, 'weak'], [2, 'medium']] : [[0, 'off']];
for (const [level, tag] of levels) {
  shots.push({ name: `settings_${tag}`, widget: name('WBP_Settings'), level, fill: settingsFill, select: 0, times: [1.5] });
  shots.push({ name: `loadout_${tag}`, widget: name('WBP_GadgetLoadout'), level, fill: stageFill(false), select: 0, times: [1.5] });
  shots.push({ name: `archive_${tag}`, widget: W + 'WBP_ArchiveDisplaySelection' + (after ? '_CRT' : ''), level, fill: archiveFill(false), times: [1.5] });
}
if (after) {
  // 選択の移動（BGM → SE → 戻る）
  for (const [sel, tag] of [[1, 'se'], [2, 'back']])
    shots.push({ name: `settings_sel_${tag}`, widget: name('WBP_Settings'), level: 1, fill: settingsFill, select: sel, times: [1.5] });
  shots.push({ name: 'settings_open', widget: name('WBP_Settings'), level: 1, fill: settingsFill, select: 0, times: [0.03, 0.1, 0.17, 0.25, 0.4] });
  shots.push({ name: 'settings_change', widget: name('WBP_Settings'), level: 1, fill: settingsFill, select: 0,
    actions: [[1.0, 'feedback:Change.BGM']], times: [1.04, 1.12, 1.25, 1.45] });
  shots.push({ name: 'loadout_equip', widget: name('WBP_GadgetLoadout'), level: 1, fill: stageFill(false), select: 0,
    actions: [[1.0, 'feedback:Equip']], times: [1.05, 1.2, 1.45, 1.8] });
  shots.push({ name: 'loadout_long', widget: name('WBP_GadgetLoadout'), level: 1, fill: stageFill(true), select: 0, times: [1.5] });
  shots.push({ name: 'archive_long', widget: name('WBP_ArchiveDisplaySelection'), level: 1, fill: archiveFill(true), times: [1.5] });
  for (const [size, scale, tag] of [[[1280, 720], 0.6667, '720'], [[2560, 1440], 1.3333, '1440']]) {
    shots.push({ name: `settings_${tag}`, widget: name('WBP_Settings'), level: 1, fill: settingsFill, select: 0, size, scale, times: [1.5] });
    shots.push({ name: `loadout_${tag}`, widget: name('WBP_GadgetLoadout'), level: 1, fill: stageFill(true), select: 0, size, scale, times: [1.5] });
    shots.push({ name: `archive_${tag}`, widget: name('WBP_ArchiveDisplaySelection'), level: 1, fill: archiveFill(true), size, scale, times: [1.5] });
  }
}
fs.writeFileSync(out, JSON.stringify({ out_dir: `C:/UnrealGames/REBoarGetch/Saved/Verification/CRTUI/c4/${mode}`, background: plaza, shots }, null, 1));
console.log(out, shots.length);
