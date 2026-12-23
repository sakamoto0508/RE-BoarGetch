"""タイトル画面（L_Title）のWidget・Controller・GameModeを、正式なタイトル画面の構成へそろえる。

    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/TitleScreen/Scripts/setup_title_screen.py"

- WBP_Title: 親を UBoarTitleWidget にし、ロゴ（T_TitleLogo）と PRESS START、UMG Animation（ロゴ登場・PRESS START の出現・明滅・決定）を作る。
  旧試作のメニュー（ゲーム開始・オンライン・設定・終了）と、そのBlueprint Graphは取り除く。
- BP_PC_Title: 親を ABoarTitlePlayerController にし、Widget・Sequence・遷移先のLobbyを設定する。
- L_Title: GameMode を BP_GM_Title にし、イントロの Auto Play を切る（Controllerが準備後に先頭から再生する）。

何度実行しても同じ結果になる。エディタを閉じてから実行する（開いていると保存できない）。
配置・色・Animationの値はこのファイルの定数にある。エディタで直接調整した場合、再実行するとその変更は上書きされる。
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), 'SourceArt/CRTUI/Scripts'))
import crt_common as C  # noqa: E402

E = unreal.EditorAssetLibrary
L = unreal.BoarUIAuthoringLibrary

WBP_TITLE = '/Game/REBoarGetch/BP/Widget/WBP_Title'
PC_TITLE = '/Game/REBoarGetch/BP/Title/BP_PC_Title'
GM_TITLE = '/Game/REBoarGetch/BP/Title/BP_GM_Title'
TITLE_MAP = '/Game/REBoarGetch/Levels/Title/L_Title'
LOBBY_MAP = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
LOGO_TEXTURE = '/Game/REBoarGetch/UI/Title/T_TitleLogo'
LS_INTRO = '/Game/REBoarGetch/Cinematics/Title/LS_Title_Intro'
LS_LOOP = '/Game/REBoarGetch/Cinematics/Title/LS_Title_IdleLoop'

CANVAS = 'TitleCanvas'
OLD_PROTOTYPE_WIDGETS = ['TitleLogo', 'TitleTagline', 'TitleMenu', 'InputGuide']

# ---- 配置（1920×1080基準のUMG座標。DPI Scaleで解像度に合わせて等倍拡縮される）
LOGO_SIZE = (960, 480)          # ロゴの表示サイズ（px）。T_TitleLogo（2048×1024）と同じ2:1で、画面幅の半分
LOGO_ANCHOR = (0.5, 0.25)       # ロゴの中心（画面に対する割合）。下側は背景の追いかけっこを見せる
PRESS_START_ANCHOR = (0.5, 0.86)  # PRESS STARTの中心（画面に対する割合）
PRESS_START_TEXT = 'PRESS START'
PRESS_START_SIZE = 46           # 文字サイズ（pt）
PRESS_START_LETTER_SPACING = 180  # 字間（1/1000 em）
# 色はリニア値。ロゴの黄色（sRGB #FFD84A）と紺のフチ（sRGB #22306B）に合わせる。
PRESS_START_COLOR = (1.0, 0.686, 0.068, 1.0)
PRESS_START_OUTLINE = 4         # フチの太さ（px）
PRESS_START_OUTLINE_COLOR = (0.016, 0.030, 0.147, 1.0)
PRESS_START_SHADOW_OFFSET = (0, 4)
PRESS_START_SHADOW_COLOR = (0.0, 0.005, 0.03, 0.75)
# 背景の3D画面にはRetroRenderの走査線が掛かるが、UMGには掛からない。UI共通の走査線・ノイズをロゴと文字の形の中だけに重ね、背景には二重に掛けない。
TITLE_CRT_INTENSITY = 0.8       # UI共通のCRTの強さに掛ける倍率（オプションパネルと同じ）

# ---- UMG Animation（(秒, 値) のKey列、Cubic補間）
# ロゴ：勢いよく拡大 → 目標を少し超える → 軽く戻って弾む → 等倍（約0.5秒）
LOGO_ENTRANCE_OPACITY = [(0.0, 0.0), (0.1, 1.0), (0.5, 1.0)]
LOGO_ENTRANCE_SCALE = [(0.0, 0.0), (0.18, 1.12), (0.30, 0.94), (0.40, 1.03), (0.50, 1.0)]
# PRESS START：フェードイン → 1.6秒周期でゆっくり明滅（不透明度は0.35までしか下げない）
PRESS_START_REVEAL_OPACITY = [(0.0, 0.0), (0.3, 1.0)]
PRESS_START_REVEAL_SCALE = [(0.0, 0.9), (0.3, 1.0)]
PRESS_START_BLINK_OPACITY = [(0.0, 1.0), (0.8, 0.35), (1.6, 1.0)]
# 決定：一瞬ふくらんでから消える
PRESS_START_ACCEPTED_OPACITY = [(0.0, 1.0), (0.08, 1.0), (0.35, 0.0)]
PRESS_START_ACCEPTED_SCALE = [(0.0, 1.0), (0.08, 1.12), (0.35, 1.2)]


def keys(pairs):
    return [unreal.Vector2D(t, v) for t, v in pairs]


def reparent(bp, class_path):
    cls = unreal.load_class(None, class_path)
    if cls is None:
        raise C.SetupError('class not found: ' + class_path)
    gen = bp.generated_class()
    if gen is None or not unreal.MathLibrary.class_is_child_of(gen, cls):
        # ReparentBlueprintは戻り値を持たないので、コンパイル後の親クラスで成否を確かめる。
        unreal.BlueprintEditorLibrary.reparent_blueprint(bp, cls)
    # 旧試作のGraph（メニュー操作・OpenLevel・空のBeginPlay/Tick）は新しい親と責務が合わないので消す。
    L.clear_blueprint_graphs(bp)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    gen = bp.generated_class()
    if gen is None or not unreal.MathLibrary.class_is_child_of(gen, cls):
        raise C.SetupError('reparent failed: ' + bp.get_path_name())


def canvas_group(wbp, name):
    """絵とCRT Overlayをまとめ、1つのAnimationで一緒に動かすための入れ物。C++はこの名前で表示を切り替える。"""
    old = L.find_blueprint_widget(wbp, name)
    if old is not None and not isinstance(old, unreal.Overlay) and not L.remove_widget(wbp, name):
        raise C.SetupError('remove failed: ' + name)
    group = C.widget(wbp, unreal.Overlay, name, CANVAS, var=True)
    group.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    group.set_editor_property('render_transform_pivot', unreal.Vector2D(0.5, 0.5))
    return group


def fill_slot(w):
    slot = w.get_editor_property('slot')
    slot.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_FILL)
    slot.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_FILL)


def press_start_text(wbp, cls, name):
    press = C.widget(wbp, cls, name, 'PressStartText')
    C.text(wbp, name, PRESS_START_TEXT, PRESS_START_SIZE, PRESS_START_COLOR, 'dela', C.CENTER, shadow=False)
    font = press.get_editor_property('font')
    font.set_editor_property('letter_spacing', PRESS_START_LETTER_SPACING)
    outline = font.get_editor_property('outline_settings')
    outline.set_editor_property('outline_size', PRESS_START_OUTLINE)
    outline.set_editor_property('outline_color', unreal.LinearColor(*PRESS_START_OUTLINE_COLOR))
    font.set_editor_property('outline_settings', outline)
    press.set_editor_property('font', font)
    press.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    fill_slot(press)
    return press


def setup_widget():
    wbp = unreal.load_asset(WBP_TITLE)
    reparent(wbp, '/Script/REBoarGetch.BoarTitleWidget')

    for name in OLD_PROTOTYPE_WIDGETS:
        if L.find_blueprint_widget(wbp, name) is not None and not L.remove_widget(wbp, name):
            raise C.SetupError('remove failed: ' + name)

    canvas_group(wbp, 'LogoImage')
    logo_texture = unreal.load_asset(LOGO_TEXTURE)
    logo = C.widget(wbp, unreal.Image, 'LogoArt', 'LogoImage')
    C.set_brush(logo, logo_texture, LOGO_SIZE)
    logo.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    fill_slot(logo)
    fill_slot(C.overlay(wbp, 'LogoCRTOverlay', 'LogoImage', None, None, mask=logo_texture, intensity=TITLE_CRT_INTENSITY))
    C.anchors(wbp, 'LogoImage', LOGO_ANCHOR, LOGO_ANCHOR, (0.5, 0.5))
    C.layout(wbp, 'LogoImage', (0, 0), LOGO_SIZE)

    canvas_group(wbp, 'PressStartText')
    press = press_start_text(wbp, unreal.TextBlock, 'PressStartLabel')
    press.set_shadow_offset(unreal.Vector2D(*PRESS_START_SHADOW_OFFSET))
    press.set_shadow_color_and_opacity(unreal.LinearColor(*PRESS_START_SHADOW_COLOR))
    # 同じ文字・フォントを重ね、文字の形の中だけに走査線を描く。
    press_start_text(wbp, unreal.BoarCRTText, 'PressStartCRTText').set_editor_property('intensity_scale', TITLE_CRT_INTENSITY)
    C.anchors(wbp, 'PressStartText', PRESS_START_ANCHOR, PRESS_START_ANCHOR, (0.5, 0.5))
    if not L.set_canvas_slot_layout(wbp, 'PressStartText', unreal.Vector2D(0, 0), unreal.Vector2D(0, 0), True):
        raise C.SetupError('layout failed: PressStartText')

    # 画面全体は入力もFocusも受けない（開始入力はControllerが受ける）。右上のオプションボタン（setup_title_options.py）だけはクリックを受ける。
    root = L.find_blueprint_widget(wbp, 'TitleSafeZone')
    if root is not None:
        root.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)

    anims = [
        ('LogoEntrance', 'LogoImage', LOGO_ENTRANCE_OPACITY, LOGO_ENTRANCE_SCALE),
        ('PressStartReveal', 'PressStartText', PRESS_START_REVEAL_OPACITY, PRESS_START_REVEAL_SCALE),
        ('PressStartBlink', 'PressStartText', PRESS_START_BLINK_OPACITY, []),
        ('PressStartAccepted', 'PressStartText', PRESS_START_ACCEPTED_OPACITY, PRESS_START_ACCEPTED_SCALE),
    ]
    for name, target, opacity, scale in anims:
        if not L.ensure_keyed_animation(wbp, name, target, keys(opacity), keys(scale)):
            raise C.SetupError('animation failed: ' + name)

    C.compile_and_save(wbp)
    unreal.log_warning('[TitleScreen] widget:\n' + L.describe_widget_blueprint(wbp))
    return wbp


def setup_controller(wbp):
    pc = unreal.load_asset(PC_TITLE)
    reparent(pc, '/Script/REBoarGetch.BoarTitlePlayerController')
    d = C.cdo(pc)
    d.set_editor_property('title_widget_class', wbp.generated_class())
    d.set_editor_property('intro_sequence', unreal.load_asset(LS_INTRO))
    d.set_editor_property('background_loop_sequence', unreal.load_asset(LS_LOOP))
    d.set_editor_property('lobby_level', unreal.load_asset(LOBBY_MAP))
    C.compile_and_save(pc)

    gm = C.cdo(unreal.load_asset(GM_TITLE))
    if gm.get_editor_property('player_controller_class') != pc.generated_class() or gm.get_editor_property('default_pawn_class') is not None:
        raise C.SetupError('BP_GM_Title must use BP_PC_Title without a pawn')


def setup_map():
    unreal.EditorLoadingAndSavingUtils.load_map(TITLE_MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not world.get_path_name().startswith(TITLE_MAP):
        raise C.SetupError('opened map is not L_Title: ' + world.get_path_name())
    world.get_world_settings().set_editor_property('default_game_mode', unreal.load_class(None, GM_TITLE + '.BP_GM_Title_C'))

    intro = unreal.load_asset(LS_INTRO)
    found = 0
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LevelSequenceActor):
        if actor.get_sequence() == intro:
            ps = actor.get_editor_property('playback_settings')
            ps.set_editor_property('auto_play', False)
            actor.set_editor_property('playback_settings', ps)
            found += 1
    if found != 1:
        raise C.SetupError('expected one intro LevelSequenceActor, found %d' % found)
    if not unreal.EditorLoadingAndSavingUtils.save_packages([world.get_outermost()], False):
        raise C.SetupError('save failed: ' + TITLE_MAP)


def main():
    wbp = setup_widget()
    setup_controller(wbp)
    setup_map()
    unreal.log_warning('[TitleScreen] COMPLETE setup')


main()
