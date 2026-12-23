"""Shared portal field for the lobby gates (headless; run with the editor closed). Re-runnable.
Creates / rebuilds:
  /Game/REBoarGetch/Levels/Lobby/Materials/HubPortal/M_HubPortal_Field          master: Translucent, Unlit, Two Sided
  /Game/REBoarGetch/Levels/Lobby/Materials/HubPortal/MI_HubPortal_Field_Default  the instance the gates use
  /Game/REBoarGetch/Levels/Lobby/Meshes/HubGates/SM_HubPortal_Field              arch plane (FBX/SM_HubPortal_Field.fbx)
and points the PortalSurface component of the three redesign gate BPs at it
(BP_StageEntrance_Stage01_Redesign, BP_Portal_ToGadgetLab_Redesign, BP_Portal_ToArchive_Redesign).
-HubPortalMaterialOnly rebuilds only the master and the instance (the mesh and the gate BPs are left as they are).
Gate frames, triggers and transition logic are not touched; the original BPs are not opened.

The pattern is one Custom node driven by UV0 (the arch spans U/V 0..1, aspect 1.25):
a bright blue body, arch mask + rim from the UV distance to the arch edge, a brighter base, a fine scrolling grid
(anti-aliased, about 23 cm cells on the stage gate) whose cells light up and flicker like pixels, data streams: in
about two thirds of the grid columns a bright packet with a fading tail climbs cell by cell, so the field reads as the
player being broken into data and sent upward; horizontal rings drifting upward, one scanline, sparse particles, a soft
centre glow, a gentle pulse.
Outside the node: Fresnel adds a little rim at grazing angles, Depth Fade softens where the field meets the gate.
Writes Logs/ue_build_portal_material.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Materials/HubPortal'
MESH_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGates'
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
# name: default (scalars) — the values the gates start with
SCALARS = {'EmissiveStrength': 5.0, 'Opacity': 0.85, 'GridDensity': 22.0, 'GridScrollSpeed': 0.04, 'ScanlineSpeed': 0.06,
           'ParticleDensity': 14.0, 'RimGlowStrength': 1.8, 'DepthFadeStrength': 10.0, 'DistortionAmount': 0.012,
           'RingIntensity': 0.9, 'PulseSpeed': 0.35, 'StreamIntensity': 1.3, 'StreamSpeed': 1.0, 'CellLightChance': 0.08}
BASE_COLOR = (0.12, 0.65, 1.0)
MATERIAL_ONLY = '-HubPortalMaterialOnly' in unreal.SystemLibrary.get_command_line()
GATES = {  # BP: (field location z, yaw, scale) — opening bottom is 20 cm above each gate's floor pivot
    '/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01_Redesign': (-130 + 20, 0, 1.0),
    '/Game/REBoarGetch/BP/Lobby/BP_Portal_ToGadgetLab_Redesign': (-140 + 20, -90, 0.8),
    '/Game/REBoarGetch/BP/Lobby/BP_Portal_ToArchive_Redesign': (-140 + 20, 90, 0.8),
}
HLSL = r'''
float2 p = float2(UV.x - 0.5, (1.0 - UV.y) * Aspect);
float2 c = float2(0.0, Aspect - 0.5);
// distance to the side / top edge only: the field runs straight down into the gate base
float d = (p.y < c.y) ? 0.5 - abs(p.x) : 0.5 - length(p - c);
d = max(d, 0.0);
float mask = saturate(d * 60.0);
float rim = exp(-d * 14.0);
float n = sin(p.x * 9.0 + T * 0.6) * sin(p.y * 7.0 - T * 0.45);
float2 q = p + Distortion * float2(n, 0.5 * n);
float2 cc = (q - float2(0.0, Aspect * 0.45)) * float2(1.0, 0.85);
float core = exp(-dot(cc, cc) * 5.0);
float2 gq = q * GridDensity + float2(0.0, -T * GridScroll);
float2 g = abs(frac(gq) - 0.5);
float2 lw = 0.05 + fwidth(gq);  // line half-width in cells, widened by the pixel footprint so the fine grid does not shimmer
float2 gl = saturate(1.0 - (0.5 - g) / lw);
float gridLine = max(gl.x, gl.y);
float2 cell = floor(gq);
// cells that light up and flicker like pixels
float hc = frac(sin(dot(cell + floor(T * 2.0 + cell.x * 0.37), float2(127.1, 311.7))) * 43758.5453);
float holo = step(1.0 - CellChance, hc) * (0.6 + 0.4 * sin(T * 9.0 + hc * 30.0));
// data streams: a packet climbing each lit column cell by cell, with a fading tail below it
float colH = frac(sin(cell.x * 91.7 + 3.1) * 43758.5453);
float head = T * (3.0 + 5.0 * colH) * StreamSpeed + colH * 57.0;
float dy = frac((head - cell.y) / 16.0) * 16.0;
float stream = exp(-dy * 0.42) * step(0.33, colH);
float inner = 1.0 - smoothstep(0.30, 0.5, max(g.x, g.y));
stream *= inner;
float s = frac(q.y / Aspect - T * ScanSpeed);
float scan = exp(-pow((s - 0.03) / 0.012, 2.0));
float rings = 0.0;
for (int i = 0; i < 3; i++)
{
    float t = frac(T * 0.035 + i / 3.0);
    float yi = 0.05 + t * (Aspect - 0.25);
    float e = length(float2(q.x / 0.40, (q.y - yi) / 0.045));
    rings += exp(-pow((e - 1.0) * 10.0, 2.0)) * sin(t * 3.14159);
}
float2 pc = q * PartDensity;
pc.y -= T * 0.6;
float2 pcell = floor(pc);
float2 pf = frac(pc) - 0.5;
float h1 = frac(sin(dot(pcell, float2(127.1, 311.7))) * 43758.5453);
float h2 = frac(sin(dot(pcell + 17.3, float2(269.5, 183.3))) * 43758.5453);
float2 off = (float2(h1, h2) - 0.5) * 0.6;
float spark = smoothstep(0.09, 0.0, length(pf - off)) * step(0.72, h1) * (0.6 + 0.4 * sin(T * 3.0 + h2 * 40.0));
float pulse = 0.85 + 0.15 * sin(T * Pulse * 6.2831);
float3 hi = lerp(Col, float3(1.0, 1.0, 1.0), 0.55);
float bottom = exp(-p.y * 5.0);
// a deep blue body (high alpha) so the bright room does not wash the field out; lines and light layers on top
float3 emis = Col * (0.24 + 0.5 * core + 0.42 * gridLine + 0.8 * holo + 0.35 * bottom) * pulse
            + hi * (rim * Rim + 1.4 * spark + 0.6 * scan + Ring * rings + Stream * stream);
float alpha = mask * saturate(0.66 + 0.15 * core + 0.15 * gridLine + 0.25 * holo + 0.3 * rim * Rim + spark + 0.2 * scan + 0.4 * Ring * rings + 0.3 * stream);
return float4(emis, alpha);
'''
rep = {}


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


def build_master():
    m = asset(MAT_DIR + '/M_HubPortal_Field', unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided', True)
    uv = node(m, unreal.MaterialExpressionTextureCoordinate, -1400, -300)
    tm = node(m, unreal.MaterialExpressionTime, -1400, -200)
    col = node(m, unreal.MaterialExpressionVectorParameter, -1400, -100, parameter_name='BaseColor',
               default_value=unreal.LinearColor(*BASE_COLOR, 1.0))
    p = {k: node(m, unreal.MaterialExpressionScalarParameter, -1400, 0 + i * 70, parameter_name=k, default_value=v)
         for i, (k, v) in enumerate(SCALARS.items())}
    aspect = node(m, unreal.MaterialExpressionConstant, -1400, 900, r=1.25)
    custom = node(m, unreal.MaterialExpressionCustom, -900, 0, code=HLSL, description='PortalField',
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    pins = [('UV', uv), ('T', tm), ('Col', col), ('Aspect', aspect), ('GridDensity', p['GridDensity']),
            ('GridScroll', p['GridScrollSpeed']), ('ScanSpeed', p['ScanlineSpeed']), ('PartDensity', p['ParticleDensity']),
            ('Rim', p['RimGlowStrength']), ('Distortion', p['DistortionAmount']), ('Ring', p['RingIntensity']), ('Pulse', p['PulseSpeed']),
            ('Stream', p['StreamIntensity']), ('StreamSpeed', p['StreamSpeed']), ('CellChance', p['CellLightChance'])]
    inputs = []
    for name, _ in pins:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', name)
        inputs.append(ci)
    custom.set_editor_property('inputs', inputs)
    for name, src in pins:
        assert mel.connect_material_expressions(src, '', custom, name), 'pin ' + name
    rgb = node(m, unreal.MaterialExpressionComponentMask, -600, -100, r=True, g=True, b=True, a=False)
    alpha = node(m, unreal.MaterialExpressionComponentMask, -600, 150, r=False, g=False, b=False, a=True)
    mel.connect_material_expressions(custom, '', rgb, '')
    mel.connect_material_expressions(custom, '', alpha, '')
    # Fresnel: a little extra rim when the field is seen at a grazing angle
    fres = node(m, unreal.MaterialExpressionFresnel, -600, -300, exponent=3.0, base_reflect_fraction=0.0)
    fr_k = node(m, unreal.MaterialExpressionMultiply, -450, -300, const_b=0.25)
    mel.connect_material_expressions(fres, '', fr_k, 'A')
    fr_rim = node(m, unreal.MaterialExpressionMultiply, -320, -300)
    mel.connect_material_expressions(fr_k, '', fr_rim, 'A')
    mel.connect_material_expressions(p['RimGlowStrength'], '', fr_rim, 'B')
    fr_col = node(m, unreal.MaterialExpressionMultiply, -200, -300)
    mel.connect_material_expressions(fr_rim, '', fr_col, 'A')
    mel.connect_material_expressions(col, '', fr_col, 'B')
    add = node(m, unreal.MaterialExpressionAdd, -300, -100)
    mel.connect_material_expressions(rgb, '', add, 'A')
    mel.connect_material_expressions(fr_col, '', add, 'B')
    emis = node(m, unreal.MaterialExpressionMultiply, -150, -100)
    mel.connect_material_expressions(add, '', emis, 'A')
    mel.connect_material_expressions(p['EmissiveStrength'], '', emis, 'B')
    mel.connect_material_property(emis, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    op = node(m, unreal.MaterialExpressionMultiply, -400, 150)
    mel.connect_material_expressions(alpha, '', op, 'A')
    mel.connect_material_expressions(p['Opacity'], '', op, 'B')
    fade = node(m, unreal.MaterialExpressionDepthFade, -200, 150)
    mel.connect_material_expressions(op, '', fade, 'Opacity')
    mel.connect_material_expressions(p['DepthFadeStrength'], '', fade, 'FadeDistance')
    mel.connect_material_property(fade, '', unreal.MaterialProperty.MP_OPACITY)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def import_field():
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'FBX', 'SM_HubPortal_Field.fbx'))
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
    return unreal.load_asset(MESH_DIR + '/SM_HubPortal_Field')


try:
    master = build_master()
    mi = asset(MAT_DIR + '/MI_HubPortal_Field_Default', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', master)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    rep['params'] = {'vector': [str(x) for x in mel.get_vector_parameter_names(mi)], 'scalar': [str(x) for x in mel.get_scalar_parameter_names(mi)]}
    assert eal.save_asset(MAT_DIR + '/M_HubPortal_Field', only_if_is_dirty=False)
    assert eal.save_asset(MAT_DIR + '/MI_HubPortal_Field_Default', only_if_is_dirty=False)
    if MATERIAL_ONLY:
        raise StopIteration
    field = import_field()
    field.set_material(0, mi)
    field.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    eal.save_loaded_asset(field)
    b = field.get_bounding_box()
    rep['field_bounds'] = [[round(b.min.x), round(b.min.y), round(b.min.z)], [round(b.max.x), round(b.max.y), round(b.max.z)]]
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    rep['gates'] = {}
    for bp_path, (z, yaw, s) in GATES.items():
        bp = unreal.load_asset(bp_path)
        surf = next(lib.get_object(lib.get_data(h)) for h in sds.k2_gather_subobject_data_for_blueprint(bp)
                    if lib.get_object(lib.get_data(h)) and lib.get_object(lib.get_data(h)).get_name().startswith('PortalSurface'))
        before = surf.get_editor_property('static_mesh').get_path_name().split('/')[-1]
        surf.set_editor_property('static_mesh', field)
        surf.set_editor_property('override_materials', [mi])
        surf.set_editor_property('relative_location', unreal.Vector(0, 0, z))
        surf.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        surf.set_editor_property('relative_scale3d', unreal.Vector(s, s, s))
        surf.set_editor_property('cast_shadow', False)
        surf.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        assert eal.save_loaded_asset(bp, False)
        rep['gates'][bp_path.split('/')[-1]] = {'before': before, 'z': z, 'yaw': yaw, 'scale': s}
    rep['ok'] = True
except StopIteration:
    rep['ok'] = True
    rep['material_only'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_build_portal_material.json'), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[HubGate] portal material COMPLETE')
