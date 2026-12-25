"""A_Player_Unarmed_Idle / _Walk / _BriskWalk：ガジェットを持っていないときの待機と歩き。待機は両腕を下ろし、歩きは両腕を自然に振る。

元の歩き（A_Player_Walk）と早歩き（A_Player_BriskWalk）は、右手が網を持つ構えのまま体の前で止まっている。
足・腰・胴・頭は元のまま、腕だけを差し替える。
- 早歩き：左腕 = 元の左腕の腕振り、右腕 = それを左右反転して半周期ずらしたもの。どちらも arm_delay だけ遅らせ、
  反対の足が接地するときに手が最も前に出るようにする。
- 歩き　：同じ腕振りを、左足の接地をそろえた位相で使い、振り幅を walk_amp 倍に縮める。
- 待機　：元の待機（A_Player_Idle）は両手を体の前で合わせている。両腕を体の横へ下ろし、呼吸に合わせてわずかに揺らす。
腕の向きは体の空間で写すので、胴がひねれていても手は前後へまっすぐ振れる。

先に SourceArt/Radar/Scripts/export_player_anims_for_radar.py（UE）で元の動きを Saved/RadarAnimExport/ へ書き出しておく。
出力：Animation/<名前>.fbx（長さ・fpsは元と同じ、最終フレーム = 先頭フレーム）、
      Animation/Review/<名前>_report.json（手の前後位置・めり込み）、--sheet=<フォルダ> で確認画像
Run: blender -b --factory-startup --python build_unarmed_walk.py -- [Idle|Walk|BriskWalk] [--sheet=<dir>]
"""
import json, math, os, sys
import bpy
from mathutils import Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.dirname(ROOT)
SRC = os.path.join(os.path.dirname(ART), 'Saved', 'RadarAnimExport')
sys.path.append(os.path.join(ART, 'StageClear', 'Scripts'))
import victory_common as V  # noqa: E402

P = dict(
    walk_amp=0.6,             # 歩きの振り幅（早歩きに対する割合）
    arm_delay=0.19,           # 腕振りを遅らせる量（周期の割合）。反対の足の接地で手が最も前に出るようにする
    open_l=0.0, open_r=0.0,   # 腕を肩から外へ開く角度（度）
    idle_upper_out=8.0, idle_upper_fwd=-4.0,    # 待機の上腕の向き：真下から外・前へ（度）
    idle_lower_out=4.0, idle_lower_fwd=14.0,    # 待機の前腕の向き（度）。上腕より前へ出し、肘を軽く曲げる
    idle_sway=1.0,            # 待機の腕の揺れ（度）
)
OPEN = {'Idle': dict(open_l=5.0, open_r=5.0),
        'Walk': dict(open_l=16.0, open_r=6.0),   # 歩きは胴が約30度ひねれていて左腕が腰に当たるので、左を大きく開く
        'BriskWalk': dict(open_l=3.0, open_r=3.0)}
BONES = ['clavicle', 'upperarm', 'lowerarm', 'hand', 'thumb_01', 'thumb_02', 'thumb_03', 'index_01', 'index_02', 'index_03']
MIRROR = Matrix.Diagonal((-1.0, 1.0, 1.0))   # 体の左右（Blender X）
ARGS = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
SETS = {k: float(v) for k, v in (a[6:].split('=') for a in ARGS if a.startswith('--set='))}   # --set=open_r=10 で試す
CHECK = '--check' in ARGS     # 数値だけ出し、ファイルは書かない


def upd():
    bpy.context.view_layer.update()


class Src:
    """UEから書き出した1周期の動き。末尾の1コマは余分なキーなので除く。"""
    def __init__(self, name):
        self.act = V.load_action(os.path.join(SRC, name + '.fbx'), name)
        self.fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
        a, b = self.act.frame_range
        self.a, self.n = a, int(round(b - 1 - a))


def apply(rig, src, u):
    V.assign_action(rig, src.act)
    f = src.a + src.n * (u % 1.0)
    bpy.context.scene.frame_set(int(f), subframe=f - int(f))
    upd()
    basis = {p.name: p.matrix_basis.copy() for p in rig.pose.bones}
    rig.animation_data.action = None
    for p in rig.pose.bones:
        p.matrix_basis = basis[p.name]
    upd()


def world(rig, bone):
    return rig.matrix_world @ rig.pose.bones[bone].matrix


def rot(rig, bone):
    return world(rig, bone).to_quaternion()


def set_rot(rig, bone, q):
    m = world(rig, bone)
    loc, _, sc = m.decompose()
    rig.pose.bones[bone].matrix = rig.matrix_world.inverted() @ Matrix.LocRotScale(loc, q, sc)
    upd()


