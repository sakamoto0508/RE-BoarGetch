"""Stage 1 初見チュートリアルの定義を、本番のCatalog（DA_TutorialCatalog）へ書き込む。

    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Tutorial/Scripts/setup_stage01_tutorials.py"

- 書き込むのは Tutorial.Stage01.* の行だけ。ほかの行（他Phaseの定義）は触らず、順序も保つ。
- 同じIDの行があれば内容を置き換え、無ければ末尾へ足す。何度実行しても同じ結果になる。
- 開発用のCatalog（Dev/DA_TutorialCatalog_DevCheck）には書かない（本番と混ぜない）。
- いつ要求するか（発火条件）はC++（UBoarStage01TutorialComponent）が正本。ここは文言・表示方式・優先度・時間だけ。
- IDは保存済みの確認情報と結び付くので、変えない（C++の BoarStage01Tutorial と同じ綴り）。
"""
import json
import os
import traceback

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CATALOG = '/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog'
DEV_CATALOG = '/Game/REBoarGetch/Levels/Tutorial/Dev/DA_TutorialCatalog_DevCheck'
IA_GADGET = '/Game/REBoarGetch/Input/Actions/IA_Gadget'
IA_PAUSE = '/Game/REBoarGetch/Input/Actions/IA_Pause'
STAGE_ID = 'Stage01'
PREFIX = 'Tutorial.Stage01.'

P = unreal.BoarTutorialPresentation
C = unreal.BoarTutorialCompletion
S = unreal.BoarTutorialScope
A = unreal.BoarTutorialConfirmAction

# 優先度（大きいほど先）：緊急（檻の被弾）> 捕獲の結果 > 装備（Menu強調 > Pauseの開き方 > 案内）> アミの使い方 > 状況（接近・回復）
# > 補足（ギアチップの初回説明 > 操作一覧）。
# 本文の {Input} は InputAction の現在の入力表記（ゲームパッド・キーボードの実際の割り当て）に置き換わる。
# Stage終了・遷移はTutorial側が全件を取り下げるので、ここでの優先度より常に上になる。
DEFINITIONS = [
    dict(id='CageDamage', presentation=P.COMMUNICATION, priority=300, pause=True, completion=C.CONFIRM,
         message='檻が攻撃されている！ 壊されると捕まえたイノシシが逃げてしまうぞ。檻を守ろう！'),
    dict(id='FirstCapture', presentation=P.COMMUNICATION, priority=250, pause=True, completion=C.CONFIRM,
         # {TargetCaptureCount} は表示時にStageConfigの目標捕獲数へ置き換わる（数値を文言へ直書きしない）。
         message='捕獲成功だ！ 捕まえたイノシシは檻に収容されるぞ。合計{TargetCaptureCount}匹を収容すればステージクリアだ！'),
    dict(id='LoadoutFocusSlot', presentation=P.MENU_FOCUS, priority=212, pause=False, completion=C.PRACTICE,
         focus='Loadout.Slots.Net', message='アミを装備するスロットを選ぼう'),
    dict(id='LoadoutFocusNet', presentation=P.MENU_FOCUS, priority=211, pause=False, completion=C.PRACTICE,
         focus='Loadout.Gadget.Net', message='アミを選ぼう'),
    dict(id='LoadoutFocus', presentation=P.MENU_FOCUS, priority=210, pause=False, completion=C.PRACTICE,
         focus='Pause.Loadout', message='「ガジェットギア装備」からアミを装備しよう'),
    # 確認入力（○・左クリック）ではなく、実際のPause入力でPause Menuが開いたら完了する停止型の実践。
    dict(id='OpenPause', presentation=P.COMMUNICATION, priority=205, pause=True, completion=C.PRACTICE,
         after=A.OPEN_PAUSE_MENU, action=IA_PAUSE,
         message='まずはイノシシを捕まえるための準備をしよう！\n{Input}を押してポーズメニューを開こう。'),
    dict(id='EquipNet', presentation=P.COMMUNICATION, priority=200, pause=True, completion=C.CONFIRM,
         after=A.OPEN_PAUSE_MENU,
         message='まずはアミを装備しよう！ ポーズメニューからガジェットギアの装備を変更できるぞ。'),
    dict(id='UseNet', presentation=P.CONTROL_GUIDE, priority=190, pause=True, completion=C.CONFIRM,
         action=IA_GADGET, message='アミを使う'),
    dict(id='ApproachBoar', presentation=P.CONTROL_GUIDE, priority=150, pause=True, completion=C.CONFIRM,
         action=IA_GADGET, message='イノシシにアミを使って捕まえよう！'),
    dict(id='HealPickup', presentation=P.COMMUNICATION, priority=120, pause=True, completion=C.CONFIRM,
         message='回復アイテムが出現したぞ！ 拾うとHPを回復できる。'),
    dict(id='Controls', presentation=P.COMMUNICATION, priority=50, pause=False, completion=C.TIMED, duration=4.5,
         message='操作方法を忘れたら、オプションの操作一覧で確認できるぞ！'),
    # ギアチップの初回説明。フィールドで初めて拾ったとき（発光・SEを見せてから）か、初回Clear報酬を保存してLobbyへ戻ったとき。
    # どちらも同じIDで、先に出た方の1回だけ（いつ要求するかはC++が決める）。次にどこへ行くかは左上の目的（setup_objective_guide.py）が示す。
    dict(id='CoinReward', presentation=P.COMMUNICATION, priority=60, pause=False, completion=C.TIMED, duration=7.0,
         scope=S.ANYWHERE, header='ギアチップ獲得！', icon='/Game/REBoarGetch/UI/Result/T_Result_IconCoin',
         message='ギアチップを集めると、ガジェットラボで\n新しいガジェットギアを解放できるぞ！\n解放してもギアチップは消費されないぞ。'),
]
# 要求しなくなった説明。行は消すが、確認済みIDの判定はC++（IsCoinUsageKnown）に残る（綴りを別の説明へ使い回さない）。
RETIRED = ('CoinUsage', 'LabGuide')

