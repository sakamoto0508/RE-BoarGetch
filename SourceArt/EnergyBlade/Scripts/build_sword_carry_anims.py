"""剣を装備している間の、立ち・歩き・走り・空中の右腕を作る（Blender 5.x）。攻撃と構えは build_sword_anims.py。

実行（リポジトリのルート）：
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python SourceArt/EnergyBlade/Scripts/build_sword_carry_anims.py -- [--only=Run,Air] [--export] [--video]

UE で使うのは右腕（clavicle_r 以下）だけ。レーダー装備中の右腕と同じく、移動アニメーションの上へ Layered Blend per Bone で重ねる前提。
足・胴・左腕は元の移動アニメーションの姿勢をそのまま入れてあり、プレビュー用。Root は動かさない。
  - A_Player_Sword_Carry_Idle / _Walk / _BriskWalk / _Run：元と同じ長さ・同じ周期のループ。BS_Player_Locomotion のサンプルと差し替えて使う
  - A_Player_Sword_Carry_Air：ジャンプ・落下・2段ジャンプ・着地で共通の静止姿勢（0.2秒）
出力（50fps）：Animation/<名前>.fbx（--export）、Logs/build_sword_carry_anims.json（貫通・体とのすき間・手首・伸び）、
  Screenshots/anim/<名前>.png（コマ一覧）、<名前>_*.mp4（--video）

角度は度、0 = 正面、+ = プレイヤーの左。長さは m。
"""
import json, math, os, sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
import build_sword_anims as B  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402

FWD, RIGHT, UP = Vector((0, -1, 0)), Vector((-1, 0, 0)), Vector((0, 0, 1))
ARM = ('clavicle_r', 'upperarm_r', 'lowerarm_r', 'hand_r')
SOURCE_FPS = {'A_Player_BriskWalk': 60.0}      # 元のキーの間隔。ほかは 30fps

# 右肩から見た握りの位置（右・前・下）、剣の方位・仰角、肘の高さ（0 = 下げる、1 = 張る）、
# 元の手首の前後・上下の動きを残す割合、手が 1m 前へ動くごとに剣先を下げる角度
CARRY = {
    'Idle': dict(src='A_Player_Idle', out=0.22, fwd=0, drop=0.25, az=-66, el=22, elbow=0.0, swing=0.0, lift=0.0, rock=0),
    'Walk': dict(src='A_Player_Walk', out=0.22, fwd=0, drop=0.25, az=-70, el=-22, elbow=0.3, swing=0.5, lift=0.5, rock=40),
    'BriskWalk': dict(src='A_Player_BriskWalk', out=0.22, fwd=-0.06, drop=0.24, az=-125, el=-18, elbow=0.5, swing=0.4, lift=0.4, rock=40),
    'Run': dict(src='A_Player_Run', out=0.22, fwd=-0.1, drop=0.25, az=-145, el=-20, elbow=0.5, swing=0.35, lift=0.35, rock=40),
    'Air': dict(src='A_Player_FallLoop', out=0.27, fwd=-0.06, drop=0.22, az=-125, el=-15, elbow=0.6, swing=0.0, lift=0.0, rock=0),
}
AIR_CHECK = ('A_Player_JumpStart', 'A_Player_FallLoop', 'A_Player_DoubleJump', 'A_Player_Land')


