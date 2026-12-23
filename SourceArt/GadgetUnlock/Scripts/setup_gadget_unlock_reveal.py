"""ガジェットギア解放演出（WBP_GadgetUnlockReveal_CRT）を作り、研究所の装備画面へ設定します（commandlet、何度実行しても同じ結果）。

  sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/GadgetUnlock/Scripts/setup_gadget_unlock_reveal.py"

前に実行しておくもの：
  node SourceArt/GadgetUnlock/Scripts/make_unlock_textures.js   （T_UI_Unlock_*.png）
  node SourceArt/Audio/Scripts/gen_retro_sfx.js                 （SFX_GadgetLab_*.wav）
  SourceArt/GadgetPortrait/Scripts/setup_gadget_portraits.py    （紹介画像とMI_UI_GadgetPortrait）

演出の進行・入力・SEの再生はC++（UBoarGadgetUnlockRevealWidget）が持ち、ここでは部品の配置と既定値だけを決めます。
部品の名前はC++が探す名前と同じにします。時間・色・強さはWBPのClass Defaultsで調整できます。
結果：Saved/Verification/GadgetUnlock/setup_gadget_unlock_reveal.json
"""
import json
import pathlib
import sys
import traceback
import unreal

ROOT = pathlib.Path(unreal.Paths.project_dir()).resolve()
sys.path.insert(0, str(ROOT / 'SourceArt/CRTUI/Scripts'))
import crt_common as C  # noqa: E402

SRC = ROOT / 'SourceArt/GadgetUnlock'
TEX_DST = '/Game/REBoarGetch/UI/GadgetUnlock/Textures'
SFX_SRC = ROOT / 'SourceArt/Audio/Retro/GadgetLab'
SFX_DST = '/Game/REBoarGetch/Art/Audio/GadgetLab'
WBP_DIR = '/Game/REBoarGetch/BP/WBP/Gameplay'
WBP_NAME = 'WBP_GadgetUnlockReveal_CRT'
LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT'
PORTRAIT_MI = '/Game/REBoarGetch/UI/GadgetPortrait/MI_UI_GadgetPortrait'
PLACEHOLDER = '/Game/REBoarGetch/UI/GadgetPortrait/T_GadgetPortrait_Placeholder'
UNLOCK_GLOW = C.DST + '/MI_UI_CRT_Glow_Unlock'
OUT_DIR = ROOT / 'Saved/Verification/GadgetUnlock'

TEXTURES = ['T_UI_Unlock_Frame', 'T_UI_Unlock_Ring', 'T_UI_Unlock_Projector', 'T_UI_Unlock_Beam', 'T_UI_Unlock_Spark']
SOUNDS = ['SFX_GadgetLab_HologramBuild', 'SFX_GadgetLab_UnlockSuccess']

# ウィンドウ（1920x1080の中央）と、その中の配置（ウィンドウの左上が原点）。
WIN = (1100, 620)
PORTRAIT = (400, 175, 300, 300)  # x, y, w, h（中心 550, 325）
SPARKS = 10
WHITE = (1.0, 1.0, 1.0, 1.0)
CYAN = (0.22, 0.85, 1.0, 1.0)
YELLOW = (1.0, 0.72, 0.12, 1.0)
OUT = {'errors': []}


def import_assets(files, dst, ui_texture):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', str(f))
        t.set_editor_property('destination_path', dst)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('automated', True)
        t.set_editor_property('save', False)
        tasks.append(t)
    C.TOOLS.import_asset_tasks(tasks)
    result = {}
    for f in files:
        path = dst + '/' + f.stem
        asset = unreal.load_asset(path)
        if asset is None:
            raise C.SetupError('import failed: ' + path)
        if ui_texture:
            asset.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
            asset.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
            asset.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            asset.set_editor_property('never_stream', True)
            asset.set_editor_property('srgb', True)
        result[f.stem] = C.E.save_loaded_asset(asset, False)
    return result


def tex(name):
    return unreal.load_asset(TEX_DST + '/' + name)


