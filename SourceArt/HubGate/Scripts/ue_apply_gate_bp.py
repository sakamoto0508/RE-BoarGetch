"""Swap the stage entrance frame to SM_HubGate_Stage (headless; run with the editor closed).
Only the FrameMesh component template of BP_StageEntrance_Stage01 changes: mesh, rotation 0, scale 1.
Trigger, portal surface, chevrons, sounds and gameplay logic are untouched. Writes Logs/ue_apply_gate_bp.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BP = '/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01'
MESH = '/Game/REBoarGetch/Levels/Lobby/Meshes/SM_HubGate_Stage'
report = {}
try:
    bp = unreal.load_asset(BP)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    frame = None
    for h in handles:
        obj = lib.get_object(lib.get_data(h))
        if obj and obj.get_name().startswith('FrameMesh'):
            frame = obj
    assert frame, 'FrameMesh template not found'
    report['before'] = {'mesh': frame.get_editor_property('static_mesh').get_path_name(),
                        'rot': str(frame.get_editor_property('relative_rotation')),
                        'scale': str(frame.get_editor_property('relative_scale3d'))}
    frame.set_editor_property('static_mesh', unreal.load_asset(MESH))
    frame.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=0))
    frame.set_editor_property('relative_scale3d', unreal.Vector(1, 1, 1))
    frame.set_editor_property('override_materials', [])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    report['after'] = {'mesh': frame.get_editor_property('static_mesh').get_path_name(),
                       'rot': str(frame.get_editor_property('relative_rotation')),
                       'scale': str(frame.get_editor_property('relative_scale3d'))}
    # Level instance must follow the template (no per-instance override on FrameMesh)
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/REBoarGetch/Levels/Unused/L_Lobby')
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    a = next(x for x in ea.get_all_level_actors() if x.get_actor_label() == 'Stage01_UIEntrance')
    c = next(x for x in a.get_components_by_class(unreal.StaticMeshComponent) if x.get_name().startswith('FrameMesh'))
    report['instance'] = {'mesh': c.get_editor_property('static_mesh').get_path_name(),
                          'scale': str(c.get_editor_property('relative_scale3d'))}
    report['ok'] = True
except Exception:
    report['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_gate_bp.json'), 'w').write(json.dumps(report, indent=1))
unreal.log_warning('[HubGate] bp COMPLETE')
