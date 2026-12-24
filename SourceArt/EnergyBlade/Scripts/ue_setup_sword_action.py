"""剣の攻撃Montage・調整値・右腕のレイヤーをUEへ組み込みます（headless commandlet、再実行可）。

Editorを閉じた状態で、Git Bashでプロジェクトのルートから実行する：
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/EnergyBlade/Scripts/ue_setup_sword_action.py"

1. AM_Player_Sword_*：攻撃5種のアニメーションを Slot 'FullBody' で再生する Montage（なければ作る）。
2. DA_Sword_Attacks：時間・移動・入力の調整値。なければ下の初期値で作る。あれば調整済みの値を残し、Montage が空の攻撃だけ設定する。
3. BP_SwordGadget：親クラスを ASwordGadget にし、DA_Sword_Attacks を設定する。握り位置（GripRoot）と装備先は変えない。
4. BS_Player_Locomotion_SwordArm：BS_Player_Locomotion を複製し、サンプルを A_Player_Sword_Carry_* に差し替える。
5. ABP_Player：Slot 'FullBody' の直前に、剣を持つ右腕の Layered Blend per Bone（clavicle_r 以下、重み SwordCarryWeight）を差し込む。
   中身は地上＝BS_Player_Locomotion_SwordArm（同期グループ GroundLocomotion の追従側）と空中＝SwordCarryAirAnimation を
   SwordCarryAirAlpha で混ぜる Two Way Blend。Slot より前なので、攻撃の Montage が腕より優先される。
結果：SourceArt/EnergyBlade/Logs/ue_setup_sword_action.json
"""
import json, os, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ANIM = '/Game/REBoarGetch/Animation/Player/Sword'
ABP = '/Game/REBoarGetch/Animation/Player/ABP_Player'
BP = '/Game/REBoarGetch/BP/Gadget/BP_SwordGadget'
DATA_DIR, DATA_NAME = '/Game/REBoarGetch/DataAssets/Gadget', 'DA_Sword_Attacks'
LOCO_BS = '/Game/REBoarGetch/Animation/Player/Locomotion/BS_Player_Locomotion'
ARM_BS = ANIM + '/BS_Player_Locomotion_SwordArm'
SYNC_GROUP = 'GroundLocomotion'
SLOT = 'FullBody'
CARRY = {'A_Player_Idle': 'A_Player_Sword_Carry_Idle', 'A_Player_Walk': 'A_Player_Sword_Carry_Walk',
         'A_Player_BriskWalk': 'A_Player_Sword_Carry_BriskWalk', 'A_Player_Run': 'A_Player_Sword_Carry_Run'}
# 攻撃ごとの初期値。DA を作るときだけ使う（以後の正本は DA）。
ATTACKS = {
    'attack1': ('Attack1', dict(startup_time=0.12, chain_time=0.32, cancel_time=0.32, end_time=0.46, blend_in_time=0.06,
                                move_distance=60.0, move_start_time=0.06, move_end_time=0.22)),
    'attack2': ('Attack2', dict(startup_time=0.15, chain_time=0.36, cancel_time=0.36, end_time=0.50, blend_in_time=0.06,
                                move_distance=70.0, move_start_time=0.08, move_end_time=0.24)),
    'attack3': ('Attack3', dict(startup_time=0.23, chain_time=0.72, cancel_time=0.50, end_time=0.72, blend_in_time=0.06,
                                move_distance=110.0, move_start_time=0.14, move_end_time=0.34)),
    'dash': ('DashAttack', dict(startup_time=0.10, chain_time=0.38, cancel_time=0.38, end_time=0.55, blend_in_time=0.08)),
    'air': ('AirAttack', dict(startup_time=0.14, chain_time=0.38, cancel_time=0.38, end_time=0.52, blend_in_time=0.06)),
}
MONTAGE_BLEND_OUT = 0.15

L, E = unreal.BoarAnimAuthoringLibrary, unreal.EditorAssetLibrary
BEL, G = unreal.BlueprintEditorLibrary, unreal.BlueprintGraphEditor
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
OUT = {'steps': []}


