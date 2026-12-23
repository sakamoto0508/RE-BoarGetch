"""CRT UI Phase C-2：Stage Selectの新画面 WBP_LobbyStageSelect_CRT を作成・更新します。何度実行しても同じ結果になります。

  bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_stageselect.py
  （エディタを閉じた状態で実行。フォントは先に setup_fonts.py で移行済みであること）

旧画面 WBP_LobbyStageSelect は変更しません（比較用）。ステージ入口のBP（BP_StageEntrance_Stage01 / _Redesign）は新画面を開き、
旧画面は DefaultGame.ini の LegacyScreenClasses から Boar.UI.LegacyScreens 1 で開けます。
ジオラマ（Carousel*）は背景と同じ1枚のOverlayで覆い、走査線を統一します（形を歪ませる信号演出は掛けません）。Retainerはヘッダーと情報パネルの小さな範囲だけです。
結果は Saved/Verification/CRTUI/setup_stageselect_result.json。
"""
import json
import pathlib
import sys
import traceback
import unreal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import crt_common as C  # noqa: E402

W = '/Game/REBoarGetch/BP/Widget/'
SS = '/Game/REBoarGetch/UI/StageSelect/'
OUT = {'errors': []}
GLOW = C.DST + '/M_UI_CRT_Glow'
LABEL = (0.72, 0.9, 1.0, 1.0)
WHITE = (0.94, 0.98, 1.0, 1.0)
AMBER = (1.0, 0.58, 0.033, 1.0)


def tex(name):
    return unreal.load_asset(SS + name)


def build_materials():
    # 同じ色の発光を、矢印・出発ボタン・情報パネル・台座など複数の形（各ImageのMask）で使い回す。
    C.make_mi('MI_UI_CRT_Glow_SSAccent', GLOW, vectors={'GlowColor': (1.0, 0.64, 0.10, 1.0)},
              scalars={'GlowIntensity': 1.1, 'BaseGlow': 0.4, 'SweepWidth': 0.14})
    C.make_mi('MI_UI_CRT_Glow_SSScan', GLOW, vectors={'GlowColor': (0.35, 0.88, 1.0, 1.0)},
              scalars={'GlowIntensity': 0.55, 'BaseGlow': 0.12, 'SweepWidth': 0.10})


def group(wbp, children, name, rect_pos, rect_size):
    if not C.L.group_canvas_children(wbp, children, name, unreal.Vector2D(*rect_pos), unreal.Vector2D(*rect_size)):
        raise C.SetupError('group failed: ' + name)


def centered(wbp, name, pos, size):
    """画面中央Anchorの子として配置します（StageSelectRootの既存部品と同じ座標系）。"""
    C.anchors(wbp, name, (0.5, 0.5), (0.5, 0.5), (0, 0))
    C.layout(wbp, name, pos, size)


