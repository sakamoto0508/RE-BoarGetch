"""Lobby floor pass on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
1. Materials (new): /Game/REBoarGetch/Levels/Lobby/Materials/HubFloor/
     M_HubFloor_Tile / MI_HubFloor_Tile   lit floor: 300 cm world-aligned tiles, thin pale-blue seams, small navy plates
                                          at the seam crossings, a faint per-tile tint and a few pale-blue accent tiles
     M_HubHolo_Beam / MI_HubHolo_Beam     additive, unlit, two-sided light cone: fades upward, scrolling scan lines and
                                          one rising band
2. Meshes: FBX/SM_HubFloor_ProjectorPad / _HoloEmitter / _HoloBeam -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubFloor.
3. Level (copy only): the white floor actors (LobbyFloor, LobbyArt_Ref_Surface_Ivory, LobbyArt_Surface_Ivory) get MI_HubFloor_Tile
   as a per-actor override (the shared MI_Hub_White asset is not changed). Each of the four sunken equipment beds gets
   a projector pad (fitted to the bed's navy surface, kept clear of the wall skirting), the emitter and the beam;
   the bed's CRT terminal moves from the bed centre to the far edge of the pad, facing the room centre.
   All new actors have no collision (like the other lobby props), so walking and navigation are unchanged.
   ue_apply_props.py later picks the final CRT spot on each pad; run it again after re-running this script.
-HubFloorMaterialOnly rebuilds only the two materials and their instances (no meshes, no level changes).
Writes Logs/ue_apply_floor.json."""
import os, json, math, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
MAT_DIR, GATE_MATS, MESH_DIR = '/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate', '/Game/REBoarGetch/Levels/Lobby/Meshes/HubFloor'
MESHES = ['SM_HubFloor_ProjectorPad', 'SM_HubFloor_HoloEmitter', 'SM_HubFloor_HoloBeam']
FLOOR_ACTORS = ['LobbyFloor', 'LobbyArt_Ref_Surface_Ivory', 'LobbyArt_Surface_Ivory']  # LobbyFloor is the main walkable floor (z 0)
PAD_INRADIUS = 300 * math.cos(math.radians(22.5))  # SM_HubFloor_ProjectorPad, flat sides on the axes
LIMIT_X, LIMIT_Y = 1745, 1440  # keep pads in front of the wall skirting
RIM = 95  # the bed's white rim foot lies 75..95 cm outside its navy (Grass) surface
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}

TILE_HLSL = r'''
float2 p = WP.xy;
float2 f = frac(p / Tile + 0.5) * Tile;
float2 e = min(f, Tile - f);
// edges are softened over one screen pixel (fwidth, in cm), so the thin seams do not break up into crawling dots
// at a distance; once a seam is thinner than a pixel it fades towards the floor colour instead of aliasing
float aa = max(max(fwidth(p.x), fwidth(p.y)), 0.05);
float seam = 1.0 - smoothstep(Seam * 0.5 - aa, Seam * 0.5 + aa, min(e.x, e.y));
seam *= saturate(Seam / (2.0 * aa));
float plate = 1.0 - smoothstep(Plate * 0.5 - aa, Plate * 0.5 + aa, max(e.x, e.y));
float2 cell = floor(p / Tile + 0.5);
float h = frac(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453);
float3 c = Base * (0.975 + 0.04 * h);
c = lerp(c, Accent, step(0.88, h) * 0.55);
c = lerp(c, SeamCol, seam);
c = lerp(c, PlateCol, plate);
return c;
'''
BEAM_HLSL = r'''
float h = 1.0 - UV.y;
float fade = pow(saturate(1.0 - h), 1.6) * smoothstep(0.0, 0.05, h);
float lines = smoothstep(0.25, 0.45, abs(frac(h * Lines - T * Speed) - 0.5));
float band = exp(-pow((frac(h - T * 0.12) - 0.5) / 0.05, 2.0));
float ribs = 0.75 + 0.25 * pow(abs(cos(UV.x * 3.14159 * 16.0)), 12.0);
return Col * Strength * fade * ribs * (0.18 + 0.30 * lines + 0.9 * band);
'''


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


