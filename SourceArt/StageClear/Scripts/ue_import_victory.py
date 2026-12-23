"""勝利アニメーション（build_victory.py が書き出した Player_Victory_NetRaise.fbx）をUEへ再Importし、Montageの長さを合わせる。
何度実行しても同じ結果になる。

1. /Game/REBoarGetch/Animation/Player/A_Player_Victory_NetRaise を置き換える（30fps、Root Motion無し、PlayerのSkeleton）。
2. AM_Player_Victory_NetRaise（Slot FullBody）の区間の終端をアニメーションの長さへ合わせる。Blend In/Out・Slotは変えない。
   区間の終端が古い長さのままだと、短くなったアニメーションの後ろで最終フレームを保持する時間が延び、
   演出DirectorがMontageを止める位置（終端 − Blend Out − 0.05秒）もずれる。

Editorを閉じた状態で、Git Bashでプロジェクトのルートから実行する：
  Tools/Verification/run_ue_py.sh "$PWD/SourceArt/StageClear/Scripts/ue_import_victory.py"
"""
import unreal

E = unreal.EditorAssetLibrary
FBX = 'C:/UnrealGames/REBoarGetch/SourceArt/StageClear/Player_Victory_NetRaise.fbx'
DST = '/Game/REBoarGetch/Animation/Player'
ANIM = 'A_Player_Victory_NetRaise'
MONTAGE = DST + '/AM_Player_Victory_NetRaise'
SKEL = '/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE_Skeleton'
FPS = 30
LENGTH = 42 / FPS
"""build_victory.py の DURATION（1.4秒 = 42フレーム）。"""


def log(msg):
    unreal.log_warning('[VictoryImport] ' + msg)


def import_anim():
    t = unreal.AssetImportTask()
    t.filename = FBX
    t.destination_path = DST
    t.destination_name = ANIM
    t.automated = True
    t.replace_existing = True
    t.save = False
    ui = unreal.FbxImportUI()
    ui.import_mesh = False
    ui.import_animations = True
    ui.import_materials = False
    ui.import_textures = False
    ui.import_as_skeletal = True
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    ui.skeleton = unreal.load_asset(SKEL)
    ad = ui.anim_sequence_import_data
    ad.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    ad.set_editor_property('import_bone_tracks', True)
    ad.set_editor_property('remove_redundant_keys', False)
    ad.set_editor_property('use_default_sample_rate', False)
    ad.set_editor_property('custom_sample_rate', FPS)
    t.options = ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    anim = unreal.load_asset(DST + '/' + ANIM)
    assert anim and anim.get_editor_property('skeleton').get_path_name().startswith(SKEL), 'import failed'
    assert abs(anim.get_play_length() - LENGTH) < 0.002, 'length %.4f' % anim.get_play_length()
    anim.set_editor_property('enable_root_motion', False)
    assert E.save_loaded_asset(anim, only_if_is_dirty=False), 'anim not saved'
    log('imported %s (%.4fs)' % (ANIM, anim.get_play_length()))
    return anim


def fit_montage(anim):
    montage = unreal.load_asset(MONTAGE)
    tracks = montage.get_editor_property('slot_anim_tracks')
    for track in tracks:
        anim_track = track.get_editor_property('anim_track')
        segments = anim_track.get_editor_property('anim_segments')
        for seg in segments:
            if seg.get_editor_property('anim_reference') == anim:
                seg.set_editor_property('anim_start_time', 0.0)
                seg.set_editor_property('anim_end_time', anim.get_play_length())
        anim_track.set_editor_property('anim_segments', segments)
        track.set_editor_property('anim_track', anim_track)
    montage.set_editor_property('slot_anim_tracks', tracks)
    assert E.save_loaded_asset(montage, only_if_is_dirty=False), 'montage not saved'
    log('montage %s length=%.4f blend_in=%.2f blend_out=%.2f' % (
        montage.get_name(), montage.get_play_length(), montage.get_editor_property('blend_in').get_editor_property('blend_time'),
        montage.get_editor_property('blend_out').get_editor_property('blend_time')))


unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
try:
    fit_montage(import_anim())
finally:
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
log('COMPLETE')
