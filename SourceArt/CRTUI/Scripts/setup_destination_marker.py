"""目的地マーカー（WBP_DestinationMarker_CRT）を作り、WBP_LobbyHUD_CRTへ入れる。何度実行しても同じ結果になる。

    node SourceArt/CRTUI/build_textures.js T_CRT_MarkerPin T_CRT_MarkerArrow
    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/CRTUI/Scripts/setup_destination_marker.py"

- いつ・どの施設を指すか：C++（UBoarGadgetLabTutorialComponent::RefreshLabEntranceGuide）。
- 指す位置と施設名：施設のBP（GuideMarkerAnchor・Guide Marker Label）。
- 画面端の余白・左上の目的を避ける範囲：WBPのClass Defaults（Layout）。本体の大きさ（BODY）はLayoutのBodySizeと同じ値にする。
"""
import json
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import crt_common as C  # noqa: E402

DIR = '/Game/REBoarGetch/BP/WBP/Lobby'
NAME = 'WBP_DestinationMarker_CRT'
HUD = DIR + '/WBP_LobbyHUD_CRT'
BODY = (240, 150)
PLATE = (240, 48)
PIN = (84, 99)
rep = {}


def tex(name):
    return unreal.load_asset(C.TEX_DST + '/' + name)


def build_marker():
    path = DIR + '/' + NAME
    if not C.E.does_asset_exist(path):
        factory = unreal.WidgetBlueprintFactory()
        factory.set_editor_property('parent_class', unreal.BoarDestinationMarkerWidget)
        C.TOOLS.create_asset(NAME, DIR, unreal.WidgetBlueprint, factory)
    wbp = unreal.load_asset(path)
    C.widget(wbp, unreal.CanvasPanel, 'MarkerRoot', None)
    # 位置はC++が中心で指定するので、本体と矢印は中心揃えにする。
    C.widget(wbp, unreal.CanvasPanel, 'MarkerBody', 'MarkerRoot', (960, 540), BODY, var=True)
    C.anchors(wbp, 'MarkerBody', (0, 0), (0, 0), (0.5, 0.5))
    arrow = C.widget(wbp, unreal.Image, 'MarkerArrow', 'MarkerRoot', (1120, 540), (52, 52), var=True)
    C.anchors(wbp, 'MarkerArrow', (0, 0), (0, 0), (0.5, 0.5))
    C.set_brush(arrow, tex('T_CRT_MarkerArrow'), (52, 52))

    plate = C.widget(wbp, unreal.Image, 'MarkerPlate', 'MarkerBody', (0, 0), PLATE)
    C.set_brush(plate, tex('T_CRT_DataPanel'), (64, 64), box_margin=0.3)
    C.widget(wbp, unreal.TextBlock, 'MarkerLabel', 'MarkerBody', (8, 10), (PLATE[0] - 16, 32), var=True)
    C.text(wbp, 'MarkerLabel', 'ガジェットラボ', 17, (1.0, 0.68, 0.14, 1.0), 'ExtraBold', C.CENTER, shadow=True)
    # ピンの先は本体の下端の中央（C++はここを目的地へ合わせる）。
    pin = C.widget(wbp, unreal.Image, 'MarkerPin', 'MarkerBody', ((BODY[0] - PIN[0]) / 2, BODY[1] - PIN[1] + 4), PIN)
    C.set_brush(pin, tex('T_CRT_MarkerPin'), PIN)
    for name in ('MarkerPlate', 'MarkerLabel', 'MarkerPin', 'MarkerArrow'):
        C.find(wbp, name).set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    C.compile_and_save(wbp)
    return unreal.load_class(None, path + '.' + NAME + '_C')


def add_to_hud(marker_class):
    wbp = unreal.load_asset(HUD)
    root = 'LobbyCanvas'
    C.widget(wbp, marker_class, 'DestinationMarker', root, (0, 0), (0, 0))
    # 画面全体に広げ、マーカーの座標をViewportの座標とそろえる。左上の目的より奥に描く。
    C.anchors(wbp, 'DestinationMarker', (0, 0), (1, 1))
    C.layout(wbp, 'DestinationMarker', (0, 0), (0, 0))
    C.L.set_child_order(wbp, 'DestinationMarker', 0)
    C.find(wbp, 'DestinationMarker').set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.compile_and_save(wbp)
    rep['hud'] = C.L.describe_widget_blueprint(wbp)


try:
    rep['before'] = C.L.describe_widget_blueprint(unreal.load_asset(HUD))
    rep['textures'] = C.import_textures(['T_CRT_MarkerPin', 'T_CRT_MarkerArrow'])
    add_to_hud(build_marker())
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
finally:
    out = C.ROOT / 'Saved/Verification/CRTUI/setup_destination_marker.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(rep, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('COMPLETE setup_destination_marker ok=%s' % rep.get('ok'))
