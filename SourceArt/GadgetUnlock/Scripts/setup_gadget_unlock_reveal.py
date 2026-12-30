"""ガジェットギア解放演出（WBP_GadgetUnlockReveal_CRT）を作り、研究所の装備画面へ設定します（commandlet、何度実行しても同じ結果）。

  sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/GadgetUnlock/Scripts/setup_gadget_unlock_reveal.py"

前に実行しておくもの：
  node SourceArt/GadgetUnlock/Scripts/make_unlock_textures.js   （T_UI_Unlock_*.png）
  node SourceArt/Audio/Scripts/gen_retro_sfx.js                 （SFX_GadgetLab_*.wav）
  SourceArt/GadgetPortrait/Scripts/setup_gadget_portraits.py    （紹介画像とMI_UI_GadgetPortrait）

見た目は研究所の装備画面（WBP_GadgetLoadout_CRT）と同じ端末です。位置・枠・文字の大きさと色・走査線をそろえます。
Texture・SEは、Assetが無いときと -ImportAssets を付けたときだけ取り込みます。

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
LIST_FRAME = '/Game/REBoarGetch/BP/WBP/Common/WBP_CRTListFrame.WBP_CRTListFrame_C'
WBP_DIR = '/Game/REBoarGetch/BP/WBP/Gameplay'
WBP_NAME = 'WBP_GadgetUnlockReveal_CRT'
LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT'
PORTRAIT_MI = '/Game/REBoarGetch/UI/GadgetPortrait/MI_UI_GadgetPortrait'
PLACEHOLDER = '/Game/REBoarGetch/UI/GadgetPortrait/T_GadgetPortrait_Placeholder'
UNLOCK_GLOW = C.DST + '/MI_UI_CRT_Glow_Unlock'
OUT_DIR = ROOT / 'Saved/Verification/GadgetUnlock'

TEXTURES = ['T_UI_Unlock_Ring', 'T_UI_Unlock_Projector', 'T_UI_Unlock_Beam', 'T_UI_Unlock_Spark']
SOUNDS = ['SFX_GadgetLab_HologramBuild', 'SFX_GadgetLab_UnlockSuccess']

# 端末（1920x1080の中央、装備画面と同じ大きさ）と、その中の配置（端末の左上が原点）。
WIN = (1120, 800)
STAGE = ((48, 118), (1024, 362))     # ガジェットを投影する欄
DETAIL = ((48, 490), (1024, 172))    # 進捗バー → 名前・役割・説明
PORTRAIT = (410, 126, 300, 300)      # x, y, w, h
SPARKS = 10
# 重ねる順（奥から手前）。
ORDER = ['Image_Terminal', 'Image_StagePanel', 'Image_DetailPanel', 'UnlockGlow', 'Text_Caption', 'Text_Heading', 'Text_SubHeading',
         'Image_ProjectorBeam', 'Image_Projector', 'Image_Portrait', 'Progress_Build', 'Image_SuccessRing', 'SparkPanel', 'InfoPanel',
         'ConfirmEntry', 'Text_Guide', 'WindowCRT']
WHITE = (0.94, 0.98, 1.0, 1.0)
LABEL = (0.62, 0.9, 1.0, 1.0)
SUB = (0.55, 0.8, 0.92, 1.0)
CYAN = (0.22, 0.85, 1.0, 1.0)
AMBER = (1.0, 0.62, 0.08, 1.0)
OUT = {'errors': []}


def import_assets(files, dst, ui_texture):
    if '-ImportAssets' not in unreal.SystemLibrary.get_command_line():
        files = [f for f in files if not C.E.does_asset_exist(dst + '/' + f.stem)]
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


def text(wbp, name, parent, value, size, color, face, justify, pos, box, wrap=False, shadow=True):
    known = C.L.find_blueprint_widget(wbp, name) is not None
    C.widget(wbp, unreal.TextBlock, name, parent)
    t = C.text(wbp, name, None if known else value, size, color, face, justify, shadow=shadow, pos=pos, box=box)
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

    # 端末：装備画面と同じ枠。背後の装備画面にちょうど重なる。
    C.widget(wbp, unreal.CanvasPanel, 'Window', 'Root')
    C.anchors(wbp, 'Window', (0.5, 0.5), (0.5, 0.5), (0.5, 0.5))
    C.layout(wbp, 'Window', (0, 0), WIN)
    C.find(wbp, 'Window').set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    for old in ('Image_WindowFill', 'Image_WindowFrame'):
        if C.L.find_blueprint_widget(wbp, old) is not None and not C.L.remove_widget(wbp, old):
            raise C.SetupError('remove failed: ' + old)
    terminal, data = (unreal.load_asset(C.TEX_DST + '/' + n) for n in ('T_CRT_TerminalPanel', 'T_CRT_DataPanel'))
    image(wbp, 'Image_Terminal', 'Window', (0, 0), WIN, terminal, image_size=(320, 320), box=0.2)
    image(wbp, 'Image_StagePanel', 'Window', *STAGE, data, image_size=(96, 96), box=0.3)
    image(wbp, 'Image_DetailPanel', 'Window', *DETAIL, data, image_size=(96, 96), box=0.3)
    # 解放成功のときの面の発光（画面のC++がUnlockのタグで光らせる）。
    glow = C.glow(wbp, 'UnlockGlow', 'Window', *STAGE, UNLOCK_GLOW, mask=data)
    glow.set_editor_property('feedback_tags', ['Unlock'])
    # 面全体を黄色く染めない（白・黄の大きなフラッシュにしない）。成功は見出しの色・リング・粒で伝え、面は薄く短く光らせるだけにする。
    glow.set_editor_property('intensity_scale', 0.3)
    glow.set_editor_property('glow_duration_scale', 0.5)

    text(wbp, 'Text_Caption', 'Window', 'GADGET UNLOCK TERMINAL', 13, LABEL, 'ExtraBold', C.LEFT, (62, 38), (400, 20), shadow=False)
    text(wbp, 'Text_Heading', 'Window', 'ガジェットギア認証中', 30, WHITE, 'dela', C.LEFT, (58, 54), (700, 40))
    text(wbp, 'Text_SubHeading', 'Window', 'ガジェットギア解放', 16, LABEL, 'ExtraBold', C.RIGHT, (700, 74), (360, 26), shadow=False)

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

    bar = C.widget(wbp, unreal.ProgressBar, 'Progress_Build', 'Window', (260, DETAIL[0][1] + DETAIL[1][1] / 2 - 4), (600, 8))
    style = bar.get_editor_property('widget_style')
    bg = style.get_editor_property('background_image')
    bg.set_editor_property('tint_color', unreal.SlateColor(unreal.LinearColor(0.05, 0.16, 0.24, 0.9)))
    style.set_editor_property('background_image', bg)
    bar.set_editor_property('widget_style', style)
    bar.set_fill_color_and_opacity(unreal.LinearColor(*CYAN))
    bar.set_visibility(unreal.SlateVisibility.COLLAPSED)

    ring_size = 360
    image(wbp, 'Image_SuccessRing', 'Window', (px + pw / 2 - ring_size / 2, py + ph / 2 - ring_size / 2), (ring_size, ring_size),
          tex('T_UI_Unlock_Ring'), color=AMBER, image_size=(256, 256))
    C.find(wbp, 'Image_SuccessRing').set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.widget(wbp, unreal.CanvasPanel, 'SparkPanel', 'Window', (px + pw / 2 - 14, py + ph / 2 - 14), (28, 28))
    C.find(wbp, 'SparkPanel').set_visibility(unreal.SlateVisibility.COLLAPSED)
    for i in range(SPARKS):
        image(wbp, 'Image_Spark_%d' % i, 'SparkPanel', (0, 0), (28, 28), tex('T_UI_Unlock_Spark'), color=AMBER, image_size=(64, 64))

    # ガジェット紹介：装備画面の詳細欄と同じ並び。共通の一文は、装備画面の状態の文章と同じ行に出す。
    C.widget(wbp, unreal.CanvasPanel, 'InfoPanel', 'Window', DETAIL[0], (1024, 230))
    C.find(wbp, 'InfoPanel').set_visibility(unreal.SlateVisibility.COLLAPSED)
    text(wbp, 'Text_GadgetName', 'InfoPanel', 'ガジェット', 24, WHITE, 'dela', C.LEFT, (38, 12), (660, 36))
    text(wbp, 'Text_GadgetRole', 'InfoPanel', '探索ギア', 15, AMBER, 'ExtraBold', C.RIGHT, (694, 20), (292, 24), shadow=False)
    text(wbp, 'Text_GadgetDescription', 'InfoPanel', '説明', 15, LABEL, 'Medium', C.LEFT, (38, 54), (948, 108), wrap=True, shadow=False)
    text(wbp, 'Text_UnlockNote', 'InfoPanel', '装備・試用が可能になりました。', 15, LABEL, 'ExtraBold', C.LEFT, (10, 182), (586, 48), shadow=False)

    # 確認ボタン：装備画面の「戻る」と同じ枠・位置。操作表記は最下段だけに出し、キーはC++が入力機器に合わせて入れる。
    btn = C.widget(wbp, unreal.Button, 'Button_Confirm', 'Window') if C.L.find_blueprint_widget(wbp, 'ConfirmEntry') is None \
        else C.find(wbp, 'Button_Confirm')
    btn.set_editor_property('widget_style', C.find(unreal.load_asset(LOADOUT), 'Button_Back').get_editor_property('widget_style'))
    btn.set_visibility(unreal.SlateVisibility.VISIBLE)
    if not C.L.wrap_widget_in_user_widget(wbp, 'Button_Confirm', unreal.load_class(None, LIST_FRAME), 'ConfirmEntry', 'ActionContent'):
        raise C.SetupError('wrap failed: Button_Confirm')
    C.layout(wbp, 'ConfirmEntry', (660, 672), (400, 52))
    C.find(wbp, 'ConfirmEntry').set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.widget(wbp, unreal.TextBlock, 'Text_Confirm', 'Button_Confirm')
    label = C.find(wbp, 'Text_Confirm')
    # 以前はキー名をC++が入れていた。固定の文章になったので、CSVで直した文章は上書きしない。
    C.text(wbp, 'Text_Confirm', '確認' if str(label.get_text()) in ('', 'Text Block', 'Enter  確認') else None, 21, WHITE, 'ExtraBold', C.CENTER)
    label.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    text(wbp, 'Text_Guide', 'Window', 'Enter  確認', 14, SUB, 'Medium', C.LEFT, (60, 730), (1000, 22), shadow=False)

    # 走査線：装備画面と同じ強さで、文字や画像の上から端末の形に重ねる（最前面）。
    C.overlay(wbp, 'WindowCRT', 'Window', (0, 0), WIN, mask=terminal, intensity=0.8).set_editor_property('normal_noise_scale', 1.0)
    for i, name in enumerate(ORDER):
        if not C.L.set_child_order(wbp, name, i):
            raise C.SetupError('order failed: ' + name)

    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    d.set_editor_property('hologram_build_sound', unreal.load_asset(SFX_DST + '/SFX_GadgetLab_HologramBuild'))
    d.set_editor_property('unlock_success_sound', unreal.load_asset(SFX_DST + '/SFX_GadgetLab_UnlockSuccess'))
    # 紹介では画像を投影欄の中央で少し大きくする（説明は下の詳細欄に出るので、左へは寄せない）。
    d.set_editor_property('portrait_intro_offset', unreal.Vector2D(0, 23))
    d.set_editor_property('portrait_intro_scale', 1.12)
    # リングと粒は投影欄からはみ出さない大きさにする。
    d.set_editor_property('success_ring_scale', unreal.Vector2D(0.45, 0.98))
    d.set_editor_property('spark_distance', 160.0)
    C.compile_and_save(wbp)
    OUT['widget'] = C.L.describe_widget_blueprint(wbp)
    return unreal.load_class(None, path + '.' + WBP_NAME + '_C')


def attach_to_loadout(reveal_class):
    wbp = unreal.load_asset(LOADOUT)
    if C.cdo(wbp).get_editor_property('unlock_reveal_class') == reveal_class:
        return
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
