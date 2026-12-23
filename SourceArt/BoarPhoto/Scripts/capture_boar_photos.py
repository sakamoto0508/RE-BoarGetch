"""ボア個体写真（EncyclopediaPhoto）の原画を、実際のStage Levelで撮影します（PIEは使いません。Levelは保存しません）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/BoarPhoto/Scripts/capture_boar_photos.py" [-BoarPhotoOnly=Stage01_Boar_001,Stage02_Boar_003]
出力: Saved/Verification/BoarPhoto/raw/<BoarUniqueId>.png（2048x2048。make_boar_photos.jsで512x512へ縮小します）

- 各個体のBP（BoarClass）をEditor Worldへ一時的に置き、MeshをSingle Node再生へ切り替えて、指定したアニメーションの指定時刻で止めます。
  Editor WorldではBeginPlayが走らないため、AI・移動・捕獲は動きません。撮影後にActorを消し、Levelは保存しません。
- カメラはSceneCapture2Dです。Editorのアイコン（Light・SpawnPoint等）は写りません。
- 構図はSHOTSで個体ごとに決めます。カメラ距離は、Meshの境界が画面のFILLの範囲へ収まるように自動で求めます（全個体の大きさをそろえるため）。
"""
import math, os, time, traceback, unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved/Verification/BoarPhoto/raw').replace(chr(92), '/')
SIZE = 2048
# Mesh境界の箱が画面の半幅に対して占める割合。境界は実際の輪郭より大きいので、見た目の占有率はこれより小さくなります。
FILL = 1.05
# 補助光：カメラの斜め上に置く影なしの点光源。Stageの太陽光の向きは変えず、ボアの陰の側だけを少し持ち上げます（全個体共通）。
FILL_LIGHT_CANDELA = 30.0
FILL_LIGHT_OFFSET = (0.0, 0.0, 150.0)
ANIM = '/Game/REBoarGetch/Animation/Boar/A_Boar_'
BP = '/Game/REBoarGetch/BP/Boar/BP_%sBoar'

# id: BoarUniqueId / level: 撮影するStage / bp: 個体のBoarClass / anim, t: 止めるアニメーションと時刻（秒）
# spawn: 立たせる場所（そのStageのSpawnPointId）/ offset: SpawnPointからのずらし（cm, World XY）
# view: カメラを置くWorldの方角（度。背景を選ぶ）/ turn: カメラから見たボアの向き（0=正面、90=右向きの真横、-90=左向き）
# pitch: カメラの見下ろし角（度）/ fov: 画角 / lift: 注視点の上下（境界の高さに対する割合。+で被写体が下寄り）
SHOTS = [
    dict(id='Stage01_Boar_001', level='/Game/REBoarGetch/Levels/Stage01/L_Stage01', bp='Normal', anim='Alert', t=0.30,
         spawn='Stage01_Spawn_002', offset=(0, 0), view=90, turn=-35, pitch=10, fov=38, lift=0.05),
    dict(id='Stage01_Boar_002', level='/Game/REBoarGetch/Levels/Stage01/L_Stage01', bp='Normal', anim='Run', t=0.17,
         spawn='Stage01_Spawn_005', offset=(0, 0), view=0, turn=80, pitch=7, fov=38, lift=0.0),
    dict(id='Stage01_Boar_003', level='/Game/REBoarGetch/Levels/Stage01/L_Stage01', bp='Normal', anim='AttackTelegraph', t=0.70,
         spawn='Stage01_Spawn_001', offset=(0, 0), view=0, turn=-20, pitch=4, fov=38, lift=0.0),
    dict(id='Stage02_Boar_001', level='/Game/REBoarGetch/Levels/Stage02/L_Stage02', bp='Normal', anim='Walk', t=0.12,
         spawn='Stage02_Spawn_003', offset=(0, 0), view=0, turn=-60, pitch=14, fov=38, lift=0.05),
    dict(id='Stage02_Boar_002', level='/Game/REBoarGetch/Levels/Stage02/L_Stage02', bp='Normal', anim='PivotBrace', t=0.25,
         spawn='Stage02_Spawn_004', offset=(0, 0), view=-20, turn=65, pitch=10, fov=38, lift=0.0),
    dict(id='Stage02_Boar_003', level='/Game/REBoarGetch/Levels/Stage02/L_Stage02', bp='Red', anim='Charge', t=0.10,
         spawn='Stage02_Spawn_003', offset=(0, 0), view=225, turn=20, pitch=5, fov=38, lift=0.0),
    dict(id='Stage02_Boar_004', level='/Game/REBoarGetch/Levels/Stage02/L_Stage02', bp='Blue', anim='Tired', t=0.50,
         spawn='Stage02_Spawn_003', offset=(0, 0), view=180, turn=-50, pitch=16, fov=38, lift=0.05),
]

ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
RLIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
args = unreal.SystemLibrary.get_command_line().split()
ONLY = next((a.split('=', 1)[1].split(',') for a in args if a.startswith('-BoarPhotoOnly=')), None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1800, 'log': []}


def log(msg):
    state['log'].append(msg)


def shaders():
    if RLIB is None:
        yield 60
        return
    stable = 0
    while stable < 3:
        if RLIB.get_remaining_shader_jobs() > 0:
            RLIB.finish_shader_compilation()
            stable = 0
        else:
            stable += 1
        yield 5


def spawn_points():
    pts = {}
    for a in eas.get_all_level_actors():
        try:
            pts[str(a.get_editor_property('spawn_point_id'))] = a.get_actor_location()
        except Exception:
            pass
    return pts