class Carry(B.Player):
    def __init__(self):
        super().__init__()
        want = sorted({c['src'] for c in CARRY.values()} | set(AIR_CHECK))
        with bpy.data.libraries.load(os.path.join(B.ART, 'Radar', 'Animation', 'BoarRadarAnims.blend')) as (src, dst):
            dst.actions = list(want)
        self.acts = dict(zip(want, dst.actions))
        # 右腕全体を除いた体。右腕を動かしても形が変わらないので、コマごとに1回だけ作ればよい
        self.trunk = [p for p in self.polys if not any(self.dom[i] in ARM for i in p)]

    def source(self, name, n=None):
        """元のアニメーションの1周期を n 等分した姿勢。末尾の余分な1コマは除く。長さ（秒）も返す。"""
        act = self.acts[name]
        a, b = act.frame_range
        b -= 1
        sec = (b - a) / SOURCE_FPS.get(name, 30.0)
        n = n or max(2, round(sec * B.FPS))
        ad = self.rig.animation_data or self.rig.animation_data_create()
        ad.action = act
        ad.action_slot = act.slots[0]
        out = []
        for i in range(n):
            f = a + (b - a) * i / n
            self.scn.frame_set(int(f), subframe=f - int(f))
            # Root の動き（2段ジャンプの前方1回転など）は Rig の側に入っている。親のない骨へ移して、体ごと動かす
            move = self.W.inverted() @ self.rig.matrix_world
            pose = {p.name: p.matrix_basis.copy() for p in self.pb}
            pose.update({p.name: p.bone.convert_local_to_pose(move @ p.matrix, p.bone.matrix_local, invert=True) for p in self.pb if not p.parent})
            out.append(pose)
        ad.action = None
        self.rig.matrix_world = self.W
        rel = []
        for pose in out:
            self.set(pose)
            d = self.world('hand_r').translation - self.world('upperarm_r').translation
            rel.append((d.dot(FWD), d.dot(UP)))
        mf, mu = (sum(r[i] for r in rel) / n for i in (0, 1))
        return out, [(f - mf, u - mu) for f, u in rel], sec

    def tree(self):
        ev = self.body.evaluated_get(bpy.context.evaluated_depsgraph_get())
        me = ev.to_mesh()
        t = BVHTree.FromPolygons([ev.matrix_world @ v.co for v in me.vertices], self.trunk)
        ev.to_mesh_clear()
        return t

    def carry(self, pose, c, off):
        """元の姿勢 pose の右腕だけを、剣の位置と向きから IK で解き直す。"""
        self.set(pose)
        for n, m in self.fingers.items():
            self.pb[n].matrix_basis = m
        dfwd, dup = off
        sh = self.world('upperarm_r').translation
        grip = sh + RIGHT * c['out'] + FWD * (c['fwd'] + c['swing'] * dfwd) - UP * (c['drop'] - c['lift'] * dup)
        el = c['el'] - c['rock'] * dfwd * c['swing']
        d = B.heading(c['az'], el)
        e = B.heading(c['az']) * 0.4 - UP
        x = (e - d * e.dot(d)).normalized()
        H = B.mat(Matrix((x, d.cross(x), d)).transposed(), grip) @ self.G.inverted()
        pole = Vector((-0.5, 0.35, -0.6)).lerp(Vector((-0.5, 0.2, 0.4)), c['elbow'])
        reach = self.limb('upperarm_r', 'lowerarm_r', 'hand_r', H.translation, pole)
        H = B.mat(H.to_3x3(), self.world('hand_r').translation)
        self.put('hand_r', H)
        q = self.pb['hand_r'].matrix_basis.to_quaternion()
        tw = (math.degrees(2 * math.atan2(q.y, q.w)) + 60) % 360 - 60
        self.pb['lowerarm_r'].matrix_basis = self.pb['lowerarm_r'].matrix_basis @ Matrix.Rotation(math.radians(tw * B.FOREARM_TWIST), 4, 'Y')
        bpy.context.view_layer.update()
        self.put('hand_r', H)
        return dict(reach=round(reach, 3), twist=round(tw))

    def measure(self, tree):
        """剣の中心線と体（右腕を除く）のすき間の最小（cm、体の中なら負）、体の中の長さ、手首の曲がり、剣先の高さ。"""
        S, ray = self.world('hand_r') @ self.G, Vector((.123, .456, .881)).normalized()
        gap, inside = 9.0, 0
        for i in range(56):
            p = S @ Vector((0, 0, -.18 + i * .02))
            near, q, hits = tree.find_nearest(p)[3], p.copy(), 0
            while hits < 40:
                h = tree.ray_cast(q, ray)
                if h[0] is None:
                    break
                hits, q = hits + 1, h[0] + ray * 1e-4
            if hits % 2:
                near, inside = -near, inside + 2
            gap = min(gap, near)
        bend = math.degrees(self.world('lowerarm_r').to_3x3().col[1].angle(self.world('hand_r').to_3x3().col[1]))
        return dict(gap=round(gap * 100, 1), inside=inside, bend=round(bend), tip=round((S @ Vector((0, 0, .925))).z, 2))

    def arm(self):
        return {n: self.pb[n].matrix_basis.copy() for n in (*ARM, *self.fingers)}