def image(wbp, name, parent, pos, size, texture=None, color=WHITE, image_size=None, box=None, hit=False):
    img = C.widget(wbp, unreal.Image, name, parent, pos, size)
    if texture is not None:
        C.set_brush(img, texture, image_size or size, box)
    img.set_color_and_opacity(unreal.LinearColor(*color))
    img.set_visibility(unreal.SlateVisibility.VISIBLE if hit else unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    return img


def text(wbp, name, parent, value, size, color, face, justify, pos, box, wrap=False):
    C.widget(wbp, unreal.TextBlock, name, parent)
    t = C.text(wbp, name, value, size, color, face, justify, shadow=True, pos=pos, box=box)
    t.set_editor_property('auto_wrap_text', wrap)
    if wrap:
        # 長い説明でも枠の外へ描かない（折り返し、枠の高さで切る）。
        t.set_editor_property('clipping', unreal.WidgetClipping.CLIP_TO_BOUNDS)
    t.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    return t


def build_widget():
    path = WBP_DIR + '/' + WBP_NAME
    if not C.E.does_asset_exist(path):
        factory = unreal.WidgetBlueprintFactory()
        factory.set_editor_property('parent_class', unreal.BoarGadgetUnlockRevealWidget)
        C.TOOLS.create_asset(WBP_NAME, WBP_DIR, unreal.WidgetBlueprint, factory)
    wbp = unreal.load_asset(path)
    C.widget(wbp, unreal.CanvasPanel, 'Root', None)

    # 背景の暗転：画面全体。表示中はマウスを受け止め、背後の研究所UIを押させない。
    image(wbp, 'Backdrop', 'Root', (0, 0), (0, 0), color=(0.0, 0.005, 0.015, 1.0), hit=True)
    C.anchors(wbp, 'Backdrop', (0, 0), (1, 1))
    C.layout(wbp, 'Backdrop', (0, 0), (0, 0))

    # 認証ウィンドウ（画面中央）。
    C.widget(wbp, unreal.CanvasPanel, 'Window', 'Root')
    C.anchors(wbp, 'Window', (0.5, 0.5), (0.5, 0.5), (0.5, 0.5))
    C.layout(wbp, 'Window', (0, 0), WIN)
    C.find(wbp, 'Window').set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    image(wbp, 'Image_WindowFill', 'Window', (0, 0), WIN, color=(0.008, 0.024, 0.055, 0.94))
    C.overlay(wbp, 'WindowCRT', 'Window', (0, 0), WIN, intensity=0.8)
    image(wbp, 'Image_WindowFrame', 'Window', (-6, -6), (WIN[0] + 12, WIN[1] + 12), tex('T_UI_Unlock_Frame'),
          color=CYAN, image_size=(256, 256), box=0.25)
    # 解放成功のときの面の発光（画面のC++がUnlockのタグで光らせる）。
    glow = C.glow(wbp, 'UnlockGlow', 'Window', (0, 0), WIN, UNLOCK_GLOW)
    glow.set_editor_property('feedback_tags', ['Unlock'])
    # 面全体を黄色く染めない（白・黄の大きなフラッシュにしない）。成功は枠の色・リング・粒で伝え、面は薄く短く光らせるだけにする。
    glow.set_editor_property('intensity_scale', 0.3)
    glow.set_editor_property('glow_duration_scale', 0.5)

    text(wbp, 'Text_Heading', 'Window', 'ガジェットギア認証中', 38, CYAN, 'dela', C.CENTER, (0, 34), (WIN[0], 56))
    text(wbp, 'Text_SubHeading', 'Window', 'ガジェットギア解放', 22, WHITE, 'ExtraBold', C.CENTER, (0, 94), (WIN[0], 34))

    # 投影：光の柱 → 投影台 → 紹介画像 → 成功のリング・粒の順に重ねる。
    px, py, pw, ph = PORTRAIT
    image(wbp, 'Image_ProjectorBeam', 'Window', (px - 10, py + 10), (pw + 20, ph + 10), tex('T_UI_Unlock_Beam'),
          color=CYAN, image_size=(256, 512))
    image(wbp, 'Image_Projector', 'Window', (px - 45, py + ph - 52), (pw + 90, 110), tex('T_UI_Unlock_Projector'),
          color=CYAN, image_size=(512, 160))
    portrait = C.widget(wbp, unreal.BoarGadgetPortraitImage, 'Image_Portrait', 'Window', (px, py), (pw, ph))
    portrait.set_editor_property('portrait_material', unreal.load_asset(PORTRAIT_MI))
    portrait.set_editor_property('placeholder_texture', unreal.load_asset(PLACEHOLDER))
    portrait.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    C.set_brush(portrait, unreal.load_asset(PLACEHOLDER), (pw, ph))

    bar = C.widget(wbp, unreal.ProgressBar, 'Progress_Build', 'Window', (px, py + ph + 72), (pw, 8))
    style = bar.get_editor_property('widget_style')
    bg = style.get_editor_property('background_image')
    bg.set_editor_property('tint_color', unreal.SlateColor(unreal.LinearColor(0.05, 0.16, 0.24, 0.9)))
    style.set_editor_property('background_image', bg)
    bar.set_editor_property('widget_style', style)
    bar.set_fill_color_and_opacity(unreal.LinearColor(*CYAN))
    bar.set_visibility(unreal.SlateVisibility.COLLAPSED)

    ring_size = 360
    image(wbp, 'Image_SuccessRing', 'Window', (px + pw / 2 - ring_size / 2, py + ph / 2 - ring_size / 2), (ring_size, ring_size),
          tex('T_UI_Unlock_Ring'), color=YELLOW, image_size=(256, 256))
    C.find(wbp, 'Image_SuccessRing').set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.widget(wbp, unreal.CanvasPanel, 'SparkPanel', 'Window', (px + pw / 2 - 14, py + ph / 2 - 14), (28, 28))
    C.find(wbp, 'SparkPanel').set_visibility(unreal.SlateVisibility.COLLAPSED)
    for i in range(SPARKS):
        image(wbp, 'Image_Spark_%d' % i, 'SparkPanel', (0, 0), (28, 28), tex('T_UI_Unlock_Spark'), color=YELLOW, image_size=(64, 64))

    # ガジェット紹介（右側）：名前・役割・説明・共通の一文。
    C.widget(wbp, unreal.CanvasPanel, 'InfoPanel', 'Window', (560, 150), (500, 370))
    C.find(wbp, 'InfoPanel').set_visibility(unreal.SlateVisibility.COLLAPSED)
    text(wbp, 'Text_GadgetName', 'InfoPanel', 'ガジェット', 36, WHITE, 'dela', C.LEFT, (0, 0), (500, 52))
    text(wbp, 'Text_GadgetRole', 'InfoPanel', '探索ギア', 20, YELLOW, 'ExtraBold', C.LEFT, (2, 58), (500, 30))
    text(wbp, 'Text_GadgetDescription', 'InfoPanel', '説明', 22, (0.86, 0.95, 1.0, 1.0), 'Medium', C.LEFT, (2, 102), (496, 196),
         wrap=True)
    text(wbp, 'Text_UnlockNote', 'InfoPanel', '装備・試用が可能になりました。', 20, CYAN, 'ExtraBold', C.LEFT, (2, 316), (496, 30))

    # 確認ボタン（右下）。キーの表記はC++が入力機器に合わせて入れる。
    btn = C.widget(wbp, unreal.Button, 'Button_Confirm', 'Window', (WIN[0] - 330, WIN[1] - 84), (290, 56))
    style = btn.get_editor_property('widget_style')
    for state, alpha in (('normal', 0.75), ('hovered', 1.0), ('pressed', 1.0)):
        b = style.get_editor_property(state)
        b.set_editor_property('resource_object', tex('T_UI_Unlock_Frame'))
        b.set_editor_property('draw_as', unreal.SlateBrushDrawType.BOX)
        b.set_editor_property('margin', unreal.Margin(0.25, 0.25, 0.25, 0.25))
        b.set_editor_property('image_size', C.vec(256, 256))
        b.set_editor_property('tint_color', unreal.SlateColor(unreal.LinearColor(YELLOW[0], YELLOW[1], YELLOW[2], alpha)))
        style.set_editor_property(state, b)
    btn.set_editor_property('widget_style', style)
    btn.set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.widget(wbp, unreal.TextBlock, 'Text_Confirm', 'Button_Confirm')
    C.text(wbp, 'Text_Confirm', 'Enter  確認', 22, WHITE, 'ExtraBold', C.CENTER, shadow=True)
    C.find(wbp, 'Text_Confirm').set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)

    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    d.set_editor_property('hologram_build_sound', unreal.load_asset(SFX_DST + '/SFX_GadgetLab_HologramBuild'))
    d.set_editor_property('unlock_success_sound', unreal.load_asset(SFX_DST + '/SFX_GadgetLab_UnlockSuccess'))
    C.compile_and_save(wbp)
    OUT['widget'] = C.L.describe_widget_blueprint(wbp)
    return unreal.load_class(None, path + '.' + WBP_NAME + '_C')


def attach_to_loadout(reveal_class):
    wbp = unreal.load_asset(LOADOUT)
    C.cdo(wbp).set_editor_property('unlock_reveal_class', reveal_class)
    C.compile_and_save(wbp)
    OUT['loadout'] = str(C.cdo(wbp).get_editor_property('unlock_reveal_class'))


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    try:
        OUT['textures'] = import_assets([SRC / 'Textures' / (n + '.png') for n in TEXTURES], TEX_DST, True)
        OUT['sounds'] = import_assets([SFX_SRC / (n + '.wav') for n in SOUNDS], SFX_DST, False)
        attach_to_loadout(build_widget())
    except Exception as e:  # noqa: BLE001
        OUT['errors'].append('%s\n%s' % (e, traceback.format_exc()))
    (OUT_DIR / 'setup_gadget_unlock_reveal.json').write_text(json.dumps(OUT, ensure_ascii=False, indent=2), encoding='utf-8')
    unreal.log_warning('[GadgetUnlockSetup] COMPLETE errors=%d' % len(OUT['errors']))


main()
