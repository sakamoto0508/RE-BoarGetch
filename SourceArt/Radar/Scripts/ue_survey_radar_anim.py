"""ボアレーダー使用アニメーション制作前の現物調査（読み取り専用、何も保存しない）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Radar/Scripts/ue_survey_radar_anim.py"

- ABP_Player の全Graph（AnimGraph・State Machine・EventGraph）のNodeとPinの接続
- BP_PlayerCharacter の EventGraph（OnGadgetUseStarted / Stopped の実装）
- Player Skeleton の Bone 階層・Slot 名、既存Montageの Slot
- BP_BoarRadarGadget / BP_NetGadget の Component と装着Socket
Log: SourceArt/Radar/Logs/ue_survey_radar_anim.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Logs', 'ue_survey_radar_anim.json')
rep = {'errors': []}

ABP = '/Game/REBoarGetch/Animation/Player/ABP_Player'
BP_PLAYER = '/Game/REBoarGetch/BP/Player/BP_PlayerCharacter'
BP_RADAR = '/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget'
BP_NET = '/Game/REBoarGetch/BP/Gadget/BP_NetGadget'
SKM = '/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE'


def vec(v):
    return [round(v.x, 3), round(v.y, 3), round(v.z, 3)]


def rot(r):
    return {'pitch': round(r.pitch, 3), 'yaw': round(r.yaw, 3), 'roll': round(r.roll, 3)}


def dump_pins(node):
    out = []
    for p in node.get_all_pins() if hasattr(node, 'get_all_pins') else []:
        try:
            links = []
            for lp in p.get_linked_to():
                links.append('%s.%s' % (lp.get_owning_node().get_node_title(), lp.get_pin_name()))
            d = {'name': str(p.get_pin_name()),
                 'dir': 'in' if p.get_pin_direction() == unreal.EdGraphPinDirection.EGPD_INPUT else 'out'}
            try:
                v = p.get_pin_value()
                if v:
                    d['value'] = str(v)
            except Exception:
                pass
            if links:
                d['links'] = links
            out.append(d)
        except Exception as e:
            out.append({'err': str(e)})
    return out


def dump_graph(ed):
    nodes = []
    for n in ed.list_all_nodes():
        try:
            nodes.append({'title': str(n.get_node_title()), 'class': n.get_class().get_name(),
                          'pins': dump_pins(n)})
        except Exception as e:
            nodes.append({'err': str(e)})
    return nodes


def dump_bp_graphs(path, names=None):
    bp = unreal.load_asset(path)
    out = {}
    graphs = []
    try:
        graphs = unreal.BlueprintGraphEditor.list_graphs(bp)
    except Exception as e:
        out['_list_graphs_err'] = str(e)
    out['_graph_names'] = [str(g.get_name()) if hasattr(g, 'get_name') else str(g) for g in graphs]
    for g in graphs:
        try:
            ed = unreal.BlueprintGraphEditor.get_graph_editor(g)
            out[str(g.get_name())] = dump_graph(ed)
        except Exception as e:
            out[str(g)] = 'err %s' % e
    for nm in names or []:
        if nm in out:
            continue
        try:
            ed = unreal.BlueprintGraphEditor.get_graph_editor_by_name(bp, nm)
            out[nm] = dump_graph(ed) if ed else None
        except Exception as e:
            out[nm] = 'err %s' % e
    return out


try:
    rep['bge_api'] = [a for a in dir(unreal.BlueprintGraphEditor) if not a.startswith('_')]
except Exception as e:
    rep['errors'].append('bge %s' % e)

for key, path, names in (('abp', ABP, ['AnimGraph', 'EventGraph']), ('bp_player', BP_PLAYER, ['EventGraph'])):
    try:
        rep[key] = dump_bp_graphs(path, names)
    except Exception:
        rep['errors'].append(traceback.format_exc())

# ABP variables / class defaults
try:
    abp = unreal.load_asset(ABP)
    rep['abp_parent'] = str(abp.get_editor_property('parent_class').get_name())
    gen = abp.generated_class()
    cdo = unreal.get_default_object(gen)
    rep['abp_props'] = [p for p in dir(cdo) if not p.startswith('_')][:0]
    rep['abp_target_skeleton'] = str(abp.get_editor_property('target_skeleton').get_path_name())
except Exception:
    rep['errors'].append(traceback.format_exc())

# Skeleton
try:
    skm = unreal.load_asset(SKM)
    skel = skm.get_editor_property('skeleton')
    rep['skeleton'] = skel.get_path_name()
    bones = []
    ref = unreal.AnimationLibrary if False else None
    names = skm.get_editor_property('skeleton').get_reference_pose() if False else None
    try:
        lib = unreal.SkeletalMeshEditorSubsystem
    except Exception:
        pass
    # bone names via SkeletalMesh
    n = skm.get_num_bones() if hasattr(skm, 'get_num_bones') else 0
    rep['num_bones_method'] = n
    try:
        bnames = unreal.SkeletalMeshLibrary.get_bone_names(skm) if hasattr(unreal, 'SkeletalMeshLibrary') else None
    except Exception:
        bnames = None
    rep['bone_names_lib'] = [str(b) for b in bnames] if bnames else None
    try:
        rep['slot_groups'] = [str(x) for x in skel.get_editor_property('slot_groups')] if False else None
    except Exception:
        pass
except Exception:
    rep['errors'].append(traceback.format_exc())

# Montages using the player skeleton
try:
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    mons = ar.get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'AnimMontage'), True)
    lst = []
    for a in mons:
        p = str(a.package_name)
        if not p.startswith('/Game/REBoarGetch'):
            continue
        m = unreal.load_asset(p)
        try:
            sk = m.get_editor_property('skeleton').get_path_name()
        except Exception:
            sk = '?'
        if 'GreatSword' not in sk:
            continue
        slots = []
        for st in m.get_editor_property('slot_anim_tracks'):
            segs = []
            for seg in st.get_editor_property('anim_track').get_editor_property('anim_segments'):
                ar_ = seg.get_editor_property('anim_reference')
                segs.append(ar_.get_path_name() if ar_ else None)
            slots.append({'slot': str(st.get_editor_property('slot_name')), 'segs': segs})
        lst.append({'path': p, 'len': round(m.get_play_length(), 3), 'slots': slots,
                    'blend_in': round(m.get_editor_property('blend_in').get_editor_property('blend_time'), 3),
                    'blend_out': round(m.get_editor_property('blend_out').get_editor_property('blend_time'), 3),
                    'auto_out': m.get_editor_property('enable_auto_blend_out')})
    rep['player_montages'] = lst
    seqs = ar.get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'AnimSequence'), True)
    rep['player_sequences'] = sorted(str(a.package_name) for a in seqs
                                     if str(a.package_name).startswith('/Game/REBoarGetch') and 'Player' in str(a.package_name))
except Exception:
    rep['errors'].append(traceback.format_exc())


def bp_info(path):
    bp = unreal.load_asset(path)
    gen = bp.generated_class()
    cdo = unreal.get_default_object(gen)
    out = {'path': path}
    for prop in ('equip_socket_name', 'use_style', 'cooldown_time', 'can_move_while_using'):
        try:
            out[prop] = str(cdo.get_editor_property(prop))
        except Exception:
            pass
    comps = []
    try:
        sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
        handles = sub.k2_gather_subobject_data_for_blueprint(bp)
        for h in handles:
            d = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
            obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(d)
            if obj is None:
                continue
            c = {'name': obj.get_name(), 'class': obj.get_class().get_name()}
            if isinstance(obj, unreal.SceneComponent):
                c['rel_loc'] = vec(obj.get_editor_property('relative_location'))
                c['rel_rot'] = rot(obj.get_editor_property('relative_rotation'))
                c['rel_scale'] = vec(obj.get_editor_property('relative_scale3d'))
                try:
                    c['attach_socket'] = str(obj.get_attach_socket_name())
                except Exception:
                    pass
            for mp in ('static_mesh', 'skeletal_mesh_asset', 'skeletal_mesh'):
                try:
                    m = obj.get_editor_property(mp)
                    if m:
                        c['mesh'] = m.get_path_name()
                        break
                except Exception:
                    pass
            if isinstance(obj, unreal.ShapeComponent):
                try:
                    c['sphere_r'] = obj.get_editor_property('sphere_radius')
                except Exception:
                    pass
            try:
                mats = obj.get_editor_property('override_materials')
                c['override_mats'] = [m.get_path_name() if m else None for m in mats]
            except Exception:
                pass
            comps.append(c)
    except Exception:
        out['comp_err'] = traceback.format_exc()
    out['components'] = comps
    return out


for key, path in (('bp_radar', BP_RADAR), ('bp_net', BP_NET), ('bp_player_comps', BP_PLAYER)):
    try:
        rep[key] = bp_info(path)
    except Exception:
        rep['errors'].append(traceback.format_exc())

with open(OUT, 'w', encoding='utf-8') as f:
    json.dump(rep, f, ensure_ascii=False, indent=1)
unreal.log_warning('[RadarAnimSurvey] COMPLETE %s' % OUT)