def custom_material(path, code, pins, out_type, setup, outputs):
    """pins: [(pin, expression factory(m, x, y))]; outputs: [(MaterialProperty, expression or 'custom')]."""
    m = asset(path, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    setup(m)
    srcs = [(n, f(m, -900, -300 + i * 80)) for i, (n, f) in enumerate(pins)]
    custom = node(m, unreal.MaterialExpressionCustom, -450, 0, code=code, description=path.split('/')[-1], output_type=out_type)
    ins = []
    for n, _ in srcs:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    custom.set_editor_property('inputs', ins)
    for n, src in srcs:
        assert mel.connect_material_expressions(src, '', custom, n), 'pin ' + n
    for prop, src in outputs:
        assert mel.connect_material_property(custom if src == 'custom' else src(m), '', prop)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def vec(name, c):
    return lambda m, x, y: node(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                                default_value=unreal.LinearColor(c[0], c[1], c[2], 1.0))


def sca(name, v):
    return lambda m, x, y: node(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)


def instance(name, parent):
    path = MAT_DIR + '/' + name
    mi = asset(path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', parent)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def build_materials():
    base = (0.86, 0.89, 0.93)
    white = unreal.load_asset('/Game/REBoarGetch/Levels/Lobby/Materials/MI_Hub_White')
    try:
        c = mel.get_material_instance_vector_parameter_value(white, 'Base Color')
        if c.r + c.g + c.b > 0.3:
            base = (c.r, c.g, c.b)
    except Exception:
        pass
    rep['tile_base'] = [round(v, 3) for v in base]
    tile = custom_material(
        MAT_DIR + '/M_HubFloor_Tile', TILE_HLSL,
        [('WP', lambda m, x, y: node(m, unreal.MaterialExpressionWorldPosition, x, y)),
         ('Tile', sca('TileSize', 300.0)), ('Seam', sca('SeamWidth', 4.0)), ('Plate', sca('PlateSize', 20.0)),
         ('Base', vec('BaseColor', base)), ('Accent', vec('AccentColor', (0.70, 0.80, 0.93))),
         ('SeamCol', vec('SeamColor', (0.48, 0.58, 0.75))), ('PlateCol', vec('PlateColor', (0.03, 0.07, 0.24)))],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3, lambda m: None,
        [(unreal.MaterialProperty.MP_BASE_COLOR, 'custom'),
         (unreal.MaterialProperty.MP_ROUGHNESS, lambda m: node(m, unreal.MaterialExpressionScalarParameter, -300, 300,
                                                                parameter_name='Roughness', default_value=0.55))])

    def beam_setup(m):
        m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)
        m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
        m.set_editor_property('two_sided', True)
    beam = custom_material(
        MAT_DIR + '/M_HubHolo_Beam', BEAM_HLSL,
        [('UV', lambda m, x, y: node(m, unreal.MaterialExpressionTextureCoordinate, x, y)),
         ('T', lambda m, x, y: node(m, unreal.MaterialExpressionTime, x, y)),
         ('Col', vec('BeamColor', (0.08, 0.55, 1.0))), ('Strength', sca('Strength', 3.0)),
         ('Lines', sca('LineCount', 18.0)), ('Speed', sca('LineSpeed', 0.35))],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3, beam_setup,
        [(unreal.MaterialProperty.MP_EMISSIVE_COLOR, 'custom')])
    return instance('MI_HubFloor_Tile', tile), instance('MI_HubHolo_Beam', beam)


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
    slots = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        key = str(s.get_editor_property('material_slot_name'))
        if key in mats:
            sm.set_material(i, mats[key])
        slots.append([key, key in mats])
    eal.save_loaded_asset(sm)
    return {'slots': slots, 'tris': sm.get_num_triangles(0)}


def world_points(actor):
    c = actor.static_mesh_component
    xf = c.get_world_transform()
    out = []
    for s in range(c.static_mesh.get_num_sections(0)):
        v = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(c.static_mesh, 0, s)[0]
        out += [unreal.MathLibrary.transform_location(xf, p) for p in v]
    return out


try:
    tile_mi, beam_mi = build_materials()
    if '-HubFloorMaterialOnly' in unreal.SystemLibrary.get_command_line():
        for p in (MAT_DIR + '/M_HubFloor_Tile', MAT_DIR + '/MI_HubFloor_Tile', MAT_DIR + '/M_HubHolo_Beam', MAT_DIR + '/MI_HubHolo_Beam'):
            assert eal.save_asset(p, only_if_is_dirty=False), 'save failed: ' + p
        raise StopIteration
    mats = {k: unreal.load_asset(GATE_MATS + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite']}
    mats['Holo'] = beam_mi
    rep['imports'] = {n: import_mesh(n, mats) for n in MESHES}

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}

    rep['floor_override'] = []
    for lab in FLOOR_ACTORS:
        c = have[lab].static_mesh_component
        before = [m.get_path_name().split('/')[-1] if m else None for m in c.get_materials()]
        for i in range(len(before)):
            c.set_material(i, tile_mi)
        rep['floor_override'].append([lab, before])

    grass = [p for p in world_points(have['LobbyArt_Surface_Grass']) if p.z > 10]
    rep['pads'] = []
    for i in range(4):
        crt = have['HubProp_CRT_Bed%d' % i]
        # search around the pad once it exists (the CRT moves off the bed centre on the first run)
        g = (have.get('HubFloor_Pad%d' % i) or crt).get_actor_location()
        pts = [p for p in grass if math.hypot(p.x - g.x, p.y - g.y) < 520]
        x0, x1 = min(p.x for p in pts), max(p.x for p in pts)
        y0, y1 = min(p.y for p in pts), max(p.y for p in pts)
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        hx, hy = (x1 - x0) / 2 + RIM, (y1 - y0) / 2 + RIM
        # each axis covers the bed's rim (the old beds are stretched octagons)
        sx, sy = hx / PAD_INRADIUS, hy / PAD_INRADIUS
        if abs(cx) + sx * PAD_INRADIUS > LIMIT_X:
            shift = abs(cx) + sx * PAD_INRADIUS - LIMIT_X
            cx -= math.copysign(shift, cx)
        if abs(cy) + sy * PAD_INRADIUS > LIMIT_Y:
            shift = abs(cy) + sy * PAD_INRADIUS - LIMIT_Y
            cy -= math.copysign(shift, cy)
        spec = [('HubFloor_Pad%d' % i, 'SM_HubFloor_ProjectorPad', (sx, sy, 1.0)),
                ('HubFloor_Emitter%d' % i, 'SM_HubFloor_HoloEmitter', (1.0, 1.0, 1.0)),
                ('HubFloor_Beam%d' % i, 'SM_HubFloor_HoloBeam', (1.0, 1.0, 1.0))]
        for label, mesh, scale in spec:
            a = have.get(label) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(cx, cy, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
            a.set_actor_label(label)
            a.set_folder_path('Lobby_Visual/HubFloor')
            a.set_actor_location(unreal.Vector(cx, cy, 0), False, False)
            a.set_actor_scale3d(unreal.Vector(*scale))
            c = a.static_mesh_component
            c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + mesh))
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            c.set_editor_property('can_ever_affect_navigation', False)
            if mesh.endswith('Beam'):
                c.set_editor_property('cast_shadow', False)
            have[label] = a
        # CRT terminal: far side of the pad (away from the room centre), facing the room centre
        L = math.hypot(cx, cy)
        ux, uy = cx / L, cy / L
        reach = 1.0 / math.hypot(ux / (sx * PAD_INRADIUS), uy / (sy * PAD_INRADIUS)) - 75
        crt.set_actor_location(unreal.Vector(cx + ux * reach, cy + uy * reach, 26), False, False)
        crt.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=math.degrees(math.atan2(-uy, -ux))), False)
        rep['pads'].append({'bed': i, 'centre': [round(cx), round(cy)], 'grass_half': [round(hx - RIM), round(hy - RIM)],
                            'scale': [round(sx, 3), round(sy, 3)], 'crt': [round(cx + ux * reach), round(cy + uy * reach)]})
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except StopIteration:
    rep['ok'] = True
    rep['material_only'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_floor.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubFloor] floor apply COMPLETE')
