"""Turns the PS1 vertex snap off for the facility's flat-colour materials (headless; run with the editor closed).
Re-runnable.
Why: M_FlatCol runs MF_RetroVertexSnap, which (with the PS1 preset, 160 x 120 grid) moves every vertex to a coarse
screen grid. A panel laid 1 cm over a box snaps to other grid points than the box under it, so seen at an angle
the two swap in depth and the panel breaks up into jagged pieces. The lobby, Gadget Lab, Archive and test rooms
are built from such layered panels; the stages' nature and the characters are not, and keep the PS1 wobble.
M_FlatCol lives in Content/ThirdParty, which git ignores (and it cannot be duplicated headless: the asset is rooted),
so it is left as shipped. The facility gets its own master, /Game/REBoarGetch/Art/Materials/M_FacilityFlatCol
(tracked), built with M_FlatCol's parameter names (Base Color, Metallic, Roughness) so re-parented instances keep
their values, plus the same MF_RetroVertexSnap behind a switch.
1. M_FacilityFlatCol: the snap's World Position Offset is multiplied by a scalar parameter RetroVertexSnapScale
   (default 0 for the facility; set it to 1 on an instance to bring the PS1 wobble back).
2. Every Material Instance under the facility folders whose parent is M_FlatCol is re-parented to the copy (its
   colour and other parameter values carry over: the copy has the same parameters). Instances elsewhere
   (Stage01 / Stage02 ...) keep M_FlatCol and the wobble.
Writes SourceArt/Tools/Logs/ue_facility_snap_optout.json."""
import os, json, traceback, unreal

SOURCE = '/Game/ThirdParty/LevelPrototyping/Materials/M_FlatCol'
MASTER = '/Game/REBoarGetch/Art/Materials/M_FacilityFlatCol'
PARAM = 'RetroVertexSnapScale'
FACILITY = ('/Game/REBoarGetch/Levels/Lobby/', '/Game/REBoarGetch/Levels/GadgetLab/', '/Game/REBoarGetch/Levels/Archive/',
            '/Game/REBoarGetch/Levels/Test/')
LOG = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'Logs')
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
rep = {}


def root_of(mi):
    m = mi
    while isinstance(m, unreal.MaterialInstance):
        m = m.get_editor_property('parent')
        if m is None:
            return None
    return m.get_path_name().split('.')[0]


try:
    wpo = unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET
    # the original stays as shipped: if an earlier run routed its snap through a switch, wire the snap straight to
    # World Position Offset again (the asset is rooted, so its leftover nodes cannot be deleted headless; unconnected
    # they do nothing)
    src_m = unreal.load_asset(SOURCE)
    if isinstance(mel.get_material_property_input_node(src_m, wpo), unreal.MaterialExpressionMultiply):
        call = next(e for e in mel.get_material_expressions(src_m) if isinstance(e, unreal.MaterialExpressionMaterialFunctionCall))
        assert mel.connect_material_property(call, 'WPO', wpo)
        mel.recompile_material(src_m)
        assert eal.save_asset(SOURCE, only_if_is_dirty=False), 'save failed: ' + SOURCE
        rep['source_restored'] = True
    rep['source_wpo_from'] = mel.get_material_property_input_node(src_m, wpo).get_class().get_name()

    # facility master, rebuilt every run
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    m = unreal.load_asset(MASTER) if eal.does_asset_exist(MASTER) else \
        tools.create_asset(MASTER.split('/')[-1], MASTER.rsplit('/', 1)[0], unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    node = lambda cls, x, y: mel.create_material_expression(m, cls, x, y)
    col = node(unreal.MaterialExpressionVectorParameter, -600, -200)
    col.set_editor_property('parameter_name', 'Base Color')
    col.set_editor_property('default_value', unreal.LinearColor(0.18, 0.18, 0.18, 1.0))
    met = node(unreal.MaterialExpressionScalarParameter, -600, 0)
    met.set_editor_property('parameter_name', 'Metallic')
    met.set_editor_property('default_value', 0.0)
    rough = node(unreal.MaterialExpressionScalarParameter, -600, 100)
    rough.set_editor_property('parameter_name', 'Roughness')
    rough.set_editor_property('default_value', 1.0)
    call = node(unreal.MaterialExpressionMaterialFunctionCall, -600, 300)
    call.set_editor_property('material_function', unreal.load_asset('/RetroRender/MF_RetroVertexSnap'))
    sw = node(unreal.MaterialExpressionScalarParameter, -600, 450)
    sw.set_editor_property('parameter_name', PARAM)
    sw.set_editor_property('default_value', 0.0)
    mul = node(unreal.MaterialExpressionMultiply, -300, 350)
    assert mel.connect_material_property(col, '', unreal.MaterialProperty.MP_BASE_COLOR)
    assert mel.connect_material_property(met, '', unreal.MaterialProperty.MP_METALLIC)
    assert mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    assert mel.connect_material_expressions(call, 'WPO', mul, 'A')
    assert mel.connect_material_expressions(sw, '', mul, 'B')
    assert mel.connect_material_property(mul, '', wpo)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    assert eal.save_asset(MASTER, only_if_is_dirty=False), 'save failed: ' + MASTER
    rep['master'] = [str(n) for n in mel.get_scalar_parameter_names(m)] + [str(n) for n in mel.get_vector_parameter_names(m)]

    rep['instances'], rep['left_alone'] = [], []
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    for ad in ar.get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'MaterialInstanceConstant')):
        path = str(ad.package_name)
        if not path.startswith('/Game/'):
            continue
        mi = unreal.load_asset(path)
        if not mi or root_of(mi) not in (SOURCE, MASTER):
            continue
        if path.startswith(FACILITY):
            if mi.get_editor_property('parent').get_path_name().split('.')[0] == SOURCE:
                mel.set_material_instance_parent(mi, m)
            mel.set_material_instance_scalar_parameter_value(mi, PARAM, 0.0)
            mel.update_material_instance(mi)
            assert eal.save_asset(path, only_if_is_dirty=False), 'save failed: ' + path
            rep['instances'].append(path)
        else:
            rep['left_alone'].append(path)
    # read back
    rep['readback'] = {p.split('/')[-1]: [root_of(unreal.load_asset(p)).split('/')[-1],
                                          mel.get_material_instance_scalar_parameter_value(unreal.load_asset(p), PARAM)]
                       for p in rep['instances']}
    rep['ok'] = rep['source_wpo_from'] == 'MaterialExpressionMaterialFunctionCall' and bool(rep['instances']) and all(v == ['M_FacilityFlatCol', 0.0] for v in rep['readback'].values())
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(LOG, exist_ok=True)
open(os.path.join(LOG, 'ue_facility_snap_optout.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[Tools] facility snap opt-out COMPLETE')
