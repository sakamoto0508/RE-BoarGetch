"""Stage選択の静止画を取り込み、StageConfig.Thumbnailへ設定する（何度実行しても同じ結果）。Editorを閉じて実行:
  sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/StageSelectUI/Thumbnails/import_stage_thumbnails.py"

- SourceArt/StageSelectUI/Thumbnails/T_StageThumbnail_Stage0N.png -> /Game/REBoarGetch/UI/StagePreview/T_StageThumbnail_Stage0N
  （make_thumbnails.js export で作る。1024×768 RGBA、ジオラマのRender Targetと同じ大きさ・比率）
- DA_Stage01Config / DA_Stage02StageConfig の Thumbnail に設定する。
- WBP_LobbyStageSelect_CRT の StageThumbnailImageWidgetName を空にする。Mission Dataの小枠（236×106）は
  ジオラマの有無に関係なくThumbnailを引き伸ばして出すため使わず、静止画はジオラマを表示できないカードだけに出す。
  小枠のImage（StageThumbnail）は既定で非表示にし、ステージ写真（StageConfig.Photo）の表示は import_stage_photos.py が設定する。
Writes Saved/Verification/import_stage_thumbnails.json."""
import json
import traceback
from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
SRC = ROOT / 'SourceArt/StageSelectUI/Thumbnails'
DST = '/Game/REBoarGetch/UI/StagePreview'
STAGES = {'Stage01': '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config',
          'Stage02': '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig'}
WIDGET = '/Game/REBoarGetch/BP/WBP/Lobby/WBP_LobbyStageSelect_CRT'
E = unreal.EditorAssetLibrary
OUT = {}


def import_textures():
    tasks = []
    for key in STAGES:
        png = SRC / ('T_StageThumbnail_%s.png' % key)
        if not png.is_file():
            raise FileNotFoundError(png)
        t = unreal.AssetImportTask()
        t.filename = str(png)
        t.destination_path = DST
        t.destination_name = 'T_StageThumbnail_' + key
        t.automated = True
        t.replace_existing = True
        t.save = False
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    result = {}
    for key in STAGES:
        tex = unreal.load_asset('%s/T_StageThumbnail_%s' % (DST, key))
        if not tex:
            raise RuntimeError('取り込みに失敗しました: ' + key)
        # StageSelectのUI部品と同じ設定。1.5M画素未満なので非圧縮にして、ジオラマのRender Targetと同じ見え方を保つ。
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


def assign_thumbnails():
    result = {}
    for key, path in STAGES.items():
        stage = unreal.load_asset(path)
        tex = unreal.load_asset('%s/T_StageThumbnail_%s' % (DST, key))
        if str(stage.get_editor_property('stage_id')) != key:
            raise RuntimeError('StageIdが一致しません: %s %s' % (path, stage.get_editor_property('stage_id')))
        stage.set_editor_property('thumbnail', tex)
        if not E.save_loaded_asset(stage, False):
            raise RuntimeError('保存に失敗しました: ' + path)
        result[key] = str(stage.get_editor_property('thumbnail'))
    return result


def disable_info_panel_thumbnail():
    bp = unreal.load_asset(WIDGET)
    cdo = unreal.get_default_object(bp.generated_class())
    before = str(cdo.get_editor_property('stage_thumbnail_image_widget_name'))
    # C++が参照しなくなった小枠のImageは、Brushが空のまま白い矩形として残るため、従来どおり畳んで「NO IMAGE」を見せる。
    image = unreal.BoarUIAuthoringLibrary.find_blueprint_widget(bp, 'StageThumbnail')
    if not image:
        raise RuntimeError('StageThumbnail が見つかりません: ' + WIDGET)
    visibility_before = str(image.get_visibility())
    changed = False
    if before != 'None':
        cdo.set_editor_property('stage_thumbnail_image_widget_name', 'None')
        changed = True
    if image.get_visibility() != unreal.SlateVisibility.COLLAPSED:
        image.set_visibility(unreal.SlateVisibility.COLLAPSED)
        changed = True
    if changed:
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        if not E.save_loaded_asset(bp, False):
            raise RuntimeError('保存に失敗しました: ' + WIDGET)
    return {'before': before, 'after': str(cdo.get_editor_property('stage_thumbnail_image_widget_name')),
            'visibility_before': visibility_before, 'visibility_after': str(image.get_visibility())}


try:
    OUT['textures'] = import_textures()
    OUT['thumbnails'] = assign_thumbnails()
    OUT['widget'] = disable_info_panel_thumbnail()
    OUT['status'] = 'COMPLETE'
except Exception:
    OUT['error'] = traceback.format_exc()
    unreal.log_error(OUT['error'])
(ROOT / 'Saved/Verification').mkdir(parents=True, exist_ok=True)
(ROOT / 'Saved/Verification/import_stage_thumbnails.json').write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
unreal.log_warning('[import_stage_thumbnails] %s' % OUT.get('status', 'ERROR'))
