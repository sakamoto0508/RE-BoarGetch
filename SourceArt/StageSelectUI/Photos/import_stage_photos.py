"""Stage選択の情報パネル小枠に出すステージ写真を取り込み、StageConfig.Photoへ設定する（何度実行しても同じ結果）。Editorを閉じて実行:
  sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/StageSelectUI/Photos/import_stage_photos.py"

- SourceArt/StageSelectUI/Photos/final/T_StagePhoto_Stage0N.png -> /Game/REBoarGetch/UI/StagePreview/T_StagePhoto_Stage0N
  （capture_stage_photos.py で撮影。944×424、小枠 236×106 と同じ比率）
- DA_Stage01Config / DA_Stage02StageConfig の Photo に設定する。
- WBP_LobbyStageSelect_CRT の StagePhotoImageWidgetName を小枠のImage（StageThumbnail）にする。
  表示・非表示はC++が写真の有無で切り替えるので、Image自体は既定のCollapsedのままにする。
Writes Saved/Verification/import_stage_photos.json."""
import json
import traceback
from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
SRC = ROOT / 'SourceArt/StageSelectUI/Photos/final'
DST = '/Game/REBoarGetch/UI/StagePreview'
STAGES = {'Stage01': '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config',
          'Stage02': '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig'}
WIDGET = '/Game/REBoarGetch/BP/WBP/Lobby/WBP_LobbyStageSelect_CRT'
IMAGE = 'StageThumbnail'
E = unreal.EditorAssetLibrary
OUT = {}


def import_textures():
    tasks = []
    for key in STAGES:
        png = SRC / ('T_StagePhoto_%s.png' % key)
        if not png.is_file():
            raise FileNotFoundError(png)
        t = unreal.AssetImportTask()
        t.filename = str(png)
        t.destination_path = DST
        t.destination_name = 'T_StagePhoto_' + key
        t.automated = True
        t.replace_existing = True
        t.save = False
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    result = {}
    for key in STAGES:
        tex = unreal.load_asset('%s/T_StagePhoto_%s' % (DST, key))
        if not tex:
            raise RuntimeError('取り込みに失敗しました: ' + key)
        # 他のStage選択UI画像と同じ設定（非圧縮・Mipなし・UIグループ）。
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property('srgb', True)
        if not E.save_loaded_asset(tex, False):
            raise RuntimeError('保存に失敗しました: ' + tex.get_path_name())
        result[key] = {'path': tex.get_path_name(), 'size': [tex.blueprint_get_size_x(), tex.blueprint_get_size_y()]}
    return result


def assign_photos():
    result = {}
    for key, path in STAGES.items():
        stage = unreal.load_asset(path)
        tex = unreal.load_asset('%s/T_StagePhoto_%s' % (DST, key))
        if str(stage.get_editor_property('stage_id')) != key:
            raise RuntimeError('StageIdが一致しません: %s %s' % (path, stage.get_editor_property('stage_id')))
        if stage.get_editor_property('photo') != tex:
            stage.set_editor_property('photo', tex)
            if not E.save_loaded_asset(stage, False):
                raise RuntimeError('保存に失敗しました: ' + path)
        result[key] = str(stage.get_editor_property('photo'))
    return result


def bind_widget():
    bp = unreal.load_asset(WIDGET)
    cdo = unreal.get_default_object(bp.generated_class())
    if not unreal.BoarUIAuthoringLibrary.find_blueprint_widget(bp, IMAGE):
        raise RuntimeError('%s が見つかりません: %s' % (IMAGE, WIDGET))
    before = str(cdo.get_editor_property('stage_photo_image_widget_name'))
    if before != IMAGE:
        cdo.set_editor_property('stage_photo_image_widget_name', IMAGE)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        if not E.save_loaded_asset(bp, False):
            raise RuntimeError('保存に失敗しました: ' + WIDGET)
    return {'before': before, 'after': str(cdo.get_editor_property('stage_photo_image_widget_name')),
            'thumbnail_widget': str(cdo.get_editor_property('stage_thumbnail_image_widget_name'))}


try:
    OUT['textures'] = import_textures()
    OUT['photos'] = assign_photos()
    OUT['widget'] = bind_widget()
    OUT['status'] = 'COMPLETE'
except Exception:
    OUT['error'] = traceback.format_exc()
    unreal.log_error(OUT['error'])
(ROOT / 'Saved/Verification').mkdir(parents=True, exist_ok=True)
(ROOT / 'Saved/Verification/import_stage_photos.json').write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
unreal.log_warning('[import_stage_photos] %s' % OUT.get('status', 'ERROR'))
