"""ボアレーダーの使用アニメーション（build_radar_anims.py の書き出し）をUEへ組み込む。何度実行しても同じ結果になる。

1. A_Player_Radar_Grip / CarryMove / Raise / HoldLoop / Lower と、歩き・走りの右腕の振り A_Player_Radar_Swing_* を /Game/REBoarGetch/Animation/Player/Radar へImport（50fps、Root Motion無し）。
2. BP_BoarRadarGadget：装備Socketを網と同じ hand_r_net_socket にし、SM_BoarRadar の StaticMeshComponent（RadarMesh、
   当たり判定なし）を build_radar_anims.json の ue_attach（右手で握る位置）に置く。
3. ABP_Player：
   - 親クラスを UBoarPlayerAnimInstance にし、Class Defaults に4つのアニメーションを設定する。
   - BS_Player_Locomotion_RadarArm：BS_Player_Locomotion を複製し、各サンプルを A_Player_Radar_Swing_*（同じ長さ・同じ周期の
     右腕の振り。Idle の位置は腰の横で提げる姿勢）に差し替える。
   - AnimGraph：LocomotionStateMachine → 握りの Layered Blend per Bone（hand_r 以下）→ 構えていない間の右腕の
     Layered Blend per Bone（clavicle_r 以下、重み RadarCarryWeight。中身は地上＝BS_Player_Locomotion_RadarArm
     〔X は NormalizedSpeed、同期グループ GroundLocomotion の追従側なので足の動きとそろう〕と空中＝CarryMove を
     RadarCarryMoveAlpha で混ぜる Two Way Blend）→ 右腕の Layered Blend per Bone
     （clavicle_r 以下、Local Space）→ Slot 'FullBody' → Output Pose。Slot より前に置くので、FullBody の Montage
     （網振り・スタン・ダウン・ゲームオーバー・勝利）はレーダーの腕より優先される。
     右腕の中身：bRadarArmHolding ? HoldLoop : (bRadarArmRaising ? Raise を RadarRaiseTime で評価 : Lower を RadarLowerTime で評価)。
     アニメーションは C++ の Class Defaults から Sequence Pin へつなぎ、長さの正本を1か所にする。
   - EventGraph：bIsHoldingNet（網を持った移動アニメーションを使うか）は網を装備しているときだけにする。
     網を持った移動アニメーションは手を胸の前に置くので、レーダー装備中は普通の歩き・走り（左腕も振る）を使う。
   - コンパイルして保存する。
すでに組み込み済みの AnimGraph（Layered Blend per Bone がある）は作り直さず、設定値だけ確かめる。

Editorを閉じた状態で、Git Bashでプロジェクトのルートから実行する：
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Radar/Scripts/ue_setup_radar_anims.py"
結果：SourceArt/Radar/Logs/ue_setup_radar_anims.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'Animation').replace('\\', '/') + '/'
DST = '/Game/REBoarGetch/Animation/Player/Radar'
SKEL = '/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE_Skeleton'
ABP = '/Game/REBoarGetch/Animation/Player/ABP_Player'
BP_RADAR = '/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget'
RADAR_MESH = '/Game/REBoarGetch/Art/Meshes/BoarRadar/SM_BoarRadar'
FPS = 50
ANIMS = {  # Class Defaults のプロパティ名 → アセット名
    'radar_grip_animation': 'A_Player_Radar_Grip',
    'radar_carry_move_animation': 'A_Player_Radar_CarryMove',
    'radar_raise_animation': 'A_Player_Radar_Raise',
    'radar_hold_animation': 'A_Player_Radar_HoldLoop',
    'radar_lower_animation': 'A_Player_Radar_Lower',
}
SWING_ANIMS = {   # BS_Player_Locomotion のサンプル → 差し替える右腕の振り
    'A_Player_Idle': 'A_Player_Radar_Swing_Idle',
    'A_Player_Walk': 'A_Player_Radar_Swing_Walk',
    'A_Player_BriskWalk': 'A_Player_Radar_Swing_BriskWalk',
    'A_Player_Run': 'A_Player_Radar_Swing_Run',
}
LOCO_BS = '/Game/REBoarGetch/Animation/Player/Locomotion/BS_Player_Locomotion'
SWING_BS = DST + '/BS_Player_Locomotion_RadarArm'
SYNC_GROUP = 'GroundLocomotion'   # Grounded ステートの移動の BlendSpace と同じ同期グループ
STALE = [DST + '/A_Player_Radar_Carry']   # 以前の組み込みで使っていたが、今は Swing_Idle に置き換わったもの
# Raise・Lower が切り替わる瞬間（途中での逆向き）だけを埋める短いBlend（秒）。Raise→Hold は同じ姿勢なので見えない。
ARM_SWITCH_BLEND = 0.06
L = unreal.BoarAnimAuthoringLibrary
E = unreal.EditorAssetLibrary
BEL = unreal.BlueprintEditorLibrary
G = unreal.BlueprintGraphEditor
OUT = {}


def log(msg):
    OUT.setdefault('steps', []).append(msg)
    unreal.log_warning('[RadarAnim] ' + msg)


def import_anims():
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name in list(ANIMS.values()) + list(SWING_ANIMS.values()):
        t = unreal.AssetImportTask()
        t.filename = SRC + name + '.fbx'
        t.destination_path = DST
        t.destination_name = name
        t.automated = True
        t.replace_existing = True
        t.save = False
        ui = unreal.FbxImportUI()
        ui.import_mesh = False
        ui.import_animations = True
        ui.import_materials = False
        ui.import_textures = False
        ui.import_as_skeletal = True
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
        ui.skeleton = unreal.load_asset(SKEL)
        ad = ui.anim_sequence_import_data
        ad.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
        ad.set_editor_property('import_bone_tracks', True)
        ad.set_editor_property('remove_redundant_keys', False)
        ad.set_editor_property('use_default_sample_rate', False)
        ad.set_editor_property('custom_sample_rate', FPS)
        t.options = ui
        tools.import_asset_tasks([t])
        anim = unreal.load_asset(DST + '/' + name)
        assert anim and anim.get_editor_property('skeleton').get_path_name().startswith(SKEL), 'import failed: ' + name
        anim.set_editor_property('enable_root_motion', False)
        E.save_loaded_asset(anim, only_if_is_dirty=False)
        OUT.setdefault('anims', {})[name] = round(anim.get_play_length(), 4)
        log('imported %s (%.4fs)' % (name, anim.get_play_length()))


def ensure_swing_blendspace():
    """BS_Player_Locomotion と同じ並び・倍率の BlendSpace を作り、サンプルを右腕の振りに差し替える。"""
    if not E.does_asset_exist(SWING_BS):
        assert E.duplicate_asset(LOCO_BS, SWING_BS), 'duplicate failed'
        log('created %s from %s' % (SWING_BS, LOCO_BS))
    bs = unreal.load_asset(SWING_BS)
    rows = []
    # sample_data を Python で書き換えても保存されないので、UBlendSpace::ReplaceSampleAnimation を呼ぶ
    for i, smp in enumerate(bs.get_editor_property('sample_data')):
        anim = smp.get_editor_property('animation')
        src = anim.get_name() if anim else None
        dst = src if src in SWING_ANIMS.values() else SWING_ANIMS.get(src)
        assert dst, 'unexpected sample ' + str(src)
        new = unreal.load_asset(DST + '/' + dst)
        assert L.set_blend_space_sample_animation(bs, i, new), 'replace sample failed: ' + dst
    for smp in bs.get_editor_property('sample_data'):
        anim = smp.get_editor_property('animation')
        rows.append((anim.get_name(), round(smp.get_editor_property('sample_value').x, 3), round(smp.get_editor_property('rate_scale'), 3),
                     round(anim.get_play_length(), 4)))
    assert all(r[0] in SWING_ANIMS.values() for r in rows), 'samples not replaced: %s' % rows
    L.resample_blend_space(bs)
    E.save_loaded_asset(bs, only_if_is_dirty=False)
    OUT['swing_blendspace'] = rows
    log('BS_Player_Locomotion_RadarArm samples: %s' % rows)


def setup_radar_gadget():
    attach = json.load(open(os.path.join(ROOT, 'Logs', 'build_radar_anims.json'), encoding='utf-8'))['ue_attach']
    bp = unreal.load_asset(BP_RADAR)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('equip_socket_name', attach['socket'])
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    comp = None
    root = None
    for h in handles:
        if lib.get_object(lib.get_data(h)).get_name().startswith('DefaultSceneRoot'):
            root = h
        c = lib.get_object(lib.get_data(h))
        if isinstance(c, unreal.StaticMeshComponent) and c.get_name().startswith('RadarMesh'):
            comp = c
    if comp is None:
        h, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.StaticMeshComponent,
                                                                     blueprint_context=bp))
        assert not str(fail), fail
        sds.rename_subobject(h, unreal.Text('RadarMesh'))
        comp = lib.get_object(lib.get_data(h))
        log('added RadarMesh')
    comp.set_editor_property('static_mesh', unreal.load_asset(RADAR_MESH))
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property('generate_overlap_events', False)
    comp.set_editor_property('can_character_step_up_on', unreal.CanBeCharacterBase.ECB_NO)
    x, y, z, w = attach['rel_quat_xyzw']
    rot = unreal.Quat(x, y, z, w).rotator()
    comp.set_editor_property('relative_location', unreal.Vector(*attach['rel_loc_cm']))
    comp.set_editor_property('relative_rotation', rot)
    comp.set_editor_property('relative_scale3d', unreal.Vector(*attach['rel_scale']))
    BEL.compile_blueprint(bp)
    OUT['radar_gadget'] = {'socket': str(cdo.get_editor_property('equip_socket_name')),
                           'mesh': comp.get_editor_property('static_mesh').get_path_name(),
                           'loc': str(comp.get_editor_property('relative_location')), 'rot': str(rot)}
    assert E.save_loaded_asset(bp, only_if_is_dirty=False)
    log('BP_BoarRadarGadget socket=%s rot=%s' % (attach['socket'], rot))


def pin(node, name):
    for p in node.list_all_pins():
        if str(p.get_pin_name()) == name:
            return p
    raise RuntimeError('pin %s not found on %s (%s)' % (name, node.get_node_title(), [str(p.get_pin_name()) for p in node.list_all_pins()]))


def connect(a, b):
    assert a.try_create_connection(b), 'connect failed: %s -> %s' % (a.get_pin_name(), b.get_pin_name())


def var_get(ed, name, x, y):
    n = ed.add_get_member_variable_node(name)
    assert n, 'getter failed: ' + name
    n.set_node_pos(unreal.IntPoint(x, y))
    return n.list_output_pins()[0]


def anim_node(abp, graph, cls, x, y, text=None, pins=()):
    n = L.add_anim_graph_node(abp, graph, cls, unreal.Vector2D(x, y))
    assert n, 'node failed: ' + cls.__name__
    if text:
        assert L.import_anim_node_text(n, text), 'import text failed: ' + text
    for p in pins:
        assert L.set_anim_node_pin_visible(n, p, True), 'pin failed: ' + p
    return n


def build_anim_graph(abp):
    ed = G.get_graph_editor_by_name(abp, 'AnimGraph')
    nodes = ed.list_all_nodes()
    if any(n.get_class().get_name() == 'AnimGraphNode_LayeredBoneBlend' for n in nodes):
        log('AnimGraph already has Layered Blend per Bone; left as is')
        return
    sm = next(n for n in nodes if n.get_class().get_name() == 'AnimGraphNode_StateMachine')
    slot = next(n for n in nodes if n.get_class().get_name() == 'AnimGraphNode_Slot')
    root = next(n for n in nodes if n.get_class().get_name() == 'AnimGraphNode_Root')
    sm_pose, slot_src = pin(sm, 'Pose'), pin(slot, 'Source')
    sm_pose.break_pin_links()
    sx, sy = sm.get_node_pos().x, sm.get_node_pos().y
    # Slot と Output Pose を右へずらし、間に握り・右腕のレイヤーを置く
    shift = 1400
    for n in (slot, root):
        p = n.get_node_pos()
        n.set_node_pos(unreal.IntPoint(p.x + shift, p.y))

    grip = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_LayeredBoneBlend, sx + 350, sy,
                     '(LayerSetup=((BranchFilters=((BoneName="hand_r",BlendDepth=0)))))')
    grip_seq = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_SequencePlayer, sx + 50, sy + 200, pins=('Sequence',))
    arm = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_LayeredBoneBlend, sx + 1150, sy,
                    '(LayerSetup=((BranchFilters=((BoneName="clavicle_r",BlendDepth=0)))))')
    holding = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_BlendListByBool, sx + 850, sy + 350,
                        '(BlendTime=(%f,%f),ChildUpateMode=ResetChildOnActivate)' % (ARM_SWITCH_BLEND, ARM_SWITCH_BLEND))
    hold_seq = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_SequencePlayer, sx + 550, sy + 300, pins=('Sequence',))
    raising = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_BlendListByBool, sx + 550, sy + 500,
                        '(BlendTime=(%f,%f))' % (ARM_SWITCH_BLEND, ARM_SWITCH_BLEND))
    raise_eval = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_SequenceEvaluator, sx + 250, sy + 480,
                           '(bShouldLoop=False,bTeleportToExplicitTime=True)', pins=('Sequence',))
    lower_eval = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_SequenceEvaluator, sx + 250, sy + 650,
                           '(bShouldLoop=False,bTeleportToExplicitTime=True)', pins=('Sequence',))

    connect(sm_pose, pin(grip, 'BasePose'))
    connect(pin(grip_seq, 'Pose'), pin(grip, 'BlendPoses_0'))
    connect(var_get(ed, 'RadarGripAnimation', sx - 250, sy + 230), pin(grip_seq, 'Sequence'))
    connect(var_get(ed, 'RadarGripWeight', sx + 100, sy + 330), pin(grip, 'BlendWeights_0'))

    connect(pin(grip, 'Pose'), pin(arm, 'BasePose'))
    connect(pin(holding, 'Pose'), pin(arm, 'BlendPoses_0'))
    connect(var_get(ed, 'RadarArmWeight', sx + 900, sy + 230), pin(arm, 'BlendWeights_0'))
    connect(pin(arm, 'Pose'), slot_src)

    connect(var_get(ed, 'bRadarArmHolding', sx + 600, sy + 250), pin(holding, 'bActiveValue'))
    connect(pin(hold_seq, 'Pose'), pin(holding, 'BlendPose_0'))
    connect(var_get(ed, 'RadarHoldAnimation', sx + 250, sy + 330), pin(hold_seq, 'Sequence'))
    connect(pin(raising, 'Pose'), pin(holding, 'BlendPose_1'))

    connect(var_get(ed, 'bRadarArmRaising', sx + 300, sy + 430), pin(raising, 'bActiveValue'))
    connect(pin(raise_eval, 'Pose'), pin(raising, 'BlendPose_0'))
    connect(pin(lower_eval, 'Pose'), pin(raising, 'BlendPose_1'))
    connect(var_get(ed, 'RadarRaiseAnimation', sx - 50, sy + 480), pin(raise_eval, 'Sequence'))
    connect(var_get(ed, 'RadarRaiseTime', sx - 50, sy + 540), pin(raise_eval, 'ExplicitTime'))
    connect(var_get(ed, 'RadarLowerAnimation', sx - 50, sy + 650), pin(lower_eval, 'Sequence'))
    connect(var_get(ed, 'RadarLowerTime', sx - 50, sy + 710), pin(lower_eval, 'ExplicitTime'))
    log('AnimGraph wired')


def lbb_bone(node):
    text = L.export_anim_node_text(node)
    return text.split('BoneName="')[1].split('"')[0] if 'BoneName="' in text else None


def ensure_carry_layer(abp):
    """握りと右腕のレイヤーの間に、立ち止まり中に腰の横で提げる右腕（Carry）のレイヤーを差し込む（あれば何もしない）。"""
    ed = G.get_graph_editor_by_name(abp, 'AnimGraph')
    lbbs = [n for n in ed.list_all_nodes() if n.get_class().get_name() == 'AnimGraphNode_LayeredBoneBlend']
    if len(lbbs) >= 3:
        log('AnimGraph already has the carry layer; left as is')
        return
    grip = next(n for n in lbbs if lbb_bone(n) == 'hand_r')
    arm = next(n for n in lbbs if lbb_bone(n) == 'clavicle_r')
    grip_out, arm_base = pin(grip, 'Pose'), pin(arm, 'BasePose')
    arm_base.break_pin_links()
    # 右腕のレイヤーと、その入力側の Node を右へずらして場所を空ける
    gx, gy = grip.get_node_pos().x, grip.get_node_pos().y
    for n in ed.list_all_nodes():
        pos = n.get_node_pos()
        if pos.x > gx + 100:
            n.set_node_pos(unreal.IntPoint(pos.x + 400, pos.y))
    carry = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_LayeredBoneBlend, gx + 400, gy,
                      '(LayerSetup=((BranchFilters=((BoneName="clavicle_r",BlendDepth=0)))))')
    carry_seq = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_SequencePlayer, gx + 150, gy - 220, pins=('Sequence',))
    connect(grip_out, pin(carry, 'BasePose'))
    connect(pin(carry_seq, 'Pose'), pin(carry, 'BlendPoses_0'))
    connect(var_get(ed, 'RadarCarryWeight', gx + 150, gy - 80), pin(carry, 'BlendWeights_0'))
    connect(pin(carry, 'Pose'), arm_base)
    log('AnimGraph: carry layer inserted between grip and arm')


def ensure_carry_move(abp):
    """構えていない間の右腕のレイヤーの中身を「地上の腕と CarryMove を RadarCarryMoveAlpha で混ぜる」Blend にする（あれば何もしない）。"""
    ed = G.get_graph_editor_by_name(abp, 'AnimGraph')
    carry_layer = [n for n in ed.list_all_nodes() if n.get_class().get_name() == 'AnimGraphNode_LayeredBoneBlend'
                   and any('RadarCarryWeight' in str(q.get_owning_node().get_node_title()) for q in pin(n, 'BlendWeights_0').list_connected_pins())]
    assert len(carry_layer) == 1, 'carry layer not found'
    src = pin(carry_layer[0], 'BlendPoses_0').list_connected_pins()
    assert len(src) == 1, 'carry layer input missing'
    carry_seq = src[0].get_owning_node()
    dst = pin(carry_seq, 'Pose').list_connected_pins()
    assert len(dst) == 1, 'unexpected carry output %d' % len(dst)
    if carry_seq.get_class().get_name() == 'AnimGraphNode_TwoWayBlend':
        log('AnimGraph already blends the ground arm and CarryMove; left as is')
        return
    if dst[0].get_owning_node().get_class().get_name() == 'AnimGraphNode_TwoWayBlend':
        log('AnimGraph already blends Carry and CarryMove; left as is')
        return
    layer_in = dst[0]
    p = carry_seq.get_node_pos()
    carry_seq.set_node_pos(unreal.IntPoint(p.x - 250, p.y - 120))
    blend = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_TwoWayBlend, p.x + 20, p.y)
    move_seq = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_SequencePlayer, p.x - 250, p.y + 80, pins=('Sequence',))
    layer_in.break_pin_links()
    connect(pin(carry_seq, 'Pose'), pin(blend, 'A'))
    connect(pin(move_seq, 'Pose'), pin(blend, 'B'))
    connect(var_get(ed, 'RadarCarryMoveAnimation', p.x - 500, p.y + 100), pin(move_seq, 'Sequence'))
    connect(var_get(ed, 'RadarCarryMoveAlpha', p.x - 200, p.y + 200), pin(blend, 'Alpha'))
    connect(pin(blend, 'Pose'), layer_in)
    log('AnimGraph: carry layer now blends Carry and CarryMove by RadarCarryMoveAlpha')


def ensure_swing_layer(abp):
    """Two Way Blend の A（地上の腕）を、BS_Player_Locomotion_RadarArm の BlendSpace Player（同期グループの追従側）にする。"""
    ed = G.get_graph_editor_by_name(abp, 'AnimGraph')
    blend = [n for n in ed.list_all_nodes() if n.get_class().get_name() == 'AnimGraphNode_TwoWayBlend'
             and any('RadarCarryMoveAlpha' in str(q.get_owning_node().get_node_title()) for q in pin(n, 'Alpha').list_connected_pins())]
    assert len(blend) == 1, 'carry Two Way Blend not found'
    blend = blend[0]
    text = ('(GroupName="%s",GroupRole=AlwaysFollower,Method=SyncGroup,PlayRate=1.000000,bLoop=True,'
            'BlendSpace="/Script/Engine.BlendSpace1D\'%s.%s\'")' % (SYNC_GROUP, SWING_BS, SWING_BS.split('/')[-1]))
    src = pin(blend, 'A').list_connected_pins()
    old = src[0].get_owning_node() if src else None
    if old and old.get_class().get_name() == 'AnimGraphNode_BlendSpacePlayer':
        assert L.import_anim_node_text(old, text), 'BS player text failed'
        log('AnimGraph: ground arm BlendSpace Player already in place; settings refreshed')
        return
    pos = old.get_node_pos() if old else blend.get_node_pos()
    stale = []
    if old:
        stale.append(old)
        for q in pin(old, 'Sequence').list_connected_pins():
            stale.append(q.get_owning_node())
        pin(blend, 'A').break_pin_links()
    bsp = anim_node(abp, 'AnimGraph', unreal.AnimGraphNode_BlendSpacePlayer, pos.x, pos.y - 60, text)
    connect(pin(bsp, 'Pose'), pin(blend, 'A'))
    connect(var_get(ed, 'NormalizedSpeed', pos.x - 250, pos.y), pin(bsp, 'X'))
    for n in stale:
        for p_ in n.list_all_pins():
            p_.break_pin_links()
    if stale:
        ed.remove_nodes(stale)
    log('AnimGraph: ground arm is BS_Player_Locomotion_RadarArm (sync group %s, follower); removed %d old nodes' % (SYNC_GROUP, len(stale)))


def build_event_graph(abp):
    """bIsHoldingNet = IsA(NetGadget) OR bRadarEquipped にする。"""
    ed = G.get_graph_editor_by_name(abp, 'EventGraph')
    setter = next(n for n in ed.list_all_nodes() if n.get_class().get_name() == 'K2Node_VariableSet' and 'bIsHoldingNet' in str(n.get_node_title())
                  or (n.get_class().get_name() == 'K2Node_VariableSet' and any(str(p.get_pin_name()) == 'bIsHoldingNet' for p in n.list_input_pins())))
    value = pin(setter, 'bIsHoldingNet')
    src = value.list_connected_pins()
    assert len(src) == 1, 'unexpected bIsHoldingNet input %d' % len(src)
    src_node = src[0].get_owning_node()
    if 'Or' in str(src_node.get_node_title()) or 'OR' in str(src_node.get_node_title()):
        # 以前の組み込みで足した「OR bRadarEquipped」を外し、網を装備しているときだけにする
        a_src = pin(src_node, 'A').list_connected_pins()
        assert len(a_src) == 1, 'OR.A input missing'
        b_nodes = [q.get_owning_node() for q in pin(src_node, 'B').list_connected_pins()]
        value.break_pin_links()
        connect(a_src[0], value)
        stale = [src_node] + [n for n in b_nodes if 'bRadarEquipped' in str(n.get_node_title())]
        for n in stale:
            for p_ in n.list_all_pins():
                p_.break_pin_links()
        ed.remove_nodes(stale)
        log('EventGraph: bIsHoldingNet = IsA(NetGadget) (removed OR bRadarEquipped)')
        return
    if True:
        log('EventGraph: bIsHoldingNet is net only; left as is')
        return
    p = setter.get_node_pos()
    orn = None
    for path in ('/Script/Engine.KismetMathLibrary:BooleanOR', '/Script/Engine.KismetMathLibrary.BooleanOR'):
        try:
            orn = ed.add_call_function_node(path)
        except Exception:
            orn = None
        if orn:
            break
    assert orn, 'BooleanOR node failed'
    orn.set_node_pos(unreal.IntPoint(p.x - 220, p.y + 160))
    value.break_pin_links()
    connect(src[0], pin(orn, 'A'))
    connect(var_get(ed, 'bRadarEquipped', p.x - 450, p.y + 260), pin(orn, 'B'))
    connect(pin(orn, 'ReturnValue'), value)
    log('EventGraph: bIsHoldingNet = IsA(NetGadget) OR bRadarEquipped')


def setup_abp():
    abp = unreal.load_asset(ABP)
    parent = BEL.get_blueprint_parent_class(abp)
    if parent != unreal.BoarPlayerAnimInstance.static_class():
        BEL.reparent_blueprint(abp, unreal.BoarPlayerAnimInstance)
        log('reparented ABP_Player (%s → BoarPlayerAnimInstance)' % parent.get_name())
    BEL.compile_blueprint(abp)
    build_anim_graph(abp)
    ensure_carry_layer(abp)
    ensure_carry_move(abp)
    ensure_swing_layer(abp)
    build_event_graph(abp)
    BEL.compile_blueprint(abp)
    cdo = unreal.get_default_object(abp.generated_class())
    for prop, name in ANIMS.items():
        cdo.set_editor_property(prop, unreal.load_asset(DST + '/' + name))
    BEL.compile_blueprint(abp)
    rep = {}
    for gname in ('AnimGraph', 'EventGraph'):
        ed = G.get_graph_editor_by_name(abp, gname)
        rep[gname] = {'errors': [str(n.get_node_title()) + ': ' + str(n.error_msg) for n in ed.list_nodes_with_errors()],
                      'warnings': [str(n.get_node_title()) + ': ' + str(n.error_msg) for n in ed.list_nodes_with_warnings()],
                      'nodes': [str(n.get_node_title()).replace('\n', ' / ') for n in ed.list_all_nodes()]}
    rep['parent'] = BEL.get_blueprint_parent_class(abp).get_name()
    rep['defaults'] = {p: (cdo.get_editor_property(p).get_path_name() if cdo.get_editor_property(p) else None) for p in ANIMS}
    OUT['abp'] = rep
    assert not rep['AnimGraph']['errors'] and not rep['EventGraph']['errors'], 'ABP compile errors'
    assert E.save_loaded_asset(abp, only_if_is_dirty=False)
    log('ABP_Player saved')
    for path in STALE:
        if E.does_asset_exist(path):
            refs = unreal.AssetRegistryHelpers.get_asset_registry().get_referencers(path.rsplit('.', 1)[0],
                                                                                     unreal.AssetRegistryDependencyOptions())
            if refs:
                log('kept %s (still referenced by %s)' % (path, [str(r) for r in refs]))
            else:
                E.delete_asset(path)
                log('deleted unused %s' % path)


try:
    import_anims()
    ensure_swing_blendspace()
    setup_radar_gadget()
    setup_abp()
    OUT['ok'] = True
except Exception:
    OUT['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_setup_radar_anims.json'), 'w', encoding='utf-8').write(json.dumps(OUT, indent=1, default=str, ensure_ascii=False))
unreal.log_warning('[RadarAnim] setup COMPLETE')
