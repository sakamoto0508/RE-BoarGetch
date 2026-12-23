"""ボア個体写真をUEへ取り込み、StageConfigのEncyclopediaPhotoへ設定します。何度実行しても同じ結果になります。

  bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/BoarPhoto/Scripts/ue_setup_boar_photos.py"
EditorとPIEを閉じた状態で、リポジトリのルートから実行します。

1. SourceArt/BoarPhoto/Textures/T_BoarPhoto_<BoarUniqueId>.png を /Game/REBoarGetch/UI/BoarPhoto/ へImportします。
   設定は既存のUI用Texture（T_Result_*）と同じ：UserInterface2D（無圧縮）・UI Group・Mipなし・sRGB。
2. DA_Stage01Config / DA_Stage02StageConfig の BoarSpawnDefinitions を BoarUniqueId で探し、EncyclopediaPhotoへ設定します。
   同じTextureを図鑑・展示選択・リザルトが共通で参照します（画面ごとに複製しません）。
3. 写真の表示枠が正方形でない2か所（図鑑の記録写真、展示カード）で、写真のImageをScaleBox（ScaleToFit）で包みます。
   枠の位置・大きさ・Widget名は変えず、写真を縦横比のまま枠の中央へ収めます（引き伸ばし防止）。
"""
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
TEX_DIR = os.path.join(ROOT, 'SourceArt/BoarPhoto/Textures')
DEST = '/Game/REBoarGetch/UI/BoarPhoto'
CONFIGS = ['/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config', '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig']
IDS = ['Stage01_Boar_001', 'Stage01_Boar_002', 'Stage01_Boar_003',
       'Stage02_Boar_001', 'Stage02_Boar_002', 'Stage02_Boar_003', 'Stage02_Boar_004']
# (Widget Blueprint, 写真のImage, 包むScaleBoxの名前)
FIT_WIDGETS = [
    ('/Game/REBoarGetch/BP/Widget/WBP_BoarEncyclopedia_CRT', 'Image_Photo', 'PhotoFit'),
    ('/Game/REBoarGetch/BP/Widget/WBP_ArchiveBoarCard_CRT', 'Portrait', 'PortraitFit'),
]
EAL = unreal.EditorAssetLibrary
L = unreal.BoarUIAuthoringLibrary


def import_textures():
    tasks = []
    for bid in IDS:
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', os.path.join(TEX_DIR, 'T_BoarPhoto_%s.png' % bid))
        task.set_editor_property('destination_path', DEST)
        task.set_editor_property('destination_name', 'T_BoarPhoto_' + bid)
        task.set_editor_property('replace_existing', True)
        task.set_editor_property('automated', True)
        task.set_editor_property('save', False)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    textures = {}
    for bid in IDS:
        path = '%s/T_BoarPhoto_%s' % (DEST, bid)
        tex = unreal.load_asset(path)
        assert tex is not None, 'import failed: ' + path
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('srgb', True)
        EAL.save_loaded_asset(tex, False)
        textures[bid] = tex
        unreal.log_warning('[BoarPhoto] texture %s %dx%d' % (path, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
    return textures


def assign_photos(textures):
    assigned = set()
    for path in CONFIGS:
        config = unreal.load_asset(path)
        defs = list(config.get_editor_property('boar_spawn_definitions'))
        changed = False
        for d in defs:
            bid = str(d.get_editor_property('boar_unique_id'))
            tex = textures.get(bid)
            if tex is None:
                continue
            assigned.add(bid)
            current = d.get_editor_property('encyclopedia_photo')
            if current is None or current.get_path_name() != tex.get_path_name():
                d.set_editor_property('encyclopedia_photo', tex)
                changed = True
            unreal.log_warning('[BoarPhoto] %s %s -> %s' % (path, bid, tex.get_path_name()))
        if changed:
            config.set_editor_property('boar_spawn_definitions', defs)
            EAL.save_loaded_asset(config, False)
    missing = set(IDS) - assigned
    assert not missing, 'no StageConfig entry for ' + ', '.join(sorted(missing))


def fit_photo_widgets():
    for path, image, wrapper in FIT_WIDGETS:
        bp = unreal.load_asset(path)
        assert L.wrap_widget(bp, image, unreal.ScaleBox, wrapper, False), 'wrap failed: %s %s' % (path, image)
        box = L.find_blueprint_widget(bp, wrapper)
        box.set_editor_property('stretch', unreal.Stretch.SCALE_TO_FIT)
        box.set_editor_property('stretch_direction', unreal.StretchDirection.BOTH)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        EAL.save_loaded_asset(bp, False)
        unreal.log_warning('[BoarPhoto] %s: %s wrapped in ScaleBox %s' % (path, image, wrapper))


fit_photo_widgets()
assign_photos(import_textures())
unreal.log_warning('[BoarPhoto] COMPLETE')
