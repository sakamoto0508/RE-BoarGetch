"""Floor guidance pass on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
1. Import FBX/SM_HubFloor_Routes -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubFloor (no collision) and place it at the origin
   (HubFloor_Routes, folder Lobby_Visual/HubFloor).
2. StageApproach (walkable collision top z 6) keeps its collision and only loses its visual. The four
   Port_DirectionTile_* lose their visual and their collision: their top (z 11) stood 4 cm above the route plates
   (top z 7), so the character floated over them; without them it stands on the floor / StageApproach like everywhere
   else on the routes.
3. Decorative primitive inlays without collision are removed from this level: LobbyArt_WalkPanel* / WalkEdge*,
   LobbyArt_Hub3_MainGuide* / GadgetPath* / GadgetThreshold* / ArchivePath* / ArchiveThreshold*,
   LobbyArt_GateThresholdMark*, and the earlier HubFloor_Guides actor (its asset stays).
Run ue_apply_plaza.py as well when the plaza mesh changes. Writes Logs/ue_apply_routes.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubFloor', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
HIDE_VISUAL_PREFIX = ('StageApproach', 'Port_DirectionTile_')
NO_COLLISION_PREFIX = ('Port_DirectionTile_',)
REMOVE_PREFIX = ('LobbyArt_WalkPanel', 'LobbyArt_WalkEdge', 'LobbyArt_Hub3_MainGuide', 'LobbyArt_Hub3_GadgetPath',
                 'LobbyArt_Hub3_GadgetThreshold', 'LobbyArt_Hub3_ArchivePath', 'LobbyArt_Hub3_ArchiveThreshold',
                 'LobbyArt_GateThresholdMark', 'HubFloor_Guides')
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}

try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'BluePanel']}
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'FBX', 'SM_HubFloor_Routes.fbx'))
    t.set_editor_property('destination_path', MESH_DIR)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    sd = ui.get_editor_property('static_mesh_import_data')
    sd.set_editor_property('combine_meshes', True)
    sd.set_editor_property('auto_generate_collision', False)
    t.set_editor_property('options', ui)
    tools.import_asset_tasks([t])
    sm = unreal.load_asset(MESH_DIR + '/SM_HubFloor_Routes')
    missing = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        key = str(s.get_editor_property('material_slot_name'))
        if key in mats:
            sm.set_material(i, mats[key])
        else:
            missing.append(key)
    eal.save_loaded_asset(sm)
    rep['import'] = {'tris': sm.get_num_triangles(0), 'missing_slots': missing}

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}

    rep['hidden'] = []
    for lab in [l for l in have if l.startswith(HIDE_VISUAL_PREFIX)]:
        for c in have[lab].get_components_by_class(unreal.StaticMeshComponent):
            c.set_editor_property('visible', False)
            c.set_editor_property('hidden_in_game', True)
            if lab.startswith(NO_COLLISION_PREFIX):
                c.set_collision_profile_name('NoCollision')
                c.set_editor_property('can_ever_affect_navigation', False)
            rep['hidden'].append([lab, str(c.get_collision_enabled())])
    rep['removed'] = []
    for lab in [l for l in have if l.startswith(REMOVE_PREFIX)]:
        ea.destroy_actor(have.pop(lab))
        rep['removed'].append(lab)

    a = have.get('HubFloor_Routes') or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
    a.set_actor_label('HubFloor_Routes')
    a.set_folder_path('Lobby_Visual/HubFloor')
    a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
    c = a.static_mesh_component
    c.set_static_mesh(sm)
    c.set_collision_profile_name('NoCollision')
    c.set_editor_property('can_ever_affect_navigation', False)
    rep['routes_collision'] = str(c.get_collision_enabled())
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_routes.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubRoutes] routes apply COMPLETE')
