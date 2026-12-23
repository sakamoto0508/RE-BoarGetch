"""ボアレーダーの使用アニメーション（右腕の上半身レイヤー）と、手に持たせる位置を作る（Blender 5.x）。

実行（リポジトリのルート）：
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python SourceArt/Radar/Scripts/build_radar_anims.py -- [--video] [--set=name=value ...]

入力：
  - Player の Rig と体（SourceArt/StageClear/UEExport の A_Player_Idle.fbx・Player_Mesh.fbx・socket_probe.json）
  - レーダー本体（SourceArt/Radar/Blend/BoarRadar.blend の SM_BoarRadar）
  - 姿勢確認に使う既存アニメーション（Saved/RadarAnimExport/*.fbx。export_player_anims_for_radar.py で書き出す）
出力（50fps）：
  - Animation/A_Player_Radar_Grip.fbx      装備中の握り（hand_r と指だけを使う。0.2秒の静止姿勢）
  - Animation/A_Player_Radar_Carry.fbx     立ち止まり中に腰の横で提げる右腕（clavicle_r 以下。0.2秒の静止姿勢）
  - Animation/A_Player_Radar_Raise.fbx     腰の横 → 胸の前（0.18秒、9フレーム）
  - Animation/A_Player_Radar_HoldLoop.fbx  胸の前で保持（2.0秒、最終フレーム = 先頭フレーム）
  - Animation/A_Player_Radar_Lower.fbx     胸の前 → 腰の横（0.22秒、11フレーム）
  - Animation/BoarRadarAnims.blend、Logs/build_radar_anims.json（UE の取り付け Transform・貫通の計測）
  - Screenshots/anim/*.png（--video のときは *.mp4 も）

UE で使うのは右腕（clavicle_r 以下）だけ。ほかの骨は A_Player_Idle の先頭フレームの姿勢を入れてあり、プレビュー用。
Root は動かさない（Root Motion なし）。
"""
import bpy, bmesh, math, os, sys, json
from mathutils import Vector, Matrix, Quaternion
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
ART = os.path.dirname(ROOT)
PROJ = os.path.dirname(ART)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ART, 'HubGate', 'Scripts'))
sys.path.insert(0, os.path.join(ART, 'StageClear', 'Scripts'))
import victory_common as V  # noqa: E402
import gate_kit as K  # noqa: E402
import build_boar_radar as RB  # noqa: E402

EXPORT = os.path.join(PROJ, 'Saved', 'RadarAnimExport')
ANIM_DIR = os.path.join(ROOT, 'Animation')
SHOTS = os.path.join(ROOT, 'Screenshots', 'anim')
FPS = 50
UP = Vector((0, 0, 1))
FWD = Vector((0, -1, 0))        # プレイヤーの正面（Blender -Y）。右手側は -X
RIGHT = Vector((-1, 0, 0))

P = dict(
    raise_frames=9,          # 0.18秒
    lower_frames=11,         # 0.22秒
    hold_frames=100,         # 2.0秒
    grip_local_x=3.0, grip_local_y=3.0, grip_local_z=8.2,   # 手（hand_r）の空間での保持点（cm）。build_boar_radar の合わせと同じ
    grip_wrist_dev=16.0,     # 装備中（腰の横）の手首の振り（度、手のひらの法線まわり）。手のひら・前腕がグリップに入らない角度
    grip_hand=1.0,           # 1：装備中は手首（hand_r）も Grip の向きにする。0：指だけ（手首は移動アニメーションのまま）
    grip_search=75.0, grip_step=15.0,
    grip_twist_free=35.0, grip_twist_weight=0.1,   # 歩き・走りの握りで、手首のねじれがこれ（度）を超えた分 1度を何 cm とみなすか
    carry_down=55.0,         # 装備中（歩き）のセンサーの向き：前から何度下げるか
    carry_weight=0.08,       # 向きのずれ 1度を貫通何 cm と同じとみなすか   # 装備中の手首の向きを探す範囲と刻み（度）
    # 立ち止まり（Carry）：腕を体の横に下ろし、肘を軽く曲げてレーダーを腰の横で提げる。以下の範囲を総当たりし、
    # レーダーが体へ入る深さ・手首の曲がり・腕の開きの和が最小のものを選ぶ
    carry_reach=0.93,                        # 肩 → 手首の距離が腕の長さの何割か（1 で伸び切り）
    carry_out=(0.02, 0.16, 0.02),            # 手首を肩の真下から右へ（m、最小・最大・刻み）
    carry_fwd=(-0.04, 0.08, 0.02),           # 手首を肩の真下から前へ（m）
    carry_pitch=(-80.0, -30.0, 10.0),        # センサーの上下（度。-90 で真下）
    carry_yaw=(-20.0, 20.0, 10.0),           # センサーの内外（度）
    carry_bend_free=25.0, carry_bend_weight=0.15,   # 手首の曲がりがこれ（度）を超えた分 1度を何 cm とみなすか
    carry_twist_free=15.0, carry_twist_weight=0.15,  # 手首のねじれ（前腕へ分けた後）の同上
    carry_out_weight=10.0,                   # 腕の開き 1m を何 cm とみなすか（体に沿わせる方を優先）
    carry_pole_out=0.10, carry_pole_back=0.30, carry_pole_down=0.15,   # 肘の向き（右肩からの目標点、m）
    # 移動中・空中（CarryMove）：網を持つ移動アニメーションの腕は手を胸の前に置くので、そのままだとレーダーが胸に入り、
    # Carry（腰の横）のままだと走りの太ももに当たる。肘を曲げてレーダーを体の右前・腰の高さに持つ姿勢を総当たりし、
    # 移動・空中アニメーションの各コマで体へ入る深さが最小のものを選ぶ
    move_out=(0.04, 0.16, 0.04),             # 手首を肩の真下から右へ（m、最小・最大・刻み）
    move_fwd=(0.16, 0.36, 0.04),             # 手首を肩から前へ（m）
    move_drop=(0.14, 0.30, 0.04),            # 手首を肩から下へ（m）
    move_pitch=(-45.0, 15.0, 15.0),          # センサーの上下（度）
    move_yaw=(0.0, 40.0, 20.0),              # センサーの内外（度）
    move_pole_out=0.25, move_pole_back=0.25, move_pole_down=0.30,   # 肘の向き（右肩からの目標点、m）
    move_keep=30,                            # Idle の上で手首の無理が小さい順に、何個を移動・空中の全コマで調べるか
    # 歩き・走りの右腕の振り（Swing）：普通の歩き・走りの右手首の前後・上下の動き（足と同じ周期・形）だけを取り出し、
    # 左右は体の右側の一定の位置に置いて IK で腕を解く。元の腕振りは手が体の中心線を横切るので、そのままではレーダーが胸・お腹に入る。
    # 以下を総当たりし、各コマで体へ入る深さ・手首の無理・振りの小ささの和が最小のものを選ぶ
    swing_out=(0.10, 0.18, 0.04),            # 手首を肩から右へ（m）
    swing_fwd=(0.00, 0.10, 0.05),            # 振りの中心を肩から前へ（m）
    swing_drop=(0.28, 0.36, 0.04),           # 振りの中心を肩から下へ（m）
    swing_amp=(0.7, 1.0, 0.3),               # 元の手首の前後・上下の動きに対する割合
    swing_hand=(-60.0, 60.0, 30.0),          # 手首の向き（前腕に対して一定）を探す範囲と刻み（度、2軸）
    swing_pole_out=0.20, swing_pole_back=0.30, swing_pole_down=0.20,   # 肘の向き（右肩からの目標点、m）
    swing_amp_weight=4.0, swing_out_weight=10.0,   # 振りを 1 小さくする・右へ 1m 開く を何 cm とみなすか
    swing_bend_free=35.0, swing_bend_weight=0.2,   # 手首の曲がりがこれ（度）を超えた分 1度を何 cm とみなすか
    swing_frames=6,                          # 1つのアニメーションで何コマ調べるか
    swing_fix_step=0.02, swing_fix_max=0.20,  # それでも体に入るコマだけ、手首を右・右上・上・前へずらす刻みと上限（m、IK で腕を解き直す）
    swing_fix_spread=3,                      # 余分に開く量を前後何コマへ広げてなめらかにつなぐか
    hold_side=1.6,          # 胸の中心 → 右肩 の何割だけ右に寄せるか（保持点）。TPS の後ろからも端末が見える位置
    hold_fwd=0.22,           # 右肩から前へ（m）
    hold_drop=0.20,          # 右肩から下へ（m）
    hold_pitch=-10.0,        # センサーの上下（度、+で上向き）。少し下げて画面を顔へ向ける
    hold_yaw=0.0,            # 内側への向き（度）
    hold_roll=-45.0,         # センサーの軸まわりの傾き（度、+で画面を外側へ）。0 だと手首が約80°ねじれて付け根の肌がつぶれる
    clav_lift=4.0,           # 構えたときの鎖骨の持ち上げ（度）
    twist_to_forearm=0.25,    # 手首（hand_r）のねじれのうち前腕（lowerarm_r の軸まわり）へ移す割合。リグに前腕のねじれ用の骨がなく、
                             # 手首だけでねじると付け根の肌がつぶれ、前腕へ多く移すと前腕の中ほどが絞られるため、少しだけ移す
    pole_out=0.30, pole_back=0.25, pole_down=0.45,   # 肘の向き（右肩からの目標点、m）
    breath_z=0.45, breath_y=0.25, breath_pitch=0.9, breath_yaw=0.6, breath_roll=0.5,   # Hold の揺れ（cm・度）
    raise_overshoot=1.1,     # Raise の終端の小さな行き過ぎ（easeOutBack の係数。0 で無し）
    raise_delay_lower=0.12, raise_delay_hand=0.24,   # 肩 → 肘 → 手首 の順に動かす遅れ（全体に対する割合）
    lower_delay_lower=0.06, lower_delay_hand=0.16,
)
for a in sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []:
    if a.startswith('--set='):
        k, v = a[6:].split('=')
        P[k] = tuple(float(x) for x in v.split(',')) if ',' in v else float(v)

