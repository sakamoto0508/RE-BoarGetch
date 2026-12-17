"""Lobby readability pass on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never
opened.
1. Re-imports the meshes whose boar artwork or purpose read badly (build_gate.py, build_walls.py, build_props.py,
   build_floor.py): the plaza floor emblem, the four wall kits (the big wall monitor), the floor guides, the stage
   gate control station (now a mission terminal: "MISSION", the boar in a target reticle, the stage row) and the
   holo emitter (its floating crystal is gone). Every material slot keeps the material it has now and the collision
   settings stay as they are; a slot that is new gets MI_HubGate_<slot>.
2. M_HubHolo_Figure / MI_HubHolo_Figure (translucent, unlit): rim glow and rising scan lines in world space, a faint
   flicker, so a solid mesh reads as a projection; translucent rather than additive so it still shows against the
   white walls.
3. SM_HubFloor_HoloBoar (the game's boar) floats in each projector beam (scaled to 170 cm, z 118 .. 232), side on to the room centre, so the pads
   read as boar hologram displays. No collision, no shadow, no navigation.
Writes Logs/ue_apply_boar_icons.json."""
import os, json, math, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
GATE_MATS, FLOOR_MATS, FLOOR_MESH = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate', '/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor', '/Game/REBoarGetch/Levels/Lobby/Meshes/HubFloor'
REIMPORT = ['SM_HubFloorEmblem', 'SM_HubWall_North', 'SM_HubWall_South', 'SM_HubWall_East', 'SM_HubWall_West',
            'SM_HubFloor_Guides', 'SM_HubProp_GateStation', 'SM_HubFloor_HoloEmitter']
HOLO = 'SM_HubFloor_HoloBoar'
# The mesh is 130 cm long and floats z 90 .. 177 (pivot on the floor); scaled about its pivot it is 170 cm long at
# z 118 .. 232, filling the upper, wider part of the projector beam (r 48 at z 48 .. r 125 at z 235) over the lens.
HOLO_SCALE = 1.31
FIGURE_HLSL = r'''
float f = pow(1.0 - saturate(abs(dot(normalize(N), normalize(V)))), 2.0);
float l = smoothstep(0.15, 0.5, abs(frac(WP.z / Spacing - T * Speed) - 0.5));
float flick = 0.94 + 0.06 * sin(T * 23.0);
return Col * Strength * flick * (0.55 + 0.35 * l + 1.2 * f);
'''
OPACITY_HLSL = r'''
float f = pow(1.0 - saturate(abs(dot(normalize(N), normalize(V)))), 2.0);
float l = smoothstep(0.15, 0.5, abs(frac(WP.z / Spacing - T * Speed) - 0.5));
return saturate(Base + 0.25 * l + 0.6 * f);
'''
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
EA = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rep = {}


def find(name):
    hits = [p for p in eal.list_assets('/Game/REBoarGetch/Levels/Lobby', recursive=True, include_folder=False) if p.split('/')[-1].split('.')[0] == name]
    assert len(hits) == 1, (name, hits)
    return hits[0].split('.')[0]


def reimport(path, fbx, fallback=None):
    exists = eal.does_asset_exist(path)
    keep, flag = {}, None
    if exists:
        sm = unreal.load_asset(path)
        for s in sm.get_editor_property('static_materials'):
            keep[str(s.get_editor_property('material_slot_name'))] = s.get_editor_property('material_interface')
        flag = sm.get_editor_property('body_setup').get_editor_property('collision_trace_flag')
        tris0 = sm.get_num_triangles(0)
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', fbx)
    t.set_editor_property('destination_path', path.rsplit('/', 1)[0])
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
    sm = unreal.load_asset(path)
    slots = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        key = str(s.get_editor_property('material_slot_name'))
        m = keep.get(key) or (fallback or {}).get(key) or unreal.load_asset(GATE_MATS + '/MI_HubGate_' + key)
        if m:
            sm.set_material(i, m)
        slots.append([key, m.get_name() if m else None])
    if flag is not None:
        sm.get_editor_property('body_setup').set_editor_property('collision_trace_flag', flag)
    assert eal.save_asset(path, only_if_is_dirty=False), 'save failed: ' + path
    return {'tris': [tris0 if exists else None, sm.get_num_triangles(0)], 'slots': slots}