def log(msg):
    OUT['steps'].append(msg)
    unreal.log_warning('[SwordAction] ' + msg)


def save(asset):
    assert E.save_loaded_asset(asset, only_if_is_dirty=False), 'save failed: ' + asset.get_name()


def ensure_montage(suffix):
    name = 'AM_Player_Sword_' + suffix
    path = ANIM + '/' + name
    anim = unreal.load_asset(ANIM + '/A_Player_Sword_' + suffix)
    assert anim, 'animation missing: ' + suffix
    if not E.does_asset_exist(path):
        factory = unreal.AnimMontageFactory()
        factory.set_editor_property('target_skeleton', anim.get_editor_property('skeleton'))
        factory.set_editor_property('source_animation', anim)
        montage = TOOLS.create_asset(name, ANIM, unreal.AnimMontage, factory)
        assert montage, 'montage not created: ' + name
        blend = montage.get_editor_property('blend_out')
        blend.set_editor_property('blend_time', MONTAGE_BLEND_OUT)
        montage.set_editor_property('blend_out', blend)
        save(montage)
        log('created ' + name)
    montage = unreal.load_asset(path)
    tracks = montage.get_editor_property('slot_anim_tracks')
    if str(tracks[0].get_editor_property('slot_name')) != SLOT:
        track = tracks[0]   # 配列から取り出すと複製になるので、書き換えた後に配列へ戻す
        track.set_editor_property('slot_name', SLOT)
        tracks[0] = track
        montage.set_editor_property('slot_anim_tracks', tracks)
        save(montage)
    slots = [str(t.get_editor_property('slot_name')) for t in montage.get_editor_property('slot_anim_tracks')]
    OUT.setdefault('montages', {})[name] = {'length': round(montage.get_play_length(), 3), 'slots': slots,
                                            'blend_out': montage.get_editor_property('blend_out').get_editor_property('blend_time')}
    assert slots == [SLOT] and abs(montage.get_play_length() - anim.get_play_length()) < 0.01, 'unexpected montage: ' + name
    return montage


def ensure_data():
    path = DATA_DIR + '/' + DATA_NAME
    created = not E.does_asset_exist(path)
    if created:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', unreal.SwordAttackDataAsset)
        assert TOOLS.create_asset(DATA_NAME, DATA_DIR, unreal.SwordAttackDataAsset, factory), 'data asset not created'
    data = unreal.load_asset(path)
    changed = created
    for prop, (suffix, values) in ATTACKS.items():
        montage = ensure_montage(suffix)
        entry = data.get_editor_property(prop)
        if created:
            for k, v in values.items():
                entry.set_editor_property(k, v)
        if entry.get_editor_property('montage') is None:
            entry.set_editor_property('montage', montage)
            changed = True
        data.set_editor_property(prop, entry)
    if changed:
        save(data)
    OUT['data'] = {p: data.get_editor_property(p).export_text() for p in ATTACKS}
    log('%s %s' % (DATA_NAME, 'created' if created else 'kept'))
    return data


def bp_layout(bp):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    out = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if isinstance(o, unreal.SceneComponent):
            out[o.get_name()] = '%s %s %s' % tuple(o.get_editor_property(p) for p in ('relative_location', 'relative_rotation', 'relative_scale3d'))
    cdo = unreal.get_default_object(bp.generated_class())
    for p in ('equip_socket_name', 'use_style', 'cooldown_seconds', 'can_move_while_using'):
        try:
            out[p] = str(cdo.get_editor_property(p))
        except Exception:
            out[p] = str(cdo.get_editor_property('b_' + p))
    return out


def setup_gadget(data):
    bp = unreal.load_asset(BP)
    before = bp_layout(bp)
    if BEL.get_blueprint_parent_class(bp) != unreal.SwordGadget.static_class():
        BEL.reparent_blueprint(bp, unreal.SwordGadget)
        log('BP_SwordGadget reparented to SwordGadget')
    BEL.compile_blueprint(bp)
    unreal.get_default_object(bp.generated_class()).set_editor_property('attack_data', data)
    BEL.compile_blueprint(bp)
    after = bp_layout(bp)
    OUT['gadget'] = {'before': before, 'after': after}
    assert before == after, 'BP_SwordGadget layout changed'
    assert unreal.get_default_object(bp.generated_class()).get_editor_property('attack_data') == data
    save(bp)


