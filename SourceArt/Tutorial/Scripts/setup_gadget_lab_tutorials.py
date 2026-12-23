"""Gadget Lab・ボアレーダー試用の初見チュートリアルを、本番のアセットへ書き込む（headless、Editorを閉じて実行）。

    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Tutorial/Scripts/setup_gadget_lab_tutorials.py"

1. DA_TutorialCatalog：Tutorial.Lab.* / Tutorial.Radar.* / Tutorial.Facility.Interact の行だけを書く。
   ほかの行（Stage 1 等）は触らず順序も保つ。同じIDの行は置き換え、無ければ末尾へ足す。何度実行しても同じ結果になる。
   いつ要求するか（発火条件）はC++（UBoarGadgetLabTutorialComponent）が正本。ここは文言・表示方式・優先度・時間だけ。
   Tutorial.Radar.TestCompleted（試用完了）は試用GameModeが保存する完了済みIDで、表示の定義は持たない（完了通知は既存のTEST COMPLETE）。
2. BP_BoarPlayerController：GadgetLabTutorial の GadgetLabDestination に、Portalと共通の DA_Level_GadgetLab を設定する。
3. BP_Portal_ToGadgetLab_Redesign：既存の床の誘導ライン（FloorGuideLeft/Right、既定で非表示）へ PortalGuideHighlight タグを付ける。
   研究所への案内の条件を満たす間だけ、C++がこの目印を表示する。
IDは保存済みの確認情報と結び付くので、変えない（C++の BoarGadgetLabTutorial と同じ綴り）。
結果は SourceArt/Tutorial/Logs/setup_gadget_lab_tutorials.json。
"""
import json
import os
import traceback

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CATALOG = '/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog'
PLAYER_CONTROLLER = '/Game/REBoarGetch/BP/Player/BP_BoarPlayerController'
LAB_DESTINATION = '/Game/REBoarGetch/DataAssets/Level/DA_Level_GadgetLab'
LAB_PORTAL = '/Game/REBoarGetch/BP/Lobby/BP_Portal_ToGadgetLab_Redesign'
GUIDE_TAG = 'PortalGuideHighlight'
GUIDE_COMPONENTS = ('FloorGuideLeft', 'FloorGuideRight')
IA_GADGET = '/Game/REBoarGetch/Input/Actions/IA_Gadget'
IA_INTERACT = '/Game/REBoarGetch/Input/Actions/IA_FacilityInteract'
# Test LevelではSlot 2がアミ（BP_GM_GadgetTest_Radar の TestGadgetSlots = [Radar, Net]）。Slot 2へ切り替える入力を表示する。
IA_SLOT2 = '/Game/REBoarGetch/Input/Actions/GamePad/IA_West'
OWNED_PREFIXES = ('Tutorial.Lab.', 'Tutorial.Radar.', 'Tutorial.Facility.')

P = unreal.BoarTutorialPresentation
C = unreal.BoarTutorialCompletion
S = unreal.BoarTutorialScope
A = unreal.BoarTutorialConfirmAction

