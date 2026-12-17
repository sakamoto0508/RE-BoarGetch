"""Import the wall kit and place it in L_Lobby_Redesign (headless; run with the editor closed). Re-runnable.
Meshes -> /Game/REBoarGetch/Levels/Lobby/Meshes/SM_HubWall_{North,South,East,West}; extra MIs in /Game/REBoarGetch/Levels/Lobby/Materials/HubGate, plus
M_HubScreen_Display / MI_HubScreen_Display (unlit monitor face: dark navy, faint grid, slow scanline, soft vignette)
for the ScreenUI slot.
Actors HubWall_<Side> at the origin, folder Lobby_Visual/HubWalls, no collision. The wall kit now dresses the parapet
itself, so the old primitive dressing (LobbyArt_Ref_Wall* / Ref_End*) is removed from L_Lobby_Redesign only;
the parapet / fall-guard blocking and L_Lobby are not touched.
Writes Logs/ue_apply_walls.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
SIDES = ['North', 'South', 'East', 'West']
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}
REF_DRESSING = ('LobbyArt_Ref_WallPanel', 'LobbyArt_Ref_WallGlow', 'LobbyArt_Ref_WallUpper', 'LobbyArt_Ref_EndPanel',
                'LobbyArt_Ref_EndGlow', 'LobbyArt_Ref_WallPillar')
SCREEN_HLSL = r'''
float2 p = float2(UV.x * Aspect, UV.y);
float2 g = abs(frac(p * Grid) - 0.5);
float grid = max(smoothstep(0.46, 0.5, g.x), smoothstep(0.46, 0.5, g.y));
float s = frac(UV.y + T * Scan);
float scan = exp(-pow((s - 0.5) / 0.035, 2.0));
float fine = 0.92 + 0.08 * sin(UV.y * 420.0);
float vig = smoothstep(0.0, 0.18, UV.x) * smoothstep(0.0, 0.18, 1.0 - UV.x) * smoothstep(0.0, 0.25, UV.y) * smoothstep(0.0, 0.25, 1.0 - UV.y);
float flick = 0.97 + 0.03 * sin(T * 5.3);
float3 c = Base * (0.55 + 0.45 * vig) * fine + Line * (0.16 * grid * vig + 0.22 * scan);
return c * flick * Bright;
'''


def node(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def screen_material():
    path = MAT_DIR + '/M_HubScreen_Display'
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        'M_HubScreen_Display', MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    pins = [('UV', node(m, unreal.MaterialExpressionTextureCoordinate, -900, -200)),
            ('T', node(m, unreal.MaterialExpressionTime, -900, -120)),
            ('Base', node(m, unreal.MaterialExpressionVectorParameter, -900, -40, parameter_name='ScreenColor',
                          default_value=unreal.LinearColor(0.012, 0.045, 0.20, 1.0))),
            ('Line', node(m, unreal.MaterialExpressionVectorParameter, -900, 60, parameter_name='LineColor',
                          default_value=unreal.LinearColor(0.05, 0.45, 1.0, 1.0))),
            ('Grid', node(m, unreal.MaterialExpressionScalarParameter, -900, 160, parameter_name='GridDensity', default_value=9.0)),
            ('Scan', node(m, unreal.MaterialExpressionScalarParameter, -900, 230, parameter_name='ScanlineSpeed', default_value=0.07)),
            ('Bright', node(m, unreal.MaterialExpressionScalarParameter, -900, 300, parameter_name='Brightness', default_value=1.0)),
            ('Aspect', node(m, unreal.MaterialExpressionConstant, -900, 370, r=1.58))]
    custom = node(m, unreal.MaterialExpressionCustom, -500, 0, code=SCREEN_HLSL, description='ScreenDisplay',
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for n, _ in pins:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    custom.set_editor_property('inputs', ins)
    for n, src in pins:
        assert mel.connect_material_expressions(src, '', custom, n), 'pin ' + n
    mel.connect_material_property(custom, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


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


try:
    FLAT = '/Game/ThirdParty/LevelPrototyping/Materials/M_FlatCol'
    mats = {'White': unreal.load_asset(MAT_DIR + '/MI_HubGate_White'),
            'Navy': unreal.load_asset(MAT_DIR + '/MI_HubGate_Navy'),
            'Yellow': unreal.load_asset(MAT_DIR + '/MI_HubGate_Yellow'),
            'NeonBlue': unreal.load_asset(MAT_DIR + '/MI_HubGate_NeonBlue'),
            'PanelWhite': mi('MI_HubGate_PanelWhite', FLAT, {'Base Color': (0.70, 0.76, 0.84)}, {'Roughness': 0.65}),
            'Screen': mi('MI_HubGate_Screen', MAT_DIR + '/M_HubGate_Neon', {'NeonColor': (0.01, 0.07, 0.30)}, {'Intensity': 1.2}),
            'BluePanel': unreal.load_asset(MAT_DIR + '/MI_HubGate_BluePanel'),
            'ScreenUI': mi('MI_HubScreen_Display', screen_material().get_path_name())}
    for side in SIDES:
        name = 'SM_HubWall_' + side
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
        slots = []
        for i, s in enumerate(sm.get_editor_property('static_materials')):
            key = str(s.get_editor_property('material_slot_name'))
            if key in mats:
                sm.set_material(i, mats[key])
            slots.append([key, key in mats])
        sm.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        eal.save_loaded_asset(sm)
        rep[name] = {'slots': slots, 'tris': sm.get_num_triangles(0)}

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}
    rep['removed'] = []
    for lab in [l for l in have if l.startswith(REF_DRESSING)]:
        ea.destroy_actor(have.pop(lab))
        rep['removed'].append(lab)
    for side in SIDES:
        label = 'HubWall_' + side
        a = have.get(label) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
        a.set_actor_label(label)
        a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
        a.set_folder_path('Lobby_Visual/HubWalls')
        c = a.static_mesh_component
        c.set_static_mesh(unreal.load_asset(MESH_DIR + '/SM_HubWall_' + side))
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_editor_property('can_ever_affect_navigation', False)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_walls.json'), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[HubGate] walls apply COMPLETE')
