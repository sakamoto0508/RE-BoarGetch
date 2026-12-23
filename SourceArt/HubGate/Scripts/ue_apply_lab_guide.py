"""Imports the lab guidance and adds it to BP_Portal_ToGadgetLab_Redesign (headless). Re-runnable; no level is saved.
    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/HubGate/Scripts/ue_apply_lab_guide.py"
1. M_HubGuide_Run + MI_HubGuide_Run: amber light that runs along the trail towards the gate.
2. FBX/SM_HubGuide_LabTrail -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubGuide (no collision).
3. A hidden trail component with the tag PortalGuideHighlight, and GuideMarkerAnchor (tag PortalGuideMarker): the point above
   the gate that the on-screen destination marker aims at. Move it in the Blueprint to tune the marker.
   AHubPortal::SetGuideHighlighted shows them together with the
   threshold lines, on the condition that UBoarGadgetLabTutorialComponent::RefreshLabEntranceGuide decides.
The mesh is in lobby world space, so the component cancels the portal's place in the lobby (PORTAL).
Writes Logs/ue_apply_lab_guide.json."""
import json, os, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BP = '/Game/REBoarGetch/BP/Lobby/BP_Portal_ToGadgetLab_Redesign'
MESH_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGuide'
GATE_MATS = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGuide'
PORTAL = unreal.Vector(0, -1240, 140)
TAG = 'PortalGuideHighlight'
MARKER_TAG = 'PortalGuideMarker'
MARKER_POS = unreal.Vector(0, 100, 410)  # relative to the portal; only the first run places it
MARKER_LABEL = 'ガジェットラボ'
RETIRED = 'LabGuideSign'  # the 3D board; the on-screen marker names the facility now
PARTS = {'LabGuideTrail': 'SM_HubGuide_LabTrail'}
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
# strong enough for the bright lobby exposure (an unlit 1.0 reads as brown there)
COLORS = {'BaseColor': (5.5, 1.75, 0.03, 1), 'RunColor': (16.0, 10.0, 1.5, 1)}
rep = {}