def ensure_arm_blendspace():
    if not E.does_asset_exist(ARM_BS):
        assert E.duplicate_asset(LOCO_BS, ARM_BS), 'duplicate failed'
    bs = unreal.load_asset(ARM_BS)
    # sample_data を Python で書き換えても保存されないので、専用の関数で差し替える
    for i, smp in enumerate(bs.get_editor_property('sample_data')):
        src = smp.get_editor_property('animation').get_name()
        dst = src if src in CARRY.values() else CARRY[src]
        assert L.set_blend_space_sample_animation(bs, i, unreal.load_asset(ANIM + '/' + dst)), 'replace failed: ' + dst
    L.resample_blend_space(bs)
    save(bs)
    OUT['blendspace'] = {str(x): L.describe_blend_weights(bs, x) for x in (0.0, 0.25, 0.5, 0.75, 1.0)}
    OUT['blendspace_source'] = {str(x): L.describe_blend_weights(unreal.load_asset(LOCO_BS), x) for x in (0.0, 0.25, 0.5, 0.75, 1.0)}
    log('BS_Player_Locomotion_SwordArm ready')


def pin(node, name):
    for p in node.list_all_pins():
        if str(p.get_pin_name()) == name:
            return p
    raise RuntimeError('pin %s not found on %s' % (name, node.get_node_title()))


def connect(a, b):
    assert a.try_create_connection(b), 'connect failed: %s -> %s' % (a.get_pin_name(), b.get_pin_name())


def var_get(ed, name, x, y):
    n = ed.add_get_member_variable_node(name)
    assert n, 'getter failed: ' + name
    n.set_node_pos(unreal.IntPoint(x, y))
    return n.list_output_pins()[0]


def anim_node(abp, cls, x, y, text=None, pins=()):
    n = L.add_anim_graph_node(abp, 'AnimGraph', cls, unreal.Vector2D(x, y))
    assert n, 'node failed: ' + cls.__name__
    if text:
        assert L.import_anim_node_text(n, text), 'import text failed: ' + text
    for p in pins:
        assert L.set_anim_node_pin_visible(n, p, True), 'pin failed: ' + p
    return n


def cls_name(n):
    return n.get_class().get_name()


def has_sword_layer(nodes):
    return any(cls_name(n) == 'AnimGraphNode_LayeredBoneBlend'
               and any('SwordCarryWeight' in str(q.get_owning_node().get_node_title()) for q in pin(n, 'BlendWeights_0').list_connected_pins())
               for n in nodes)