ARM = ['clavicle_r', 'upperarm_r', 'lowerarm_r', 'hand_r']


def GRIP_BONES():
    return (['hand_r'] if P['grip_hand'] else []) + FINGERS
FINGERS = ['index_01_r', 'index_02_r', 'index_03_r', 'thumb_01_r', 'thumb_02_r', 'thumb_03_r']


def upd():
    bpy.context.view_layer.update()


def smoothstep(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def ease_out_back(t, s):
    t = max(0.0, min(1.0, t))
    if s <= 0:
        return 1 - (1 - t) ** 3
    u = t - 1
    return 1 + (s + 1) * u ** 3 + s * u ** 2


def qpow(q0, q1, f):
    """q0 から q1 への回転を割合 f（1 を超えてもよい）だけ進めた回転。"""
    d = q0.rotation_difference(q1)
    axis, ang = d.to_axis_angle()
    return q0 @ Quaternion(axis, ang * f)


class Rig:
    def __init__(self):
        V.reset()
        self.rig, self.body, self.idle = V.load_rig()
        self.scn = bpy.context.scene
        self.pb = self.rig.pose.bones
        self.W = self.rig.matrix_world
        for p in self.pb:
            p.rotation_mode = 'QUATERNION'
        self.names = [p.name for p in self.pb]
        missing = [n for n in ARM + FINGERS if n not in self.pb]
        assert not missing, missing
        self.radar = self.load_radar()

    def load_radar(self):
        path = os.path.join(ROOT, 'Blend', 'BoarRadar.blend')
        with bpy.data.libraries.load(path) as (src, dst):
            dst.objects = ['SM_BoarRadar']
        ob = dst.objects[0]
        self.scn.collection.objects.link(ob)
        ob.matrix_world = Matrix.Identity(4)
        return ob

    # ---- pose helpers
    def bases(self):
        return {p.name: p.matrix_basis.copy() for p in self.pb}

    def set_bases(self, d):
        for n, m in d.items():
            self.pb[n].matrix_basis = m
        upd()

    def action_bases(self, act, frame):
        V.assign_action(self.rig, act)
        self.scn.frame_set(int(frame), subframe=frame - int(frame))
        upd()
        b = self.bases()
        self.rig.animation_data.action = None
        return b

    def world(self, name):
        return self.W @ self.pb[name].matrix

    def set_world(self, name, M):
        self.pb[name].matrix = self.W.inverted() @ M
        upd()

    def attach(self, L):
        self.radar.matrix_world = self.world('hand_r') @ L


# 姿勢確認に使う既存アニメーション（UE から書き出したもの。Blender 側の原本は Rig の向きが違うので使わない）
ANIM_SOURCES = {n: os.path.join(EXPORT, n + '.fbx') for n in (
    'A_Player_Idle', 'A_Player_Walk', 'A_Player_BriskWalk', 'A_Player_Run', 'A_Player_JumpStart', 'A_Player_FallLoop',
    'A_Player_DoubleJump', 'A_Player_Land', 'A_Player_Walk_Net', 'A_Player_BriskWalk_Net', 'A_Player_Run_Net')}


def load_anim(name):
    return V.load_action(ANIM_SOURCES[name], name)


def rotate_about(M, pivot, R3):
    return Matrix.Translation(pivot) @ R3.to_4x4() @ Matrix.Translation(-pivot) @ M


def swing(a, b):
    return a.normalized().rotation_difference(b.normalized()).to_matrix()


def solve_arm(R, wrist, hand_rot, pole, clav_lift):
    """右腕の2ボーンIK。肩（upperarm_r）から手首（hand_r の head）を wrist へ届かせ、肘は pole の方へ曲げる。
    骨は今の向きから最小の回転（swing）で向け直すので、ねじれは元の姿勢（Idle）を引き継ぐ。"""
    if clav_lift:
        C = R.world('clavicle_r')
        ax = (C.to_3x3() @ Vector((0, 1, 0))).normalized().cross(FWD).normalized()
        R.set_world('clavicle_r', rotate_about(C, C.translation, Matrix.Rotation(math.radians(clav_lift), 3, ax)))
    U = R.world('upperarm_r')
    S = U.translation.copy()
    E0 = R.world('lowerarm_r').translation.copy()
    H0 = R.world('hand_r').translation.copy()
    a, b = (E0 - S).length, (H0 - E0).length
    d = max(1e-4, min((wrist - S).length, a + b - 1e-4))
    n = (wrist - S).normalized()
    cosA = (a * a + d * d - b * b) / (2 * a * d)
    sinA = math.sqrt(max(0.0, 1 - cosA * cosA))
    u = (pole - S) - n * (pole - S).dot(n)
    u.normalize()
    E = S + n * a * cosA + u * a * sinA
    R.set_world('upperarm_r', rotate_about(U, S, swing(E0 - S, E - S)))
    Lm = R.world('lowerarm_r')
    R.set_world('lowerarm_r', rotate_about(Lm, Lm.translation, swing(R.world('hand_r').translation - Lm.translation, wrist - Lm.translation)))
    Hm = R.world('hand_r')
    # Rig の Object Scale（0.01）が骨の World 行列に入っているので、回転だけを差し替えて Scale を残す
    sc = Hm.to_scale()
    hand_w = Matrix.Translation(Hm.translation) @ hand_rot.to_4x4() @ Matrix.Diagonal((sc.x, sc.y, sc.z, 1.0))
    R.set_world('hand_r', hand_w)
    distribute_twist(R, hand_w, P['twist_to_forearm'])
    elbow = math.degrees((S - E).angle(wrist - E))
    return {'reach_ratio': round((wrist - S).length / (a + b), 3), 'elbow_inner_deg': round(elbow, 1),
            'upperarm_m': round(a, 3), 'lowerarm_m': round(b, 3)}


def basis_twist_deg(R, name):
    """骨の基準姿勢からのねじれ（度、骨の軸 = ローカル Y まわり、符号付き）。swing-twist 分解の twist 側。"""
    q = R.pb[name].matrix_basis.to_quaternion()
    tw = 2.0 * math.atan2(q.y, q.w)
    tw = (tw + math.pi) % (2 * math.pi) - math.pi
    return math.degrees(tw)


def distribute_twist(R, hand_w, f):
    """手首のねじれの割合 f を前腕の軸まわりの回転へ移し、手の World の向きは hand_w のまま保つ。
    前腕は肘から手首への軸で回すので、手首の位置は変わらない。"""
    if f <= 0.0:
        return
    tw = basis_twist_deg(R, 'hand_r')
    R.pb['lowerarm_r'].matrix_basis = R.pb['lowerarm_r'].matrix_basis @ Matrix.Rotation(math.radians(tw * f), 4, 'Y')
    upd()
    R.set_world('hand_r', hand_w)


def wrist_angles(R):
    """前腕に対する手首の曲がり（hand_r と lowerarm_r の骨の向きの角度）とねじれ（度）。"""
    Lm, Hm = R.world('lowerarm_r').to_3x3(), R.world('hand_r').to_3x3()
    ly, hy = (Lm @ Vector((0, 1, 0))).normalized(), (Hm @ Vector((0, 1, 0))).normalized()
    bend = math.degrees(ly.angle(hy))
    # ねじれは基準姿勢からの hand_r のねじれ（前腕へ分けた後に手首の付け根に残る分）
    return round(bend, 1), round(abs(basis_twist_deg(R, 'hand_r')), 1)


# ---------------------------------------------------------------- penetration
HAND_GROUPS = ('hand_r', 'index_01_r', 'index_02_r', 'index_03_r', 'thumb_01_r', 'thumb_02_r', 'thumb_03_r')


def radar_tree(R):
    bm = bmesh.new()
    bm.from_mesh(R.radar.data)
    bm.transform(R.radar.matrix_world)
    t = BVHTree.FromBMesh(bm)
    bm.free()
    return t


WRIST_NEAR = 0.10   # 手首からこの距離（m）以内の前腕の頂点は、握っている手として数える（ミトン状の手の厚み）


def body_points(R):
    wrist = R.world('hand_r').translation
    dg = bpy.context.evaluated_depsgraph_get()
    ev = R.body.evaluated_get(dg)
    me = ev.to_mesh()
    names = {g.index: g.name for g in R.body.vertex_groups}
    mw = R.body.matrix_world
    pts = []
    for v in me.vertices:
        if not v.groups:
            continue
        g = names[max(v.groups, key=lambda x: x.weight).group]
        p = mw @ v.co
        if g == 'lowerarm_r' and (p - wrist).length < WRIST_NEAR:
            g = 'hand_r'
        pts.append((p, g))
    ev.to_mesh_clear()
    return pts


RADAR_BOX = None


def penetration(R):
    """レーダーの中に入った体の頂点の深さ（cm）。握っている手（hand_r・指）は別に数える。
    レーダーは凸でないので、Mesh の Bounding Box の内側にある点だけを、最寄りの面の表裏で判定する。"""
    global RADAR_BOX
    if RADAR_BOX is None:
        vs = [v.co for v in R.radar.data.vertices]
        RADAR_BOX = (Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs))),
                     Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs))))
    lo, hi = RADAR_BOX
    inv = R.radar.matrix_world.inverted()
    tree = radar_tree(R)
    worst, worst_g, hand = 0.0, None, 0.0
    for p, g in body_points(R):
        q = inv @ p
        if not (lo.x <= q.x <= hi.x and lo.y <= q.y <= hi.y and lo.z <= q.z <= hi.z):
            continue
        loc, nrm, _, dd = tree.find_nearest(p, 0.12)
        if loc is None or (p - loc).dot(nrm) >= 0:
            continue
        if g in HAND_GROUPS:
            hand = max(hand, dd)
        elif dd > worst:
            worst, worst_g = dd, g
    return {'body_cm': round(worst * 100, 2), 'body_bone': worst_g, 'hand_cm': round(hand * 100, 2)}


