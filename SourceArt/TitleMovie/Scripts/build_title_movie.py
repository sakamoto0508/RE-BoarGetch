"""タイトルムービー用のMap・演出用BP・Level Sequenceを作る（再実行可）。

    Tools/Verification/run_ue_gui.sh SourceArt/TitleMovie/Scripts/build_title_movie.py

フルエディタ（オフスクリーン）で実行する。地面の高さをLine Traceで取るため、コマンドレットではなくGUI実行にしている。
エディタで L_Title を開いたままだと保存できないので、実行前にエディタを閉じること。

作るもの（すべて /Game/REBoarGetch/Cinematics/Title と /Game/REBoarGetch/Levels/Title/L_Title）
- L_Title          : L_Stage01 をテンプレートに作る。Stage 1本体は変更しない。ゲーム用のActor（PlayerStart・NavMesh・SpawnPoint・檻・
                     導入カメラ）を除き、GameModeをGameModeBaseにする。既にあれば作り直さず、演出用Actorだけをそろえる。
- BP_TitleMovieBoar / BP_TitleMoviePlayer : 見た目だけの演出用Actor（AI・入力・当たり判定・捕獲を持たない）。
- LS_Title_Intro / LS_Title_IdleLoop      : 中身（Binding・Track）を毎回作り直す。

このスクリプトが作った印（Metadata Tag）の無い同名アセットがある場合は、上書きせずに止まる。
振り付け・カメラ・タイミングは title_movie_choreo.py にある。
"""
import json
import math
import os
import random
import re
import sys
import time
import traceback
import importlib

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJECT_DIR, 'SourceArt/TitleMovie/Scripts'))
sys.path.insert(0, os.path.join(PROJECT_DIR, 'SourceArt/DirectSE/Scripts'))
import title_movie_choreo as C  # noqa: E402
import direct_se  # noqa: E402

importlib.reload(C)

# ---------------------------------------------------------------- アセットのパス

SOURCE_MAP = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
TITLE_MAP = '/Game/REBoarGetch/Levels/Title/L_Title'
TITLE_GAME_MODE = '/Game/REBoarGetch/BP/Title/BP_GM_Title.BP_GM_Title_C'
FOLDER = '/Game/REBoarGetch/Cinematics/Title'
BP_BOAR = FOLDER + '/BP_TitleMovieBoar'
BP_PLAYER = FOLDER + '/BP_TitleMoviePlayer'
LS_INTRO = FOLDER + '/LS_Title_Intro'
LS_LOOP = FOLDER + '/LS_Title_IdleLoop'

PLAYER_MESH = '/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE'
BOAR_MESH = '/Game/REBoarGetch/Characters/Boar/Imported/Meshy_AI_ローポリ風のサ_quadruped/Meshy_AI_ローポリ風のサ_quadruped_model_Animation_Walking_withSkin'
NET_MESH = '/Game/REBoarGetch/Art/Meshes/Net/mushitoriami'
ICON_MATERIAL = '/Game/REBoarGetch/UI/World/DiscoveryIcon/MI_BoarDiscoveryIcon'
ICON_DISTANCE_CURVE = '/Game/REBoarGetch/UI/World/DiscoveryIcon/C_BoarDiscoveryIconDistanceScale'
NS_FOOTSTEP_DUST = '/Game/REBoarGetch/Art/VFX/Common/NS_FootstepDust'
NS_BRAKE_DUST = '/Game/REBoarGetch/Art/VFX/Boar/NS_BoarBrakeDust'
# SEは音源を直接持たず、ゲーム中の設定から読む（ゲーム側で音源・音量を差し替えればタイトルにも反映される）。
GAME_PLAYER_BP = '/Game/REBoarGetch/BP/Player/BP_PlayerCharacter'
GAME_NET_GADGET_BP = '/Game/REBoarGetch/BP/Gadget/BP_NetGadget'
GAME_BOAR_DATA_ASSET = '/Game/REBoarGetch/DataAssets/Boar/DA_BoarDataAsset'
GAME_AUDIO_INI = 'Config/DefaultGame.ini'
"""音源ごとの音量（Project Settings > REBoarGetch Audio > Sound Volumes）の保存先。PythonからはこのSettingsを読めないのでiniを読む。"""

# ---------------------------------------------------------------- 値

GENERATED_TAG = 'TitleMovieGenerated'
"""このスクリプトが作ったアセットに付けるMetadata Tag。無いアセットは上書きしない。"""
ACTOR_TAG = 'TitleMovie'
"""L_Titleに置いた演出用Actorに付けるTag。再実行ではこのTagとLabelで探して使い回す。"""

NET_SOCKET = 'hand_r_net_socket'
"""網を持たせるSocket（BP_NetGadgetのEquipSocketNameと同じ）。"""
NET_SCALE = 0.63
"""網の大きさ（BP_NetGadgetのmushitoriamiと同じ）。"""
MESH_YAW = -90.0
"""キャラクターMeshの前方はローカル+Yなので、Actorの+Xへ向けるための回転（BP_PlayerCharacter・BP_NormalBoarと同じ）。"""
TITLE_BOAR_ARCHETYPE = unreal.BoarArchetype.NORMAL
"""演出のイノシシ（3体ともノーマル）のSEを読むDA_BoarDataAssetの種別。"""

SE_BOAR_KEY = 'BoarHero'
"""イノシシのSEを鳴らす1体。3体分を鳴らすと、同じ音が少しずつずれて重なり、聞き分けにくく音も割れるため。"""
SE_VARIATION_SEED = 1208
"""足音のピッチの揺らぎ（ゲームと同じ範囲）の乱数の種。再実行しても同じ揺らぎにする。"""

ROTOR_MESH_KEYWORD = 'WindmillRotor'
"""風車の羽根のStatic Mesh名に含まれる語。"""
ROTOR_SPEED = 36.0
"""風車の羽根の回転速度（度/秒）。羽根4枚（90度対称）なので、イントロ15秒＝540度・ループ20秒＝720度で継ぎ目が出ない。"""