def make_material():
    path = MAT_DIR + '/M_HubGuide_Run'
    if not eal.does_asset_exist(path):
        m = tools.create_asset('M_HubGuide_Run', MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
        node = lambda c, x, y: mel.create_material_expression(m, c, x, y)

        def scalar(name, value, y):
            e = node(unreal.MaterialExpressionScalarParameter, -1200, y)
            e.set_editor_property('parameter_name', name)
            e.set_editor_property('default_value', value)
            return e

        def vector(name, value, y):
            e = node(unreal.MaterialExpressionVectorParameter, -1200, y)
            e.set_editor_property('parameter_name', name)
            e.set_editor_property('default_value', unreal.LinearColor(*value))
            return e
        pos = node(unreal.MaterialExpressionWorldPosition, -1200, -200)
        code = node(unreal.MaterialExpressionCustom, -700, 0)
        code.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        code.set_editor_property('description', 'RunningLight')
        # a short bright band that travels along Direction, then a pause
        code.set_editor_property('code', 'float p = frac(dot(P, normalize(Dir.xyz)) / max(Length, 1.0) - T * Speed);\nreturn smoothstep(0.55, 0.9, p) * (1.0 - smoothstep(0.95, 1.0, p));')
        ins = []
        for n in ('P', 'Dir', 'Length', 'Speed', 'T'):
            i = unreal.CustomInput()
            i.set_editor_property('input_name', n)
            ins.append(i)
        code.set_editor_property('inputs', ins)
        mel.connect_material_expressions(pos, '', code, 'P')
        mel.connect_material_expressions(vector('RunDirection', (1020, -870, 0, 0), 0), '', code, 'Dir')
        mel.connect_material_expressions(scalar('RunLength', 700, 250), '', code, 'Length')
        mel.connect_material_expressions(scalar('RunSpeed', 0.8, 350), '', code, 'Speed')
        mel.connect_material_expressions(node(unreal.MaterialExpressionTime, -1200, 450), '', code, 'T')
        lerp = node(unreal.MaterialExpressionLinearInterpolate, -350, 0)
        mel.connect_material_expressions(vector('BaseColor', (0.85, 0.28, 0.01, 1), 550), '', lerp, 'A')
        mel.connect_material_expressions(vector('RunColor', (2.6, 1.7, 0.35, 1), 750), '', lerp, 'B')
        mel.connect_material_expressions(code, '', lerp, 'Alpha')
        m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
        mel.connect_material_property(lerp, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        mel.recompile_material(m)
        eal.save_loaded_asset(m)
    mi_path = MAT_DIR + '/MI_HubGuide_Run'
    if not eal.does_asset_exist(mi_path):
        mi = tools.create_asset('MI_HubGuide_Run', MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, unreal.load_asset(path))
    mi = unreal.load_asset(mi_path)
    for name, value in COLORS.items():
        mel.set_material_instance_vector_parameter_value(mi, name, unreal.LinearColor(*value))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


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
    slots = [str(s.get_editor_property('material_slot_name')) for s in sm.get_editor_property('static_materials')]
    for i, key in enumerate(slots):
        sm.set_material(i, mats[key])
    eal.save_loaded_asset(sm)
    b = sm.get_bounding_box()
    rep[name] = {'slots': slots, 'min': str(b.min), 'max': str(b.max), 'tris': sm.get_num_triangles(0)}
    return sm


def add_component(sds, lib, bp, parent, cls, name):
    p = unreal.AddNewSubobjectParams()
    p.set_editor_property('parent_handle', parent)
    p.set_editor_property('new_class', cls)
    p.set_editor_property('blueprint_context', bp)
    h, reason = sds.add_new_subobject(p)
    assert lib.is_handle_valid(h), str(reason)
    sds.rename_subobject(h, unreal.Text(name))
    return lib.get_object(lib.get_data(h))


def add_components(meshes):
    bp = unreal.load_asset(BP)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    objs, handles = {}, {}
    parent = None
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if o is None:
            continue
        n = o.get_name().replace('_GEN_VARIABLE', '')
        objs[n] = o
        handles[n] = h
        if n == 'PortalTrigger':
            parent = h
    assert parent is not None, 'PortalTrigger not found'
    if RETIRED in handles:
        rep['retired'] = sds.delete_subobjects(parent, [handles[RETIRED]], bp)
    if 'GuideMarkerAnchor' not in objs:
        o = add_component(sds, lib, bp, parent, unreal.SceneComponent, 'GuideMarkerAnchor')
        o.set_editor_property('relative_location', MARKER_POS)
        o.set_editor_property('component_tags', [MARKER_TAG])
    for name, mesh in meshes.items():
        o = objs.get(name)
        if o is None:
            o = add_component(sds, lib, bp, parent, unreal.StaticMeshComponent, name)
        o.set_editor_property('static_mesh', mesh)
        o.set_editor_property('relative_location', PORTAL * -1.0)
        o.set_editor_property('visible', False)
        o.set_editor_property('cast_shadow', False)
        o.set_editor_property('component_tags', [TAG])
        o.set_collision_profile_name('NoCollision')
        o.set_editor_property('can_ever_affect_navigation', False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.get_default_object(bp.generated_class()).set_editor_property('guide_marker_label', unreal.Text(MARKER_LABEL))
    eal.save_loaded_asset(bp)
    rep['tagged'] = sorted(o.get_name() for o in [lib.get_object(lib.get_data(h)) for h in sds.k2_gather_subobject_data_for_blueprint(bp)]
                           if isinstance(o, unreal.SceneComponent) and o.component_has_tag(TAG))


try:
    mats = {k: unreal.load_asset(GATE_MATS + '/MI_HubGate_' + k) for k in ('Navy', 'White', 'Yellow')}
    mats['Guide'] = make_material()
    add_components({c: import_mesh(m, mats) for c, m in PARTS.items()})
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
with open(os.path.join(ROOT, 'Logs', 'ue_apply_lab_guide.json'), 'w', encoding='utf-8') as f:
    json.dump(rep, f, indent=1)
unreal.log_warning('COMPLETE ue_apply_lab_guide ok=%s' % rep['ok'])