# ---------------------------------------------------------------- build
def build():
    R = Rig()
    log = {'params': P}
    idle0 = R.action_bases(R.idle, 0)
    R.set_bases({n: Matrix.Identity(4) for n in R.names})

    # 1) 手に持たせる位置（hand_r の空間で固定）と指の握り。基準姿勢で build_boar_radar と同じ合わせを作る
    grip_cm = (P['grip_local_x'], P['grip_local_y'], P['grip_local_z'])
    RB.place_in_hand(R.radar, R.rig, grip_cm)
    L = R.world('hand_r').inverted() @ R.radar.matrix_world
    dev = Matrix.Rotation(math.radians(P['grip_wrist_dev']), 4, 'Z')
    R.pb['hand_r'].matrix_basis = dev
    upd()
    R.attach(L)
    curl = RB.curl_fingers(R.rig, R.body, R.radar, [tuple(FINGERS[:3]), tuple(FINGERS[3:])])
    finger_bases = {n: R.pb[n].matrix_basis.copy() for n in FINGERS}
    log['curl'] = curl
    log['rest_grip_penetration'] = penetration(R)

    # 2) UE の取り付け Transform：hand_r_net_socket（Scale は使わない）からの StaticMeshComponent の相対 Transform
    R.set_bases({n: Matrix.Identity(4) for n in R.names})
    R.attach(L)
    probe = json.load(open(os.path.join(V.EXP, 'socket_probe.json')))
    sk = probe['hand_r_net_socket']
    sock = V.ue_matrix(sk['loc'], sk['quat'], [1, 1, 1])
    m_ue = V.UE_TO_WORLD.inverted() @ R.radar.matrix_world @ K.C_UE2B
    rel = sock.inverted() @ m_ue
    loc, q, sc = rel.decompose()
    log['ue_attach'] = {'socket': 'hand_r_net_socket', 'rel_loc_cm': [round(c, 3) for c in loc],
                        'rel_quat_xyzw': [round(q.x, 6), round(q.y, 6), round(q.z, 6), round(q.w, 6)],
                        'rel_scale': [round(c, 4) for c in sc]}

    # 4) 構え（Hold）の目標：胸の前・やや右。センサーはプレイヤーの正面
    R.set_bases(idle0)
    chest = R.world('spine_03').translation.copy()
    sh = R.world('upperarm_r').translation.copy()
    base_pivot = Vector((chest.x + (sh.x - chest.x) * P['hold_side'], sh.y + FWD.y * P['hold_fwd'], sh.z - P['hold_drop']))
    log['body_ref_m'] = {'chest': [round(c, 3) for c in chest], 'shoulder_r': [round(c, 3) for c in sh],
                         'hold_pivot': [round(c, 3) for c in base_pivot],
                         'head': [round(c, 3) for c in R.world('head').translation]}
    Linv = L.inverted()

    def hold_pose(t):
        """Hold の t（0..1、1周期）での右腕の basis。呼吸に合わせた小さな揺れを足す。"""
        w = 2 * math.pi * t
        piv = base_pivot + Vector((0, 0, P['breath_z'] * 0.01 * math.sin(w))) + FWD * (P['breath_y'] * 0.01 * math.sin(w + 0.9))
        rot = (Matrix.Rotation(math.radians(P['hold_yaw'] + P['breath_yaw'] * math.sin(w + 2.1)), 3, 'Z') @
               Matrix.Rotation(math.radians(P['hold_pitch'] + P['breath_pitch'] * math.sin(w + 0.4)), 3, RIGHT) @
               Matrix.Rotation(math.radians(P['hold_roll'] + P['breath_roll'] * math.sin(w + 1.3)), 3, FWD) @
               Matrix.Rotation(math.radians(-90), 3, 'Z'))
        radar_w = Matrix.Translation(piv) @ rot.to_4x4()
        hand_w = radar_w @ Linv
        R.set_bases(idle0)
        pole = sh + RIGHT * P['pole_out'] - FWD * P['pole_back'] - UP * P['pole_down']
        info = solve_arm(R, hand_w.translation, hand_w.to_3x3().normalized(), pole, P['clav_lift'])
        out = {n: R.pb[n].matrix_basis.copy() for n in ARM}
        out.update(finger_bases)
        return out, info

    hold = []
    for f in range(P['hold_frames'] + 1):
        b, info = hold_pose(f / P['hold_frames'])
        hold.append(b)
        if f == 0:
            log['hold_ik'] = info
            pose = dict(idle0)
            pose.update(b)
            R.set_bases(pose)
            log['hold_wrist_bend_twist_deg'] = wrist_angles(R)
    return R, L, idle0, finger_bases, hold, log