def asset(path, cls, factory):
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    d, n = path.rsplit('/', 1)
    return tools.create_asset(n, d, cls, factory)


def node(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def figure_material():
    m = asset(FLOOR_MATS + '/M_HubHolo_Figure', unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    pins = [('WP', lambda x, y: node(m, unreal.MaterialExpressionWorldPosition, x, y)),
            ('N', lambda x, y: node(m, unreal.MaterialExpressionVertexNormalWS, x, y)),
            ('V', lambda x, y: node(m, unreal.MaterialExpressionCameraVectorWS, x, y)),
            ('T', lambda x, y: node(m, unreal.MaterialExpressionTime, x, y)),
            ('Col', lambda x, y: node(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name='FigureColor',
                                      default_value=unreal.LinearColor(0.08, 0.55, 1.0, 1.0))),
            ('Strength', lambda x, y: node(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name='Strength', default_value=6.0)),
            ('Base', lambda x, y: node(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name='BaseOpacity', default_value=0.5)),
            ('Spacing', lambda x, y: node(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name='LineSpacing', default_value=6.0)),
            ('Speed', lambda x, y: node(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name='LineSpeed', default_value=0.6))]
    srcs = [(n, f(-900, -300 + i * 80)) for i, (n, f) in enumerate(pins)]
    custom = node(m, unreal.MaterialExpressionCustom, -450, 0, code=FIGURE_HLSL, description='M_HubHolo_Figure',
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for n, _ in srcs:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    custom.set_editor_property('inputs', ins)
    opac = node(m, unreal.MaterialExpressionCustom, -450, 300, code=OPACITY_HLSL, description='M_HubHolo_Figure opacity',
                output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    opac.set_editor_property('inputs', ins)
    for n, src in srcs:
        assert mel.connect_material_expressions(src, '', custom, n), 'pin ' + n
        assert mel.connect_material_expressions(src, '', opac, n), 'opacity pin ' + n
    assert mel.connect_material_property(custom, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert mel.connect_material_property(opac, '', unreal.MaterialProperty.MP_OPACITY)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    mi = asset(FLOOR_MATS + '/MI_HubHolo_Figure', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', m)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


try:
    rep['reimport'] = {n: reimport(find(n), os.path.join(ROOT, 'FBX', n + '.fbx')) for n in REIMPORT}
    holo_mi = figure_material()
    rep['holo'] = reimport(FLOOR_MESH + '/' + HOLO, os.path.join(ROOT, 'FBX', HOLO + '.fbx'), {'Holo': holo_mi})

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    have = {a.get_actor_label(): a for a in EA.get_all_level_actors()}
    rep['figures'] = []
    for i in range(4):
        if 'HubFloor_Emitter%d' % i not in have:  # the north-west pad's projector made way for the athletic course
            continue
        e = have['HubFloor_Emitter%d' % i].get_actor_location()
        yaw = math.degrees(math.atan2(-e.y, -e.x)) + 90.0  # snout along local +X: this turns its side to the room centre
        lab = 'HubFloor_HoloBoar%d' % i
        a = have.get(lab) or EA.spawn_actor_from_class(unreal.StaticMeshActor, e, unreal.Rotator())
        a.set_actor_label(lab)
        a.set_folder_path('Lobby_Visual/HubFloor')
        a.set_actor_location(unreal.Vector(e.x, e.y, e.z), False, False)
        a.set_actor_scale3d(unreal.Vector(HOLO_SCALE, HOLO_SCALE, HOLO_SCALE))
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yaw), False)
        c = a.static_mesh_component
        c.set_static_mesh(unreal.load_asset(FLOOR_MESH + '/' + HOLO))
        c.set_collision_profile_name('NoCollision')
        c.set_editor_property('can_ever_affect_navigation', False)
        c.set_editor_property('cast_shadow', False)
        rep['figures'].append([lab, [round(e.x), round(e.y), round(e.z)], round(yaw)])
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)  # read back
    rep['readback'] = {a.get_actor_label(): str(a.static_mesh_component.get_collision_enabled()).split('.')[-1].split(':')[0]
                       for a in EA.get_all_level_actors() if a.get_actor_label().startswith('HubFloor_HoloBoar')}
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_boar_icons.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubLobby] boar icons COMPLETE')
