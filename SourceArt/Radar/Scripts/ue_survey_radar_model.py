"""ボアレーダーのモデル制作前の現物調査（読み取り専用、何も保存しない）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Radar/Scripts/ue_survey_radar_model.py"

- プレイヤーMeshのSocket（Skeleton・Mesh両方）、手のボーン位置
- BP_PlayerCharacter の Mesh Component の Transform
- BP_BoarRadarGadget / BP_NetGadget の Component・EquipSocketName
- 比較用 Static Mesh の Triangle 数・大きさ、既存の単色 Material の Parameter
Log: SourceArt/Radar/Logs/ue_survey_radar_model.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
E = unreal.EditorAssetLibrary
rep = {}


def vec(v):
    return [round(v.x, 3), round(v.y, 3), round(v.z, 3)]


def rot(r):
    return {'pitch': round(r.pitch, 3), 'yaw': round(r.yaw, 3), 'roll': round(r.roll, 3)}


def xf(t):
    return {'loc': vec(t.translation), 'rot': rot(t.rotation.rotator()), 'scale': vec(t.scale3d)}


def find(name):
    for p in E.list_assets('/Game/REBoarGetch', recursive=True):
        if p.split('.')[-1] == name:
            return p
    return None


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


def bp_components(path):
    bp = unreal.load_asset(path)
    out = {'path': path}
    gen = bp.generated_class()
    cdo = unreal.get_default_object(gen)
    for prop in ('equip_socket_name', 'use_style'):
        try:
            out[prop] = str(cdo.get_editor_property(prop))
        except Exception as e:
            out[prop] = 'n/a'
    comps = []
    try:
        sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
        handles = sub.k2_gather_subobject_data_for_blueprint(bp)
        for h in handles:
            d = sub.k2_find_subobject_data_from_handle(h)
            o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(d)
            if o is None:
                continue
            c = {'name': o.get_name(), 'class': o.get_class().get_name()}
            if isinstance(o, unreal.SceneComponent):
                c['rel_loc'] = vec(o.get_editor_property('relative_location'))
                c['rel_rot'] = rot(o.get_editor_property('relative_rotation'))
                c['rel_scale'] = vec(o.get_editor_property('relative_scale3d'))
                try:
                    c['attach_socket'] = str(o.get_editor_property('attach_socket_name'))
                except Exception:
                    pass
            if isinstance(o, unreal.StaticMeshComponent):
                sm = o.get_editor_property('static_mesh')
                c['mesh'] = sm.get_path_name() if sm else None
            if isinstance(o, unreal.SkeletalMeshComponent):
                sk = o.get_editor_property('skeletal_mesh_asset') if hasattr(o, 'skeletal_mesh_asset') else None
                c['mesh'] = sk.get_path_name() if sk else None
            comps.append(c)
    except Exception:
        out['comp_error'] = traceback.format_exc()
    out['components'] = comps
    return out


def mesh_info(path):
    a = unreal.load_asset(path)
    if a is None:
        return None
    b = a.get_bounding_box() if hasattr(a, 'get_bounding_box') else a.get_bounds().box_extent
    info = {'class': a.get_class().get_name()}
    if isinstance(a, unreal.StaticMesh):
        info.update({'tris': a.get_num_triangles(0), 'verts': a.get_num_vertices(0),
                     'size': vec(b.max - b.min), 'slots': [str(s.get_editor_property('material_slot_name'))
                                                         for s in a.get_editor_property('static_materials')],
                     'nanite': a.get_editor_property('nanite_settings').get_editor_property('enabled')})
    return info


def material_params(path):
    m = unreal.load_asset(path)
    if m is None:
        return None
    MEL = unreal.MaterialEditingLibrary
    base = m if isinstance(m, unreal.Material) else m.get_base_material()
    out = {'class': m.get_class().get_name(), 'base': base.get_path_name()}
    out['scalars'] = [str(n) for n in MEL.get_scalar_parameter_names(base)]
    out['vectors'] = [str(n) for n in MEL.get_vector_parameter_names(base)]
    out['textures'] = [str(n) for n in MEL.get_texture_parameter_names(base)]
    out['blend'] = str(base.get_editor_property('blend_mode'))
    out['shading'] = str(base.get_editor_property('shading_model'))
    return out


def main():
    try:
        player = unreal.load_asset('/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE')
        skel = player.get_editor_property('skeleton')
        rep['player_mesh_sockets'] = sockets_of(player)
        rep['player_skeleton_sockets'] = sockets_of(skel)
        b = player.get_bounds()
        rep['player_bounds'] = {'origin': vec(b.origin), 'extent': vec(b.box_extent)}
        ref = unreal.SkeletalMeshEditorSubsystem if hasattr(unreal, 'SkeletalMeshEditorSubsystem') else None
        rep['bp_player'] = bp_components(find('BP_PlayerCharacter'))
        rep['bp_radar'] = bp_components('/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget')
        rep['bp_net'] = bp_components('/Game/REBoarGetch/BP/Gadget/BP_NetGadget')
        meshes = {}
        for n in ('SM_RecoveryBatteryCell', 'SM_SpecialCoin', 'SM_Cage', 'SM_GadgetPod', 'SM_GadgetResearchStation',
                  'SM_GadgetLabDisplay_Ivory', 'SM_GadgetHub_Equipment_Ivory'):
            p = find(n)
            meshes[n] = {'path': p, **(mesh_info(p) or {})} if p else None
        rep['meshes'] = meshes
        mats = {}
        for n in ('M_RecoveryBatteryCell', 'M_SpecialCoin', 'M_HubScreen_Display', 'M_HubGate_Neon', 'M_RetroFBXPhong',
                  'M_Lobby_CyanEdge', 'M_Cage', 'M_GadgetPod'):
            p = find(n)
            if p:
                mats[n] = {'path': p, **(material_params(p) or {})}
        rep['materials'] = mats
        # 単色 Material の候補を広く拾う（Art 配下の Material だけ）
        rep['art_materials'] = [p.split('.')[0] for p in E.list_assets('/Game/REBoarGetch/Art', recursive=True)
                                if p.split('/')[-1].startswith('M_')]
        rep['ok'] = True
    except Exception:
        rep['ok'] = False
        rep['error'] = traceback.format_exc()
        unreal.log_error(rep['error'])
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_survey_radar_model.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, indent=1, ensure_ascii=False)
    unreal.log_warning('[RadarSurvey] COMPLETE')


main()
