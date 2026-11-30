"""Export the lobby architecture meshes to SourceArt/HubGate/UEExport (headless, read-only for the project).
Used to measure the walls and to preview the wall kit in Blender. UEExport/ is git-ignored."""
import os, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'UEExport')
os.makedirs(OUT, exist_ok=True)
NAMES = ['SM_L_Lobby_Architecture_Ivory', 'SM_L_Lobby_Architecture_Navy', 'SM_L_Lobby_Architecture_Cyan',
         'SM_L_Lobby_Architecture_Ice', 'SM_L_Lobby_Architecture_Yellow', 'SM_L_Lobby_Architecture_SoftWhite',
         'SM_L_Lobby_CeilingDiffuser']
reg = unreal.AssetRegistryHelpers.get_asset_registry()
for n in NAMES:
    found = reg.get_assets_by_package_name  # placeholder to keep the registry warm
    hits = [a for a in reg.get_assets(unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'StaticMesh')],
                                                     recursive_paths=True, package_paths=['/Game'])) if str(a.asset_name) == n]
    if not hits:
        unreal.log_warning('[HubGate] missing ' + n)
        continue
    sm = hits[0].get_asset()
    t = unreal.AssetExportTask()
    t.set_editor_property('object', sm)
    t.set_editor_property('filename', os.path.join(OUT, n + '.fbx'))
    t.set_editor_property('automated', True)
    t.set_editor_property('replace_identical', True)
    t.set_editor_property('prompt', False)
    t.set_editor_property('exporter', unreal.StaticMeshExporterFBX())
    ok = unreal.Exporter.run_asset_export_task(t)
    unreal.log_warning('[HubGate] export %s %s %s' % (n, ok, sm.get_path_name()))
unreal.log_warning('[HubGate] export COMPLETE')
