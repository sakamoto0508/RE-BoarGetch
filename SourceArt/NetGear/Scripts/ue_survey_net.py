"""既存アミ（mushitoriami）の現物調査（読み取り専用、何も保存しない）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/NetGear/Scripts/ue_survey_net.py"

- mushitoriami（Skeletal Mesh）の Bone・Bounds・Material Slot・面数・PhysicsAsset・Cloth・Morph・Socket
- BP_NetGadget / BP_Display_Net / BP_GM_GadgetTest_Net の Component（Transform、Anim、Physics、Collision）
- 捕獲判定 CaptureCollision の半径と位置、プレイヤーの hand_r_net_socket
- mushitoriami を参照している Asset、既存 Material の Parameter と Texture の大きさ
Log: SourceArt/NetGear/Logs/ue_survey_net.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
E = unreal.EditorAssetLibrary
NET = '/Game/REBoarGetch/Art/Meshes/Net/mushitoriami'
rep = {}


def vec(v):
    return [round(v.x, 3), round(v.y, 3), round(v.z, 3)]


def rot(r):
    return {'pitch': round(r.pitch, 3), 'yaw': round(r.yaw, 3), 'roll': round(r.roll, 3)}


def safe(f, *a):
    try:
        return f(*a)
    except Exception as e:
        return 'ERR ' + str(e)


def sockets_of(obj):
    out = []
    n = obj.num_sockets() if hasattr(obj, 'num_sockets') else 0
    for i in range(n):
        s = obj.get_socket_by_index(i)
        out.append({'name': str(s.get_editor_property('socket_name')), 'bone': str(s.get_editor_property('bone_name')),
                    'loc': vec(s.get_editor_property('relative_location')),
                    'rot': rot(s.get_editor_property('relative_rotation')),
                    'scale': vec(s.get_editor_property('relative_scale'))})
    return out


def comp_info(o):
    c = {'name': o.get_name(), 'class': o.get_class().get_name()}
    if isinstance(o, unreal.SceneComponent):
        c['rel_loc'] = vec(o.get_editor_property('relative_location'))
        c['rel_rot'] = rot(o.get_editor_property('relative_rotation'))
        c['rel_scale'] = vec(o.get_editor_property('relative_scale3d'))
        c['attach_parent'] = safe(lambda: o.get_editor_property('attach_parent').get_name() if o.get_editor_property('attach_parent') else None)
        c['attach_socket'] = safe(lambda: str(o.get_editor_property('attach_socket_name')))
    if isinstance(o, unreal.PrimitiveComponent):
        c['collision_enabled'] = safe(lambda: str(o.get_collision_enabled()))
        c['collision_profile'] = safe(lambda: str(o.get_collision_profile_name()))
        c['generate_overlap'] = safe(lambda: o.get_editor_property('generate_overlap_events'))
        c['cast_shadow'] = safe(lambda: o.get_editor_property('cast_shadow'))
    if isinstance(o, unreal.SphereComponent):
        c['sphere_radius'] = safe(lambda: o.get_editor_property('sphere_radius'))
    if isinstance(o, unreal.StaticMeshComponent):
        sm = o.get_editor_property('static_mesh')
        c['mesh'] = sm.get_path_name() if sm else None
    if isinstance(o, unreal.SkeletalMeshComponent):
        sk = safe(lambda: o.get_editor_property('skeletal_mesh_asset'))
        c['mesh'] = sk.get_path_name() if hasattr(sk, 'get_path_name') else str(sk)
        c['animation_mode'] = safe(lambda: str(o.get_editor_property('animation_mode')))
        c['anim_class'] = safe(lambda: str(o.get_editor_property('anim_class')))
        c['simulate_physics'] = safe(lambda: o.get_editor_property('body_instance').get_editor_property('simulate_physics'))
        c['override_materials'] = safe(lambda: [m.get_path_name() if m else None for m in o.get_editor_property('override_materials')])
        c['disable_cloth'] = safe(lambda: o.get_editor_property('disable_cloth_simulation'))
    return c


def bp_components(path):
    bp = unreal.load_asset(path)
    if bp is None:
        return None
    out = {'path': path}
    cdo = unreal.get_default_object(bp.generated_class())
    for prop in ('equip_socket_name', 'use_style', 'cooldown_time', 'cooldown'):
        out[prop] = safe(lambda: str(cdo.get_editor_property(prop)))
    comps = []
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for h in sub.k2_gather_subobject_data_for_blueprint(bp):
        d = sub.k2_find_subobject_data_from_handle(h)
        o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(d)
        if o is not None:
            comps.append(comp_info(o))
    out['components'] = comps
    return out


def skeletal_info(sk):
    info = {'class': sk.get_class().get_name()}
    b = sk.get_bounds()
    info['bounds'] = {'origin': vec(b.origin), 'extent': vec(b.box_extent)}
    ib = safe(lambda: sk.get_imported_bounds())
    if not isinstance(ib, str):
        info['imported_bounds'] = {'origin': vec(ib.origin), 'extent': vec(ib.box_extent)}
    skel = sk.get_editor_property('skeleton')
    info['skeleton'] = skel.get_path_name() if skel else None
    info['mesh_sockets'] = sockets_of(sk)
    info['skeleton_sockets'] = sockets_of(skel) if skel else []
    info['materials'] = []
    for m in sk.get_editor_property('materials'):
        mi = m.get_editor_property('material_interface')
        info['materials'].append({'slot': str(m.get_editor_property('material_slot_name')),
                                  'material': mi.get_path_name() if mi else None})
    pa = safe(lambda: sk.get_editor_property('physics_asset'))
    info['physics_asset'] = pa.get_path_name() if hasattr(pa, 'get_path_name') else str(pa)
    info['morph_targets'] = safe(lambda: [str(n) for n in sk.get_all_morph_target_names()])
    info['cloth'] = safe(lambda: [c.get_name() for c in sk.get_editor_property('mesh_clothing_assets')])
    info['lods'] = safe(lambda: sk.get_lod_num() if hasattr(sk, 'get_lod_num') else unreal.SkeletalMeshEditorSubsystem.get_lod_count(sk))
    ses = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem) if hasattr(unreal, 'SkeletalMeshEditorSubsystem') else None
    if ses:
        info['lod_count'] = safe(ses.get_lod_count, sk)
        info['num_verts_lod0'] = safe(ses.get_num_verts, sk, 0)
        info['num_sections_lod0'] = safe(ses.get_num_sections, sk, 0) if hasattr(ses, 'get_num_sections') else None
    return info


def bone_dump(sk):
    """一時 Actor に載せて Bone の名前と参照姿勢の位置を読む（Editor World に置くだけ、保存しない）。"""
    world = unreal.EditorLevelLibrary.get_editor_world() if hasattr(unreal, 'EditorLevelLibrary') else None
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    a = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    c = a.skeletal_mesh_component
    c.set_skeletal_mesh_asset(sk) if hasattr(c, 'set_skeletal_mesh_asset') else c.set_skeletal_mesh(sk)
    out = []
    n = c.get_num_bones()
    for i in range(n):
        name = c.get_bone_name(i)
        t = c.get_socket_transform(name, unreal.RelativeTransformSpace.RTS_COMPONENT)
        out.append({'i': i, 'name': str(name), 'parent': str(c.get_parent_bone(name)),
                    'loc': vec(t.translation), 'rot': rot(t.rotation.rotator()), 'scale': vec(t.scale3d)})
    eas.destroy_actor(a)
    return out


def material_params(path):
    m = unreal.load_asset(path)
    if m is None:
        return None
    MEL = unreal.MaterialEditingLibrary
    base = m if isinstance(m, unreal.Material) else m.get_base_material()
    out = {'class': m.get_class().get_name(), 'base': base.get_path_name(),
           'blend': str(base.get_editor_property('blend_mode')), 'shading': str(base.get_editor_property('shading_model')),
           'two_sided': base.get_editor_property('two_sided'),
           'scalars': [str(n) for n in MEL.get_scalar_parameter_names(base)],
           'vectors': [str(n) for n in MEL.get_vector_parameter_names(base)],
           'textures': [str(n) for n in MEL.get_texture_parameter_names(base)]}
    out['used_textures'] = []
    for t in safe(MEL.get_used_textures, base) or []:
        if hasattr(t, 'blueprint_get_size_x'):
            out['used_textures'].append({'path': t.get_path_name(), 'size': [t.blueprint_get_size_x(), t.blueprint_get_size_y()]})
    return out


def referencers(path):
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
    return [str(p) for p in reg.get_referencers(path, opt) or []]


def main():
    try:
        sk = unreal.load_asset(NET)
        rep['net'] = skeletal_info(sk)
        rep['net']['bones'] = bone_dump(sk)
        pa = unreal.load_asset(NET + '_PhysicsAsset')
        if pa:
            bodies = []
            setups = safe(lambda: pa.get_editor_property('skeletal_body_setups'))
            for bs in (setups if not isinstance(setups, str) else []):
                agg = bs.get_editor_property('agg_geom')
                bodies.append({'bone': str(bs.get_editor_property('bone_name')),
                               'physics_type': str(bs.get_editor_property('physics_type')),
                               'shapes': {k: len(agg.get_editor_property(k)) for k in ('sphere_elems', 'box_elems', 'sphyl_elems', 'convex_elems')}})
            rep['physics_asset'] = {'bodies': bodies if not isinstance(setups, str) else setups,
                                    'constraints': safe(lambda: len(pa.get_editor_property('constraint_setup')))}
        for m in rep['net']['materials']:
            if m['material']:
                m['params'] = material_params(m['material'].split('.')[0])
        rep['net_referencers'] = referencers(NET)
        rep['net_material_referencers'] = referencers('/Game/REBoarGetch/Art/Meshes/Net/マテリアル')
        rep['bp_net'] = bp_components('/Game/REBoarGetch/BP/Gadget/BP_NetGadget')
        rep['bp_display_net'] = bp_components('/Game/REBoarGetch/BP/Lobby/BP_Display_Net')
        rep['bp_gm_test_net'] = bp_components('/Game/REBoarGetch/BP/Lobby/BP_GM_GadgetTest_Net')
        player = unreal.load_asset('/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE')
        rep['player_mesh_sockets'] = sockets_of(player)
        for n in ('MI_BoarRadar_White', 'MI_BoarRadar_Blue', 'MI_BoarRadar_Yellow', 'MI_BoarRadar_Glow'):
            rep.setdefault('radar_mis', {})[n] = E.does_asset_exist('/Game/REBoarGetch/Art/Meshes/BoarRadar/' + n)
        rep['ok'] = True
    except Exception:
        rep['ok'] = False
        rep['error'] = traceback.format_exc()
        unreal.log_error(rep['error'])
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_survey_net.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, indent=1, ensure_ascii=False)
    unreal.log_warning('[NetSurvey] COMPLETE')


main()
