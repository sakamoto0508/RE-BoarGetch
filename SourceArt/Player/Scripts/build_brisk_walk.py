"""A_Player_BriskWalk / A_Player_BriskWalk_Net：通常移動（MaxWalkSpeed 500cm/s）用の大股の早歩きループ。等倍で足滑り0。

元の歩き（A_Player_Walk）は等倍で足が約81cm/sしか進まず、500cm/sで動くと地面の上を大きく滑っていた。
移動速度はゲームバランスのため変えないので、歩幅とテンポを作り直す。
- 常に片足以上が接地する歩き（両足が浮く瞬間が無い）。duty（1歩の周期のうち接地している割合）は0.5より大きい。
- 立脚中の足は「かかと接地 → 足裏全体 → つま先の付け根で蹴り出し」と転がる。転がる支点は地面に固定するので、
  ブーツの長さ（かかと〜つま先 約50cm）も歩幅に使える。
- 足・脚はIK（解析的な2ボーン）で目標へ合わせ、腰を少し落として前傾させ、腕を大きく振る。
- 上半身の動き・持ち方（右腕・網）は元の歩き（Net版は網を持った歩き A_Player_Walk_Net）を同じ位相で使う。
  元のアクションは SourceArt/Player/Animation/A_Player_Walk_Net.blend に入っている。
- 左腕は走り（A_Player_Run / Net版は A_Player_Run_Net）の腕振りを、左足の接地をそろえた位相で使う。
  元の歩きの左手は体の前で構えたままで、大股の歩きでは拳がお腹の前で揺れるだけになるため。
  走りは外部アセットなので、先に export_player_run.py で Saved/PlayerRunExport/ へ書き出しておく（Git管理外）。

出力（60fps、最終フレーム = 先頭フレーム）：
  Animation/A_Player_BriskWalk.fbx・A_Player_BriskWalk_Net.fbx・A_Player_BriskWalk.blend
  Animation/Review/A_Player_BriskWalk*_report.json・_sheet.png
Run: blender -b --python build_brisk_walk.py [-- --sheet]"""
import sys, math, json
sys.path.append('C:/UnrealGames/REBoarGetch/SourceArt/StageClear/Scripts')
import bpy, bmesh
import numpy as np
from mathutils import Matrix, Quaternion, Vector
from victory_common import reset, load_rig, load_action, attach_net, assign_action, setup_preview, aim_camera, render

ROOT = 'C:/UnrealGames/REBoarGetch/SourceArt/Player/'
SRC_BLEND = ROOT + 'Animation/A_Player_Walk_Net.blend'
BASE_ACTIONS = {'A_Player_BriskWalk': 'root|Unreal Take|Base Layer', 'A_Player_BriskWalk_Net': 'A_Player_Walk_Net'}
RUN_FBX = 'C:/UnrealGames/REBoarGetch/Saved/PlayerRunExport/%s.fbx'
RUN_ACTIONS = {'A_Player_BriskWalk': 'A_Player_Run', 'A_Player_BriskWalk_Net': 'A_Player_Run_Net'}
RUN_PERIOD = 16           # 走りの1周期（30fpsで16フレーム。フレーム1と17が同じ姿勢）
RUN_LEFT_STRIKE = 6.07    # 走りで左足が接地するフレーム（足音Notify 0.1689秒）
LEFT_ARM = ('clavicle_l', 'upperarm_l', 'lowerarm_l', 'hand_l', 'thumb_01_l', 'thumb_02_l', 'thumb_03_l',
            'index_01_l', 'index_02_l', 'index_03_l')
BASE_PERIOD = 42          # 元の歩きの1周期（30fpsで42フレーム。フレーム1と43が同じ姿勢）
BASE_LEFT_STRIKE = 13     # 元の歩きで左かかとが接地するフレーム（新しい歩きの u=0 に合わせる）
FLAT_REF = {'l': 19, 'r': 39}   # 元の歩きで各足が足裏全体で接地しているフレーム（足の基準姿勢）
FPS = 60
UP = Vector((0, 0, 1))