DUST_PER_RUN = 2
"""走っている1区間に使う土煙のComponentの数。NS_FootstepDust は1回のBurstの後、Loop Duration（1.5秒）が過ぎるまで終わらないため、
1つのComponentでは1.5秒に1回しか出せない。DUST_RUN_OFFSET ずつずらした複数のComponentで間隔を詰める。"""
DUST_RUN_OFFSET = 0.75
"""同じ区間の2つ目以降のComponentを始める遅れ（秒）。"""
DUST_RUNS = 3
"""1体が持てる「走っている区間」の数。Niagara System TrackはSequence全体で評価され、最初のSectionしか使わないため、
1つのComponentには1区間しか割り当てられない。"""
DUST_COMPONENTS = DUST_PER_RUN * DUST_RUNS
"""走りの土煙のNiagara Componentの数。"""
BRAKE_COMPONENTS = 2
"""踏ん張りの土煙のNiagara Componentの数（＝1体が1つのSequenceで踏ん張れる回数）。"""
BRAKE_SECTION = 0.9
"""踏ん張りの土煙1回分のSectionの長さ（秒）。"""
GROUND_TRACE_TOP, GROUND_TRACE_BOTTOM = 5000.0, -3000.0
"""地面を探すLine Traceの上端・下端のZ（cm）。"""
GROUND_CACHE_GRID = 5.0
"""地面の高さのキャッシュの格子（cm）。"""
GROUND_SMOOTH_RADIUS = 2
"""地面の高さを前後何フレームで平均するか（細かな凹凸で上下に震えないように）。"""
FILMBACK = (23.76, 13.365)
"""CineCameraのセンサーサイズ（mm、16:9）。"""
LOADING_WAIT_TICKS = 90
"""Mapを開いてから当たり判定・シェーダーが落ち着くまで待つSlate Tick数。"""
DEADLINE_SECONDS = 2400

GAMEPLAY_ACTOR_CLASSES = {'PlayerStart', 'NavMeshBoundsVolume', 'RecastNavMesh', 'BP_BoarSpawnPoint_C', 'BP_Cage_C'}
"""L_Titleから取り除くゲーム用Actorのクラス名。"""
GAMEPLAY_ACTOR_LABELS = ('StageIntroductionCameraRig',)
"""L_Titleから取り除くゲーム用Actorのラベル（前方一致）。"""

REPORT_PATH = os.path.join(PROJECT_DIR, 'Saved/TitleMovie/build_report.json')

EAS = unreal.EditorAssetLibrary
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
SUBOBJ = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
REPORT = {'warnings': []}


def log(msg):
    unreal.log_warning('[TitleMovie] ' + msg)


def warn(msg):
    REPORT['warnings'].append(msg)
    log('WARNING ' + msg)


# ---------------------------------------------------------------- 既存アセットの保護


def check_owned(path):
    """path が無ければFalse、このスクリプトが作ったものならTrue。印の無い同名アセットがあれば止める。"""
    if not EAS.does_asset_exist(path):
        return False
    asset = EAS.load_asset(path)
    if EAS.get_metadata_tag(asset, GENERATED_TAG) != '1':
        raise RuntimeError('%s は既にあり、このスクリプトが作ったものではないため上書きしません' % path)
    return True


def mark_owned(asset):
    EAS.set_metadata_tag(asset, GENERATED_TAG, '1')


# ---------------------------------------------------------------- 演出用BP


def _handles(bp):
    out = {}
    for h in SUBOBJ.k2_gather_subobject_data_for_blueprint(bp):
        d = SDL.get_data(h)
        out[str(SDL.get_variable_name(d))] = h
    return out


def _template(h):
    return SDL.get_object(SDL.get_data(h))


def ensure_component(bp, name, cls, parent):
    """BPに name のComponentが無ければ parent の子として作る。テンプレート（設定先）を返す。"""
    hs = _handles(bp)
    if name not in hs:
        params = unreal.AddNewSubobjectParams(parent_handle=hs[parent], new_class=cls, blueprint_context=bp)
        h, fail = SUBOBJ.add_new_subobject(params)
        if not SDL.is_handle_valid(h):
            raise RuntimeError('%s に %s を追加できません: %s' % (bp.get_name(), name, fail))
        SUBOBJ.rename_subobject(h, unreal.Text(name))
        hs = _handles(bp)
    return _template(hs[name])


def root_name(bp):
    """BPのルートのSceneComponent（新規BPではDefaultSceneRoot）の変数名。Actorの原点＝足元の高さ。"""
    for n, h in _handles(bp).items():
        if SDL.is_root_component(SDL.get_data(h)):
            return n
    raise RuntimeError('%s にルートのComponentがありません' % bp.get_name())


def setup_mesh_template(t, mesh_path):
    t.set_editor_property('skeletal_mesh_asset', unreal.load_asset(mesh_path))
    t.set_editor_property('animation_mode', unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    t.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=0.0, yaw=MESH_YAW))
    t.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, 0.0))
    # 画面に映っていないときは姿勢を更新しない（タイトル中は誰かが必ず画面外にいるため）。
    t.set_editor_property('visibility_based_anim_tick_option', unreal.VisibilityBasedAnimTickOption.ONLY_TICK_POSE_WHEN_RENDERED)
    t.set_collision_profile_name('NoCollision')
    t.set_editor_property('generate_overlap_events', False)


def setup_niagara_template(t, system_path):
    t.set_editor_property('asset', unreal.load_asset(system_path))
    t.set_editor_property('auto_activate', False)


def build_display_bp(path, mesh_path, with_icon):
    """演出用BP（ルート → Mesh・土煙・発見アイコン）を作る／設定をそろえる。"""
    owned = check_owned(path)
    folder, name = path.rsplit('/', 1)
    if owned:
        bp = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property('parent_class', unreal.Actor)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Blueprint, factory)
        mark_owned(bp)
    root = root_name(bp)
    setup_mesh_template(ensure_component(bp, 'Mesh', unreal.SkeletalMeshComponent, root), mesh_path)
    for i in range(DUST_COMPONENTS):
        setup_niagara_template(ensure_component(bp, 'Dust%d' % i, unreal.NiagaraComponent, root), NS_FOOTSTEP_DUST)
    if with_icon:
        for name in brake_component_names():
            setup_niagara_template(ensure_component(bp, name, unreal.NiagaraComponent, root), NS_BRAKE_DUST)
        icon = ensure_component(bp, 'DiscoveryIcon', unreal.MaterialBillboardComponent, root)
        half = C.icon_board_half()
        elem = unreal.MaterialSpriteElement()
        elem.set_editor_property('material', unreal.load_asset(ICON_MATERIAL))
        elem.set_editor_property('distance_to_size_curve', unreal.load_asset(ICON_DISTANCE_CURVE))
        elem.set_editor_property('size_is_in_screen_space', False)
        elem.set_editor_property('base_size_x', half)
        elem.set_editor_property('base_size_y', half)
        icon.set_editor_property('elements', [elem])
        # ゲームのBoarDiscoveryIconComponentと同じく、取り込み時の大きさの頭頂＋Offsetに板の下端を置く。
        bounds = unreal.load_asset(mesh_path).get_bounds()
        head_top = bounds.origin.z + bounds.box_extent.z
        icon.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, head_top + C.ICON_HEAD_OFFSET + half))
        # 表示の切り替えはSequencerのbHiddenInGameで行う（SetHiddenInGameが呼ばれ、描画状態も更新される）。
        icon.set_editor_property('visible', True)
        icon.set_editor_property('hidden_in_game', True)
        icon.set_collision_profile_name('NoCollision')
        REPORT['icon_head_top'] = head_top
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    hs = _handles(bp)
    for n, h in hs.items():
        d = SDL.get_data(h)
        if SDL.is_component(d) and n != root and not SDL.is_attached_to(d, hs[root]):
            raise RuntimeError('%s の %s がルートに付いていません' % (name, n))
    EAS.save_loaded_asset(bp, False)
    return bp