def choose_grip(R, L, idle0, finger_bases, acts, log):
    """装備中（構えていない間）の手首の向きを決める。網を持った移動（_Net）の手首を基準に、
    手首の2軸の回転を総当たりし、移動・空中アニメーションでレーダーが体へ入る深さと、
    歩きの姿勢でセンサーが「前下」（carry_dir）からずれる角度の和が最小になる向きを選ぶ（腕を下ろして機器を提げる持ち方）。"""
    carry = (FWD * math.cos(math.radians(P['carry_down'])) - UP * math.sin(math.radians(P['carry_down']))).normalized()
    walk0 = R.action_bases(acts['A_Player_Walk_Net'], acts['A_Player_Walk_Net'].frame_range[0])
    base = R.action_bases(acts['A_Player_Walk_Net'], acts['A_Player_Walk_Net'].frame_range[0])['hand_r']
    names = [n for n in ('A_Player_Idle', 'A_Player_Walk_Net', 'A_Player_BriskWalk_Net', 'A_Player_Run_Net',
                         'A_Player_JumpStart', 'A_Player_FallLoop', 'A_Player_DoubleJump', 'A_Player_Land') if n in acts]
    samples = []
    for n in names:
        a, b = acts[n].frame_range
        for k in range(3):
            samples.append((n, R.action_bases(acts[n], a + (b - a) * k / 3.0)))
    best, table = None, []
    rng = range(-int(P['grip_search']), int(P['grip_search']) + 1, int(P['grip_step']))
    for ax in rng:
        for az in rng:
            hand = base @ Matrix.Rotation(math.radians(ax), 4, 'X') @ Matrix.Rotation(math.radians(az), 4, 'Z')
            worst, total, per = 0.0, 0.0, {}
            for n, bases in samples:
                b = dict(bases)
                b['hand_r'] = hand
                b.update(finger_bases)
                R.set_bases(b)
                R.attach(L)
                pen = penetration(R)['body_cm']
                worst, total = max(worst, pen), total + pen
                per[n] = max(per.get(n, 0.0), pen)
            b = dict(walk0)
            b['hand_r'] = hand
            R.set_bases(b)
            R.attach(L)
            sensor = (R.radar.matrix_world.to_3x3() @ Vector((1, 0, 0))).normalized()
            off = math.degrees(sensor.angle(carry))
            q = hand.to_quaternion()
            twist = abs(math.degrees((2.0 * math.atan2(q.y, q.w) + math.pi) % (2 * math.pi) - math.pi))
            cost = (worst + 0.3 * total / len(samples) + P['carry_weight'] * off +
                    P['grip_twist_weight'] * max(0.0, twist - P['grip_twist_free']))
            table.append((round(cost, 2), ax, az, round(worst, 2), round(off, 1), round(twist, 1)))
            if best is None or cost < best[0]:
                best = (cost, ax, az, worst, per, hand, off, twist)
    log['grip_search'] = {'best_rot_x_deg': best[1], 'best_rot_z_deg': best[2], 'worst_cm': round(best[3], 2),
                          'sensor_off_carry_deg': round(best[6], 1), 'hand_twist_deg': round(best[7], 1),
                          'worst_by_anim_cm': {k: round(v, 2) for k, v in best[4].items()},
                          'top5': sorted(table)[:5]}
    grip = dict(idle0)
    grip['hand_r'] = best[5] if P['grip_hand'] else idle0['hand_r']
    grip.update(finger_bases)
    return grip


CARRY = []   # twist_survey が参照する Carry の腕（main で決める）
MOVE = []    # survey が参照する CarryMove の腕（main で決める）
SWING = []   # 歩き・走りの右腕の振り（main で決める）
SWING_BAKED = {}   # 書き出した右腕の振り（コマごと）。動画は書き出したものと同じ腕を使う


def frange(lo, hi, step):
    n = int(round((hi - lo) / step))
    return [lo + i * step for i in range(n + 1)]


def choose_carry(R, L, idle0, finger_bases, log):
    """立ち止まり中に腰の横でレーダーを提げる右腕。既存の Idle は両手を体の前で合わせる姿勢なので、そのままだと
    レーダーがお腹の前に来る。Idle の上半身のまま右腕だけを IK で体の横に下ろし（肘は後ろへ軽く曲げる）、
    手首の位置・レーダーの向きを総当たりして、体（短パン・シャツの裾）へ入る深さと手首の無理が小さいものを選ぶ。"""
    Linv = L.inverted()
    R.set_bases(idle0)
    sh = R.world('upperarm_r').translation.copy()
    a = (R.world('lowerarm_r').translation - sh).length
    b = (R.world('hand_r').translation - R.world('lowerarm_r').translation).length
    pole = sh + RIGHT * P['carry_pole_out'] - FWD * P['carry_pole_back'] - UP * P['carry_pole_down']
    best, rows = None, []
    for out in frange(*P['carry_out']):
        for fwd in frange(*P['carry_fwd']):
            horiz = RIGHT * out + FWD * fwd
            reach = (a + b) * P['carry_reach']
            down = math.sqrt(max(0.0, reach * reach - horiz.length_squared))
            wrist = sh + horiz - UP * down
            for pitch in frange(*P['carry_pitch']):
                for yaw in frange(*P['carry_yaw']):
                    rot = (Matrix.Rotation(math.radians(yaw), 3, 'Z') @ Matrix.Rotation(math.radians(pitch), 3, RIGHT) @
                           Matrix.Rotation(math.radians(-90), 3, 'Z'))
                    hand_rot = (rot.to_4x4() @ Linv).to_3x3().normalized()
                    pose = dict(idle0)
                    pose.update(finger_bases)
                    R.set_bases(pose)
                    solve_arm(R, wrist, hand_rot, pole, 0.0)
                    R.attach(L)
                    pen = penetration(R)
                    bend, twist = wrist_angles(R)
                    cost = (pen['body_cm'] + P['carry_bend_weight'] * max(0.0, bend - P['carry_bend_free']) +
                            P['carry_twist_weight'] * max(0.0, twist - P['carry_twist_free']) + P['carry_out_weight'] * out)
                    if best is None or cost < best[0]:
                        arm = {n: R.pb[n].matrix_basis.copy() for n in ARM + FINGERS}
                        best = (cost, dict(out=round(out, 3), fwd=round(fwd, 3), pitch=pitch, yaw=yaw, bend=bend, twist=twist,
                                           body_cm=pen['body_cm'], body_bone=pen['body_bone'], hand_cm=pen['hand_cm']), arm)
                    rows.append(round(cost, 2))
    pose = dict(idle0)
    pose.update(best[2])
    R.set_bases(pose)
    R.attach(L)
    E = R.world('lowerarm_r').translation
    elbow = math.degrees((sh - E).angle(R.world('hand_r').translation - E))
    log['carry'] = dict(best[1], cost=round(best[0], 2), elbow_inner_deg=round(elbow, 1), candidates=len(rows),
                        radar_z_cm=round(R.radar.matrix_world.translation.z * 100, 1),
                        wrist_z_cm=round(R.world('hand_r').translation.z * 100, 1))
    return best[2]


MOVE_ANIMS = ('A_Player_Walk_Net', 'A_Player_BriskWalk_Net', 'A_Player_Run_Net', 'A_Player_JumpStart',
              'A_Player_FallLoop', 'A_Player_DoubleJump', 'A_Player_Land')