P = dict(
    frames=26,            # 1周期 = 26/60秒 = 0.433秒。1歩 = 500 × 0.433 / 2 = 1.08m（約4.6歩/秒）
    speed=500.0,          # cm/s（MaxWalkSpeed）
    duty=0.53,
    height=67.0,          # 骨盤の高さ（元の歩きは平均約74cm）
    bob=1.8,              # 骨盤の上下（立脚の中ほどで高く、両足接地で低い）
    sway=1.6,             # 骨盤の左右（立脚側へ寄る）
    pelvis_yaw=9.0,       # 骨盤のひねり（前へ出る脚の側の腰が前）
    shoulder_yaw=6.0,     # 肩のひねり（骨盤と逆）
    chest_turn=0.3,       # 元の歩きの胸の半身のひねりをどれだけ残すか（0=正面、1=元のまま）。正面寄りにして左肩を体の横へ戻す
    lean=7.0,             # 前傾（度）。首で一部を戻して視線を保つ
    arm_swing=14.0,       # 右腕の振り（上腕を肩まわりに前後へ）。左腕は走りの腕振りを使う
    left_arm_swing=0.55,  # 左腕の振りの大きさ（走りの腕振りに対する倍率。1周期の平均の向きを中心に縮める）
    left_arm_out_max=45.0,  # 左腕を肩から外へ開く角度の上限（度）。角度はフレームごとに、前腕・手が胴にめり込まない最小値を探す
    arm_clear=0.3,        # 前腕・手が胴（腰・ズボンを含む凸包）の内側へ入ってよい深さ（cm）
    left_arm_lean=0.5,    # 左腕（走りの向き）を前傾にどれだけ合わせるか
    net_arm_swing=6.0,    # Net版の右腕（網を持つ腕）の振り
    heel_strike=16.0,     # かかと接地時のつま先の上がり（度）
    toe_off=38.0,         # 蹴り出し時のかかとの上がり（度）
    flat_from=0.12, heel_off=0.50,   # 立脚内の区間：かかと支点 → 足裏全体 → つま先支点
    lift=9.0,             # 遊脚の足首の持ち上げ（cm）
    clearance=1.5,        # 遊脚の足裏が地面から離れている最小距離（cm）
    turnout=8.0,          # つま先の外向き（度）
    narrow=2.0,           # 早歩きで左右の足の間隔を狭める量（cm、片足あたり）
    sole_lift=0.6,        # 基準姿勢の靴底が地面へ0.6cm沈んでいる分を戻す
)


