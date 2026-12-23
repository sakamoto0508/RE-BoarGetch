"""ボアレーダーの使用アニメーションの組み込み結果を読み直して確かめる（読み取り専用、何も保存しない）。

- ABP_Player：親クラス、Class Defaults のアニメーション、AnimGraph の Node と Pin の接続、Compile のエラー・警告
- BP_BoarRadarGadget：装備 Socket、RadarMesh の Mesh・Transform・当たり判定
- BP_NetGadget：Mesh（SK_NetGear）、旧アミが残っていること
- 変更した Asset の Data Validation

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Radar/Scripts/ue_verify_radar_anims.py"
結果：SourceArt/Radar/Logs/ue_verify_radar_anims.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ABP = '/Game/REBoarGetch/Animation/Player/ABP_Player'
BP_RADAR = '/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget'
BP_NET = '/Game/REBoarGetch/BP/Gadget/BP_NetGadget'
ANIM_DIR = '/Game/REBoarGetch/Animation/Player/Radar'
ASSETS = [ABP, BP_RADAR, BP_NET] + [ANIM_DIR + '/' + n for n in
                                    ('A_Player_Radar_Grip', 'A_Player_Radar_CarryMove', 'A_Player_Radar_Swing_Idle', 'A_Player_Radar_Swing_Walk', 'A_Player_Radar_Swing_BriskWalk', 'A_Player_Radar_Swing_Run', 'A_Player_Radar_Raise', 'A_Player_Radar_HoldLoop', 'A_Player_Radar_Lower', 'BS_Player_Locomotion_RadarArm')]
G = unreal.BlueprintGraphEditor
BEL = unreal.BlueprintEditorLibrary
rep = {}


def links(ed):
    """入力 Pin ごとの接続元（Node 名.Pin 名）。"""
    out = []
    for n in ed.list_all_nodes():
        for p in n.list_input_pins() if hasattr(n, 'list_input_pins') else []:
            for src in p.list_connected_pins():
                out.append('%s.%s <- %s.%s' % (str(n.get_node_title()).split('\n')[0], p.get_pin_name(),
                                               str(src.get_owning_node().get_node_title()).split('\n')[0], src.get_pin_name()))
    return sorted(out)


def components(bp):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    return [lib.get_object(lib.get_data(h)) for h in sds.k2_gather_subobject_data_for_blueprint(bp)]


try:
    abp = unreal.load_asset(ABP)
    BEL.compile_blueprint(abp)
    cdo = unreal.get_default_object(abp.generated_class())
    r = {'parent': BEL.get_blueprint_parent_class(abp).get_name(),
         'defaults': {p: str(cdo.get_editor_property(p).get_name() if cdo.get_editor_property(p) else None)
                      for p in ('radar_grip_animation', 'radar_carry_move_animation', 'radar_raise_animation', 'radar_hold_animation', 'radar_lower_animation')},
         'tunables': {p: cdo.get_editor_property(p) for p in
                      ('radar_raise_play_rate', 'radar_lower_play_rate', 'radar_arm_blend_lift', 'radar_equip_blend_seconds', 'radar_carry_blend_seconds')}}
    for gname in ('AnimGraph', 'EventGraph'):
        ed = G.get_graph_editor_by_name(abp, gname)
        r[gname] = {'errors': [str(n.get_node_title()) for n in ed.list_nodes_with_errors()],
                    'warnings': [str(n.get_node_title()) for n in ed.list_nodes_with_warnings()]}
    r['AnimGraph']['links'] = links(G.get_graph_editor_by_name(abp, 'AnimGraph'))
    r['AnimGraph']['layer_setup'] = [unreal.BoarAnimAuthoringLibrary.export_anim_node_text(n).split(',BlendWeights')[0]
                                     for n in G.get_graph_editor_by_name(abp, 'AnimGraph').list_all_nodes()
                                     if n.get_class().get_name() == 'AnimGraphNode_LayeredBoneBlend']
    # 構えていない間の右腕（地上）：足と同じ同期グループの追従側で、腕振りの BlendSpace を再生しているか
    r['AnimGraph']['swing_player'] = [unreal.BoarAnimAuthoringLibrary.export_anim_node_text(n)
                                      for n in G.get_graph_editor_by_name(abp, 'AnimGraph').list_all_nodes()
                                      if n.get_class().get_name() == 'AnimGraphNode_BlendSpacePlayer']
    bs = unreal.load_asset(ANIM_DIR + '/BS_Player_Locomotion_RadarArm')
    r['swing_blendspace'] = [(s_.get_editor_property('animation').get_name(), round(s_.get_editor_property('sample_value').x, 3),
                              round(s_.get_editor_property('rate_scale'), 3), round(s_.get_editor_property('animation').get_play_length(), 4))
                             for s_ in bs.get_editor_property('sample_data')]
    r['EventGraph']['holding_net'] = [l for l in links(G.get_graph_editor_by_name(abp, 'EventGraph')) if 'bIsHoldingNet' in l or 'OR' in l]
    rep['abp'] = r

    bp = unreal.load_asset(BP_RADAR)
    rcdo = unreal.get_default_object(bp.generated_class())
    mesh = next(c for c in components(bp) if isinstance(c, unreal.StaticMeshComponent))
    rep['radar_gadget'] = {'socket': str(rcdo.get_editor_property('equip_socket_name')), 'component': mesh.get_name(),
                           'mesh': mesh.get_editor_property('static_mesh').get_path_name(),
                           'loc': str(mesh.get_editor_property('relative_location')),
                           'rot': str(mesh.get_editor_property('relative_rotation')),
                           'collision': str(mesh.get_collision_enabled())}
    net = unreal.load_asset(BP_NET)
    sk = next(c for c in components(net) if isinstance(c, unreal.SkeletalMeshComponent))
    rep['net_gadget'] = {'mesh': sk.get_editor_property('skeletal_mesh_asset').get_path_name(),
                         'scale': str(sk.get_editor_property('relative_scale3d')),
                         'old_mesh_exists': unreal.EditorAssetLibrary.does_asset_exist('/Game/REBoarGetch/Art/Meshes/Net/mushitoriami')}

    val = unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem)
    settings = unreal.ValidateAssetsSettings()
    settings.set_editor_property('skip_excluded_directories', False)
    settings.set_editor_property('show_if_no_failures', True)
    data = [unreal.EditorAssetLibrary.find_asset_data(a) for a in ASSETS]
    ret = val.validate_assets_with_settings(data, settings)
    results = ret[-1] if isinstance(ret, tuple) else ret
    rep['validation'] = {k: results.get_editor_property(k) for k in ('num_checked', 'num_valid', 'num_invalid', 'num_warnings', 'num_skipped')}
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_verify_radar_anims.json'), 'w', encoding='utf-8').write(json.dumps(rep, indent=1, default=str, ensure_ascii=False))
unreal.log_warning('[RadarAnim] verify COMPLETE')