def move_samples(acts, per_anim):
    out = []
    for n in MOVE_ANIMS:
        if n not in acts:
            continue
        a, b = acts[n].frame_range
        for k in range(per_anim):
            out.append((n, a + (b - a) * k / float(per_anim)))
    return out


def choose_carry_move(R, L, idle0, finger_bases, acts, log):
    """移動中・空中の右腕（CarryMove）。Idle の上半身で IK を解いて候補を作り、手首の曲がり・ねじれが小さい順に
    move_keep 個を、網を持つ移動・空中アニメーションの各コマ（Local 空間で右腕だけ差し替え）で調べる。"""
    Linv = L.inverted()
    R.set_bases(idle0)
    sh = R.world('upperarm_r').translation.copy()
    pole = sh + RIGHT * P['move_pole_out'] - FWD * P['move_pole_back'] - UP * P['move_pole_down']
    cands = []
    for out in frange(*P['move_out']):
        for fwd in frange(*P['move_fwd']):
            for drop in frange(*P['move_drop']):
                wrist = sh + RIGHT * out + FWD * fwd - UP * drop
                for pitch in frange(*P['move_pitch']):
                    for yaw in frange(*P['move_yaw']):
                        rot = (Matrix.Rotation(math.radians(yaw), 3, 'Z') @ Matrix.Rotation(math.radians(pitch), 3, RIGHT) @
                               Matrix.Rotation(math.radians(-90), 3, 'Z'))
                        hand_rot = (rot.to_4x4() @ Linv).to_3x3().normalized()
                        pose = dict(idle0)
                        pose.update(finger_bases)
                        R.set_bases(pose)
                        solve_arm(R, wrist, hand_rot, pole, 0.0)
                        R.attach(L)
                        pen = penetration(R)['body_cm']
                        bend, twist = wrist_angles(R)
                        pre = (pen + P['carry_bend_weight'] * max(0.0, bend - P['carry_bend_free']) +
                               P['carry_twist_weight'] * max(0.0, twist - P['carry_twist_free']))
                        cands.append((pre, dict(out=round(out, 3), fwd=round(fwd, 3), drop=round(drop, 3), pitch=pitch, yaw=yaw,
                                                bend=bend, twist=twist), {n: R.pb[n].matrix_basis.copy() for n in ARM + FINGERS}))
    cands.sort(key=lambda c: c[0])
    samples = move_samples(acts, 6)
    best = None
    for pre, info, arm in cands[:int(P['move_keep'])]:
        worst, wn, total = 0.0, None, 0.0
        for n, f in samples:
            layered(R, acts[n], f, arm)
            R.attach(L)
            pen = penetration(R)
            total += pen['body_cm']
            if pen['body_cm'] > worst:
                worst, wn = pen['body_cm'], '%s@%d %s' % (n, f, pen['body_bone'])
        cost = worst + 0.3 * total / len(samples) + pre
        if best is None or cost < best[0]:
            best = (cost, dict(info, worst_body_cm=round(worst, 2), worst_at=wn, mean_body_cm=round(total / len(samples), 2)), arm)
    log['carry_move'] = dict(best[1], cost=round(best[0], 2), candidates=len(cands), checked=int(P['move_keep']),
                             samples=len(samples))
    return best[2]


SWING_ANIMS = ('A_Player_Walk', 'A_Player_BriskWalk', 'A_Player_Run')


def quat_mean(qs):
    m = Quaternion((0, 0, 0, 0))
    ref = qs[0]
    for q in qs:
        q = q.copy()
        if q.dot(ref) < 0:
            q.negate()
        m = Quaternion((m.w + q.w, m.x + q.x, m.y + q.y, m.z + q.z))
    m.normalize()
    return m


class SwingAnim:
    """普通の歩き・走り 1つぶんの元の腕（コマごと）と、腕の回転の平均（振り幅を抑える中心）。"""
    def __init__(self, R, name, act):
        self.name, self.act = name, act
        self.length_s, a, b = cycle_of(name, act)
        self.a, self.b = a, b
        n = int(round(b - a))
        self.src = [R.action_bases(act, a + k) for k in range(n)]
        # 右手首の前後・上下の動き（右肩から見た位置の、周期平均からのずれ）
        rel = []
        for b in self.src:
            R.set_bases(b)
            d = R.world('hand_r').translation - R.world('upperarm_r').translation
            rel.append((d.dot(FWD), d.dot(UP)))
        self.mf = sum(r[0] for r in rel) / n
        self.mu = sum(r[1] for r in rel) / n

    def wrist_offset(self, R, bases):
        """元の姿勢の右手首の、周期平均からの前後・上下のずれ（m）。"""
        R.set_bases(bases)
        d = R.world('hand_r').translation - R.world('upperarm_r').translation
        return d.dot(FWD) - self.mf, d.dot(UP) - self.mu

    def bases_at(self, R, u):
        """周期の割合 u（0〜1）の元の姿勢。"""
        return R.action_bases(self.act, self.a + (self.b - self.a) * (u % 1.0))


def swing_pose(R, sa, bases, prm, hand_local, finger_bases):
    """元の姿勢 bases（上半身・足はそのまま）の右腕を、Swing の設定 prm の手首の位置へ IK で解いた腕（ARM + FINGERS の Local）。
    手首の向きは前腕に対して一定（hand_local）。"""
    dfwd, dup = sa.wrist_offset(R, bases)
    R.set_bases(bases)
    sh = R.world('upperarm_r').translation.copy()
    wrist = sh + RIGHT * prm['out'] + FWD * (prm['fwd'] + prm['amp'] * dfwd) - UP * (prm['drop'] - prm['amp'] * dup)
    pole = sh + RIGHT * P['swing_pole_out'] - FWD * P['swing_pole_back'] - UP * P['swing_pole_down']
    solve_arm(R, wrist, R.world('hand_r').to_3x3().normalized(), pole, 0.0)
    R.pb['hand_r'].matrix_basis = Matrix.Translation(R.pb['hand_r'].matrix_basis.translation) @ hand_local.to_3x3().to_4x4()
    upd()
    Hm = R.world('hand_r')
    distribute_twist(R, Hm.copy(), P['twist_to_forearm'])
    for bn, m in finger_bases.items():
        R.pb[bn].matrix_basis = m
    upd()
    return {bn: R.pb[bn].matrix_basis.copy() for bn in ARM + FINGERS}


def choose_swing(R, L, finger_bases, acts, log):
    """歩き・走りの右腕の振りの設定を決める。手首の向き → 手首の位置・振り幅 → 手首の向き の順に絞り込む。"""
    sas = [SwingAnim(R, n, acts[n]) for n in SWING_ANIMS if n in acts]
    nf = int(P['swing_frames'])
    samples = [(sa, sa.bases_at(R, k / float(nf))) for sa in sas for k in range(nf)]
    hand0 = sas[0].src[0]['hand_r']
    hands = [hand0 @ Matrix.Rotation(math.radians(ax), 4, 'X') @ Matrix.Rotation(math.radians(az), 4, 'Z')
             for ax in frange(*P['swing_hand']) for az in frange(*P['swing_hand'])]

    def evaluate(prm, hand_local):
        worst, wat, total, bend_max, twist_max = 0.0, None, 0.0, 0.0, 0.0
        for sa, bases in samples:
            swing_pose(R, sa, bases, prm, hand_local, finger_bases)
            R.attach(L)
            pen = penetration(R)
            total += pen['body_cm']
            if pen['body_cm'] > worst:
                worst, wat = pen['body_cm'], '%s %s' % (sa.name, pen['body_bone'])
            bend, twist = wrist_angles(R)
            bend_max, twist_max = max(bend_max, bend), max(twist_max, twist)
        cost = (worst + 0.3 * total / len(samples) + P['swing_bend_weight'] * max(0.0, bend_max - P['swing_bend_free']) +
                P['carry_twist_weight'] * max(0.0, twist_max - P['carry_twist_free']) +
                P['swing_amp_weight'] * (1.0 - prm['amp']) + P['swing_out_weight'] * prm['out'])
        return cost, dict(prm, worst_body_cm=round(worst, 2), worst_at=wat, mean_body_cm=round(total / len(samples), 2),
                          wrist_bend_max_deg=round(bend_max, 1), wrist_twist_max_deg=round(twist_max, 1))

    def mid(r):
        return r[0] + (r[1] - r[0]) / 2

    prm0 = dict(out=mid(P['swing_out']), fwd=mid(P['swing_fwd']), drop=mid(P['swing_drop']), amp=1.0)
    hbest = min(hands, key=lambda h: evaluate(prm0, h)[0])
    best = None
    for out in frange(*P['swing_out']):
        for fwd in frange(*P['swing_fwd']):
            for drop in frange(*P['swing_drop']):
                for amp in frange(*P['swing_amp']):
                    prm = dict(out=round(out, 3), fwd=round(fwd, 3), drop=round(drop, 3), amp=round(amp, 2))
                    c, info = evaluate(prm, hbest)
                    if best is None or c < best[0]:
                        best = (c, prm, info)
    prm = best[1]
    hbest = min(hands, key=lambda h: evaluate(prm, h)[0])
    c, info = evaluate(prm, hbest)
    log['swing'] = dict(info, cost=round(c, 2), samples=len(samples), lengths_s={sa.name: round(sa.length_s, 4) for sa in sas})
    return prm, hbest, sas


