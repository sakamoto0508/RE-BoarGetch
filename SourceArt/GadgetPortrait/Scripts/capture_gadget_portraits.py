"""ガジェット紹介画像（GadgetDataAsset.PortraitImage）の原画を、ゲームと同じMesh・Materialから背景透過PNGで書き出します。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/GadgetPortrait/Scripts/capture_gadget_portraits.py" [-GadgetPortraitOnly=Net,BoarRadar]
出力: SourceArt/GadgetPortrait/Textures/T_GadgetPortrait_<GadgetId>.png（512x512、RGBA）
      Saved/Verification/GadgetPortrait/capture_log.txt

- 対象はBP_BoarGameInstanceのGadgetCatalogに並ぶガジェットです。各ガジェットBPの最初のStatic/Skeletal Mesh Component
  （Mesh・上書きMaterial）を読み、表示専用のMesh Actorを空のEditor World（/Engine/Maps/Entry）へ一時的に置きます。
  ガジェットActor自体は生成しないので、使用処理・Collision・Cooldownは動きません。Worldは保存しません。
- カメラ・照明・画角・余白は全ガジェット共通です（CAMERA・LIGHTS・FILL）。ガジェットごとに変えるのは、主な特徴が見える
  Meshの向き（POSE）だけです。新しいガジェットはCatalogへ登録すれば撮影対象になり、向きが合わなければPOSEへ足します。
- 撮影はSceneCapture2DのShow Onlyで、写るのは対象のMeshだけです。透明度の取り方は UBoarUIAuthoringLibrary::CaptureTransparentPng。
"""
import math, os, time, traceback, unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
TEX = os.path.join(ROOT, 'SourceArt/GadgetPortrait/Textures').replace(chr(92), '/')
LOG = os.path.join(ROOT, 'Saved/Verification/GadgetPortrait').replace(chr(92), '/')
GAME_INSTANCE = '/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C'
SIZE, CAPTURE = 512, 2048
# 撮影時の構図：Meshの境界の箱が画面の半幅に対して占める割合（書き出し時に切り出し直すため、少し余裕を持たせます）。
FILL = 0.7
# 書き出し時に、写った物の長い辺が画像の何割になるか（全ガジェット共通の大きさ・余白）。
FILL_RATIO = 0.86
# 共通のカメラ：被写体の斜め前方・少し上から（view: カメラを置く方角°、pitch: 見下ろし角°、fov: 画角°）。
CAMERA = dict(view=35.0, pitch=18.0, fov=30.0)
# 共通の照明（カメラから見た向き。yawはカメラの方角からの差、pitchは下向きの角度）。影は被写体自身だけに落ちます。
LIGHTS = [dict(yaw=-50.0, pitch=-45.0, lux=6.0),   # 主光：左上
          dict(yaw=70.0, pitch=-15.0, lux=2.0),    # 補助光：右
          dict(yaw=180.0, pitch=-30.0, lux=3.0)]   # 輪郭光：後ろ
SKY_CUBEMAP = '/Engine/MapTemplates/Sky/DaylightAmbientCubemap'
SKY_INTENSITY = 1.0
EXPOSURE_BIAS = 0.0
# GadgetId: (yaw, tilt)。yawでMeshを縦軸まわりに回して主な特徴（アミの網、レーダーの先端）をカメラ側へ向け、
# tiltでカメラの視線を軸に画面内で傾けます（細長いガジェットを対角に置いて大きく見せるため）。
POSE = {'Net': (80.0, -32.0)}

ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
RLIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
args = unreal.SystemLibrary.get_command_line().split()
ONLY = next((a.split('=', 1)[1].split(',') for a in args if a.startswith('-GadgetPortraitOnly=')), None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 900, 'log': []}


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


def catalog():
    """(GadgetId, Mesh Component)。Mesh ComponentはガジェットBPのテンプレートで、ここでは読むだけです。"""
    out = []
    for cls in unreal.get_default_object(unreal.load_class(None, GAME_INSTANCE)).get_editor_property('gadget_catalog'):
        definition = unreal.get_default_object(cls).get_editor_property('gadget_definition')
        gid = str(definition.get_editor_property('gadget_id')) if definition else ''
        bp = unreal.load_asset(cls.get_path_name().rsplit('.', 1)[0])
        mesh = None
        for h in sds.k2_gather_subobject_data_for_blueprint(bp):
            obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h))
            if isinstance(obj, (unreal.StaticMeshComponent, unreal.SkeletalMeshComponent)):
                mesh = obj
                break
        if gid and mesh:
            out.append((gid, mesh))
        else:
            log('skip %s: id=%r mesh=%s' % (cls.get_name(), gid, mesh))
    return out


def spawn_display_mesh(template):
    """テンプレートと同じMesh・上書きMaterial・Scaleを持つ表示専用のActorを置きます。"""
    if isinstance(template, unreal.StaticMeshComponent):
        actor = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
        comp = actor.static_mesh_component
        comp.set_static_mesh(template.get_editor_property('static_mesh'))
    else:
        actor = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0))
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(template.get_editor_property('skeletal_mesh_asset'))
    comp.set_mobility(unreal.ComponentMobility.MOVABLE)
    for i, m in enumerate(template.get_editor_property('override_materials')):
        if m:
            comp.set_material(i, m)
    actor.set_actor_scale3d(template.get_editor_property('relative_scale3d'))
    return actor, comp