# 優先度（大きいほど先）。Menu強調は同じ画面に複数の対象があるとき、解放 > 装備 > Test対象 の順に1つだけ出す。
# 項目（解放・装備・Test対象に選ぶ行）を、モードの切り替えより先にする（今のモードに項目があればそちらを指す）。
# Test Levelの使い方（停止型）は、反応・切り替え（非停止型）より先。施設の説明は通常の補足として最後。
# 場所はすべて施設（Facility）。Lab・Test Levelのどちらで出すかはC++が決める。
DEFINITIONS = [
    dict(id='Tutorial.Lab.UnlockRadar', presentation=P.MENU_FOCUS, priority=232, completion=C.PRACTICE,
         focus='Loadout.Unlock.BoarRadar', message='ギアチップでボアレーダーを解放しよう'),
    dict(id='Tutorial.Lab.UnlockMode', presentation=P.MENU_FOCUS, priority=231, completion=C.PRACTICE,
         focus='Loadout.Mode.Unlock', message='「解放」タブを選ぼう'),
    dict(id='Tutorial.Lab.EquipRadarSlot', presentation=P.MENU_FOCUS, priority=223, completion=C.PRACTICE,
         focus='Loadout.Slots.BoarRadar', message='空いているスロットに装備しよう（アミは外さなくてOK）'),
    dict(id='Tutorial.Lab.EquipRadar', presentation=P.MENU_FOCUS, priority=222, completion=C.PRACTICE,
         focus='Loadout.Gadget.BoarRadar', message='ボアレーダーを選ぼう。アミはそのまま残しておこう'),
    dict(id='Tutorial.Lab.EquipMode', presentation=P.MENU_FOCUS, priority=221, completion=C.PRACTICE,
         focus='Loadout.Mode.Equip', message='「装備」タブでボアレーダーを装備しよう'),
    dict(id='Tutorial.Lab.SelectRadarTest', presentation=P.MENU_FOCUS, priority=212, completion=C.PRACTICE,
         focus='Loadout.Test.BoarRadar', message='ボアレーダーをTest対象に選ぼう（装備とは別の設定だぞ）'),
    dict(id='Tutorial.Lab.TestMode', presentation=P.MENU_FOCUS, priority=211, completion=C.PRACTICE,
         focus='Loadout.Mode.Test', message='「試用」タブで試すガジェットを選ぼう'),
    # 専用Test Levelの入場時。転送演出が終わり操作できるようになってから出る（停止型・確認で閉じる）。入力は実際の割り当てで表示する。
    dict(id='Tutorial.Radar.UseRadar', presentation=P.COMMUNICATION, priority=200, pause=True, completion=C.CONFIRM,
         action=IA_GADGET, message='使用ボタンを長押しして、ボアレーダーを使ってみよう！'),
    # 初めてHoldが成立したとき。非停止型なので、Hold・探知音・波形HUD・発光を中断しない。
    dict(id='Tutorial.Radar.Reaction', presentation=P.COMMUNICATION, priority=190, completion=C.TIMED, duration=5.0,
         message='イノシシのいる方向を向くと、反応が強くなるぞ！'),
    # レーダーを持ってイノシシへ近づいたとき。実際にアミへ切り替えたら完了（閉じただけ・時間経過では完了にしない）。
    dict(id='Tutorial.Radar.SwitchToNet', presentation=P.CONTROL_GUIDE, priority=180, completion=C.PRACTICE,
         action=IA_SLOT2, message='アミに切り替えて、イノシシを捕まえよう！'),
    dict(id='Tutorial.Lab.Enter', presentation=P.COMMUNICATION, priority=100, completion=C.TIMED, duration=5.0,
         message='ここでは新しいガジェットギアの解放や試用ができるぞ！'),
    # どの施設でも、Interactできる対象の範囲に入っている間だけ。実際のInteractの受理で完了する。
    dict(id='Tutorial.Facility.Interact', presentation=P.CONTROL_GUIDE, priority=90, completion=C.PRACTICE,
         action=IA_INTERACT, message='装置を操作する'),
    dict(id='Tutorial.Lab.TestPortal', presentation=P.COMMUNICATION, priority=80, completion=C.TIMED, duration=5.5,
         message='Test Portalが開いたぞ！\nポータルに入って、ボアレーダーを試してみよう！'),
]

rep = {'catalog': CATALOG, 'written': [], 'kept': []}


class SetupError(Exception):
    pass


def make_definition(d):
    defn = unreal.BoarTutorialDefinition()
    defn.set_editor_property('tutorial_id', d['id'])
    defn.set_editor_property('presentation', d['presentation'])
    defn.set_editor_property('message', unreal.Text(d['message']))
    action = None
    if d.get('action'):
        action = unreal.load_asset(d['action'])
        if action is None:
            raise SetupError('InputAction not found: ' + d['action'])
    defn.set_editor_property('input_action', action)
    defn.set_editor_property('priority', d['priority'])
    defn.set_editor_property('pauses_gameplay', d.get('pause', False))
    defn.set_editor_property('after_confirm', A.NONE)
    defn.set_editor_property('completion', d['completion'])
    defn.set_editor_property('display_duration', float(d.get('duration', 0.0)))
    defn.set_editor_property('scope', S.FACILITY)
    defn.set_editor_property('scope_id', 'None')
    defn.set_editor_property('focus_target_id', d.get('focus', 'None'))
    return defn