def build():
    wbp = C.duplicate(W + 'WBP_LobbyStageSelect', W + 'WBP_LobbyStageSelect_CRT')

    # 1) 背景とジオラマの走査線：タイル画像（T_GameOver_CRTTile）をやめ、物理ピクセルに揃う共通Overlayへ。
    #    ジオラマの直後に1枚だけ置き、背景・枠・台座・ジオラマを同じ画面の映像に見せる。ヘッダーと情報パネルは自分のOverlayを持つので、その奥に置く。
    C.find(wbp, 'BackdropGrid').set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.overlay(wbp, 'BackdropCRTOverlay', 'StageSelectRoot', (0, 0), (0, 0), intensity=0.7)  # 主役のジオラマが暗くならないよう、パネル（0.9）より弱く
    C.anchors(wbp, 'BackdropCRTOverlay', (0, 0), (1, 1))
    C.layout(wbp, 'BackdropCRTOverlay', (0, 0), (0, 0))

    # 2) 文字：数字・ステージ番号はDela Gothic One、小さな日本語ラベルは読みやすいM PLUS 1pへ。
    C.text(wbp, 'StageName', None, 19, WHITE, 'ExtraBold', C.CENTER, shadow=True)
    for name in ('TargetLabel', 'CoinLabel', 'BookLabel'):
        C.text(wbp, name, None, 18, LABEL, 'ExtraBold', shadow=False)
    C.text(wbp, 'StageDescription', None, 18, WHITE, 'ExtraBold', shadow=False)
    C.text(wbp, 'Text_StageStatus', None, 21, AMBER, 'ExtraBold', shadow=True)
    for name in ('GuideEnterText', 'GuideEscText'):
        C.text(wbp, name, None, 16, LABEL, 'ExtraBold', shadow=False)
    # ボタンのラベル（入る／戻る）は太いDela Gothic Oneのまま。

    # 3) ヘッダーと情報パネルを、それぞれ1つの受信画面（CRT Screen）にまとめる。ジオラマはRetainerに入れない。
    if C.L.find_blueprint_widget(wbp, 'HeaderGroup') is None:
        group(wbp, ['TitlePlateImage', 'Text_StageNumber', 'StageName'], 'HeaderGroup', (-300, -530), (600, 190))
    if C.L.find_blueprint_widget(wbp, 'InfoGroup') is None:
        group(wbp, ['InfoPanelImage', 'ThumbPlaceholderImage', 'StageThumbnail', 'DescriptionSlash', 'StageDescription',
                    'TargetIcon', 'TargetLabel', 'TargetCount', 'CoinIcon', 'CoinLabel', 'CoinProgressValue',
                    'BookIcon', 'BookLabel', 'BookProgressValue', 'ClearBadge', 'Text_StageStatus'],
              'InfoGroup', (-790, 170), (1580, 180))
    # M PLUS 1pはDela Gothic Oneより行の下側が深いため、プレートの線に掛からないよう少し上げる（グループ中心からの位置）。
    C.layout(wbp, 'StageName', (0, 36), (320, 32))
    C.overlay(wbp, 'HeaderCRTOverlay', 'HeaderGroup', (20, 14), (560, 158), mask=tex('T_SS_TitlePlate'), intensity=0.9)
    C.overlay(wbp, 'InfoCRTOverlay', 'InfoGroup', (16, 10), (1548, 158), mask=tex('T_SS_InfoPanel'), intensity=0.9)
    C.glow(wbp, 'InfoGlow', 'InfoGroup', (16, 10), (1548, 158), C.DST + '/MI_UI_CRT_Glow_SSScan', duration_scale=1.2,
           mask=tex('T_SS_InfoPanel'))
    # チャンネル切替：約0.25秒（Transitionの0.55倍）。文字の多い情報パネルは歪みを弱める。
    C.screen(wbp, 'HeaderGroup', 'HeaderScreen', duration=0.55, distortion=0.8)
    C.screen(wbp, 'InfoGroup', 'InfoScreen', duration=0.55, distortion=0.55)

    # 4) 操作の反応：矢印・出発ボタンはアンバー、ジオラマの台座はシアンの光の走査。
    for name, arrow, pos in (('PreviousArrowGlow', 'T_SS_ArrowLeft', (-660, -220)), ('NextArrowGlow', 'T_SS_ArrowRight', (490, -220))):
        C.glow(wbp, name, 'StageSelectRoot', None, None, C.DST + '/MI_UI_CRT_Glow_SSAccent', duration_scale=1.0, mask=tex(arrow))
        centered(wbp, name, pos, (170, 160))
    C.glow(wbp, 'StartGlow', 'StageSelectRoot', None, None, C.DST + '/MI_UI_CRT_Glow_SSAccent', duration_scale=1.4,
           mask=tex('T_SS_ButtonSelected'))
    centered(wbp, 'StartGlow', (-420, 342), (380, 124))
    C.glow(wbp, 'PedestalGlow', 'StageSelectRoot', None, None, C.DST + '/MI_UI_CRT_Glow_SSScan', duration_scale=1.6,
           mask=tex('T_SS_Pedestal'))
    centered(wbp, 'PedestalGlow', (-540, -70), (1080, 340))
    # 台座の光はジオラマ（Carousel*）より奥、台座画像（背景・Overlay・枠・ヘッダー・ドームの次）の直後に置く。
    # 前回の実行でOverlayがどこにあっても同じ番号になるよう、先にOverlayを末尾へ外してから数える。
    C.L.set_child_order(wbp, 'BackdropCRTOverlay', 99)
    C.L.set_child_order(wbp, 'PedestalGlow', 6)
    # 背景(0)・旧タイル(1)・枠・ヘッダー画像・ドーム・台座(2～5)・台座の光(6)・ジオラマ3枚(7～9)の直後。
    C.L.set_child_order(wbp, 'BackdropCRTOverlay', 10)

    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    d.set_editor_property('show_signal_screen_names', ['HeaderScreen', 'InfoScreen'])
    d.set_editor_property('channel_signal_screen_names', ['HeaderScreen', 'InfoScreen'])
    d.set_editor_property('channel_glow_names', ['InfoGlow', 'PedestalGlow'])
    d.set_editor_property('previous_arrow_glow_name', 'PreviousArrowGlow')
    d.set_editor_property('next_arrow_glow_name', 'NextArrowGlow')
    d.set_editor_property('depart_glow_names', ['StartGlow', 'PedestalGlow'])
    C.compile_and_save(wbp)
    OUT['tree'] = C.L.describe_widget_blueprint(wbp)


def wire_entrances():
    new_cls = unreal.load_class(None, W + 'WBP_LobbyStageSelect_CRT.WBP_LobbyStageSelect_CRT_C')
    for path in ('/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01', '/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01_Redesign'):
        bp = unreal.load_asset(path)
        if bp is None:
            continue
        d = C.cdo(bp)
        before = d.get_editor_property('lobby_widget_class')
        OUT.setdefault('entrances', {})[path] = str(before.get_name() if before else None)
        if before is not None and before.get_name() in ('WBP_LobbyStageSelect_C', 'WBP_LobbyStageSelect_CRT_C'):
            d.set_editor_property('lobby_widget_class', new_cls)
            if not C.E.save_loaded_asset(bp, False):
                raise C.SetupError('save failed: ' + path)


def main():
    build_materials()
    build()
    wire_entrances()


try:
    main()
except Exception:
    OUT['errors'].append(traceback.format_exc())
    unreal.log_error(OUT['errors'][-1])
finally:
    out = C.ROOT / 'Saved/Verification/CRTUI/setup_stageselect_result.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('[CRTStageSelect] COMPLETE errors=%d' % len(OUT['errors']))