# ---------------------------------------------------------------- Map


def strip_gameplay_actors(world):
    removed = []
    for a in ACTORS.get_all_level_actors():
        cls = a.get_class().get_name()
        label = a.get_actor_label()
        if cls in GAMEPLAY_ACTOR_CLASSES or label.startswith(GAMEPLAY_ACTOR_LABELS):
            removed.append('%s (%s)' % (label, cls))
            ACTORS.destroy_actor(a)
    REPORT['removed_actors'] = removed


def open_title_map():
    """L_Titleを開く（無ければL_Stage01から作る）。開いたWorldを返す。"""
    created = False
    if not check_owned(TITLE_MAP):
        if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).new_level_from_template(TITLE_MAP, SOURCE_MAP):
            raise RuntimeError('L_Titleを作れません')
        created = True
    unreal.EditorLoadingAndSavingUtils.load_map(TITLE_MAP)
    world = UES.get_editor_world()
    if not world.get_path_name().startswith(TITLE_MAP):
        raise RuntimeError('開いたMapがL_Titleではありません: ' + world.get_path_name())
    if created:
        strip_gameplay_actors(world)
        mark_owned(EAS.load_asset(TITLE_MAP))
    # タイトル画面の進行（イントロ再生・スキップ・ロビー遷移）は BP_GM_Title の Controller が行う。
    world.get_world_settings().set_editor_property('default_game_mode', unreal.load_class(None, TITLE_GAME_MODE))
    REPORT['map_created'] = created
    return world


def prime_collision():
    """Mapを開いた直後はLine Traceが当たらないので、Static Meshの当たり判定を読み込ませる。"""
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for a in ACTORS.get_all_level_actors():
        if isinstance(a, unreal.StaticMeshActor):
            sm = a.static_mesh_component.static_mesh
            if sm:
                sm_sub.get_convex_collision_count(sm)