def mirrored(q):
    return (MIRROR @ q.to_matrix() @ MIRROR).to_quaternion()


def mean(qs):
    acc = [0.0] * 4
    for q in qs:
        s = -1.0 if q.dot(qs[0]) < 0 else 1.0
        acc = [x + s * y for x, y in zip(acc, q)]
    n = math.sqrt(sum(x * x for x in acc))
    return Quaternion([x / n for x in acc])


def arm_tables(rig, brisk, steps):
    """早歩きの左腕の向き（体の空間）と、それを左右反転・半周期ずらした右腕の向き。"""
    for p in rig.pose.bones:
        p.matrix_basis = Matrix.Identity(4)
    upd()
    # 左右の骨のローカル軸の違いは基準姿勢で合わせる
    fix = {b: mirrored(rot(rig, b + '_l')).inverted() @ rot(rig, b + '_r') for b in BONES}
    left = []
    for k in range(steps):
        apply(rig, brisk, k / steps)
        left.append({b: rot(rig, b + '_l') for b in BONES})
    tab = {}
    for b in BONES:
        tab[b + '_l'] = [r[b] for r in left]
        tab[b + '_r'] = [mirrored(left[(k + steps // 2) % steps][b]) @ fix[b] for k in range(steps)]
    return tab


def sample(row, u, amp, centre):
    x = (u % 1.0) * len(row)
    i = int(x)
    q = row[i % len(row)].slerp(row[(i + 1) % len(row)], x - i)
    return centre.slerp(q, amp)


def hang_arm(rig, s, prm, u):
    """腕を体の横へ下ろす。骨を最小の回転で目標の向きへ向け、手と指は前腕と一緒に回す。"""
    side = 1.0 if s == 'l' else -1.0
    sway = prm['idle_sway'] * math.sin(2 * math.pi * u)
    chain = ['upperarm', 'lowerarm', 'hand']
    for i, part in enumerate(('upper', 'lower')):
        out = math.tan(math.radians(prm['idle_%s_out' % part] + prm['open_' + s] + 0.5 * sway))
        fwd = math.tan(math.radians(prm['idle_%s_fwd' % part] + sway))
        now = world(rig, '%s_%s' % (chain[i + 1], s)).translation - world(rig, '%s_%s' % (chain[i], s)).translation
        # 子の骨（前腕・手・指）は親と一緒に回る
        turn = now.rotation_difference(Vector((side * out, -fwd, -1.0)))
        set_rot(rig, '%s_%s' % (chain[i], s), turn @ rot(rig, '%s_%s' % (chain[i], s)))


def left_strike(rig, src):
    """左足が最も前に出る位相（かかと接地の目安）。Playerの正面は Blender -Y。"""
    best = []
    for k in range(48):
        apply(rig, src, k / 48)
        best.append((world(rig, 'foot_l').translation.y - world(rig, 'pelvis').translation.y, k / 48))
    return min(best)[1]


def arm_depth_cm(body, side):
    """前腕・手の頂点が胴・脚の内側へ入った深さの最大（cm）。前後左右の4方向すべてに胴の面があれば内側とみなす。"""
    ev = body.evaluated_get(bpy.context.evaluated_depsgraph_get())
    me = ev.to_mesh()
    groups = {g.index: g.name for g in body.vertex_groups}
    dom = [groups[max(v.groups, key=lambda g: g.weight).group] if v.groups else '' for v in me.vertices]
    co = [body.matrix_world @ v.co for v in me.vertices]
    torso = [tuple(p.vertices) for p in me.polygons
             if all(dom[i].startswith(('spine', 'pelvis', 'thigh')) for i in p.vertices)]
    tree = BVHTree.FromPolygons(co, torso)
    worst = 0.0
    for i, d in enumerate(dom):
        if d in ('lowerarm_' + side, 'hand_' + side, 'index_03_' + side, 'thumb_03_' + side):
            hits = [tree.ray_cast(co[i], Vector(r))[3] for r in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0))]
            if None not in hits:
                worst = max(worst, tree.find_nearest(co[i])[3])
    ev.to_mesh_clear()
    return round(worst * 100, 1)


def hand_fwd_cm(rig, s):
    return round(-(world(rig, 'hand_' + s).translation - world(rig, 'upperarm_' + s).translation).y * 100, 1)


def build(kind, rig, body, brisk):
    src = brisk if kind == 'BriskWalk' else Src('A_Player_' + kind)
    tab = arm_tables(rig, brisk, 52)
    prm = dict(P, **OPEN[kind])
    prm.update(SETS)
    amp = 1.0 if kind == 'BriskWalk' else (0.0 if kind == 'Idle' else prm['walk_amp'])
    phase = 0.0 if kind != 'Walk' else left_strike(rig, brisk) - left_strike(rig, src)
    phase -= prm['arm_delay']
    centre = {b: mean(row) for b, row in tab.items()}
    name = 'A_Player_Unarmed_' + kind
    frames, roots, rep = [], [], []
    for k in range(src.n):
        u = k / src.n
        apply(rig, src, u)
        old = {s: (hand_fwd_cm(rig, s), arm_depth_cm(body, s)) for s in 'lr'}
        for s in 'lr':
            sign = 1.0 if s == 'l' else -1.0     # 正面 -Y まわりで外へ開く向き
            opened = Quaternion(Vector((0, -1, 0)), math.radians(prm['open_' + s]) * sign)
            for b in BONES:
                bone = '%s_%s' % (b, s)
                q = sample(tab[bone], u + phase, amp, centre[bone])
                set_rot(rig, bone, q if b == 'clavicle' or kind == 'Idle' else opened @ q)
            if kind == 'Idle':
                hang_arm(rig, s, prm, u)
        rep.append({'frame': k, 'before_fwd_depth_cm': old, 'after_fwd_depth_cm': {s: (hand_fwd_cm(rig, s), arm_depth_cm(body, s)) for s in 'lr'}})
        frames.append({p.name: p.matrix_basis.copy() for p in rig.pose.bones})
        roots.append(rig.matrix_basis.copy())   # UEの root は Armature の Object 自体の動きになっている
    frames.append(frames[0])
    roots.append(roots[0])
    span = {t: {s: [min(r[t][s][0] for r in rep), max(r[t][s][0] for r in rep), max(r[t][s][1] for r in rep)] for s in 'lr'}
            for t in ('before_fwd_depth_cm', 'after_fwd_depth_cm')}
    out = {'length_s': src.n / src.fps, 'fps': src.fps, 'phase': round(phase, 3), 'params': prm, 'min_max_fwd_and_max_depth_cm': span, 'frames': rep}
    print('[Unarmed]', name, json.dumps({k: v for k, v in out.items() if k != 'frames'}))
    if CHECK:
        return name, 0
    act = bpy.data.actions.new(name)
    V.assign_action(rig, act)
    prev = {}
    rig.rotation_mode = 'QUATERNION'
    for f, pose in enumerate(frames):
        rig.matrix_basis = roots[f]
        for c in ('location', 'rotation_quaternion', 'scale'):
            rig.keyframe_insert(c, frame=f)
        for p in rig.pose.bones:
            p.rotation_mode = 'QUATERNION'
            p.matrix_basis = pose[p.name]
            if p.name in prev:
                p.rotation_quaternion.make_compatible(prev[p.name])
            prev[p.name] = p.rotation_quaternion.copy()
            for c in ('location', 'rotation_quaternion', 'scale'):
                p.keyframe_insert(c, frame=f)
    scn = bpy.context.scene
    scn.render.fps, scn.render.fps_base = int(round(src.fps)), 1.0
    scn.frame_start, scn.frame_end = 0, src.n
    V.assign_action(rig, act)
    bpy.ops.object.select_all(action='DESELECT')
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.fbx(filepath=os.path.join(ROOT, 'Animation', name + '.fbx'), use_selection=True, object_types={'ARMATURE'},
                             add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0, use_armature_deform_only=False)
    with open(os.path.join(ROOT, 'Animation', 'Review', name + '_report.json'), 'w', encoding='utf-8') as f:
        json.dump(out, f, indent=1)
    return name, src.n


def sheet(name, n, out):
    os.makedirs(out, exist_ok=True)
    cam = V.setup_preview(0.0, (300, 360))
    scn = bpy.context.scene
    scn.display.shading.color_type = 'OBJECT'
    for view, eye in (('front34', (-1.5, -2.6, 1.55)), ('side', (-3.2, -0.25, 1.2)), ('tps', (-0.45, 3.4, 1.75))):
        V.aim_camera(cam, eye, (0, -0.15, 1.0))
        cam.data.lens = 40
        for k in range(4):
            scn.frame_set(round(n * k / 4))
            V.render(os.path.join(out, '%s_%s_%d.png' % (name, view, k)))


kinds = [a for a in ARGS if not a.startswith('--')] or ['Idle', 'Walk', 'BriskWalk']
V.reset()
rig, body, _ = V.load_rig()
brisk = Src('A_Player_BriskWalk')
for kind in kinds:
    name, n = build(kind, rig, body, brisk)
    for a in ARGS:
        if a.startswith('--sheet=') and not CHECK:
            sheet(name, n, a[8:])
