"""Lobby art pass on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
1. Import / reimport: SM_HubProp_* (5), SM_HubFloor_Guides, SM_HubWall_* (4) + MI_HubGate_BluePanel / _LightPanel.
2. Remove from the level only (assets untouched): the four free-standing plaza columns with their energy sleeves and
   decorative lines (60 actors), and the garden nature (32 actors). The garden beds stay and turn into navy
   equipment platforms (grass material -> MI_HubGate_Navy).
3. Place: wall consoles / lockers / power units, a CRT terminal on each former garden bed, ceiling light units at the
   existing atrium lights, the floor guides.
4. Lighting: dimmer sky light, warmer and slightly stronger atrium fill, spot lights on the hologram, gate and side pads.
Writes Logs/ue_apply_artpass.json (removed labels, placed transforms, light changes)."""
import os, json, math, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
FLAT = '/Game/ThirdParty/LevelPrototyping/Materials/M_FlatCol'
MESHES = ['SM_HubProp_WallConsole', 'SM_HubProp_CRTTerminal', 'SM_HubProp_PowerUnit', 'SM_HubProp_Locker',
          'SM_HubProp_CeilingLight', 'SM_HubFloor_Guides', 'SM_HubWall_North', 'SM_HubWall_South', 'SM_HubWall_East', 'SM_HubWall_West']
COLUMN_XY = [(-650, -610), (-650, 610), (650, -610), (650, 610)]
COLUMN_PREFIX = ('Port_Column', 'LobbyArt_Energy_', 'LobbyArt_Ref_ColumnLine')
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {'removed': [], 'placed': [], 'lights': []}