def same(a, b):
    keys = ('tutorial_id', 'presentation', 'message', 'input_action', 'priority', 'pauses_gameplay', 'after_confirm',
            'completion', 'display_duration', 'scope', 'scope_id', 'focus_target_id')
    return all(str(a.get_editor_property(k)) == str(b.get_editor_property(k)) for k in keys)


def write_catalog():
    catalog = unreal.load_asset(CATALOG)
    if catalog is None:
        raise SetupError('Catalog not found: ' + CATALOG)

    wanted = {d['id']: make_definition(d) for d in DEFINITIONS}
    result, placed, changed = [], set(), False
    for row in catalog.get_editor_property('definitions'):
        rid = str(row.get_editor_property('tutorial_id'))
        if rid in wanted:
            if rid in placed:
                changed = True  # 重複行は1行にまとめる
                continue
            placed.add(rid)
            changed |= not same(row, wanted[rid])
            result.append(wanted[rid])
        elif rid.startswith(OWNED_PREFIXES):
            changed = True  # このスクリプトの管轄で、もう使わない行は取り除く
        else:
            rep['kept'].append(rid)
            result.append(row)
    for d in DEFINITIONS:
        if d['id'] not in placed:
            result.append(wanted[d['id']])
            changed = True
    rep['written'] = [d['id'] for d in DEFINITIONS]
    rep['catalog_changed'] = changed

    # 内容が同じなら保存しない（不要な差分を作らない）。
    if changed:
        catalog.set_editor_property('definitions', result)
        if not unreal.EditorAssetLibrary.save_loaded_asset(catalog, only_if_is_dirty=False):
            raise SetupError('save failed: ' + CATALOG)
    rep['count'] = len(catalog.get_editor_property('definitions'))


def set_lab_destination():
    bp = unreal.load_asset(PLAYER_CONTROLLER)
    destination = unreal.load_asset(LAB_DESTINATION)
    if bp is None or destination is None:
        raise SetupError('missing: %s / %s' % (PLAYER_CONTROLLER, LAB_DESTINATION))

    component = unreal.get_default_object(bp.generated_class()).get_editor_property('gadget_lab_tutorial')
    rep['lab_level'] = str(destination.get_editor_property('level'))
    if component.get_editor_property('gadget_lab_destination') == destination:
        rep['pc_changed'] = False
        return
    component.set_editor_property('gadget_lab_destination', destination)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    if not unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False):
        raise SetupError('save failed: ' + PLAYER_CONTROLLER)
    rep['pc_changed'] = True


def tag_lab_portal_guides():
    bp = unreal.load_asset(LAB_PORTAL)
    if bp is None:
        raise SetupError('missing: ' + LAB_PORTAL)

    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    found, changed = [], False
    for handle in handles:
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if obj is None or obj.get_name().replace('_GEN_VARIABLE', '') not in GUIDE_COMPONENTS:
            continue
        found.append(obj.get_name())
        tags = [str(t) for t in obj.get_editor_property('component_tags')]
        if GUIDE_TAG not in tags:
            obj.set_editor_property('component_tags', tags + [GUIDE_TAG])
            changed = True
    rep['portal_guides'] = found
    if len(found) != len(GUIDE_COMPONENTS):
        raise SetupError('guide components not found in %s: %s' % (LAB_PORTAL, found))
    if changed:
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        if not unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False):
            raise SetupError('save failed: ' + LAB_PORTAL)
    rep['portal_changed'] = changed


def validate():
    sub = unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem)
    settings = unreal.ValidateAssetsSettings()
    settings.set_editor_property('show_if_no_failures', True)
    assets = [unreal.EditorAssetLibrary.find_asset_data(p) for p in (CATALOG, PLAYER_CONTROLLER, LAB_PORTAL)]
    ret = sub.validate_assets_with_settings(assets, settings)
    results = ret[1] if isinstance(ret, tuple) else ret
    rep['validation'] = {k: results.get_editor_property(k)
                         for k in ('num_checked', 'num_valid', 'num_invalid', 'num_warnings', 'num_skipped')}


try:
    write_catalog()
    set_lab_destination()
    tag_lab_portal_guides()
    validate()
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
finally:
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'setup_gadget_lab_tutorials.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.log_warning('COMPLETE setup_gadget_lab_tutorials ok=%s' % rep.get('ok'))