FIX_DIRS = (RIGHT, (RIGHT + UP).normalized(), UP, FWD)   # 体に入るコマで手首をずらす向き（試す順）


def shift_wrist(R, shift):
    """今の腕の手首を shift（m のベクトル）だけずらし、IK で腕を解き直す（肘も同じだけずらした方へ曲げ、手の World の向きは保つ）。"""
    if shift.length <= 1e-6:
        return
    H = R.world('hand_r')
    E = R.world('lowerarm_r').translation.copy()
    solve_arm(R, H.translation + shift, H.to_3x3().normalized(), E + shift * 1.5, 0.0)
    upd()


def swing_frames(R, L, sa, prm, hand_local, finger_bases, log):
    """1周期を 50fps で作る（最後のコマは先頭と同じ姿勢でループをつなぐ）。長さは元のアニメーションとそろえる。
    体に入るコマは、入らなくなるまで腕をさらに外へ開く。その量は周期の前後へ広げて平均し、腕が急に動かないようにする。"""
    n = max(2, int(round(sa.length_s * FPS)))
    src = [sa.bases_at(R, k / float(n)) for k in range(n)]
    def pose(b, v):
        arm = swing_pose(R, sa, b, prm, hand_local, finger_bases)
        if v.length > 1e-6:
            shift_wrist(R, v)
            arm = {bn: R.pb[bn].matrix_basis.copy() for bn in ARM + FINGERS}
        return arm

    # ずらす向きはアニメーション1つにつき1つに決める（コマごとに向きが変わると、なめらかにつなぐときに打ち消し合う）。
    # 向きごとに、各コマが体に入らなくなる量を求め、最大の量が最小の向きを使う
    best = None
    for dr in FIX_DIRS:
        need, worst_left = [], 0.0
        for b in src:
            d = 0.0
            while True:
                pose(b, dr * d)
                R.attach(L)
                pen = penetration(R)['body_cm']
                if pen <= 0.0 or d >= P['swing_fix_max'] - 1e-6:
                    worst_left = max(worst_left, pen)
                    break
                d += P['swing_fix_step']
            need.append(d)
        key = (worst_left, max(need))
        if best is None or key < best[0]:
            best = (key, dr, need)
        if worst_left <= 0.0 and max(need) <= 0.0:
            break
    _, fix_dir, need = best
    k = int(P['swing_fix_spread'])
    grown = [max(need[(i + d) % n] for d in range(-k, k + 1)) for i in range(n)]
    smooth = [max(sum(grown[(i + d) % n] for d in range(-k, k + 1)) / (2 * k + 1), need[i]) for i in range(n)]
    smooth = [fix_dir * m for m in smooth]
    frames, worst = [], 0.0
    for i in range(n + 1):
        arm = pose(src[i % n], smooth[i % n])
        R.attach(L)
        worst = max(worst, penetration(R)['body_cm'])
        frames.append(arm)
    log.setdefault('swing_fix', {})[sa.name] = {'wrist_shift_max_cm': round(max(v.length for v in smooth) * 100, 1), 'frames_fixed': sum(1 for v in need if v > 0),
                                                'shift_dir': [round(x, 2) for x in fix_dir],
                                                'frames': n, 'worst_body_cm_after': round(worst, 2)}
    return frames, n


def transitions(lowered, hold):
    """Raise（腰の横 → 胸の前）と Lower（胸の前 → 腰の横）。骨ごとに局所回転を補間し、肩 → 肘 → 手首の順に遅らせる。"""
    def blend_arm(a, b, f_of_bone):
        out = {}
        for n in ARM + FINGERS:
            qa, qb = a[n].to_quaternion(), b[n].to_quaternion()
            q = qpow(qa, qb, f_of_bone(n))
            out[n] = Matrix.Translation(a[n].translation) @ q.to_matrix().to_4x4()
        return out

    def raise_f(n, t):
        dl = {'clavicle_r': 0.0, 'upperarm_r': 0.0, 'lowerarm_r': P['raise_delay_lower']}.get(n, P['raise_delay_hand'])
        return ease_out_back((t - dl) / (1 - dl), P['raise_overshoot'])

    def lower_f(n, t):
        dl = {'clavicle_r': 0.0, 'upperarm_r': 0.0, 'lowerarm_r': P['lower_delay_lower']}.get(n, P['lower_delay_hand'])
        return smoothstep((t - dl) / (1 - dl))

    nr, nl = int(P['raise_frames']), int(P['lower_frames'])
    raise_ = [blend_arm(lowered, hold[0], lambda n, t=f / nr: raise_f(n, t)) for f in range(nr + 1)]
    lower_ = [blend_arm(hold[0], lowered, lambda n, t=f / nl: lower_f(n, t)) for f in range(nl + 1)]
    raise_[-1], lower_[0], lower_[-1] = dict(hold[0]), dict(hold[0]), dict(lowered)
    return raise_, lower_


# ---------------------------------------------------------------- write actions / export
def make_action(R, name, frames, base):
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    R.rig.animation_data_create()
    R.rig.animation_data.action = None
    V.assign_action(R.rig, act)
    for f, arm in enumerate(frames):
        pose = dict(base)
        pose.update(arm)
        R.set_bases(pose)
        for p in R.pb:
            p.keyframe_insert('location', frame=f)
            p.keyframe_insert('rotation_quaternion', frame=f)
            p.keyframe_insert('scale', frame=f)
    R.rig.animation_data.action = None
    return act


def export(R, act, name, nframes):
    os.makedirs(ANIM_DIR, exist_ok=True)
    V.assign_action(R.rig, act)
    R.scn.render.fps, R.scn.render.fps_base = FPS, 1.0
    R.scn.frame_start, R.scn.frame_end = 0, nframes
    bpy.ops.object.select_all(action='DESELECT')
    R.rig.select_set(True)
    bpy.context.view_layer.objects.active = R.rig
    bpy.ops.export_scene.fbx(filepath=os.path.join(ANIM_DIR, name + '.fbx'), use_selection=True, object_types={'ARMATURE'},
                             add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0, use_armature_deform_only=False)
    R.rig.animation_data.action = None


# ---------------------------------------------------------------- checks over the existing locomotion
def layered(R, src_act, frame, arm):
    """UE の Layered blend per bone（Local 空間、重み1）と同じく、既存の姿勢の右腕だけを差し替える。"""
    b = R.action_bases(src_act, frame)
    b.update(arm)
    R.set_bases(b)


ACT_FPS = {}   # 元アニメーションの FBX のフレームレート（ファイルごとに違う。A_Player_BriskWalk だけ 60fps）


def load_acts():
    acts = {}
    for n in ANIM_SOURCES:
        if os.path.exists(ANIM_SOURCES[n]):
            acts[n] = load_anim(n)
            ACT_FPS[n] = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    return acts


