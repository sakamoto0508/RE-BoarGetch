"""剣ガジェット（BP_SwordGadget）の見た目と持ち位置を、UE上の実アセットで固定カメラから撮ります（PIEなし、Map は保存しない）。
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/EnergyBlade/Scripts/capture_sword_gadget.py"
Writes SourceArt/EnergyBlade/Screenshots/ue/<shot>_<cam>.png と capture_log.json（握り・判定点の座標）。

- model_*：剣だけ。明るい L_Stage01 と暗い研究所
- idle_*：BP_PlayerCharacter を ABP の待機で動かし、実際の装備（UGadgetComponent::EquipGadget）と同じ規則で装着
- pose_*：走行・ジャンプ等の1コマで止めた Skeletal Mesh Actor（ガジェット用の腕レイヤーなし。剣の装備中に ABP が使う元の姿勢）
"""
import json, os, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Screenshots', 'ue').replace('\\', '/')
STAGE = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
LAB = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
PLAYER = '/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C'
SWORD = '/Game/REBoarGetch/BP/Gadget/BP_SwordGadget.BP_SwordGadget_C'
BODY = '/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE'
ANIMS = '/Game/REBoarGetch/'
P = (3160.0, -1650.0, 480.0)   # 見張り台の床 + Capsule の半分。プレイヤーは -X を向く（yaw 180）
CAMS = {  # name: (offset, pitch, yaw)
    'front34': ((-150, -100, 40), -10, 33.7),
    'front34b': ((-150, 100, 40), -10, -33.7),
    'side': ((0, -130, 20), -4, 90),
    'tps': ((230, 40, 110), -16, 190),
}
POSES = [  # name, anim, 0..1 の位置
    ('run_a', 'A_Player_Run', 0.0), ('run_b', 'A_Player_Run', 0.5),
    ('walk', 'A_Player_BriskWalk', 0.25), ('jump', 'A_Player_JumpStart', 0.6), ('fall', 'A_Player_FallLoop', 0.0),
]
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1500, 'log': {}}


def vec(v):
    return [round(x, 2) for x in v.to_tuple()]


def shaders():
    stable = 0
    while stable < 3:
        if LIB.get_remaining_shader_jobs() > 0:
            LIB.finish_shader_compilation()
            stable = 0
        else:
            stable += 1
        yield 5


def shot(name, base, cam):
    off, pitch, yaw = cam
    ues.set_level_viewport_camera_info(unreal.Vector(*[base[i] + off[i] for i in range(3)]), unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
    yield 20
    unreal.SystemLibrary.execute_console_command(ues.get_editor_world(), 'HighResShot 1280x960 filename=%s/%s.png' % (OUT, name))
    yield 30


def spawn(path, loc, yaw=0.0):
    a = eas.spawn_actor_from_class(unreal.load_class(None, path), unreal.Vector(*loc), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    for c in a.get_components_by_class(unreal.BillboardComponent):   # Editor だけに出る Actor のアイコンを写さない
        c.set_visibility(False)
    return a


def open_level(path):
    unreal.EditorLoadingAndSavingUtils.load_map(path)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)


def comp(actor, name):
    return next(c for c in actor.get_components_by_class(unreal.SceneComponent) if c.get_name() == name)


def attach(sword, mesh):
    socket = sword.get_editor_property('equip_socket_name')
    assert mesh.does_socket_exist(socket), socket
    S = unreal.AttachmentRule
    sword.attach_to_component(mesh, socket, S.SNAP_TO_TARGET, S.SNAP_TO_TARGET, S.KEEP_WORLD, False)


def points(sword):
    blade = comp(sword, 'BladeMesh')
    return {n: vec(blade.get_socket_location(n)) for n in ('BladeBase', 'BladeMid', 'BladeTip')}


def model_shots(prefix, center):
    # 剣は +Z が刃先、XZ が広い面。GripRoot の回転を打ち消して、剣そのものを立てて置く。
    s = spawn(SWORD, center)
    g = comp(s, 'GripRoot')
    g.set_relative_location_and_rotation(unreal.Vector(0, 0, 0), unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0), False, False)
    yield 10
    yield from shaders()
    mid = (center[0], center[1], center[2] + 37.0)
    for cam, v in {'front': ((0, -115, 0), 0, 90), 'side': ((-115, 0, 0), 0, 0), 'oblique': ((-80, -80, 25), -12.5, 45)}.items():
        yield from shot('%s_%s' % (prefix, cam), mid, v)
    yield from shot('%s_handle' % prefix, (center[0], center[1], center[2] + 4.0), ((-28, -42, 12), -13, 56.3))
    s.destroy_actor()


