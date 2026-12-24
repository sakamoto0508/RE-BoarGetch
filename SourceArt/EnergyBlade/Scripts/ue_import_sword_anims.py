"""剣の構え・攻撃・移動中の右腕のアニメーション（build_sword_anims.py と build_sword_carry_anims.py の書き出し）をUEへImportする。何度実行しても同じ結果になる。
Animation/ にある A_Player_Sword_*.fbx を /Game/REBoarGetch/Animation/Player/Sword へ、50fps・Root Motion なしで取り込むだけで、
ABP_Player・Montage・ガジェットの Blueprint には触らない。

Editorを閉じた状態で、Git Bashでプロジェクトのルートから実行する：
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/EnergyBlade/Scripts/ue_import_sword_anims.py"
結果：SourceArt/EnergyBlade/Logs/ue_import_sword_anims.json
"""
import glob, json, os, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DST = '/Game/REBoarGetch/Animation/Player/Sword'
SKEL = '/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE_Skeleton'
FPS = 50
out = {'error': None, 'anims': {}}


def import_anim(path):
    name = os.path.splitext(os.path.basename(path))[0]
    ui = unreal.FbxImportUI()
    ui.import_mesh = ui.import_materials = ui.import_textures = False
    ui.import_animations = ui.import_as_skeletal = True
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    ui.skeleton = unreal.load_asset(SKEL)
    ad = ui.anim_sequence_import_data
    for k, v in dict(animation_length=unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME, import_bone_tracks=True,
                     remove_redundant_keys=False, use_default_sample_rate=False, custom_sample_rate=FPS).items():
        ad.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = path.replace('\\', '/'), DST, name
    t.automated, t.replace_existing, t.save, t.options = True, True, False, ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    anim = unreal.load_asset(DST + '/' + name)
    assert anim and anim.get_editor_property('skeleton').get_path_name().startswith(SKEL), 'import failed: ' + name
    anim.set_editor_property('enable_root_motion', False)
    assert unreal.EditorAssetLibrary.save_loaded_asset(anim, only_if_is_dirty=False), 'save failed: ' + name
    out['anims'][name] = round(anim.get_play_length(), 4)


try:
    files = sorted(glob.glob(os.path.join(ROOT, 'Animation', 'A_Player_Sword_*.fbx')))
    assert files, 'no FBX'
    for f in files:
        import_anim(f)
except Exception:
    out['error'] = traceback.format_exc()
with open(os.path.join(ROOT, 'Logs', 'ue_import_sword_anims.json'), 'w') as fp:
    json.dump(out, fp, indent=1)
unreal.log_warning('[SwordAnim] COMPLETE ' + json.dumps(out))