def build(P, key, c):
    """右腕を重ねた全身の姿勢（コマごと）と計測。ループは最後に先頭のコマを足す。"""
    poses, rows = [], []
    if key == 'Air':
        src, off, _ = P.source(c['src'], 8)
        info = P.carry(src[0], c, (0, 0))
        arm = P.arm()
        for name in AIR_CHECK:
            for i, pose in enumerate(P.source(name)[0]):
                P.set({**pose, **arm})
                rows.append(dict(info, f='%s %d' % (name[9:], i), **P.measure(P.tree())))
        return [{**src[0], **arm}] * 11, rows
    src, off, _ = P.source(c['src'])
    for i, pose in enumerate(src):
        info = P.carry(pose, c, off[i])
        poses.append({p.name: p.matrix_basis.copy() for p in P.pb})
        rows.append(dict(info, f=i, **P.measure(P.tree())))
    return poses + [poses[0]], rows


def bake(P, name, poses):
    act, prev = bpy.data.actions.new(name), {}
    ad = P.rig.animation_data or P.rig.animation_data_create()
    ad.action = act
    for f, pose in enumerate(poses):
        P.set(pose)
        for ik, real in (('ik_hand_gun', 'hand_r'), ('ik_hand_r', 'hand_r')):
            P.put(ik, P.world(real))
        for p in P.pb:
            if p.name in prev and prev[p.name].dot(p.rotation_quaternion) < 0:
                p.rotation_quaternion.negate()
            prev[p.name] = p.rotation_quaternion.copy()
            for ch in ('location', 'rotation_quaternion', 'scale'):
                p.keyframe_insert(ch, frame=f)
    ad.action = None
    return act


def main():
    only = [k for a in B.ARGS if a.startswith('--only=') for k in a[7:].split(',')]
    P, log, done = Carry(), {}, {}
    for key, c in CARRY.items():
        if only and key not in only:
            continue
        name = 'A_Player_Sword_Carry_' + key
        poses, rows = build(P, key, c)
        log[name], done[key] = rows, poses
        print('ROW', key, 'コマ', len(poses) - 1, 'すき間', min(r['gap'] for r in rows), '体の中', max(r['inside'] for r in rows), '手首', max(r['bend'] for r in rows),
              'ねじれ', min(r['twist'] for r in rows), max(r['twist'] for r in rows), '伸び', max(r['reach'] for r in rows), '剣先', min(r['tip'] for r in rows))
        if '--export' in B.ARGS:
            B.export(P, bake(P, name, poses), name, len(poses) - 1)
    if not only:
        with open(os.path.join(B.ROOT, 'Logs', 'build_sword_carry_anims.json'), 'w') as fp:
            json.dump(log, fp)
    cam = B.setup_render(P)
    floor = bpy.context.object
    for key, poses in done.items():
        name = 'A_Player_Sword_Carry_' + key
        floor.location.z = -0.9 if key == 'Air' else 0      # 2段ジャンプは体を丸めて骨盤が下がるので、床で隠れないようにする
        if key == 'Air':     # 空中は、実際に重なる動きをつなげて見せる
            arm = {n: poses[0][n] for n in (*ARM, *P.fingers)}
            poses = [{**p, **arm} for n in AIR_CHECK for p in P.source(n, 20 if n == 'A_Player_FallLoop' else None)[0]]
        B.sheet(P, cam, name, poses, [round(i * (len(poses) - 1) / 8) for i in range(9)])
        if '--video' in B.ARGS:
            B.video(P, cam, name, poses if key == 'Air' else poses[:-1] * max(1, round(140 / len(poses))), True)
    print('ROW COMPLETE')


if __name__ == '__main__':
    main()