def ground(world, x, y, z):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, z + 300), unreal.Vector(x, y, z - 2000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple() if hit else None
    return t[4].z if t and t[0] else z


def frame_distance(extent, fwd, right, up, fov):
    """境界の箱の8頂点がすべて画面の±FILLへ収まる、注視点からのカメラ距離を返します。"""
    tan = math.tan(math.radians(fov) / 2) * FILL
    need = 0.0
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                p = unreal.Vector(extent.x * sx, extent.y * sy, extent.z * sz)
                f = p.dot(fwd)  # カメラへ向かう方向が+（カメラに近い）
                need = max(need, f + abs(p.dot(right)) / tan, f + abs(p.dot(up)) / tan)
    return need


def shoot(shot, world, pts, cap, rt):
    base = pts[shot['spawn']]
    x, y = base.x + shot['offset'][0], base.y + shot['offset'][1]
    gz = ground(world, x, y, base.z)
    cls = unreal.EditorAssetLibrary.load_blueprint_class(BP % shot['bp'])
    half = unreal.get_default_object(cls).get_component_by_class(unreal.CapsuleComponent).get_unscaled_capsule_half_height()
    # カメラはviewの方角に置き、ボアはカメラから見てturnの向きになるよう回します（turn=0でカメラを正面に見る）。
    boar_yaw = shot['view'] - shot['turn']
    boar = eas.spawn_actor_from_class(cls, unreal.Vector(x, y, gz + half + 2), unreal.Rotator(roll=0, pitch=0, yaw=boar_yaw))
    boar.set_actor_label('BoarPhoto_' + shot['id'])
    mesh = boar.get_component_by_class(unreal.SkeletalMeshComponent)
    mesh.set_update_animation_in_editor(True)
    mesh.override_animation_data(unreal.load_asset(ANIM + shot['anim']), False, False, shot['t'], 0.0)
    yield 20
    origin, extent, _ = unreal.SystemLibrary.get_component_bounds(mesh)
    view = math.radians(shot['view'])
    pitch = math.radians(shot['pitch'])
    to_cam = unreal.Vector(math.cos(view) * math.cos(pitch), math.sin(view) * math.cos(pitch), math.sin(pitch))
    right = unreal.Vector(-math.sin(view), math.cos(view), 0)
    up = to_cam.cross(right) * -1.0
    target = unreal.Vector(origin.x, origin.y, origin.z + extent.z * 2 * shot['lift'])
    dist = frame_distance(extent, to_cam, right, up, shot['fov'])
    cam = target + to_cam * dist
    fill = eas.spawn_actor_from_class(unreal.PointLight, cam + unreal.Vector(*FILL_LIGHT_OFFSET))
    lc = fill.point_light_component
    lc.set_editor_property('intensity_units', unreal.LightUnits.CANDELAS)
    lc.set_intensity(FILL_LIGHT_CANDELA)
    lc.set_attenuation_radius(dist * 3)
    lc.set_cast_shadows(False)
    cc = cap.capture_component2d
    cc.set_editor_property('fov_angle', float(shot['fov']))
    cap.set_actor_location_and_rotation(cam, unreal.MathLibrary.find_look_at_rotation(cam, target), False, False)
    # 1回目はStreaming・影のキャッシュが追いつかないことがあるため、数回撮ってから書き出します。
    for _ in range(4):
        cc.capture_scene()
        yield 6
    unreal.RenderingLibrary.export_render_target(world, rt, OUT, shot['id'] + '.png')
    log('%s anim=%s t=%.2f spawn=%s ground=%.0f yaw=%.0f bounds=%s/%s dist=%.0f cam=%s' % (
        shot['id'], shot['anim'], shot['t'], shot['spawn'], gz, boar_yaw, origin, extent, dist, cam))
    yield 5
    eas.destroy_actor(boar)
    eas.destroy_actor(fill)


def run():
    os.makedirs(OUT, exist_ok=True)
    shots = [s for s in SHOTS if ONLY is None or s['id'] in ONLY]
    for level in sorted({s['level'] for s in shots}):
        unreal.EditorLoadingAndSavingUtils.load_map(level)
        yield 60
        yield from shaders()
        world = ues.get_editor_world()
        assert world.get_path_name().startswith(level), world.get_path_name()
        pts = spawn_points()
        rt = unreal.RenderingLibrary.create_render_target2d(world, SIZE, SIZE, unreal.TextureRenderTargetFormat.RTF_RGBA8)
        cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 0))
        cc = cap.capture_component2d
        cc.set_editor_property('texture_target', rt)
        cc.set_editor_property('capture_source', unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        cc.set_editor_property('capture_every_frame', False)
        cc.set_editor_property('capture_on_movement', False)
        for shot in (s for s in shots if s['level'] == level):
            yield from shoot(shot, world, pts, cap, rt)
            yield from shaders()
        eas.destroy_actor(cap)


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    with open(os.path.join(OUT, 'capture_log.txt'), 'w', encoding='utf-8') as f:
        f.write('error=%s\n%s\n' % (err, '\n'.join(state['log'])))
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    unreal.SystemLibrary.quit_editor()


def tick(dt):
    if state['busy']:
        return
    state['busy'] = True
    try:
        if time.monotonic() > state['deadline']:
            finish('timeout')
            return
        if state['wait'] > 0:
            state['wait'] -= 1
            return
        if state['gen'] is None:
            state['gen'] = run()
        try:
            state['wait'] = next(state['gen'])
        except StopIteration:
            finish()
    except Exception:
        finish(traceback.format_exc())
    finally:
        state['busy'] = False


unreal.EditorPythonScripting.set_keep_python_script_alive(True)
state['h'] = unreal.register_slate_post_tick_callback(tick)
