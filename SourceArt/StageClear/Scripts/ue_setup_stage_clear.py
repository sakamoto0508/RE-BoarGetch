"""BP_StageClearPresentation の勝利カメラの調整値と、勝利ポーズまでの時間配分（Event GraphのDelay）を設定する。
何度実行しても同じ結果になる。ほかの値・ノード・SE・BGMは変えない。

勝利アニメーション（build_victory.py、1.4秒）は 0〜0.14秒でしゃがみ、0.24秒で踏み切って網と左拳を上げ、
0.46〜0.58秒で左拳を引き下ろす。勝利カメラは正面寄りへ CameraBlendTime（0.45秒）で回り込むので、
Montageを回り込みの途中（0.15秒）から始め、しゃがみと回り込みを重ねて、拳を引き下ろす所はカメラが着いた後に見せる。

| 区間（OnPresentationStarted からの秒） | 変更前 | 変更後 |
|---|---|---|
| 勝利Montage開始 | 0.25 | 0.15 |
| 星（網を上げきった後） | 0.81 | 0.55 |
| 発光（転送の収束）開始 | 1.45 | 1.25 |
| 分解・後退・暗転 | 各Delayは変えない（全体が0.2秒前倒し） |

Editorを閉じた状態で、Git Bashでプロジェクトのルートから実行する：
  Tools/Verification/run_ue_py.sh "$PWD/SourceArt/StageClear/Scripts/ue_setup_stage_clear.py"
"""
import unreal

BP = '/Game/REBoarGetch/BP/Presentation/BP_StageClearPresentation'

CAMERA = {
    # 全身が「STAGE CLEAR!」バナー（画面上部の帯）より下に収まり、掲げた網まで入る距離・高さ（cm）。
    'camera_distance': 560.0,
    'camera_height': 25.0,
    'victory_focus_offset': unreal.Vector(0.0, 0.0, 140.0),
    # 左手（ガッツポーズ）側へ少し回った正面。網は右手で外側へ掲げるので、正面寄りでも頭に隠れない。
    'camera_yaw_offset': -12.0,
    'camera_blend_time': 0.45,
    'camera_approach_ease_exponent': 2.0,
}

# 直前の呼び出しノードの名前 → その直後のDelayの秒数。
DELAYS = {
    'StopStageBGM': 0.15,           # 勝利Montageの開始（回り込みの途中から）
    'PlayPresentationSound': 0.2,   # 踏み切りのSE → 星（最初のPlayPresentationSoundの直後だけ）
    'SpawnStarBurst': 0.7,          # 星 → 発光（拳を引き下ろした姿勢を約0.5秒見せる）
}


def log(msg):
    unreal.log_warning('[StageClearSetup] ' + msg)


def exec_next(node):
    """nodeのthen（実行出力）の先のノード。"""
    for p in node.list_all_pins():
        if p.get_pin_direction() == unreal.EdGraphPinDirection.EGPD_OUTPUT and p.get_pin_name() == 'then':
            linked = p.list_connected_pins()
            return linked[0].get_owning_node() if linked else None
    return None


def pin(node, name):
    return next(p for p in node.list_all_pins()
                if p.get_pin_direction() == unreal.EdGraphPinDirection.EGPD_INPUT and p.get_pin_name() == name)


bp = unreal.load_asset(BP)
cdo = unreal.get_default_object(bp.generated_class())
for name, value in CAMERA.items():
    cdo.set_editor_property(name, value)

graph = unreal.BlueprintEditorLibrary.find_event_graph(bp)
editor = unreal.BlueprintGraphEditor.get_graph_editor(graph)
start = next(n for n in editor.list_all_nodes() if n.get_node_title() == 'Event OnPresentationStarted')
done = set()
node, previous = exec_next(start), None
while node is not None:
    title = node.get_node_title()
    if title == 'Delay' and previous in DELAYS and previous not in done:
        duration = pin(node, 'Duration')
        before = duration.get_pin_value()
        assert duration.set_pin_value(str(DELAYS[previous])), 'could not set delay after ' + previous
        log('delay after %s: %s -> %s' % (previous, before, duration.get_pin_value()))
        done.add(previous)
    if title != 'Delay':
        previous = title
    node = exec_next(node)
assert done == set(DELAYS), 'delays not found: %s' % (set(DELAYS) - done)

unreal.BlueprintEditorLibrary.compile_blueprint(bp)
assert unreal.EditorAssetLibrary.save_asset(BP, only_if_is_dirty=False), 'BP not saved'
cdo = unreal.get_default_object(bp.generated_class())
log('camera %s' % {k: str(cdo.get_editor_property(k)) for k in CAMERA})
log('COMPLETE')
