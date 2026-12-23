"""Central plaza pass on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
1. Import FBX/SM_HubPlaza_Dais / SM_HubPlaza_Projector -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubPlaza (no collision). The dais field
   uses MI_HubFloor_Tile (slot Floor) so it carries the room's floor tiles.
2. The walkable plaza blocks (CentralPlaza square, Port_PlazaOuter / Inner / CenterDisc / CenterInset) keep their collision; only their
   visuals are hidden. The plaza-only flat colour surfaces (LobbyArt_Surface_Ice / _Yellow) are hidden the same way.
   The three primitive projectors (LobbyArt_Projector* / ProjectorLens*) are removed from this level.
3. Place HubPlaza_Dais at the origin and three HubPlaza_Projector units where the old ones stood, aiming at the centre.
   The boar floor emblem (LobbyArt_FloorEmblem) is lifted so it stays on top of the new deck.
4. BP_StageEntrance_Stage01_Redesign: the six old cyan approach-chevron cubes are hidden (the side portals had theirs
   hidden already). The BP's frame, trigger and transition are untouched.
The hologram (LobbyCentralHologram) is not touched. Writes Logs/ue_apply_plaza.json."""
import os, json, math, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubPlaza', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
STAGE_BP = '/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01_Redesign'
HIDE_VISUAL = ['CentralPlaza', 'Port_PlazaOuter', 'Port_PlazaInner', 'Port_CenterDisc', 'Port_CenterInset', 'LobbyArt_Surface_Ice', 'LobbyArt_Surface_Yellow']
OLD_PROJECTORS = ('LobbyArt_Projector', 'LobbyArt_ProjectorLens')
PROJECTORS = [(125, 0), (-62.5, 108.3), (-62.5, -108.3)]
CENTRE_TOP = 39.8  # dais centre top (SM_HubPlaza_Dais)
EMBLEM_BOTTOM = 33.2  # lift the floor emblem to sit just above the 32.5 / 32.9 deck markings
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


def import_mesh(name, mats):
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'FBX', name + '.fbx'))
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
    sm = unreal.load_asset(MESH_DIR + '/' + name)
    missing = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        key = str(s.get_editor_property('material_slot_name'))
        if key in mats:
            sm.set_material(i, mats[key])
        else:
            missing.append(key)
    eal.save_loaded_asset(sm)
    return {'tris': sm.get_num_triangles(0), 'missing_slots': missing}


def place(ea, have, label, mesh, loc, yaw):
    a = have.get(label) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    a.set_actor_label(label)
    a.set_folder_path('Lobby_Visual/HubPlaza')
    a.set_actor_location(unreal.Vector(*loc), False, False)
    a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yaw), False)
    c = a.static_mesh_component
    c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + mesh))
    c.set_collision_profile_name('NoCollision')
    c.set_editor_property('can_ever_affect_navigation', False)
    have[label] = a
    return str(c.get_collision_enabled())


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'BluePanel']}
    mats['Floor'] = unreal.load_asset('/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor/MI_HubFloor_Tile')
    rep['imports'] = {n: import_mesh(n, mats) for n in ['SM_HubPlaza_Dais', 'SM_HubPlaza_Projector']}

    # stage gate BP: hide the old approach chevrons
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    bp = unreal.load_asset(STAGE_BP)
    rep['bp_hidden'] = []
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if o and o.get_name().startswith('ApproachChevron'):
            o.set_editor_property('visible', False)
            o.set_editor_property('hidden_in_game', True)
            rep['bp_hidden'].append(o.get_name().replace('_GEN_VARIABLE', ''))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert eal.save_loaded_asset(bp, False)

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}

    rep['hidden'] = []
    for lab in HIDE_VISUAL:
        a = have[lab]
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            c.set_editor_property('visible', False)
            c.set_editor_property('hidden_in_game', True)
        rep['hidden'].append([lab, [str(c.get_collision_enabled()) for c in a.get_components_by_class(unreal.StaticMeshComponent)]])
    rep['removed'] = []
    for lab in [l for l in have if l.startswith(OLD_PROJECTORS)]:
        ea.destroy_actor(have.pop(lab))
        rep['removed'].append(lab)

    rep['placed'] = [['HubPlaza_Dais', place(ea, have, 'HubPlaza_Dais', 'SM_HubPlaza_Dais', (0, 0, 0), 0)]]
    for i, (x, y) in enumerate(PROJECTORS):
        yaw = math.degrees(math.atan2(-y, -x))
        rep['placed'].append(['HubPlaza_Projector%d' % i, place(ea, have, 'HubPlaza_Projector%d' % i, 'SM_HubPlaza_Projector', (x, y, CENTRE_TOP), yaw)])

    em = have.get('LobbyArt_FloorEmblem')
    if em:
        o, e = em.get_actor_bounds(False)
        dz = EMBLEM_BOTTOM - (o.z - e.z)
        l = em.get_actor_location()
        em.set_actor_location(unreal.Vector(l.x, l.y, l.z + dz), False, False)
        rep['emblem_dz'] = round(dz, 2)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_plaza.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubPlaza] plaza apply COMPLETE')