rep = {'catalog': CATALOG, 'written': [], 'kept': []}


class SetupError(Exception):
    pass


def make_definition(d):
    defn = unreal.BoarTutorialDefinition()
    defn.set_editor_property('tutorial_id', PREFIX + d['id'])
    defn.set_editor_property('presentation', d['presentation'])
    defn.set_editor_property('message', unreal.Text(d['message']))
    action = None
    if d.get('action'):
        action = unreal.load_asset(d['action'])
        if action is None:
            raise SetupError('InputAction not found: ' + d['action'])
    defn.set_editor_property('input_action', action)
    defn.set_editor_property('priority', d['priority'])
    defn.set_editor_property('pauses_gameplay', d['pause'])
    defn.set_editor_property('after_confirm', d.get('after', A.NONE))
    defn.set_editor_property('completion', d['completion'])
    defn.set_editor_property('display_duration', float(d.get('duration', 0.0)))
    scope = d.get('scope', S.STAGE)
    defn.set_editor_property('scope', scope)
    defn.set_editor_property('scope_id', STAGE_ID if scope == S.STAGE else 'None')
    defn.set_editor_property('focus_target_id', d.get('focus', 'None'))
    if d.get('header'):
        defn.set_editor_property('header', unreal.Text(d['header']))
        defn.set_editor_property('accent_header', True)
    if d.get('icon'):
        icon = unreal.load_asset(d['icon'])
        if icon is None:
            raise SetupError('icon not found: ' + d['icon'])
        defn.set_editor_property('header_icon', icon)
    return defn


def same(a, b):
    keys = ('tutorial_id', 'presentation', 'message', 'input_action', 'priority', 'pauses_gameplay', 'after_confirm',
            'completion', 'display_duration', 'scope', 'scope_id', 'focus_target_id', 'header', 'accent_header', 'header_icon')
    return all(str(a.get_editor_property(k)) == str(b.get_editor_property(k)) for k in keys)


def main():
    catalog = unreal.load_asset(CATALOG)
    if catalog is None:
        raise SetupError('Catalog not found: ' + CATALOG)

    current = list(catalog.get_editor_property('definitions'))
    wanted = {PREFIX + d['id']: make_definition(d) for d in DEFINITIONS}
    result, placed, changed = [], set(), False
    for row in current:
        rid = str(row.get_editor_property('tutorial_id'))
        if rid in [PREFIX + r for r in RETIRED]:
            changed = True
            continue
        if rid in wanted:
            if rid in placed:
                changed = True  # 重複行は1行にまとめる
                continue
            placed.add(rid)
            if not same(row, wanted[rid]):
                changed = True
            result.append(wanted[rid])
        else:
            rep['kept'].append(rid)
            result.append(row)
    for d in DEFINITIONS:
        rid = PREFIX + d['id']
        if rid not in placed:
            result.append(wanted[rid])
            changed = True
    rep['written'] = [PREFIX + d['id'] for d in DEFINITIONS]
    rep['changed'] = changed

    # 内容が同じなら保存しない（不要な差分を作らない）。
    if changed:
        catalog.set_editor_property('definitions', result)
        if not unreal.EditorAssetLibrary.save_loaded_asset(catalog, only_if_is_dirty=False):
            raise SetupError('save failed: ' + CATALOG)

    rep['count'] = len(catalog.get_editor_property('definitions'))
    dev = unreal.load_asset(DEV_CATALOG)
    rep['dev_has_stage01'] = bool(dev) and any(
        str(r.get_editor_property('tutorial_id')).startswith(PREFIX) for r in dev.get_editor_property('definitions'))

    sub = unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem)
    settings = unreal.ValidateAssetsSettings()
    settings.set_editor_property('show_if_no_failures', True)
    ret = sub.validate_assets_with_settings([unreal.EditorAssetLibrary.find_asset_data(CATALOG)], settings)
    results = ret[1] if isinstance(ret, tuple) else ret
    rep['validation'] = {k: results.get_editor_property(k)
                         for k in ('num_checked', 'num_valid', 'num_invalid', 'num_warnings', 'num_skipped')}


try:
    main()
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
finally:
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'setup_stage01_tutorials.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.log_warning('COMPLETE setup_stage01_tutorials ok=%s' % rep.get('ok'))