def smooth(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def rot_about(axis, deg):
    return Matrix.Rotation(math.radians(deg), 4, axis)


def about_point(p, R):
    return Matrix.Translation(p) @ R @ Matrix.Translation(-p)


class Builder:
    def __init__(self):
        reset()
        bpy.context.scene.render.fps = FPS
        self.rig, self.body, _ = load_rig()
        with bpy.data.libraries.load(SRC_BLEND) as (src, dst):
            dst.actions = list(BASE_ACTIONS.values())
        self.base = {n: bpy.data.actions[a] for n, a in BASE_ACTIONS.items()}
        self.run = {n: load_action(RUN_FBX % r, r) for n, r in RUN_ACTIONS.items()}
        self.run_mean = {}
        for a in self.base.values():
            a.use_fake_user = True
        self.pb = self.rig.pose.bones
        self.scn = bpy.context.scene
        self.len = {n: self.rig.data.bones[n].length for n in ('thigh_l', 'calf_l', 'thigh_r', 'calf_r')}
        self.foot_verts = self._foot_vertices()
        self.arm_verts, self.torso_verts = self._arm_torso_vertices()
        self.refs = self._foot_refs()

    # ---------- 準備 ----------
    def upd(self):
        bpy.context.view_layer.update()

    def sample_base(self, act, base_frame):
        """元のアクションを小数フレームで評価し、全ボーンのローカル変換を返す。"""
        assign_action(self.rig, act)
        f = int(math.floor(base_frame))
        self.scn.frame_set(f, subframe=base_frame - f)
        return {p.name: p.matrix_basis.copy() for p in self.pb}

    def apply_basis(self, basis):
        for p in self.pb:
            p.matrix_basis = basis[p.name]
        self.upd()

    def _foot_vertices(self):
        vg = {g.index: g.name for g in self.body.vertex_groups}
        out = {'l': [], 'r': []}
        for v in self.body.data.vertices:
            if v.groups:
                g = max(v.groups, key=lambda g: g.weight)
                n = vg.get(g.group, '')
                if n in ('foot_l', 'ball_l'):
                    out['l'].append(v.index)
                elif n in ('foot_r', 'ball_r'):
                    out['r'].append(v.index)
        return out

    def _arm_torso_vertices(self):
        """左の前腕・手・指の頂点と、胴（骨盤・背骨に一番強く付いた頂点＝シャツ・ズボンの上部）の頂点。"""
        vg = {g.index: g.name for g in self.body.vertex_groups}
        arm, torso = [], []
        for v in self.body.data.vertices:
            if not v.groups:
                continue
            n = vg.get(max(v.groups, key=lambda g: g.weight).group, '')
            if n.endswith('_l') and any(k in n for k in ('lowerarm', 'hand', 'thumb', 'index', 'middle', 'ring', 'pinky')):
                arm.append(v.index)
            elif n in ('pelvis', 'spine_01', 'spine_02', 'spine_03'):
                torso.append(v.index)
        return arm, torso

    def arm_depth(self):
        """左の前腕・手が胴の凸包の内側へ入っている最大の深さ（cm）。元の歩きでは約0.8cm。"""
        dg = bpy.context.evaluated_depsgraph_get()
        ev = self.body.evaluated_get(dg)
        me = ev.to_mesh()
        W2A = self.rig.matrix_world.inverted() @ ev.matrix_world
        bm = bmesh.new()
        for i in self.torso_verts:
            bm.verts.new(W2A @ me.vertices[i].co)
        bmesh.ops.convex_hull(bm, input=bm.verts)
        bm.normal_update()
        c = sum((v.co for v in bm.verts), Vector()) / len(bm.verts)
        planes = []
        for fc in bm.faces:
            n = fc.normal.copy()
            p0 = fc.verts[0].co.copy()
            planes.append((p0, n if (p0 - c).dot(n) >= 0 else -n))
        bm.free()
        worst = 0.0
        for i in self.arm_verts:
            p = W2A @ me.vertices[i].co
            worst = max(worst, min(-(p - p0).dot(n) for p0, n in planes))
        ev.to_mesh_clear()
        return worst

    def _foot_refs(self):
        """足裏全体で接地している姿勢を基準にする。つま先の外向きをそろえ、かかと・母指球の支点を求める。"""
        refs = {}
        act = self.base['A_Player_BriskWalk']
        for side, frame in FLAT_REF.items():
            self.apply_basis(self.sample_base(act, frame))
            self.rig.animation_data.action = None
            foot = self.pb['foot_' + side].matrix.copy()
            ball = self.pb['ball_' + side].matrix.copy()
            ankle = foot.translation.copy()
            bh = ball.translation.copy()
            # つま先の向きを決める（左は+X、右は-Xへ外向き）
            cur = Vector((bh.x - ankle.x, bh.y - ankle.y, 0)).normalized()
            sgn = 1 if side == 'l' else -1
            want = Vector((sgn * math.sin(math.radians(P['turnout'])), -math.cos(math.radians(P['turnout'])), 0))
            ang = math.atan2(cur.cross(want).z, cur.dot(want))
            R = about_point(ankle, Matrix.Rotation(ang, 4, 'Z'))
            foot, ball = R @ foot, R @ ball
            ankle, bh = foot.translation.copy(), ball.translation.copy()
            d = Vector((bh.x - ankle.x, bh.y - ankle.y, 0)).normalized()
            # 足裏の点（メッシュ実測：かかとは足首の14cm後ろ、つま先は母指球の13cm前、どちらも足裏の高さ）
            sole_z = bh.z
            refs[side] = dict(foot=foot, ball=ball, dir=d, axis=d.cross(UP).normalized(),
                              heel=Vector((ankle.x, ankle.y, sole_z)) - d * 14.0, toe=Vector((bh.x, bh.y, sole_z)) + d * 13.0)
        return refs

    # ---------- 足の目標 ----------
    def foot_pose(self, side, p, y0):
        """位相p（0=この足のかかと接地）での足・つま先のアーマチュア空間行列と、立脚かどうか。"""
        r = self.refs[side]
        T = P['frames'] / FPS
        duty = P['duty']
        D = P['speed'] * T * duty
        inward = -P['narrow'] if side == 'l' else P['narrow']

        def placed(yh, phi, pivot, toe_bend):
            off = Vector((inward, yh - r['heel'].y, P['sole_lift']))
            k = r['axis']
            Rf = rot_about(k, phi)
            piv = {'heel': r['heel'], 'ball': r['ball'].translation}[pivot] + off
            Mf = about_point(piv, Rf) @ Matrix.Translation(off) @ r['foot']
            ball_head = about_point(piv, Rf) @ (r['ball'].translation + off)
            Rb = rot_about(k, phi + toe_bend)
            Mb = Matrix.Translation(ball_head) @ Rb @ r['ball'].to_3x3().to_4x4()
            return Mf, Mb

        if p < duty:
            s = p / duty
            yh = y0 + D * s
            if s < P['flat_from']:
                phi = P['heel_strike'] * (1 - smooth(s / P['flat_from']))
                return placed(yh, phi, 'heel', 0.0) + (True,)
            if s < P['heel_off']:
                return placed(yh, 0.0, 'heel', 0.0) + (True,)
            q = (s - P['heel_off']) / (1 - P['heel_off'])
            phi = -P['toe_off'] * (q ** 1.6)
            return placed(yh, phi, 'ball', -phi) + (True,)
        # 遊脚：蹴り出しの姿勢から次のかかと接地の姿勢へ
        q = (p - duty) / (1 - duty)
        A0, B0 = placed(y0 + D, -P['toe_off'], 'ball', P['toe_off'])
        A1, B1 = placed(y0, P['heel_strike'], 'heel', 0.0)
        e = smooth(q)
        # 前半は足首を引き上げ、つま先を前へ回しながら後半で接地の向きへ
        pos = A0.translation.lerp(A1.translation, e) + Vector((0, 0, P['lift'] * math.sin(math.pi * q) ** 0.9))
        q0, q1 = A0.to_quaternion(), A1.to_quaternion()
        rq = q0.slerp(q1, smooth(min(1.0, q * 1.25)))
        Mf = Matrix.Translation(pos) @ rq.to_matrix().to_4x4()
        bend = P['toe_off'] * (1 - smooth(min(1.0, q * 2.0)))
        k = r['axis']
        ball_local = r['foot'].inverted() @ r['ball'].translation
        ball_head = Mf @ ball_local
        # つま先：足に対して曲がっていた分を遊脚の前半で戻す
        rel = (r['foot'].to_3x3().inverted() @ r['ball'].to_3x3())
        Mb = Matrix.Translation(ball_head) @ (rot_about(k, bend).to_3x3() @ rq.to_matrix() @ rel).to_4x4()
        return Mf, Mb, False

    # ---------- 2ボーンIK ----------
    def align(self, name, head, target):
        p = self.pb[name]
        M = p.matrix.copy()
        cur = (M.to_3x3() @ Vector((0, 1, 0))).normalized()
        want = (target - head).normalized()
        Rd = cur.rotation_difference(want).to_matrix()
        p.matrix = Matrix.Translation(head) @ (Rd @ M.to_3x3()).to_4x4()
        self.upd()

    def leg_ik(self, side, Mf, Mb):
        hip = self.pb['thigh_' + side].head.copy()
        A = Mf.translation
        l1, l2 = self.len['thigh_' + side], self.len['calf_' + side]
        v = A - hip
        d = v.length
        ext = d / (l1 + l2)
        dd = min(d, (l1 + l2) * 0.9995)
        dirv = v.normalized()
        sgn = 1 if side == 'l' else -1
        pole = Vector((sgn * 0.12, -1.0, 0.05))
        perp = (pole - dirv * pole.dot(dirv)).normalized()
        a = (l1 * l1 - l2 * l2 + dd * dd) / (2 * dd)
        h = math.sqrt(max(0.0, l1 * l1 - a * a))
        knee = hip + dirv * a + perp * h
        self.align('thigh_' + side, hip, knee)
        self.align('calf_' + side, self.pb['calf_' + side].head.copy(), hip + dirv * dd)
        reached = self.pb['calf_' + side].tail.copy()
        self.pb['foot_' + side].matrix = Matrix.Translation(reached) @ Mf.to_3x3().to_4x4()
        self.upd()
        self.pb['ball_' + side].matrix = Matrix.Translation(self.pb['ball_' + side].head.copy()) @ Mb.to_3x3().to_4x4()
        self.upd()
        if 'ik_foot_' + side in self.pb:
            self.pb['ik_foot_' + side].matrix = self.pb['foot_' + side].matrix.copy()
            self.upd()
        return ext

    # ---------- 上半身 ----------
    def run_arm_mean(self, name):
        """走りの左腕の各ボーンについて、1周期の平均の向き（体の空間）を求める。振りはこの向きを中心に縮める。"""
        if name not in self.run_mean:
            acc = {n: None for n in LEFT_ARM}
            for i in range(RUN_PERIOD):
                self.sample_base(self.run[name], 1 + i)
                for n in LEFT_ARM:
                    q = self.pb[n].matrix.to_quaternion()
                    if acc[n] is None:
                        acc[n] = Vector((q.w, q.x, q.y, q.z))
                    else:
                        if Vector((q.w, q.x, q.y, q.z)).dot(acc[n]) < 0:
                            q.negate()
                        acc[n] += Vector((q.w, q.x, q.y, q.z))
            # 4次元のVector.normalized()は先頭3成分しか正規化しないので、長さで割る
            self.run_mean[name] = {n: Quaternion(tuple(v / v.length)) for n, v in acc.items()}
        return self.run_mean[name]

    def body_pose(self, name, u, arm_out=0.0):
        """元の歩きの同位相の姿勢に、骨盤の高さ・ひねり・前傾、背骨の逆ひねり、腕振りを加える。"""
        mean = self.run_arm_mean(name)   # 先に求める（中で走りを評価し直すため）
        rf = 1 + ((RUN_LEFT_STRIKE - 1) / RUN_PERIOD + u) % 1.0 * RUN_PERIOD
        self.sample_base(self.run[name], rf)
        run_arm = {}
        for n in LEFT_ARM:
            q = self.pb[n].matrix.to_quaternion()
            if q.dot(mean[n]) < 0:
                q.negate()
            # 骨の行列には拡大率が入っている（FBX読み込み由来）ので、向きだけを縮めて拡大率は戻す
            run_arm[n] = mean[n].slerp(q, P['left_arm_swing']).to_matrix() @ Matrix.Diagonal(self.pb[n].matrix.to_scale())
        bf = 1 + ((BASE_LEFT_STRIKE - 1) / BASE_PERIOD + u) % 1.0 * BASE_PERIOD
        basis = self.sample_base(self.base[name], bf)
        self.apply_basis(basis)
        self.rig.animation_data.action = None
        self.apply_basis({p.name: p.matrix_basis.copy() for p in self.pb})
        c = math.cos(2 * math.pi * u)
        pel = self.pb['pelvis']
        # 元の歩きは左腰が前に出た半身の構え（腰が約30度ひねれている）で、そのままでは右脚が前へ届かない。
        # 腰の向きを正面へ戻し、その角度の一部（chest_turn）だけを背骨で戻す。胸はほぼ正面を向く。
        hl, hr = self.pb['thigh_l'].head, self.pb['thigh_r'].head
        base_yaw = math.atan2(hl.y - hr.y, hl.x - hr.x)
        pel.matrix = about_point(pel.head.copy(), Matrix.Rotation(-base_yaw, 4, 'Z')) @ pel.matrix
        self.upd()
        sp = self.pb['spine_01']
        sp.matrix = about_point(sp.head.copy(), Matrix.Rotation(base_yaw * P['chest_turn'], 4, 'Z')) @ sp.matrix
        self.upd()
        M = pel.matrix.copy()
        z = P['height'] - P['bob'] * math.cos(4 * math.pi * (u - 0.02))
        x = M.translation.x + P['sway'] * math.sin(2 * math.pi * u)
        R = Matrix.Rotation(math.radians(-P['pelvis_yaw'] * c), 4, 'Z') @ Matrix.Rotation(math.radians(P['lean']), 4, 'X')
        pel.matrix = Matrix.Translation(Vector((x, M.translation.y, z))) @ R @ M.to_3x3().to_4x4()
        self.upd()
        # 背骨で骨盤のひねりを打ち消し、肩を逆へひねる。首で前傾とひねりを戻して前を向く
        tw = (P['pelvis_yaw'] + P['shoulder_yaw']) * c
        for n, share in (('spine_01', 0.35), ('spine_02', 0.35), ('spine_03', 0.30)):
            b = self.pb[n]
            b.matrix = about_point(b.head.copy(), Matrix.Rotation(math.radians(tw * share), 4, 'Z')) @ b.matrix
            self.upd()
        nk = self.pb['neck_01']
        nk.matrix = about_point(nk.head.copy(), Matrix.Rotation(math.radians(-P['shoulder_yaw'] * c), 4, 'Z') @
                                Matrix.Rotation(math.radians(-P['lean'] * 0.6), 4, 'X')) @ nk.matrix
        self.upd()
        # 左腕：走りの腕の向きを体の空間でそのまま使い、肩の位置だけこちらに合わせる。
        # 胸は元の歩きの半身の向き（約30度ひねれている）なので、胸に対する相対で写すと腕が胸の前を横切ってしまう
        lean = Matrix.Rotation(math.radians(P['lean'] * P['left_arm_lean']), 3, 'X')
        # 肩から腕全体を外へ開く（このキャラは胴とズボンが太く、走りの腕の向きのままだと後ろへ振ったときに前腕・手が腰へめり込むため）
        out = Matrix.Rotation(math.radians(-arm_out), 3, 'Y')
        for n in LEFT_ARM:
            b = self.pb[n]
            R = lean @ run_arm[n] if n == 'clavicle_l' else out @ lean @ run_arm[n]
            b.matrix = Matrix.Translation(b.head.copy()) @ R.to_4x4()
            self.upd()
        # 右腕の振り：左かかと接地（u=0）で右腕が前
        for side, sgn in (('r', -1),):
            amp = P['net_arm_swing'] if (side == 'r' and name.endswith('_Net')) else P['arm_swing']
            ua = self.pb['upperarm_' + side]
            ua.matrix = about_point(ua.head.copy(), Matrix.Rotation(math.radians(sgn * amp * c), 4, 'X')) @ ua.matrix
            self.upd()

    # ---------- 地面との接触（メッシュ実測） ----------
    def sole_heights(self):
        dg = bpy.context.evaluated_depsgraph_get()
        ev = self.body.evaluated_get(dg)
        me = ev.to_mesh()
        W2A = self.rig.matrix_world.inverted() @ ev.matrix_world
        out = {}
        for side, idx in self.foot_verts.items():
            out[side] = min((W2A @ me.vertices[i].co).z for i in idx)
        ev.to_mesh_clear()
        return out

    def key(self, f):
        for p in self.pb:
            p.keyframe_insert('location', frame=f)
            p.keyframe_insert('rotation_quaternion' if p.rotation_mode == 'QUATERNION' else 'rotation_euler', frame=f)
            p.keyframe_insert('scale', frame=f)


def choose_y0(B, hips):
    """左右・全フレームで脚の伸び（股関節〜足首 / 脚の長さ）の最大が最小になる接地位置を探す。"""
    N = P['frames']
    best = None
    for y0 in np.arange(-70.0, -20.0, 0.5):
        worst = 0.0
        for f in range(N):
            u = f / N
            for side, ph in (('l', 0.0), ('r', 0.5)):
                Mf, _, _ = B.foot_pose(side, (u - ph) % 1.0, y0)
                l = B.len['thigh_' + side] + B.len['calf_' + side]
                worst = max(worst, (Mf.translation - hips[f][side]).length / l)
        if best is None or worst < best[1]:
            best = (float(y0), worst)
    return best


def arm_out_angles(B, name):
    """フレームごとに、左の前腕・手が胴にめり込まない最小の開き角を探し、前後のフレームへなめらかにつなぐ。"""
    N = P['frames']
    need = []
    for f in range(N):
        a = 0.0
        while True:
            B.body_pose(name, f / N, a)
            if B.arm_depth() <= P['arm_clear'] or a >= P['left_arm_out_max']:
                break
            a += 2.5
        need.append(a)
    # 必要な角度を前後2フレームへ広げてから平均し、開き始め・戻りを急にしない（ループなので端はつなぐ）
    wide = [max(need[(f + k) % N] for k in range(-2, 3)) for f in range(N)]
    smooth_ = [sum(wide[(f + k) % N] for k in range(-2, 3)) / 5 for f in range(N)]
    return [max(a, b) for a, b in zip(smooth_, need)]


def build(B, name, y0=None):
    N = P['frames']
    # 1回目：上半身だけを作り、各フレームの股関節の位置を記録して接地位置を決める
    hips = []
    for f in range(N):
        B.body_pose(name, f / N)
        hips.append({s: B.pb['thigh_' + s].head.copy() for s in 'lr'})
    if y0 is None:
        y0, worst = choose_y0(B, hips)
        print('Y0', y0, 'worst extension', round(worst, 4))
    outs = arm_out_angles(B, name)
    print('ARM_OUT', name, [round(a, 1) for a in outs])
    rows, poses = [], []
    for f in range(N + 1):
        u = (f % N) / N
        B.body_pose(name, u, outs[f % N])
        ext, stance, heel_y = {}, {}, {}
        for side, ph in (('l', 0.0), ('r', 0.5)):
            Mf, Mb, st = B.foot_pose(side, (u - ph) % 1.0, y0)
            ext[side] = B.leg_ik(side, Mf, Mb)
            stance[side] = st
        sole = B.sole_heights()
        arm = B.arm_depth()
        poses.append({p.name: p.matrix_basis.copy() for p in B.pb})
        rows.append({'f': f, 'ext': {k: round(v, 4) for k, v in ext.items()}, 'stance': stance,
                     'sole_cm': {k: round(v, 2) for k, v in sole.items()},
                     'left_arm_out_deg': round(outs[f % N], 1), 'left_arm_depth_cm': round(arm, 2),
                     'ball_y': {s: round(B.pb['ball_' + s].head.y, 3) for s in 'lr'}})
    # 作った姿勢をまとめてキーにする（作成中にアクションを割り当てると評価で姿勢が上書きされるため最後に行う）
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    assign_action(B.rig, act)
    for f, pose in enumerate(poses):
        for p in B.pb:
            p.matrix_basis = pose[p.name]
        B.key(f)
    B.rig.animation_data.action = None
    return act, y0, rows


def summarize(name, y0, rows):
    N = P['frames']
    T = N / FPS
    # 立脚中、地面に固定された支点（かかと→母指球）が体に対して後ろへ動く速さ（= 足滑り0となる移動速度）
    D = P['speed'] * T * P['duty']
    st_sole = [r['sole_cm'][s] for r in rows for s in 'lr' if r['stance'][s]]
    sw_sole = [r['sole_cm'][s] for r in rows for s in 'lr' if not r['stance'][s]]
    out = {'anim': name, 'frames': N, 'fps': FPS, 'length_s': round(T, 4), 'step_cm': round(P['speed'] * T / 2, 1),
           'steps_per_s': round(2 / T, 2), 'stance_travel_cm': round(D, 1), 'y0': y0,
           'max_leg_extension': max(max(r['ext'].values()) for r in rows),
           'stance_sole_cm_min_max': [min(st_sole), max(st_sole)], 'swing_sole_min_cm': min(sw_sole),
           'left_arm_depth_max_cm': max(r['left_arm_depth_cm'] for r in rows), 'left_arm_out_max_deg': max(r['left_arm_out_deg'] for r in rows),
           'footstep_times_s': {'foot_l': round(1 / FPS, 4), 'foot_r': round(T / 2 + 1 / FPS, 4)}}
    json.dump({'summary': out, 'params': {k: v for k, v in P.items()}, 'frames': rows},
              open(ROOT + 'Animation/Review/%s_report.json' % name, 'w'), indent=1)
    print('REPORT', json.dumps(out))
    return out


def export(B, act, name):
    B.rig.animation_data.action = None
    assign_action(B.rig, act)
    # FBXの読み込み（load_rig）でシーンのfpsが書き換わるので、書き出しの直前に60fpsへ戻す
    B.scn.render.fps, B.scn.render.fps_base = FPS, 1.0
    B.scn.frame_start, B.scn.frame_end = 0, P['frames']
    bpy.ops.object.select_all(action='DESELECT')
    B.rig.select_set(True)
    bpy.context.view_layer.objects.active = B.rig
    bpy.ops.export_scene.fbx(filepath=ROOT + 'Animation/%s.fbx' % name, use_selection=True, object_types={'ARMATURE'},
                             add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0, use_armature_deform_only=False)
    print('EXPORTED', name)


def sheet(B, name, frames, net=None):
    if net is not None:
        net.hide_render = not name.endswith('_Net')
    scn = B.scn
    if scn.camera is None:
        setup_preview(B.rig.matrix_world.translation.z, res=(320, 400))
    cam = scn.camera
    scn.render.resolution_x, scn.render.resolution_y = 320, 400
    tiles = []
    for vn, loc in (('side', (3.2, -0.25, 0.85)), ('front', (0.9, -3.0, 1.0))):
        for f in frames:
            scn.frame_set(f)
            aim_camera(cam, loc, (0, -0.25, 0.7))
            p = ROOT + 'Animation/Review/_tile.png'
            render(p)
            img = bpy.data.images.load(p, check_existing=False)
            tiles.append(np.array(img.pixels[:]).reshape(400, 320, 4))
            bpy.data.images.remove(img)
    cols = len(frames)
    rows = len(tiles) // cols
    out = np.ones((rows * 400, cols * 320, 4))
    for i, t in enumerate(tiles):
        r, c = divmod(i, cols)
        out[(rows - 1 - r) * 400:(rows - r) * 400, c * 320:(c + 1) * 320] = t
    img = bpy.data.images.new('sheet', cols * 320, rows * 400, alpha=True)
    img.pixels = out.flatten().tolist()
    img.filepath_raw = ROOT + 'Animation/Review/%s_sheet.png' % name
    img.file_format = 'PNG'
    img.save()


# 調整用：-- --set name=value でPの値を上書きできる
for a in sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []:
    if a.startswith('--set='):
        k, v = a[6:].split('=')
        P[k] = float(v)
B = Builder()
results = {}
y0 = None
for name in BASE_ACTIONS:
    # Net版は脚を同じにするため、通常版で決めた接地位置を使う
    act, y0, rows = build(B, name, y0)
    results[name] = (act, summarize(name, y0, rows))
    export(B, act, name)
if '--sheet' in sys.argv:
    # attach_netは基準姿勢で網をソケットへ合わせるので、姿勢を戻してから付ける
    B.rig.animation_data.action = None
    for p in B.pb:
        p.matrix_basis.identity()
    B.upd()
    net = attach_net(B.rig)
    for name, (act, _) in results.items():
        assign_action(B.rig, act)
        sheet(B, name, list(range(0, P['frames'], 3)), net)
assign_action(B.rig, results['A_Player_BriskWalk'][0])
bpy.ops.wm.save_as_mainfile(filepath=ROOT + 'Animation/A_Player_BriskWalk.blend')