class Ground:
    """地面の高さ（Line Trace、格子でキャッシュ）。演出用Actorは当たり判定を持たないので無視リストは要らない。"""

    def __init__(self, world):
        self.world, self.cache, self.misses = world, {}, 0

    def __call__(self, xy):
        key = (round(xy[0] / GROUND_CACHE_GRID), round(xy[1] / GROUND_CACHE_GRID))
        if key not in self.cache:
            x, y = key[0] * GROUND_CACHE_GRID, key[1] * GROUND_CACHE_GRID
            hit = unreal.SystemLibrary.line_trace_single(self.world, unreal.Vector(x, y, GROUND_TRACE_TOP), unreal.Vector(x, y, GROUND_TRACE_BOTTOM),
                                                         unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            t = hit.to_tuple() if hit else None
            if t and t[0]:
                self.cache[key] = t[4].z
            else:
                self.misses += 1
                self.cache[key] = 0.0
        return self.cache[key]


# ---------------------------------------------------------------- 演出用Actor


def find_tagged():
    out = {}
    for a in ACTORS.get_all_level_actors():
        if ACTOR_TAG in [str(t) for t in a.tags]:
            out[a.get_actor_label()] = a
    return out


def ensure_actor(existing, label, cls):
    a = existing.get(label)
    if a is None:
        a = ACTORS.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
        a.set_actor_label(label)
        a.set_editor_property('tags', [unreal.Name(ACTOR_TAG)])
    a.set_folder_path('TitleMovie')
    return a


def component(actor, name):
    for c in actor.get_components_by_class(unreal.ActorComponent):
        if c.get_name() == name:
            return c
    raise RuntimeError('%s に %s がありません' % (actor.get_actor_label(), name))


def place_actors(cam_names):
    existing = find_tagged()
    boar_cls = unreal.load_asset(BP_BOAR).generated_class()
    player_cls = unreal.load_asset(BP_PLAYER).generated_class()
    chars = {'Player': ensure_actor(existing, 'TitleMovie_Player', player_cls)}
    for key in C.BOAR_KEYS:
        chars[key] = ensure_actor(existing, 'TitleMovie_' + key, boar_cls)
    net = ensure_actor(existing, 'TitleMovie_Net', unreal.SkeletalMeshActor)
    net_comp = net.skeletal_mesh_component
    net_comp.set_skeletal_mesh_asset(unreal.load_asset(NET_MESH))
    net_comp.set_collision_profile_name('NoCollision')
    net_comp.set_editor_property('animation_mode', unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    net.set_actor_scale3d(unreal.Vector(NET_SCALE, NET_SCALE, NET_SCALE))
    net.attach_to_component(component(chars['Player'], 'Mesh'), NET_SOCKET, unreal.AttachmentRule.SNAP_TO_TARGET,
                            unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
    cams = {}
    for name in cam_names:
        cam = ensure_actor(existing, 'TitleMovie_Cam_' + name, unreal.CineCameraActor)
        cc = cam.get_cine_camera_component()
        fb = cc.get_editor_property('filmback')
        fb.set_editor_property('sensor_width', FILMBACK[0])
        fb.set_editor_property('sensor_height', FILMBACK[1])
        cc.set_editor_property('filmback', fb)
        cc.set_editor_property('current_focal_length', C.CAMERA_FOCAL[name])
        fs = cc.get_editor_property('focus_settings')
        fs.set_editor_property('focus_method', unreal.CameraFocusMethod.DISABLE)
        cc.set_editor_property('focus_settings', fs)
        cams[name] = cam
    seq_actors = {n: ensure_actor(existing, 'TitleMovie_LS_' + n, unreal.LevelSequenceActor) for n in ('Intro', 'IdleLoop')}
    # 使われなくなったTitleMovieのActor（カメラ名を変えた後など）を片付ける。
    keep = set(['TitleMovie_Net'] + ['TitleMovie_' + k for k in chars] + ['TitleMovie_Cam_' + n for n in cam_names] + ['TitleMovie_LS_' + n for n in seq_actors])
    for label, a in find_tagged().items():
        if label not in keep:
            log('remove stale actor ' + label)
            ACTORS.destroy_actor(a)
    return chars, net, cams, seq_actors


def find_rotor():
    for a in ACTORS.get_all_level_actors():
        if isinstance(a, unreal.StaticMeshActor):
            sm = a.static_mesh_component.static_mesh
            if sm and ROTOR_MESH_KEYWORD in sm.get_name():
                return a
    return None


# ---------------------------------------------------------------- Level Sequence


def ensure_sequence(path):
    owned = check_owned(path)
    folder, name = path.rsplit('/', 1)
    if owned:
        seq = unreal.load_asset(path)
        for b in list(seq.get_bindings()):
            b.remove()
        for t in list(seq.get_tracks()):
            seq.remove_track(t)
        for t in list(seq.find_tracks_by_type(unreal.MovieSceneCameraCutTrack)):
            seq.remove_track(t)
        seq.delete_marked_frames()
    else:
        seq = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.LevelSequence, unreal.LevelSequenceFactoryNew())
        mark_owned(seq)
    seq.set_display_rate(unreal.FrameRate(C.FPS, 1))
    return seq


class SeqWriter:
    """1本のLevel Sequenceへキーを書く。時刻は秒で受け取り、表示フレーム（C.FPS）へ丸める。"""

    def __init__(self, seq, length, loop=False):
        self.seq, self.length, self.loop = seq, length, loop
        self.frames = int(round(length * C.FPS))
        tr = seq.get_tick_resolution()
        self.ticks_per_sec = tr.numerator / tr.denominator
        self.ticks_per_frame = self.ticks_per_sec / C.FPS
        self.keys = 0
        self.bindings = {}
        self.audio_rows = {}
        """Audio Trackの表示名 → (Track, 行ごとの鳴り終わりフレーム)。"""
        seq.set_playback_start(0)
        seq.set_playback_end(self.frames)

    def f(self, t):
        return int(round(t * C.FPS))

    def bind(self, obj):
        name = obj.get_path_name()
        if name not in self.bindings:
            self.bindings[name] = self.seq.add_possessable(obj)
        return self.bindings[name]

    def keep_state(self, section):
        section.set_completion_mode(unreal.MovieSceneCompletionMode.KEEP_STATE)

    def transform(self, obj, samples, f0=0, f1=None):
        """samples: [(frame, (x,y,z), (roll,pitch,yaw))]。1フレームごとに直線補間のキーを打つ。"""
        b = self.bind(obj)
        track = b.add_track(unreal.MovieScene3DTransformTrack)
        sec = track.add_section()
        sec.set_range(f0, self.frames if f1 is None else f1)
        self.keep_state(sec)
        ch = sec.get_all_channels()
        lin = unreal.MovieSceneKeyInterpolation.LINEAR
        for frame, loc, rot in samples:
            for i, v in enumerate(loc + rot):
                ch[i].add_key(unreal.FrameNumber(frame), v, interpolation=lin)
                self.keys += 1
        for i in (6, 7, 8):
            ch[i].set_default(obj.get_actor_scale3d().x if hasattr(obj, 'get_actor_scale3d') else 1.0)
        return sec

    def anim(self, mesh, segments, anim_assets, hard_cuts):
        """アニメーション区間を交互の行に置き、つなぎ目を C.ANIM_BLEND 秒でクロスフェードする（hard_cuts の時刻は切り替えのみ）。"""
        b = self.bind(mesh)
        track = b.add_track(unreal.MovieSceneSkeletalAnimationTrack)
        blend = self.f(C.ANIM_BLEND)
        out = []
        for i, (key, t0, t1, rate, offset) in enumerate(segments):
            f0, f1 = self.f(t0), self.f(t1)
            last = i == len(segments) - 1
            cut_after = last or any(abs(t1 - h) < 1e-3 for h in hard_cuts)
            cut_before = i == 0 or any(abs(t0 - h) < 1e-3 for h in hard_cuts)
            end = f1 if cut_after else min(f1 + blend, self.frames)
            sec = track.add_section()
            sec.set_range(f0, end)
            sec.set_row_index(i % 2)
            self.keep_state(sec)
            params = sec.get_editor_property('params')
            params.set_editor_property('animation', anim_assets[key])
            tw = unreal.MovieSceneTimeWarpVariant()
            tw.set_fixed_play_rate(rate)
            params.set_editor_property('play_rate', tw)
            params.set_editor_property('first_loop_start_frame_offset', unreal.FrameNumber(int(round(offset * self.ticks_per_sec))))
            params.set_editor_property('skip_anim_notifiers', True)
            sec.set_editor_property('params', params)
            # 再生速度を変えると、UEは区間の長さを「元の速度で同じ回数ループする長さ」に伸び縮みさせる。
            # 区間が短くなると次の区間との間に隙間ができ、その間は参照姿勢（Tポーズ）になるので、範囲を設定し直す。
            sec.set_range(f0, end)
            if sec.get_start_frame() != f0 or sec.get_end_frame() != end:
                raise RuntimeError('%s のアニメーション区間 %s が [%d,%d) になりません: [%d,%d)' % (
                    mesh.get_owner().get_actor_label(), key, f0, end, sec.get_start_frame(), sec.get_end_frame()))
            # Easeの長さはTick Resolution単位。
            if not cut_before:
                sec.set_ease_in_duration(int(round(blend * self.ticks_per_frame)))
            if not cut_after:
                sec.set_ease_out_duration(int(round(blend * self.ticks_per_frame)))
            out.append(sec)
        return out

    def bool_track(self, obj, values, prop=None):
        """values: [(frame, bool)]。prop を指定すればそのプロパティ、無ければActorのVisibility。"""
        b = self.bind(obj)
        if prop:
            track = b.add_track(unreal.MovieSceneBoolTrack)
            track.set_property_name_and_path(prop, prop)
        else:
            track = b.add_track(unreal.MovieSceneVisibilityTrack)
            track.set_property_name_and_path('bHidden', 'bHidden')
        sec = track.add_section()
        sec.set_range(0, self.frames)
        self.keep_state(sec)
        ch = sec.get_all_channels()[0]
        for frame, v in values:
            ch.add_key(unreal.FrameNumber(frame), v)
            self.keys += 1
        return sec

    def niagara_section(self, comp, t0, t1, repeat):
        """comp の土煙を t0～t1 秒に出す Section を書く（1つのComponentに1回だけ呼ぶ）。
        repeat=True なら区間中、一度きりのBurstが終わるたびに出し直す（走りの土煙）。False なら最初の1回だけ（踏ん張り）。
        年齢はComponent自身のTickで進める。DesiredAgeだと、出し直したSystemが区間の開始からの年齢まで早送りされて見えなくなる。"""
        f0 = self.f(t0)
        f1 = min(self.f(t1), self.frames)
        if f1 <= f0:
            return
        track = self.bind(comp).add_track(unreal.MovieSceneNiagaraSystemTrack)
        sec = track.add_section()
        sec.set_range(f0, f1)
        sec.set_section_start_behavior(unreal.NiagaraSystemSpawnSectionStartBehavior.ACTIVATE)
        sec.set_section_evaluate_behavior(unreal.NiagaraSystemSpawnSectionEvaluateBehavior.ACTIVATE_IF_INACTIVE if repeat
                                          else unreal.NiagaraSystemSpawnSectionEvaluateBehavior.NONE)
        sec.set_section_end_behavior(unreal.NiagaraSystemSpawnSectionEndBehavior.SET_SYSTEM_INACTIVE)
        sec.set_age_update_mode(unreal.NiagaraAgeUpdateMode.TICK_DELTA_TIME)

    def sound(self, track_name, snd, t, volume, pitch=1.0, active=True):
        """snd を t 秒から1回鳴らす区間を、表示名 track_name のAudio Track（2D）へ足す。
        Trackは音の種類ごとに分け、Sequencerで種類ごとに音量を調整・聞き比べできるようにする。
        ループでは終わりをはみ出す分を、先頭より前から始まる区間としてもう1つ置く（継ぎ目で音が途切れない）。"""
        length = max(1, int(math.ceil(snd.get_editor_property('duration') / pitch * C.FPS)))
        f0 = self.f(t)
        starts = [f0]
        if self.loop and f0 + length > self.frames:
            starts.append(f0 - self.frames)
        for start in starts:
            self._audio_section(track_name, snd, start, start + length, volume, pitch, active)

    def _audio_section(self, track_name, snd, f0, f1, volume, pitch, active):
        if track_name not in self.audio_rows:
            track = self.seq.add_track(unreal.MovieSceneAudioTrack)
            track.set_display_name(track_name)
            self.audio_rows[track_name] = (track, [])
        track, row_ends = self.audio_rows[track_name]
        # 前の音が鳴り終わる前に次が始まるときは別の行に置く。同じ行で区間が重なると、Sequencer上で後ろの区間が隠れて調整できない。
        row = next((i for i, end in enumerate(row_ends) if end <= f0), len(row_ends))
        if row == len(row_ends):
            row_ends.append(f1)
        else:
            row_ends[row] = f1
        sec = track.add_section()
        sec.set_row_index(row)
        sec.set_range(f0, min(f1, self.frames))
        # Sequencerの音はAudioManagerを通らないので、オプションのSE音量が掛かる専用のSound Cueで包む。
        sec.set_sound(direct_se.ensure_cue('Title_' + track_name, snd))
        # 区間の長さは音の長さに合わせてあるので、繰り返し再生はしない。
        sec.set_editor_property('looping', False)
        sec.set_is_active(active)
        for ch in sec.get_all_channels():
            name = str(ch.channel_name)
            if 'Volume' in name:
                ch.set_default(volume)
            elif 'Pitch' in name:
                ch.set_default(pitch)

    def camera_cuts(self, cuts):
        track = self.seq.add_track(unreal.MovieSceneCameraCutTrack)
        for cam, t0, t1 in cuts:
            sec = track.add_section()
            sec.set_range(self.f(t0), self.f(t1))
            sec.set_camera_binding_id(self.seq.get_binding_id(self.bind(cam)))


def unwrap(values):
    out = []
    for v in values:
        if out:
            while v - out[-1] > 180.0:
                v -= 360.0
            while v - out[-1] < -180.0:
                v += 360.0
        out.append(v)
    return out


def smooth(values, radius):
    n = len(values)
    return [sum(values[max(0, i - radius):min(n, i + radius + 1)]) / (min(n, i + radius + 1) - max(0, i - radius)) for i in range(n)]


def character_samples(actor, frames, ground, jump_frames, time_shift=0.0):
    """キャラクターの1フレームごとの (frame, 位置, 回転)。jump_frames（瞬間移動するカット）をまたいで地面の平均を取らない。"""
    pts, yaws = [], []
    for f in range(frames + 1):
        p, yaw = actor.pose(f / C.FPS + time_shift)
        pts.append(p)
        yaws.append(yaw)
    zs = [ground(p) for p in pts]
    bounds = [0] + sorted(jump_frames) + [frames + 1]
    zsm = []
    for a, b in zip(bounds, bounds[1:]):
        zsm += smooth(zs[a:b], GROUND_SMOOTH_RADIUS)
    # 瞬間移動の前後で向きを無理に連続させない（区間ごとに巻き戻しを解く）。
    ysm = []
    for a, b in zip(bounds, bounds[1:]):
        ysm += unwrap(yaws[a:b])
    steps = [abs(zsm[i + 1] - zsm[i]) for i in range(frames) if (i + 1) not in jump_frames]
    stats = {'z_min': round(min(zsm), 1), 'z_max': round(max(zsm), 1), 'z_step_max': round(max(steps) if steps else 0.0, 1)}
    return [(f, (pts[f][0], pts[f][1], zsm[f]), (0.0, 0.0, ysm[f])) for f in range(frames + 1)], stats


def camera_samples(pose, frames, ground):
    """カメラの1フレームごとの (frame, 位置, 回転)。yawは巻き戻しを解いて連続させる。"""
    out = []
    for f in frames:
        pos, look = pose(f / C.FPS, ground)
        out.append((f, pos, look_rotation(pos, look)))
    yaws = unwrap([r[2] for _, _, r in out])
    return [(f, pos, (r[0], r[1], y)) for (f, pos, r), y in zip(out, yaws)]


def look_rotation(pos, look):
    dx, dy, dz = look[0] - pos[0], look[1] - pos[1], look[2] - pos[2]
    return (0.0, math.degrees(math.atan2(dz, math.hypot(dx, dy))), math.degrees(math.atan2(dy, dx)))


def brake_component_names():
    return ['BrakeDust'] + ['BrakeDust%d' % i for i in range(1, BRAKE_COMPONENTS)]


def merge_intervals(intervals):
    """つながっている走りの区間をまとめる（Componentの数を節約する）。"""
    out = []
    for t0, t1 in sorted(intervals):
        if out and t0 <= out[-1][1] + 1e-3:
            out[-1] = (out[-1][0], max(out[-1][1], t1))
        else:
            out.append((t0, t1))
    return out


def write_characters(w, choreo, chars, anim_assets, ground, hard_cuts, stats_key):
    jump_frames = {w.f(h) for h in hard_cuts}
    stats = {}
    for key, actor in choreo.items():
        disp = chars[key]
        samples, st = character_samples(actor, w.frames, ground, jump_frames)
        w.transform(disp, samples)
        w.anim(component(disp, 'Mesh'), actor.anims, anim_assets, hard_cuts)
        runs = merge_intervals(actor.dust)
        if len(runs) > DUST_RUNS or len(actor.brakes) > BRAKE_COMPONENTS:
            raise RuntimeError('%s: 土煙の区間 %d / 踏ん張り %d 回がComponentの数を超えています' % (key, len(runs), len(actor.brakes)))
        for i, (t0, t1) in enumerate(runs):
            for k in range(DUST_PER_RUN):
                w.niagara_section(component(disp, 'Dust%d' % (i * DUST_PER_RUN + k)), t0 + k * DUST_RUN_OFFSET, t1, repeat=True)
        if actor.brakes:
            for name, t in zip(brake_component_names(), actor.brakes):
                w.niagara_section(component(disp, name), t, t + BRAKE_SECTION, repeat=False)
        if actor.hidden:
            # Visibility TrackのキーはTrue＝表示。
            vals = [(0, True)]
            for h0, h1 in actor.hidden:
                vals += [(w.f(h0), False), (w.f(h1), True)]
            w.bool_track(disp, vals)
        st['anim_sections'] = len(actor.anims)
        st['dust_runs'] = [(round(a, 2), round(b, 2)) for a, b in runs]
        stats[key] = st
    REPORT[stats_key] = stats


def write_rotor(w, rotor, start_roll, degrees):
    if rotor is None:
        warn('風車の羽根が見つかりません')
        return
    loc = rotor.get_actor_location()
    rot = rotor.get_actor_rotation()
    samples = [(0, (loc.x, loc.y, loc.z), (start_roll, rot.pitch, rot.yaw)),
               (w.frames, (loc.x, loc.y, loc.z), (start_roll + degrees, rot.pitch, rot.yaw))]
    w.transform(rotor, samples)


def material_param(name):
    """ゲームのBoarDiscoveryIconComponentと同じGlobalのMaterial Parameter。"""
    return unreal.MaterialParameterInfo(name=name, association=unreal.MaterialParameterAssociation.GLOBAL_PARAMETER, index=-1)


def write_icon(w, boar):
    icon = component(boar, 'DiscoveryIcon')
    duration = C.ICON_TIMELINE['duration']
    w.bool_track(icon, [(0, True), (w.f(C.T_ICON), False), (w.f(C.T_ICON + duration), True)], prop='bHiddenInGame')
    b = w.bind(icon)
    track = b.add_track(unreal.MovieSceneComponentMaterialTrack)
    track.set_material_index(0)
    sec = track.add_section()
    sec.set_range(w.f(C.T_ICON), w.f(C.T_ICON + duration))
    for f in range(w.f(C.T_ICON), w.f(C.T_ICON + duration) + 1):
        shown, rect, op = C.icon_pose(f / C.FPS - C.T_ICON)
        # Material ParameterのキーはTick Resolution単位の時刻で打つ（表示フレームではない）。
        fn = unreal.FrameNumber(int(round(f * w.ticks_per_frame)))
        sec.add_color_parameter_key(material_param('IconRect'), fn, unreal.LinearColor(*rect), '', '')
        sec.add_scalar_parameter_key(material_param('Fade'), fn, op, '', '')
        w.keys += 5


class GameSe:
    """ゲーム中で鳴らしているSE1種類と、ゲームと同じ鳴らし方。
    volume は音源ごとの音量（Sound Volumes）と鳴らす側の音量倍率を掛けた値。オプションのMaster・SE音量は含まない（専用のSound Classを通して実行時に掛かる）。
    volume_range / pitch_range は1回ごとに掛ける揺らぎ（最小, 最大）。min_interval_per_foot（秒）と min_speed（cm/s）は足音の間引き条件。"""

    def __init__(self, sound, volume, volume_range=(1.0, 1.0), pitch_range=(1.0, 1.0), min_interval_per_foot=0.0, min_speed=0.0):
        self.sound, self.volume = sound, volume
        self.volume_range, self.pitch_range = volume_range, pitch_range
        self.min_interval_per_foot, self.min_speed = min_interval_per_foot, min_speed


def game_sound_volumes():
    """音源パス → Sound Volumesの音量。ゲームはここに登録した倍率を、その音源のすべての再生に掛けている（未登録は1.0）。"""
    out = {}
    with open(os.path.join(PROJECT_DIR, GAME_AUDIO_INI), encoding='utf-8-sig') as fp:
        for line in fp:
            m = re.match(r'\+SoundVolumes=\(Sound="([^"]+)",Volume=([0-9.]+)', line.strip())
            if m:
                out[m.group(1)] = float(m.group(2))
    return out


def class_defaults(bp_path):
    bp = unreal.load_asset(bp_path)
    if bp is None:
        raise RuntimeError('SEを読むBlueprintがありません: %s' % bp_path)
    return unreal.get_default_object(bp.generated_class())


def interval(value):
    return (value.get_editor_property('min'), value.get_editor_property('max'))


def load_game_se():
    """タイトルムービーに置くSEを、ゲーム中に鳴らしている設定（Player BP・網のBP・DA_BoarDataAsset）から読む。
    ゲームで未設定のSEはゲームと同じく鳴らさない（None）。"""
    gains = game_sound_volumes()

    def se(sound, volume=1.0, **kw):
        if sound is None:
            return None
        return GameSe(sound, volume * gains.get(sound.get_path_name(), 1.0), **kw)

    player = class_defaults(GAME_PLAYER_BP).get_editor_property('player_audio')
    net = class_defaults(GAME_NET_GADGET_BP)
    archetypes = unreal.load_asset(GAME_BOAR_DATA_ASSET).get_editor_property('archetype_settings')
    boar = next((v for k, v in archetypes.items() if k == TITLE_BOAR_ARCHETYPE), None)
    if boar is None:
        raise RuntimeError('%s に %s の設定がありません' % (GAME_BOAR_DATA_ASSET, TITLE_BOAR_ARCHETYPE))
    boar = boar.get_editor_property('audio')
    p, b = player.get_editor_property, boar.get_editor_property
    return {
        'PlayerFootstep': se(p('footstep'), p('footstep_volume'), volume_range=interval(p('footstep_volume_variation')),
                             pitch_range=interval(p('footstep_pitch_variation')),
                             min_interval_per_foot=p('footstep_min_interval_per_foot'), min_speed=p('footstep_min_speed')),
        'PlayerDashStart': se(p('dash_start')),
        'NetSwing': se(net.get_editor_property('use_sound'), net.get_editor_property('use_sound_volume')),
        'BoarFootstep': se(b('footstep'), b('footstep_volume'), volume_range=interval(b('footstep_volume_variation')),
                           pitch_range=interval(b('footstep_pitch_variation'))),
        'BoarAlert': se(b('alert')),
        'BoarEscapeStart': se(b('escape_start')),
        'BoarPivotStart': se(b('pivot_start')),
    }


def footstep_notifies(anim_assets):
    """アニメーション論理名 → [(位相 秒, 足の骨, 音量倍率)]。ゲームで足音を鳴らすAnimNotify_BoarFootstepだけを拾う。"""
    out = {}
    for key, anim in anim_assets.items():
        out[key] = []
        for e in unreal.AnimationLibrary.get_animation_notify_events(anim):
            n = e.get_editor_property('notify')
            if isinstance(n, unreal.AnimNotify_BoarFootstep):
                out[key].append((unreal.AnimationLibrary.get_anim_notify_event_trigger_time(e),
                                 str(n.get_editor_property('foot_bone')), n.get_editor_property('volume_multiplier')))
    return out


def anim_starts(actor, keys, after=None):
    """actor のアニメーションが keys のどれかに切り替わった時刻。after を渡すと、直前のアニメーションが after のときだけ。"""
    out, prev = [], None
    for key, t0, _t1, _rate, _offset in actor.anims:
        if key in keys and key != prev and (after is None or prev in after):
            out.append(t0)
        prev = key
    return out


def ground_speed(actor, t):
    dt = 0.5 / C.FPS
    (a, _), (b, _) = actor.pose(max(0.0, t - dt)), actor.pose(t + dt)
    return math.hypot(b[0] - a[0], b[1] - a[1]) / (t + dt - max(0.0, t - dt))


def saved_sound_mix(path):
    """既存のSequenceで調整されたSEの音量と有効・無効を、Track名（SEの種類）ごとに読む。再ビルドしても調整を残すため。
    音量はTrack内の区間の中央値（区間をまとめて選んで1つの値にした場合はその値）。区間が全部無効ならそのSEは無効のまま。
    Trackのミュート（目のアイコン）はPythonから読めないので残らない。"""
    if not EAS.does_asset_exist(path) or not check_owned(path):
        return {}
    out = {}
    for track in unreal.load_asset(path).find_tracks_by_type(unreal.MovieSceneAudioTrack):
        volumes, active = [], False
        for sec in track.get_sections():
            active = active or sec.is_active()
            volumes += [ch.get_default() for ch in sec.get_all_channels() if 'Volume' in str(ch.channel_name)]
        if volumes:
            volumes.sort()
            out[str(track.get_display_name())] = {'volume': volumes[len(volumes) // 2], 'active': active}
    return out


def write_sound_effects(w, choreo, game_se, notifies, anim_len, saved_mix, stats_key):
    """ゲームと同じきっかけ（AnimNotifyの足音、状態が切り替わる瞬間）の時刻にSEを置く。
    イベントの時刻はアニメーション区間から求めるので、振り付けを変えてもSEが付いてくる。
    音量はSEの種類ごとに1つの値にする（Sequencerで種類ごとにまとめて調整できるように、足音の音量の揺らぎは付けない）。
    saved_mix にある種類は、Sequencerで調整された音量と有効・無効を引き継ぐ。無い種類はゲーム中と同じ音量で置く。"""
    rng = random.Random(SE_VARIATION_SEED)
    stats = {}

    def put(cue, t, notify_volume=1.0):
        se = game_se.get(cue)
        if se is None:
            return
        mix = saved_mix.get(cue, {'volume': se.volume * sum(se.volume_range) / 2.0, 'active': True})
        w.sound(cue, se.sound, t, mix['volume'] * notify_volume, rng.uniform(*se.pitch_range), mix['active'])
        stats[cue] = stats.get(cue, 0) + 1

    for key, actor in choreo.items():
        player = key == 'Player'
        if not player and key != SE_BOAR_KEY:
            continue

        def visible(t):
            return not any(h0 <= t < h1 for h0, h1 in actor.hidden)

        cue = 'PlayerFootstep' if player else 'BoarFootstep'
        rule = game_se.get(cue) or GameSe(None, 0.0)
        steps = [(t, bone, vol) for anim_key, events in notifies.items() for phase, bone, vol in events
                 for t in C.anim_event_times(actor.anims, anim_key, phase, anim_len[anim_key])]
        last_by_foot = {}
        for t, bone, vol in sorted(steps):
            # ゲームと同じ間引き：止まりかけの足音と、同じ足の短すぎる間隔の足音は鳴らさない。
            if not visible(t) or ground_speed(actor, t) < rule.min_speed or t - last_by_foot.get(bone, -1e9) < rule.min_interval_per_foot:
                continue
            last_by_foot[bone] = t
            put(cue, t, vol)

        if player:
            events = [('PlayerDashStart', anim_starts(actor, ('player_run',), after=('player_idle',))),
                      ('NetSwing', anim_starts(actor, ('player_swing',)))]
        else:
            events = [('BoarAlert', anim_starts(actor, ('boar_alert',))),
                      ('BoarEscapeStart', anim_starts(actor, ('boar_turn_l', 'boar_turn_r'))),
                      ('BoarPivotStart', anim_starts(actor, ('boar_brace',)))]
        for event_cue, times in events:
            for t in times:
                if visible(t):
                    put(event_cue, t)
    REPORT[stats_key] = {'sections': stats, 'kept_from_sequencer': saved_mix,
                         'missing': sorted(k for k, v in game_se.items() if v is None)}


def set_playback(seq_actor, seq, auto_play, loop):
    seq_actor.set_sequence(seq)
    ps = seq_actor.get_editor_property('playback_settings')
    ps.set_editor_property('auto_play', auto_play)
    lc = ps.get_editor_property('loop_count')
    lc.set_editor_property('value', -1 if loop else 0)
    ps.set_editor_property('loop_count', lc)
    ps.set_editor_property('pause_at_end', not loop)
    ps.set_editor_property('hide_player', True)
    ps.set_editor_property('hide_hud', True)
    ps.set_editor_property('disable_movement_input', True)
    ps.set_editor_property('disable_look_at_input', True)
    seq_actor.set_editor_property('playback_settings', ps)


# ---------------------------------------------------------------- 本体


def build():
    t_start = time.monotonic()
    build_display_bp(BP_BOAR, BOAR_MESH, with_icon=True)
    build_display_bp(BP_PLAYER, PLAYER_MESH, with_icon=False)
    yield 5
    world = open_title_map()
    prime_collision()
    yield LOADING_WAIT_TICKS
    world = UES.get_editor_world()
    ground = Ground(world)

    anim_assets = {k: unreal.load_asset(p) for k, p in C.ANIMS.items()}
    missing = [k for k, a in anim_assets.items() if a is None]
    if missing:
        raise RuntimeError('アニメーションがありません: %s' % missing)
    anim_len = {k: a.get_play_length() for k, a in anim_assets.items()}
    loop = C.build_loop(anim_len)
    intro, cut06, cam5 = C.build_intro(anim_len, loop)
    shots, loop_cam = C.camera_shots(intro, cut06, cam5)
    game_se = load_game_se()
    notifies = footstep_notifies(anim_assets)
    REPORT.update(anim_len=anim_len, cut06=cut06, footstep_notifies=notifies,
                  game_se={k: (v.sound.get_path_name(), round(v.volume, 3)) if v else None for k, v in game_se.items()})

    chars, net, cams, seq_actors = place_actors([s[0] for s in shots])
    rotor = find_rotor()
    if rotor:
        rotor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        start_roll = rotor.get_actor_rotation().roll
    yield 2

    # ---- イントロ
    intro_mix = saved_sound_mix(LS_INTRO)
    seq = ensure_sequence(LS_INTRO)
    w = SeqWriter(seq, C.INTRO_LENGTH)
    hard = [C.CHARGE_START, cut06]
    write_characters(w, intro, chars, anim_assets, ground, hard, 'intro_characters')
    write_icon(w, chars['BoarHero'])
    write_rotor(w, rotor, start_roll if rotor else 0.0, ROTOR_SPEED * C.INTRO_LENGTH)
    cuts = []
    for name, t0, t1, pose in shots:
        f0, f1 = w.f(t0), w.f(t1)
        w.transform(cams[name], camera_samples(pose, range(f0, f1 + 1), ground), f0, f1 + 1)
        cuts.append((cams[name], t0, t1))
    w.camera_cuts(cuts)
    write_sound_effects(w, intro, game_se, notifies, anim_len, intro_mix, 'intro_sound')
    seq.add_marked_frame(unreal.MovieSceneMarkedFrame(frame_number=unreal.FrameNumber(int(round(cut06 * w.ticks_per_sec))), label='LogoIn'))
    REPORT['intro'] = {'frames': w.frames, 'keys': w.keys, 'bindings': len(seq.get_bindings())}
    yield 2

    # ---- 背景ループ
    loop_mix = saved_sound_mix(LS_LOOP)
    seq_loop = ensure_sequence(LS_LOOP)
    wl = SeqWriter(seq_loop, C.LOOP_LENGTH, loop=True)
    write_characters(wl, loop, chars, anim_assets, ground, [], 'loop_characters')
    write_rotor(wl, rotor, start_roll if rotor else 0.0, ROTOR_SPEED * C.LOOP_LENGTH)
    title_cam = cams['CUT06_Title']
    wl.transform(title_cam, camera_samples(loop_cam, range(wl.frames + 1), ground))
    wl.camera_cuts([(title_cam, 0.0, C.LOOP_LENGTH)])
    write_sound_effects(wl, loop, game_se, notifies, anim_len, loop_mix, 'loop_sound')
    REPORT['loop'] = {'frames': wl.frames, 'keys': wl.keys, 'bindings': len(seq_loop.get_bindings())}

    # イントロはタイトルのControllerが準備を終えてから先頭から再生するので、Auto Playにしない。
    set_playback(seq_actors['Intro'], seq, auto_play=False, loop=False)
    set_playback(seq_actors['IdleLoop'], seq_loop, auto_play=False, loop=True)
    REPORT['ground'] = {'samples': len(ground.cache), 'misses': ground.misses}
    yield 2

    for s in (seq, seq_loop):
        EAS.save_loaded_asset(s, False)
    unreal.EditorLoadingAndSavingUtils.save_packages([world.get_outermost()], False)
    REPORT['seconds'] = round(time.monotonic() - t_start, 1)
    log('COMPLETE build %s' % json.dumps({k: REPORT[k] for k in ('intro', 'loop', 'intro_sound', 'loop_sound', 'ground', 'seconds')}))


# ---------------------------------------------------------------- Slate Tickで少しずつ進める

state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + DEADLINE_SECONDS}


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    REPORT['error'] = err
    os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
    with open(REPORT_PATH, 'w', encoding='utf-8') as fp:
        json.dump(REPORT, fp, ensure_ascii=False, indent=1, default=str)
    if err:
        unreal.log_error('[TitleMovie] ' + err)
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    if '-VerificationQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()


def tick(_dt):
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
state['gen'] = build()
state['h'] = unreal.register_slate_post_tick_callback(tick)
