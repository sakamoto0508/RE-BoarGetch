"""ボアレーダー・アミの姿勢確認用に、Playerの既存アニメーションをFBXへ書き出す（アセットは変更しない）。
外部アセットを含むため、書き出し先はGit管理外の Saved/RadarAnimExport/ にする。
Editorを閉じて、Git Bashでプロジェクトのルートから実行する：
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Radar/Scripts/export_player_anims_for_radar.py"
"""
import os, unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'RadarAnimExport')
os.makedirs(OUT, exist_ok=True)
ANIMS = [
    '/Game/REBoarGetch/Animation/Imported/A_Player_Idle',
    '/Game/REBoarGetch/Animation/Imported/A_Player_Walk',
    '/Game/REBoarGetch/Animation/Imported/A_Player_Run',
    '/Game/REBoarGetch/Animation/Imported/A_Player_JumpStart',
    '/Game/REBoarGetch/Animation/Imported/A_Player_FallLoop',
    '/Game/REBoarGetch/Animation/Imported/A_Player_DoubleJump',
    '/Game/REBoarGetch/Animation/Imported/A_Player_Land',
    '/Game/REBoarGetch/Animation/Imported/A_Player_NetSwing',
    '/Game/REBoarGetch/Animation/Imported/A_Player_Walk_Net',
    '/Game/REBoarGetch/Animation/Imported/A_Player_Run_Net',
    '/Game/REBoarGetch/Animation/Player/Locomotion/A_Player_BriskWalk',
    '/Game/REBoarGetch/Animation/Player/Locomotion/A_Player_BriskWalk_Net',
    '/Game/REBoarGetch/Animation/Player/AirNetDrop/A_Player_AirNetDrop_Anticipation',
    '/Game/REBoarGetch/Animation/Player/AirNetDrop/A_Player_AirNetDrop_Swing',
    '/Game/REBoarGetch/Animation/Player/AirNetDrop/A_Player_AirNetDrop_DropLoop',
    '/Game/REBoarGetch/Animation/Player/AirNetDrop/A_Player_AirNetDrop_Land',
]
for path in ANIMS:
    anim = unreal.load_asset(path)
    assert anim, path + ' not found'
    n = path.split('/')[-1]
    t = unreal.AssetExportTask()
    t.set_editor_property('object', anim)
    t.set_editor_property('filename', os.path.join(OUT, n + '.fbx'))
    t.set_editor_property('automated', True)
    t.set_editor_property('replace_identical', True)
    t.set_editor_property('prompt', False)
    t.set_editor_property('exporter', unreal.AnimSequenceExporterFBX())
    ok = unreal.Exporter.run_asset_export_task(t)
    assert ok, 'export failed: ' + n
    unreal.log_warning('[RadarAnimExport] %s %.4fs' % (n, anim.get_play_length()))
unreal.log_warning('[RadarAnimExport] COMPLETE')