def frame_distance(extent, to_cam, right, up, fov):
    tan = math.tan(math.radians(fov) / 2) * FILL
    need = 0.0
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                p = unreal.Vector(extent.x * sx, extent.y * sy, extent.z * sz)
                f = p.dot(to_cam)
                need = max(need, f + abs(p.dot(right)) / tan, f + abs(p.dot(up)) / tan)
    return need


def shoot(gid, template, cap):
    actor, comp = spawn_display_mesh(template)
    pose = POSE.get(gid, (0.0, 0.0))
    view, pitch = math.radians(CAMERA['view']), math.radians(CAMERA['pitch'])
    to_cam = unreal.Vector(math.cos(view) * math.cos(pitch), math.sin(view) * math.cos(pitch), math.sin(pitch))
    spin = unreal.Rotator(pitch=0.0, yaw=pose[0], roll=0.0)
    tilt = unreal.MathLibrary.rotator_from_axis_and_angle(to_cam, pose[1])
    actor.set_actor_rotation(unreal.MathLibrary.compose_rotators(spin, tilt), False)
    yield 10
    origin, extent, _ = unreal.SystemLibrary.get_component_bounds(comp)
    right = unreal.Vector(-math.sin(view), math.cos(view), 0)
    up = to_cam.cross(right) * -1.0
    dist = frame_distance(extent, to_cam, right, up, CAMERA['fov'])
    cam = origin + to_cam * dist
    cc = cap.capture_component2d
    cc.clear_show_only_components()
    cc.show_only_actor_components(actor, False)
    cap.set_actor_location_and_rotation(cam, unreal.MathLibrary.find_look_at_rotation(cam, origin), False, False)
    # 最初の数回はStreaming・影のキャッシュが追いつかないため、撮り捨ててから書き出します。
    for _ in range(4):
        cc.capture_scene()
        yield 6
    path = '%s/T_GadgetPortrait_%s.png' % (TEX, gid)
    ok = unreal.BoarUIAuthoringLibrary.capture_transparent_png(cc, CAPTURE, SIZE, path, FILL_RATIO)
    log('%s ok=%s mesh=%s pose=%s bounds=%s/%s dist=%.0f' % (gid, ok, template.get_name(), pose, origin, extent, dist))
    yield 5
    eas.destroy_actor(actor)


def place_lights():
    actors = []
    for light in LIGHTS:
        a = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 0))
        # カメラの方角から光が来る向き：光の進む向きはその逆。
        a.set_actor_rotation(unreal.Rotator(pitch=light['pitch'], yaw=CAMERA['view'] + light['yaw'] + 180.0, roll=0), False)
        lc = a.get_component_by_class(unreal.DirectionalLightComponent)
        lc.set_intensity(light['lux'])
        lc.set_editor_property('cast_shadows', True)
        actors.append(a)
    sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 0))
    sc = sky.get_component_by_class(unreal.SkyLightComponent)
    sc.set_editor_property('source_type', unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    sc.set_cubemap(unreal.load_asset(SKY_CUBEMAP))
    sc.set_intensity(SKY_INTENSITY)
    sc.recapture_sky()
    actors.append(sky)
    return actors


def make_capture():
    cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 0))
    cc = cap.capture_component2d
    cc.set_editor_property('primitive_render_mode', unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
    cc.set_editor_property('capture_every_frame', False)
    cc.set_editor_property('capture_on_movement', False)
    cc.set_editor_property('fov_angle', CAMERA['fov'])
    pp = cc.get_editor_property('post_process_settings')
    for k, v in (('auto_exposure_method', unreal.AutoExposureMethod.AEM_MANUAL), ('auto_exposure_bias', EXPOSURE_BIAS),
                 ('bloom_intensity', 0.0), ('vignette_intensity', 0.0), ('lens_flare_intensity', 0.0),
                 ('motion_blur_amount', 0.0), ('scene_fringe_intensity', 0.0), ('film_grain_intensity', 0.0)):
        pp.set_editor_property('override_' + k, True)
        pp.set_editor_property(k, v)
    cc.set_editor_property('post_process_settings', pp)
    cc.set_editor_property('post_process_blend_weight', 1.0)
    rt = unreal.RenderingLibrary.create_render_target2d(ues.get_editor_world(), 64, 64, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    cc.set_editor_property('texture_target', rt)
    return cap


def run():
    os.makedirs(TEX, exist_ok=True)
    os.makedirs(LOG, exist_ok=True)
    yield from shaders()
    items = [(g, m) for g, m in catalog() if ONLY is None or g in ONLY]
    lights = place_lights()
    cap = make_capture()
    yield 30
    for gid, template in items:
        yield from shoot(gid, template, cap)
        yield from shaders()
    for a in lights + [cap]:
        eas.destroy_actor(a)


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    with open(os.path.join(LOG, 'capture_log.txt'), 'w', encoding='utf-8') as f:
        f.write('error=%s\n%s\n' % (err, '\n'.join(state['log'])))
    unreal.log_warning('[GadgetPortrait] COMPLETE error=%s' % (err is not None))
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