def cycle_of(name, act):
    """UE のアニメーションの長さ（秒）と、1周期のフレーム範囲。UE から書き出した FBX は末尾に1コマ余分なキーがあるので除く。"""
    a, b = act.frame_range
    b = b - 1
    return (b - a) / ACT_FPS.get(name, 30.0), a, b


def survey(R, L, grip, hold, raise_, lower_, log, acts):
    grip_arm = {n: grip[n] for n in GRIP_BONES()}
    res = {}
    for n, act in acts.items():
        a, b = (int(x) for x in act.frame_range)
        frames = list(range(a, b + 1, max(1, (b - a) // 12)))
        eq, hd, cr = [], [], []
        for f in frames:
            layered(R, act, f, grip_arm)
            R.attach(L)
            eq.append(penetration(R))
            if MOVE:
                layered(R, act, f, MOVE[0])
                R.attach(L)
                cr.append(penetration(R))
            layered(R, act, f, hold[0])
            R.attach(L)
            hd.append(penetration(R))
        res[n] = {'equipped_worst': max(eq, key=lambda x: x['body_cm']), 'hold_worst': max(hd, key=lambda x: x['body_cm']),
                  'equipped_hand_worst_cm': max(x['hand_cm'] for x in eq)}
        if cr:
            res[n]['carry_move_worst'] = max(cr, key=lambda x: x['body_cm'])
    log['locomotion_penetration'] = res
    seq = {}
    for name, frames in (('raise', raise_), ('hold', hold[::10]), ('lower', lower_)):
        rows = []
        for arm in frames:
            layered(R, R.idle, 0, arm)
            R.attach(L)
            rows.append(penetration(R))
        seq[name] = {'worst_body_cm': max(r['body_cm'] for r in rows), 'worst_hand_cm': max(r['hand_cm'] for r in rows),
                     'rows': rows}
    log['sequence_penetration'] = seq
    # 腕の高さ（手首・レーダーの中心）の推移。Raise は先頭から終端へ単調に上がり、終端に小さな行き過ぎがあるか
    tr = []
    for arm in raise_:
        layered(R, R.idle, 0, arm)
        R.attach(L)
        tr.append(round(R.radar.matrix_world.translation.z * 100, 2))
    log['raise_pivot_z_cm'] = tr
    log['twist'] = twist_survey(R, grip, hold, raise_, lower_, acts)


def twist_survey(R, grip, hold, raise_, lower_, acts):
    """手首（hand_r）と前腕（lowerarm_r）の基準姿勢からのねじれ（度、絶対値の最大）。
    UE と同じく Local 空間の骨ごとの補間で、Carry と移動アニメーションの腕が混ざる途中も測る。"""
    def tw(pose_arm, base_act=None, frame=0):
        layered(R, base_act or R.idle, frame, pose_arm)
        return abs(basis_twist_deg(R, 'hand_r')), abs(basis_twist_deg(R, 'lowerarm_r'))

    def worst(rows):
        return {'hand_deg': round(max(r[0] for r in rows), 1), 'forearm_deg': round(max(r[1] for r in rows), 1)}

    def mix(a, b, w):
        return {n: Matrix.Translation(a[n].translation) @ qpow(a[n].to_quaternion(), b[n].to_quaternion(), w).to_matrix().to_4x4()
                for n in a if n in b}

    out = {'raise': worst([tw(a) for a in raise_]), 'hold': worst([tw(a) for a in hold[::5]]),
           'lower': worst([tw(a) for a in lower_]), 'carry': worst([tw(CARRY[0])])}
    rows = []
    for name in ('A_Player_Walk_Net', 'A_Player_BriskWalk_Net', 'A_Player_Run_Net'):
        if name not in acts:
            continue
        a, b = (int(x) for x in acts[name].frame_range)
        for f in range(a, b + 1, max(1, (b - a) // 8)):
            loco = R.action_bases(acts[name], f)
            loco_arm = {n: loco[n] for n in ARM + FINGERS}
            loco_arm.update({n: grip[n] for n in GRIP_BONES()})
            for w in (0.0, 0.25, 0.5, 0.75):
                rows.append(tw(mix(loco_arm, CARRY[0], w), acts[name], f))
    out['locomotion_grip_to_carry_blend'] = worst(rows)
    return out


# ---------------------------------------------------------------- renders
def setup_render(R, res=(900, 900)):
    scn = R.scn
    scn.render.engine = 'BLENDER_WORKBENCH'
    scn.display.shading.light = 'STUDIO'
    scn.display.shading.color_type = 'OBJECT'
    scn.display.shading.show_object_outline = True
    scn.render.resolution_x, scn.render.resolution_y = res
    R.body.color = (0.86, 0.84, 0.80, 1)
    R.radar.color = (0.25, 0.45, 0.85, 1)
    if 'Floor' not in bpy.data.objects:
        me = bpy.data.meshes.new('Floor')
        bm = bmesh.new()
        bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=4.0)
        bm.to_mesh(me)
        bm.free()
        fl = bpy.data.objects.new('Floor', me)
        fl.color = (0.62, 0.66, 0.70, 1)
        scn.collection.objects.link(fl)
    if scn.camera is None:
        cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
        scn.collection.objects.link(cam)
        scn.camera = cam
    return scn.camera


VIEWS = {
    'front34': ((-1.5, -2.6, 1.55), (-0.05, -0.15, 1.05), 40),
    'side': ((-3.2, -0.25, 1.2), (0.0, -0.2, 1.0), 40),
    'side_close': ((-1.7, -0.2, 1.0), (0.0, -0.15, 0.95), 40),   # 右横から腕だけを大きく
    'side_left': ((3.2, -0.25, 1.2), (0.0, -0.2, 1.0), 40),
    'front': ((0.0, -3.4, 1.3), (0.0, 0.0, 1.0), 40),
    'tps': ((-0.45, 3.4, 1.75), (-0.1, -0.5, 1.05), 35),      # ゲームの TPS カメラ（約 3.4 m 後ろ・やや上）
    'face': ((-0.25, -0.15, 1.72), (-0.1, -0.55, 1.2), 40),   # 頭の位置から端末を見る
}


def shot(R, cam, view, path):
    eye, tgt, lens = VIEWS[view]
    V.aim_camera(cam, eye, tgt)
    cam.data.lens = lens
    V.render(path)


def renders(R, L, idle0, grip, carry, hold, raise_, lower_, acts, video):
    os.makedirs(SHOTS, exist_ok=True)
    cam = setup_render(R)
    # 装備中（腰の横）・構え・Raise の途中を、正面斜め・横・TPS から
    poses = {'equipped_idle': carry, 'hold': hold[0],
             'raise_mid': raise_[len(raise_) // 2], 'lower_mid': lower_[len(lower_) // 2]}
    for pn, arm in poses.items():
        layered(R, R.idle, 0, arm)
        R.attach(L)
        for v in ('front34', 'side', 'side_close', 'front', 'tps'):
            shot(R, cam, v, os.path.join(SHOTS, 'radar_%s_%s.png' % (pn, v)))
    layered(R, R.idle, 0, hold[0])
    R.attach(L)
    shot(R, cam, 'face', os.path.join(SHOTS, 'radar_hold_face.png'))
    # 既存の移動・空中アニメーションの上に重ねた構え
    for an, fr in (('A_Player_BriskWalk', 6), ('A_Player_Run', 4), ('A_Player_DoubleJump', 10), ('A_Player_FallLoop', 20),
                   ('A_Player_Walk', 10), ('A_Player_Land', 6), ('A_Player_BriskWalk_Net', 6), ('A_Player_Run_Net', 4),
                   ('A_Player_Walk_Net', 10)):
        if an not in acts:
            continue
        for tag, arm in (('hold', hold[0]), ('equipped', MOVE[0])):
            layered(R, acts[an], acts[an].frame_range[0] + fr, arm)
            R.attach(L)
            shot(R, cam, 'front34', os.path.join(SHOTS, 'radar_%s_on_%s.png' % (tag, an)))
    if not video:
        return
    # 動画：Idle で 0.3秒 → Raise → Hold 1.2秒 → Lower → 0.3秒、と歩き・走り（レーダー装備中は網を持たない普通の歩き・走り）の上で同じ流れ。
    # --videos=Run_Net:side,Run_Net:front34 のように「アニメーション:視点」で撮るものを選べる
    clips = [('A_Player_Idle', 'front34'), ('A_Player_Idle', 'side'), ('A_Player_Walk', 'side'), ('A_Player_Run', 'side'), ('A_Player_Run', 'front34'), ('A_Player_Run', 'tps')]
    for arg in sys.argv:
        if arg.startswith('--videos='):
            clips = [('A_Player_' + c.split(':')[0], c.split(':')[1]) for c in arg[len('--videos='):].split(',')]
    scn = R.scn
    scn.render.fps = FPS
    scn.render.resolution_x, scn.render.resolution_y = 960, 720
    for base_name, view in clips:
        act = R.idle if base_name == 'A_Player_Idle' else acts.get(base_name)
        if act is None:
            continue
        nr, nl_ = len(raise_) - 1, len(lower_) - 1
        # (腕, 腕の高さ 0〜1)。UE と同じく、腕の高さが RadarArmBlendLift 未満の間は構えていない姿勢と Local 空間でなじませる
        seq = ([(None, 0.0)] * 30 + [(a, i / nr) for i, a in enumerate(raise_)] + [(a, 1.0) for a in hold[1:61]] +
               [(a, 1.0 - (j + 1) / nl_) for j, a in enumerate(lower_[1:])] + [(None, 0.0)] * 30)
        # 構えていない間：立ち止まりは Carry、歩き・走りは Swing（足と同じ周期の腕振り）、それ以外は CarryMove（ABP と同じ）
        sw = next((x for x in SWING[0][2] if x.name == base_name), None) if SWING else None
        _, a, b = cycle_of(base_name, act)
        frames_dir = os.path.join(SHOTS, '_frames')
        os.makedirs(frames_dir, exist_ok=True)
        imgs = []
        for i, (arm, lift) in enumerate(seq):
            t = i / FPS * ACT_FPS.get(base_name, 30.0)     # 元アニメーションのフレームへ（FBX ごとにフレームレートが違う）
            f = a + (t % (b - a))
            w = smoothstep(min(1.0, lift / 0.35))
            if base_name == 'A_Player_Idle':
                grip_arm = carry
            elif sw is not None and sw.name in SWING_BAKED:
                baked = SWING_BAKED[sw.name]
                u = ((f - sw.a) / (sw.b - sw.a)) % 1.0
                grip_arm = baked[int(round(u * (len(baked) - 1)))]
            else:
                grip_arm = MOVE[0]
            if arm is None or w <= 0.0:
                arm = grip_arm
            elif w < 1.0:
                arm = {n: Matrix.Translation(grip_arm[n].translation) @
                       qpow(grip_arm[n].to_quaternion(), arm[n].to_quaternion(), w).to_matrix().to_4x4() for n in arm if n in grip_arm}
            layered(R, act, f, arm)
            R.attach(L)
            eye, tgt, lens = VIEWS[view]
            V.aim_camera(cam, eye, tgt)
            cam.data.lens = lens
            scn.render.image_settings.file_format = 'PNG'
            pth = os.path.join(frames_dir, 'f%04d.png' % i)
            scn.render.filepath = pth
            bpy.ops.render.render(write_still=True)
            imgs.append(pth)
        # 連番画像を VSE で動画にする
        vscn = bpy.data.scenes.new('Video')
        vscn.render.fps = FPS
        vscn.render.resolution_x, vscn.render.resolution_y = 960, 720
        # Blender 5 系は動画出力を media_type で切り替えてから FFMPEG を選ぶ
        if hasattr(vscn.render.image_settings, 'media_type'):
            vscn.render.image_settings.media_type = 'VIDEO'
        vscn.render.image_settings.file_format = 'FFMPEG'
        vscn.render.ffmpeg.format = 'MPEG4'
        vscn.render.ffmpeg.codec = 'H264'
        vscn.render.ffmpeg.constant_rate_factor = 'HIGH'
        se = vscn.sequence_editor_create()
        strips = se.strips if hasattr(se, 'strips') else se.sequences
        st = strips.new_image('frames', imgs[0], 1, 1)
        for p in imgs[1:]:
            st.elements.append(os.path.basename(p))
        vscn.frame_start, vscn.frame_end = 1, len(imgs)
        vscn.render.filepath = os.path.join(SHOTS, 'radar_cycle_%s_%s.mp4' % (base_name.replace('A_Player_', '').lower(), view))
        bpy.ops.render.render(animation=True, scene=vscn.name)
        bpy.data.scenes.remove(vscn)
        for p in imgs:
            os.remove(p)


def main():
    R, L, idle0, finger_bases, hold, log = build()
    acts = load_acts()
    grip = choose_grip(R, L, idle0, finger_bases, acts, log)
    carry = choose_carry(R, L, idle0, finger_bases, log)
    CARRY[:] = [carry]
    carry_move = choose_carry_move(R, L, idle0, finger_bases, acts, log)
    MOVE[:] = [carry_move]
    swing_prm, swing_hand, swing_anims = choose_swing(R, L, finger_bases, acts, log)
    SWING[:] = [(swing_prm, swing_hand, swing_anims, finger_bases)]
    # Raise の開始・Lower の終わりは、立ち止まり中に腰の横で提げた姿勢（Carry）
    raise_, lower_ = transitions(carry, hold)
    survey(R, L, grip, hold, raise_, lower_, log, acts)
    layered(R, R.idle, 0, carry)
    R.attach(L)
    log['carry']['idle_penetration'] = penetration(R)
    # 握りは静止姿勢。キーが減って1フレームだけになると UE が長さを 1/30秒 に丸めて 50fps で読めないため、0.2秒ぶん置く
    grip_frames = [{n: grip[n] for n in ARM + FINGERS}] * 11
    outs = {'A_Player_Radar_Grip': (grip_frames, 10),
            'A_Player_Radar_CarryMove': ([carry_move] * 11, 10), 'A_Player_Radar_Raise': (raise_, len(raise_) - 1),
            'A_Player_Radar_HoldLoop': (hold, len(hold) - 1), 'A_Player_Radar_Lower': (lower_, len(lower_) - 1)}
    # 歩き・走りの右腕の振り。BS_Player_Locomotion と同じ並び・長さの BlendSpace に入れ、同期グループで足の動きにそろえる。
    # 止まっている間（Idle の位置）は Carry の姿勢を Idle と同じ長さだけ置く
    n_idle = max(2, int(round(cycle_of('A_Player_Idle', acts['A_Player_Idle'])[0] * FPS)))
    outs['A_Player_Radar_Swing_Idle'] = ([carry] * (n_idle + 1), n_idle)
    for sa in swing_anims:
        frames, n = swing_frames(R, L, sa, swing_prm, swing_hand, finger_bases, log)
        SWING_BAKED[sa.name] = frames
        outs[sa.name.replace('A_Player_', 'A_Player_Radar_Swing_')] = (frames, n)
    made = {}
    for name, (frames, n) in outs.items():
        made[name] = make_action(R, name, frames, idle0)
        export(R, made[name], name, n)
        log.setdefault('exported', {})[name] = {'frames': n, 'length_s': round(n / FPS, 4)}
    renders(R, L, idle0, grip, carry, hold, raise_, lower_, acts, '--video' in sys.argv)
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'build_radar_anims.json'), 'w') as f:
        json.dump(log, f, indent=1)
    V.assign_action(R.rig, made['A_Player_Radar_HoldLoop'])
    R.attach(L)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ANIM_DIR, 'BoarRadarAnims.blend'))
    print('[RadarAnims] COMPLETE', json.dumps({k: log[k] for k in ('ue_attach', 'hold_ik', 'hold_wrist_bend_twist_deg')}))


main()