def find_anim(name):
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    for a in ar.get_assets_by_path(ANIMS, True):
        if str(a.asset_name) == name:
            return a.get_asset()
    raise RuntimeError('anim not found ' + name)


def posed_body(rel, anim, t):
    base = unreal.Transform(location=unreal.Vector(*P), rotation=unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0))
    x = unreal.MathLibrary.compose_transforms(rel, base)
    actor = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, x.translation, x.rotation.rotator())
    actor.set_actor_scale3d(x.scale3d)
    body = actor.skeletal_mesh_component
    body.set_skinned_asset_and_update(unreal.load_asset(BODY))
    body.set_editor_property('animation_mode', unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    data = unreal.SingleAnimationPlayData()
    for k, v in dict(anim_to_play=anim, saved_looping=False, saved_playing=False, saved_position=t).items():
        data.set_editor_property(k, v)
    body.set_editor_property('animation_data', data)
    body.set_update_animation_in_editor(True)
    return actor, body


def run():
    os.makedirs(OUT, exist_ok=True)
    open_level(STAGE)
    yield 60
    yield from model_shots('model_stage', (P[0], P[1], P[2]))
    player = spawn(PLAYER, P, 180.0)
    mesh = player.get_component_by_class(unreal.SkeletalMeshComponent)
    rel = mesh.get_relative_transform()
    mesh.set_update_animation_in_editor(True)
    sword = spawn(SWORD, P)
    attach(sword, mesh)
    yield 30
    yield from shaders()
    log = state['log']
    log['idle'] = {'hand_r': vec(mesh.get_socket_location('hand_r')), 'grip': vec(comp(sword, 'HandleMesh').get_world_location()),
                   'scale': vec(comp(sword, 'BladeMesh').get_world_scale()), 'points': points(sword)}
    for cam in CAMS:
        yield from shot('idle_' + cam, P, CAMS[cam])
    hand = mesh.get_socket_location('hand_r').to_tuple()
    yield from shot('idle_grip', hand, ((-45, -45, 20), -17, 45))
    yield from shot('idle_grip_b', hand, ((-45, 45, 20), -17, -45))
    sword.destroy_actor()
    player.destroy_actor()

    for name, anim_name, t in POSES:
        anim = find_anim(anim_name)
        actor, body = posed_body(rel, anim, anim.get_play_length() * t)
        yield 10
        sword = spawn(SWORD, P)
        attach(sword, body)
        yield 10
        yield from shaders()
        log[name] = {'anim': anim.get_path_name(), 'hand_r': vec(body.get_socket_location('hand_r')), 'points': points(sword)}
        for cam in ('front34', 'front34b', 'tps'):
            yield from shot('pose_%s_%s' % (name, cam), P, CAMS[cam])
        sword.destroy_actor()
        actor.destroy_actor()

    bs = unreal.load_asset('/Game/REBoarGetch/Animation/Player/Locomotion/BS_Player_Locomotion')
    log['locomotion'] = [(x.get_editor_property('animation').get_name(), vec(x.get_editor_property('sample_value')))
                         for x in bs.get_editor_property('sample_data')]
    open_level(LAB)
    yield 60
    start = next((a for a in eas.get_all_level_actors() if isinstance(a, unreal.PlayerStart)), None)
    loc = start.get_actor_location().to_tuple() if start else (0.0, 0.0, 120.0)
    log['lab_at'] = [round(x, 1) for x in loc]
    yield from model_shots('model_lab', loc)
    yaw = 180.0
    player = spawn(PLAYER, loc, yaw)
    mesh = player.get_component_by_class(unreal.SkeletalMeshComponent)
    mesh.set_update_animation_in_editor(True)
    sword = spawn(SWORD, loc)
    attach(sword, mesh)
    yield 30
    yield from shaders()
    for cam in ('front34', 'tps'):
        yield from shot('idle_lab_' + cam, loc, CAMS[cam])


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    state['log']['error'] = err
    with open(OUT + '/capture_log.json', 'w') as f:
        json.dump(state['log'], f, indent=1)
    unreal.log_warning('[Sword] capture COMPLETE error=%s' % err)
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    unreal.SystemLibrary.quit_editor()


def tick(dt):
    if state['busy']:
        return
    state['busy'] = True
    try:
        if time.monotonic() > state['deadline']:
            raise TimeoutError('timeout')
        if state['wait'] > 0:
            state['wait'] -= 1
            return
        state['wait'] = next(state['gen']) or 0
    except StopIteration:
        finish()
    except Exception:
        finish(traceback.format_exc())
    finally:
        state['busy'] = False


unreal.EditorPythonScripting.set_keep_python_script_alive(True)
state['gen'] = run()
state['h'] = unreal.register_slate_post_tick_callback(tick)
