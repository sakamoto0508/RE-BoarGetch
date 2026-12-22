"""施設の左上に出す「今の目的」の文言をCatalogへ書き、WBP_LobbyHUD_CRTの枠を文の長さに合わせる。

    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Tutorial/Scripts/setup_objective_guide.py"

- 書き込むのは DA_TutorialCatalog の ObjectiveGuides だけ（説明の定義 Definitions には触らない）。何度実行しても同じ結果になる。
- どの段階を示すかはC++（BoarObjectiveGuide::Evaluate）が正本。ここは文言だけ。
- Hintの {Current}・{Required} は、保存済みのギアチップ数・ボアレーダーの必要数（ガジェットの定義）に置き換わる（枚数を直書きしない）。
- 枠の大きさは SourceArt/CRTUI/Scripts/setup_crt_facility.py の build_lobby_hud と同じ値にする。
"""
import json
import os
import sys
import traceback

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(ROOT), 'CRTUI', 'Scripts'))
import crt_common as C  # noqa: E402

CATALOG = '/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog'
HUD = '/Game/REBoarGetch/BP/WBP/Lobby/WBP_LobbyHUD_CRT'
SIZE = (650, 164)
G = unreal.BoarObjectiveGuide
GUIDES = [
    (G.GO_TO_FIRST_STAGE, 'Stage 1へ向かおう', '中央の転送ゲートから出発しよう。'),
    (G.GO_TO_GADGET_LAB, 'ガジェットラボへ向かおう！', '集めたギアチップで、新しいガジェットギアを解放できるぞ！'),
    (G.UNLOCK_RADAR, 'ボアレーダーを解放しよう', '解放タブを確認しよう。（ギアチップ {Current} / {Required}）'),
    (G.COLLECT_GEAR_CHIPS, 'ギアチップを集めよう', 'ステージで見つけよう。（ギアチップ {Current} / {Required}）'),
    (G.EQUIP_RADAR, 'ボアレーダーを装備しよう', '装備タブからスロットを選択しよう。'),
    (G.SELECT_RADAR_TRIAL, 'ボアレーダーを試してみよう', '試用対象に設定してテストエリアへ向かおう。'),
    (G.START_RADAR_TRIAL, 'ボアレーダーを試してみよう', 'テストエリアへ向かおう。'),
    (G.GO_TO_NEXT_STAGE, 'Stage 2へ向かおう', '新しいガジェットギアを活用しよう。'),
]
rep = {}


def main():
    catalog = unreal.load_asset(CATALOG)
    rows = []
    for objective, title, hint in GUIDES:
        row = unreal.BoarObjectiveGuideText()
        row.set_editor_property('objective', objective)
        row.set_editor_property('title', unreal.Text(title))
        row.set_editor_property('hint', unreal.Text(hint))
        rows.append(row)
    key = lambda r: tuple(str(r.get_editor_property(k)) for k in ('objective', 'title', 'hint'))
    rep['catalog_changed'] = [key(r) for r in catalog.get_editor_property('objective_guides')] != [key(r) for r in rows]
    if rep['catalog_changed']:
        catalog.set_editor_property('objective_guides', rows)
        if not unreal.EditorAssetLibrary.save_loaded_asset(catalog, only_if_is_dirty=False):
            raise RuntimeError('save failed: ' + CATALOG)

    wbp = unreal.load_asset(HUD)
    text = C.find(wbp, 'ObjectiveText')
    slot = C.find(wbp, 'ObjectiveScreen').get_editor_property('slot')
    rep['hud_changed'] = slot.get_size().x != SIZE[0] or text.get_editor_property('font').get_editor_property('size') != 23
    if rep['hud_changed']:
        for name in ('ObjectiveHologram', 'ObjectiveCRTOverlay'):
            C.layout(wbp, name, (0, 0), SIZE)
        C.layout(wbp, 'ObjectiveScreen', (40, 40), SIZE)
        C.layout(wbp, 'LobbyLabel', (42, 32), (566, 20))
        C.layout(wbp, 'ObjectiveText', (42, 54), (566, 38))
        C.layout(wbp, 'ObjectiveHint', (42, 100), (566, 26))
        font = text.get_editor_property('font')
        font.set_editor_property('size', 23)
        text.set_editor_property('font', font)
        C.compile_and_save(wbp)


try:
    main()
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
finally:
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'setup_objective_guide.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.log_warning('COMPLETE setup_objective_guide ok=%s' % rep.get('ok'))