def mi(name, parent, vectors=None, scalars=None):
    path = MAT_DIR + '/' + name
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    m.set_editor_property('parent', unreal.load_asset(parent))
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(m, k, unreal.LinearColor(*v, 1.0))
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(m, k, v)
    mel.update_material_instance(m)
    eal.save_loaded_asset(m)
    return m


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
    sm.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    eal.save_loaded_asset(sm)
    b = sm.get_bounding_box()
    return {'tris': sm.get_num_triangles(0), 'missing_slots': missing,
            'bounds': [[round(b.min.x), round(b.min.y), round(b.min.z)], [round(b.max.x), round(b.max.y), round(b.max.z)]]}


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'Screen']}
    mats['BluePanel'] = mi('MI_HubGate_BluePanel', FLAT, {'Base Color': (0.04, 0.22, 0.70)}, {'Roughness': 0.6})
    mats['LightPanel'] = mi('MI_HubGate_LightPanel', MAT_DIR + '/M_HubGate_Neon', {'NeonColor': (1.0, 0.96, 0.88)}, {'Intensity': 2.5})
    if eal.does_asset_exist(MAT_DIR + '/MI_HubCeil_Light'):  # pendant diffusers (built by ue_apply_ceiling.py)
        mats['CeilLight'] = unreal.load_asset(MAT_DIR + '/MI_HubCeil_Light')
    if eal.does_asset_exist(MAT_DIR + '/MI_HubScreen_Display'):  # monitor faces (built by ue_apply_walls.py)
        mats['ScreenUI'] = unreal.load_asset(MAT_DIR + '/MI_HubScreen_Display')
    rep['imports'] = {n: import_mesh(n, mats) for n in MESHES}

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = ea.get_all_level_actors()

    # garden bed centres (before the nature is removed) -> where the CRT terminals go
    beds = {}
    for a in actors:
        if str(a.get_folder_path()).endswith('Garden'):
            idx = ''.join(ch for ch in a.get_actor_label().replace('LobbyArt_', '') if ch.isdigit())[:1]
            l = a.get_actor_location()
            beds.setdefault(idx, []).append((l.x, l.y))
    rep['beds'] = {k: [round(sum(p[0] for p in v) / len(v)), round(sum(p[1] for p in v) / len(v))] for k, v in beds.items()}

    for a in actors:
        lab, l = a.get_actor_label(), a.get_actor_location()
        near = any(abs(l.x - x) < 120 and abs(l.y - y) < 120 for x, y in COLUMN_XY)
        if (near and lab.startswith(COLUMN_PREFIX)) or str(a.get_folder_path()).endswith('Garden'):
            rep['removed'].append(lab)
            ea.destroy_actor(a)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}
    grass = have.get('LobbyArt_Surface_Grass')
    if grass:
        c = grass.static_mesh_component
        rep['grass_slots_before'] = [m.get_path_name() if m else None for m in c.get_materials()]
        for i in range(len(c.get_materials())):
            c.set_material(i, mats['Navy'])

    def place(label, mesh, loc, yaw, folder='Lobby_Visual/HubProps'):
        a = have.get(label) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        a.set_actor_label(label)
        a.set_actor_location(unreal.Vector(*loc), False, False)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yaw), False)
        a.set_folder_path(folder)
        c = a.static_mesh_component
        c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + mesh))
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_editor_property('can_ever_affect_navigation', False)
        have[label] = a
        rep['placed'].append([label, mesh, list(loc), yaw])

    # walls: E (+Y) faces -Y -> yaw -90, W (-Y) -> yaw 90, S (-X) -> yaw 0; backs 45 cm off the wall plane
    place('HubProp_Console_E', 'SM_HubProp_WallConsole', (-1150, 1445, 0), -90)
    place('HubProp_Locker_E', 'SM_HubProp_Locker', (1100, 1445, 0), -90)
    place('HubProp_Power_E', 'SM_HubProp_PowerUnit', (1520, 1445, 0), -90)
    place('HubProp_Console_W', 'SM_HubProp_WallConsole', (1150, -1445, 0), 90)
    place('HubProp_Locker_W', 'SM_HubProp_Locker', (-1100, -1445, 0), 90)
    place('HubProp_Power_W', 'SM_HubProp_PowerUnit', (-1520, -1445, 0), 90)
    place('HubProp_Power_S1', 'SM_HubProp_PowerUnit', (-1745, -450, 0), 0)
    place('HubProp_Power_S2', 'SM_HubProp_PowerUnit', (-1745, 450, 0), 0)
    for k, (bx, by) in sorted(rep['beds'].items()):
        place('HubProp_CRT_Bed%s' % k, 'SM_HubProp_CRTTerminal', (bx, by, 12), round(math.degrees(math.atan2(-by, -bx))))
    for x in (-900, 900):
        for y in (-650, 650):
            place('HubProp_CeilingLight_%d_%d' % (x, y), 'SM_HubProp_CeilingLight', (x, y, 1600), 0)
    place('HubFloor_Guides', 'SM_HubFloor_Guides', (0, 0, 0), 0, folder='Lobby_Visual/HubFloor')

    # lighting
    for a in ea.get_all_level_actors():
        if isinstance(a, unreal.SkyLight):
            sc = a.get_component_by_class(unreal.SkyLightComponent)
            rep['lights'].append(['sky', sc.get_editor_property('intensity'), 0.7])
            sc.set_editor_property('intensity', 0.7)
        if isinstance(a, unreal.RectLight) and a.get_actor_label().startswith('Architecture_AtriumFill'):
            lc = a.get_component_by_class(unreal.RectLightComponent)
            rep['lights'].append([a.get_actor_label(), lc.get_editor_property('intensity'), 1000.0, str(lc.get_editor_property('intensity_units'))])
            lc.set_editor_property('intensity', 1000.0)
            lc.set_light_color(unreal.LinearColor(1.0, 0.95, 0.88, 1.0))

    def spot(label, loc, target, intensity, cone, color=(1.0, 0.97, 0.92)):
        a = have.get(label) or ea.spawn_actor_from_class(unreal.SpotLight, unreal.Vector(*loc), unreal.Rotator())
        a.set_actor_label(label)
        a.set_folder_path('Lobby_Visual/HubLights')
        a.set_actor_location(unreal.Vector(*loc), False, False)
        a.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(unreal.Vector(*loc), unreal.Vector(*target)), False)
        lc = a.get_component_by_class(unreal.SpotLightComponent)
        lc.set_editor_property('intensity_units', unreal.LightUnits.CANDELAS)
        lc.set_editor_property('intensity', intensity)
        lc.set_editor_property('outer_cone_angle', cone)
        lc.set_editor_property('inner_cone_angle', cone * 0.6)
        lc.set_editor_property('attenuation_radius', 2600.0)
        lc.set_light_color(unreal.LinearColor(*color, 1.0))
        have[label] = a
        rep['lights'].append([label, list(loc), list(target), intensity, cone])

    spot('HubLight_Spot_Hologram', (0, 0, 1500), (0, 0, 200), 900.0, 22.0)
    spot('HubLight_Spot_Gate', (300, 0, 1450), (1210, 0, 380), 900.0, 26.0)
    spot('HubLight_Spot_PadLeft', (0, -900, 1450), (0, -1210, 0), 500.0, 24.0, (0.85, 0.92, 1.0))
    spot('HubLight_Spot_PadRight', (0, 900, 1450), (0, 1210, 0), 500.0, 24.0, (0.85, 0.92, 1.0))
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_artpass.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGate] artpass COMPLETE')
