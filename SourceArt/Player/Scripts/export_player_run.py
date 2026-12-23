"""早歩き（build_brisk_walk.py）の左腕の振りの元として、外部アセットの走り A_Player_Run・A_Player_Run_Net をFBXへ書き出す。
外部アセットはGitに含めないので、書き出し先もGit管理外の Saved/PlayerRunExport/ にする（アセット本体は変更しない）。
Editorを閉じて、Git Bashでプロジェクトのルートから実行する：
  Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Player/Scripts/export_player_run.py" """
import unreal, os
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'PlayerRunExport')
os.makedirs(OUT, exist_ok=True)
for n in ('A_Player_Run', 'A_Player_Run_Net'):
    anim = unreal.load_asset('/Game/REBoarGetch/Animation/Imported/' + n)
    assert anim, n + ' not found'
    t = unreal.AssetExportTask()
    t.set_editor_property('object', anim)
    t.set_editor_property('filename', os.path.join(OUT, n + '.fbx'))
    t.set_editor_property('automated', True)
    t.set_editor_property('replace_identical', True)
    t.set_editor_property('prompt', False)
    t.set_editor_property('exporter', unreal.AnimSequenceExporterFBX())
    ok = unreal.Exporter.run_asset_export_task(t)
    assert ok, 'export failed: ' + n
    unreal.log_warning('[RunExport] %s %.4fs -> %s' % (n, anim.get_play_length(), t.filename))
unreal.log_warning('[RunExport] COMPLETE')