def setup_abp():
    abp = unreal.load_asset(ABP)
    ed = G.get_graph_editor_by_name(abp, 'AnimGraph')
    nodes = ed.list_all_nodes()
    if has_sword_layer(nodes):
        log('AnimGraph already has the sword arm layer; left as is')
    else:
        slots = [n for n in nodes if cls_name(n) == 'AnimGraphNode_Slot']
        assert len(slots) == 1 and SLOT in L.export_anim_node_text(slots[0]), 'FullBody slot not found'
        slot = slots[0]
        root = next(n for n in nodes if cls_name(n) == 'AnimGraphNode_Root')
        src = pin(slot, 'Source').list_connected_pins()
        assert len(src) == 1, 'slot source missing'
        x, y = slot.get_node_pos().x, slot.get_node_pos().y
        for n in (slot, root):
            n.set_node_pos(unreal.IntPoint(n.get_node_pos().x + 900, n.get_node_pos().y))
        layer = anim_node(abp, unreal.AnimGraphNode_LayeredBoneBlend, x + 600, y,
                          '(LayerSetup=((BranchFilters=((BoneName="clavicle_r",BlendDepth=0)))))')
        blend = anim_node(abp, unreal.AnimGraphNode_TwoWayBlend, x + 350, y + 250)
        ground = anim_node(abp, unreal.AnimGraphNode_BlendSpacePlayer, x + 50, y + 250,
                           '(GroupName="%s",GroupRole=AlwaysFollower,Method=SyncGroup,PlayRate=1.000000,bLoop=True,'
                           'BlendSpace="/Script/Engine.BlendSpace1D\'%s.%s\'")' % (SYNC_GROUP, ARM_BS, ARM_BS.split('/')[-1]))
        air = anim_node(abp, unreal.AnimGraphNode_SequencePlayer, x + 50, y + 450, pins=('Sequence',))
        pin(slot, 'Source').break_pin_links()
        connect(src[0], pin(layer, 'BasePose'))
        connect(var_get(ed, 'NormalizedSpeed', x - 200, y + 300), pin(ground, 'X'))
        connect(var_get(ed, 'SwordCarryAirAnimation', x - 200, y + 480), pin(air, 'Sequence'))
        connect(pin(ground, 'Pose'), pin(blend, 'A'))
        connect(pin(air, 'Pose'), pin(blend, 'B'))
        connect(var_get(ed, 'SwordCarryAirAlpha', x + 100, y + 600), pin(blend, 'Alpha'))
        connect(pin(blend, 'Pose'), pin(layer, 'BlendPoses_0'))
        connect(var_get(ed, 'SwordCarryWeight', x + 350, y + 450), pin(layer, 'BlendWeights_0'))
        connect(pin(layer, 'Pose'), pin(slot, 'Source'))
        log('AnimGraph: sword arm layer inserted before FullBody')
    BEL.compile_blueprint(abp)
    cdo = unreal.get_default_object(abp.generated_class())
    cdo.set_editor_property('sword_carry_air_animation', unreal.load_asset(ANIM + '/A_Player_Sword_Carry_Air'))
    BEL.compile_blueprint(abp)

    # 保存前に、差し込み後のつながりとコンパイル結果を読み直して確かめる
    rep = {}
    for g in ('AnimGraph', 'EventGraph'):
        e = G.get_graph_editor_by_name(abp, g)
        rep[g] = {'errors': [str(n.error_msg) for n in e.list_nodes_with_errors()],
                  'warnings': [str(n.error_msg) for n in e.list_nodes_with_warnings()]}
        assert not rep[g]['errors'], '%s has errors: %s' % (g, rep[g]['errors'])
    ed = G.get_graph_editor_by_name(abp, 'AnimGraph')
    chain, node = [], next(n for n in ed.list_all_nodes() if cls_name(n) == 'AnimGraphNode_Root')
    while node:
        chain.append(cls_name(node))
        nxt = None
        for name in ('Result', 'Source', 'BasePose'):
            for p in node.list_input_pins():
                if str(p.get_pin_name()) == name and p.list_connected_pins():
                    nxt = p.list_connected_pins()[0].get_owning_node()
        node = nxt
    rep['chain'] = chain
    assert has_sword_layer(ed.list_all_nodes()) and chain.count('AnimGraphNode_LayeredBoneBlend') == 4, 'unexpected pose chain %s' % chain
    cdo = unreal.get_default_object(abp.generated_class())
    rep['air'] = cdo.get_editor_property('sword_carry_air_animation').get_name()
    rep['radar_kept'] = all(cdo.get_editor_property(p) for p in ('radar_grip_animation', 'radar_carry_move_animation',
                                                                  'radar_raise_animation', 'radar_hold_animation', 'radar_lower_animation'))
    assert rep['radar_kept'], 'radar defaults lost'
    OUT['abp'] = rep
    save(abp)
    log('ABP_Player saved')


try:
    setup_gadget(ensure_data())
    ensure_arm_blendspace()
    setup_abp()
    OUT['ok'] = True
except Exception:
    OUT['error'] = traceback.format_exc()
    unreal.log_error('[SwordAction] ' + OUT['error'])
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
with open(os.path.join(ROOT, 'Logs', 'ue_setup_sword_action.json'), 'w', encoding='utf-8') as f:
    json.dump(OUT, f, indent=1, default=str, ensure_ascii=False)
unreal.log_warning('[SwordAction] setup %s' % ('COMPLETE' if OUT.get('ok') else 'FAILED'))
