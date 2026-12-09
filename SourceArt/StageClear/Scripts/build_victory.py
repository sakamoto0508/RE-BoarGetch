"""Builds Player_Victory_NetRaise on the existing player skeleton (rig from UE export) with the real net attached.
Short crouch -> small hop while thrusting the net up and the free (left) fist up -> land and pump the left fist down
("yes!") -> hold the pose with a light breath.  No root motion (pelvis bone translation only), feet stay planted
with 2-bone IK.  Saves .blend + .fbx + previews.
Run: blender -b --python build_victory.py [-- --render]

Timing (s): the in-game director starts this montage while its camera is still travelling to the front, so the
crouch (0-.14) overlaps the camera move and the pump (.46-.58) lands after the camera has arrived.  The montage is
held at PlayLength - BlendOut - .05 (= 1.15 with BlendOut .2), i.e. inside the breathing hold."""
import sys, math
sys.path.append('C:/UnrealGames/REBoarGetch/SourceArt/StageClear/Scripts')
import bpy
from mathutils import Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree
from victory_common import *

FPS = 30
DURATION = 1.4
NFRAMES = int(round(DURATION * FPS))          # last frame index
T_CROUCH = .14                                # end of the anticipation crouch
T_TAKEOFF, T_APEX, T_LAND = .24, .36, .48
JUMP_HEIGHT = 16.0                            # cm, pelvis rise at apex (a light hop, not a big jump)
CROUCH_DEPTH = 8.0                            # cm, pelvis drop of the anticipation crouch
LAND_DEPTH = 7.0                              # cm, pelvis drop when landing (absorbs the hop, accents the pump)
T_PUMP = (.46, .58)                           # left fist yanked down from overhead to the pump pose
T_SETTLE = .80                                # pelvis back to standing; breathing hold after this
DO_RENDER = '--render' in sys.argv

reset()
rig, body, idle = load_rig()
net = attach_net(rig)
assign_action(rig, idle)
scn = bpy.context.scene
scn.frame_set(1)
bpy.context.view_layer.update()
base = {pb.name: pb.matrix_basis.copy() for pb in rig.pose.bones}
for pb in rig.pose.bones:
    pb.rotation_mode = 'QUATERNION'

# Armature space == world axes in cm (rig object scale 0.01, no rotation).
A2W = rig.matrix_world
W2A = A2W.inverted()


def upd():
    bpy.context.view_layer.update()


def smooth(a, b, t):
    t = min(1.0, max(0.0, (t - a) / (b - a))) if b > a else 1.0
    return t * t * (3 - 2 * t)


def head(n):
    return rig.pose.bones[n].head.copy()


def rotate_about(n, q, pivot=None):
    pb = rig.pose.bones[n]
    p = pb.head.copy() if pivot is None else pivot
    pb.matrix = Matrix.Translation(p) @ q.to_matrix().to_4x4() @ Matrix.Translation(-p) @ pb.matrix
    upd()


def aim(n, direction):
    """Rotate bone (minimal arc) so its Y axis points along direction (armature space)."""
    pb = rig.pose.bones[n]
    y = (pb.matrix.to_3x3() @ Vector((0, 1, 0))).normalized()
    rotate_about(n, y.rotation_difference(direction.normalized()))


def two_bone(upper, lower, target, hint):
    """Analytic 2-bone IK: aim upper at the joint and lower at target; joint bends toward hint."""
    h = head(upper)
    l1 = (head(lower) - h).length
    l2 = rig.pose.bones[lower].length
    d = target - h
    dist = min(max(d.length, 1e-3), (l1 + l2) * .999)
    u = d.normalized()
    v = (hint - u * hint.dot(u))
    v = v.normalized() if v.length > 1e-4 else Vector((0, -1, 0))
    cos_a = max(-1.0, min(1.0, (l1 * l1 + dist * dist - l2 * l2) / (2 * l1 * dist)))
    a = math.acos(cos_a)
    joint = h + l1 * (math.cos(a) * u + math.sin(a) * v)
    aim(upper, joint - h)
    aim(lower, h + u * dist - head(lower))


def set_world_rotation(n, rot3):
    pb = rig.pose.bones[n]
    pb.matrix = Matrix.Translation(pb.head) @ rot3.to_4x4()
    upd()


# ---------------- reference values from the idle base pose ----------------
for pb in rig.pose.bones:
    pb.matrix_basis = base[pb.name]
upd()
foot0 = {s: head('foot_' + s) for s in 'lr'}
footrot0 = {s: rig.pose.bones['foot_' + s].matrix.to_3x3().copy() for s in 'lr'}
grip0, nethead0 = [W2A @ p for p in net_points_world(net)]
net_dir0 = (nethead0 - grip0).normalized()
print('IDLE net dir', tuple(round(x, 3) for x in net_dir0))

FWD = Vector((0, -1, 0))  # character forward in rig space


def pelvis_dz(t):
    if t < T_CROUCH:
        return -CROUCH_DEPTH * smooth(0, T_CROUCH, t)
    if t < T_TAKEOFF:
        return -CROUCH_DEPTH + (CROUCH_DEPTH + 2.0) * smooth(T_CROUCH, T_TAKEOFF, t)
    if t < T_LAND:
        # ballistic arc from +2 at takeoff to +2 at landing, peak JUMP_HEIGHT at T_APEX
        s = (t - T_APEX) / (T_LAND - T_APEX if t > T_APEX else T_APEX - T_TAKEOFF)
        return 2.0 + (JUMP_HEIGHT - 2.0) * (1 - s * s)
    if t < T_PUMP[1]:
        return 2.0 - (LAND_DEPTH + 2.0) * smooth(T_LAND, T_PUMP[1], t)
    if t < T_SETTLE:
        return -LAND_DEPTH + LAND_DEPTH * smooth(T_PUMP[1], T_SETTLE, t)
    return -.8 * math.sin((t - T_SETTLE) * 2 * math.pi / 1.4)  # breathing hold


def foot_lift(t):
    """Feet height above ground (cm). Toes push before takeoff; tucked in the air."""
    if t < T_TAKEOFF or t >= T_LAND:
        return 0.0
    air = pelvis_dz(t) - 2.0
    tuck = 5.0 * math.sin(math.pi * (t - T_TAKEOFF) / (T_LAND - T_TAKEOFF))
    return max(0.0, air - tuck + 2.0)


def raise_amount(t):
    return smooth(.06, .36, t)


# Net arm: raised diagonally up and out to the character's right (forearm ~50 deg above horizontal), slightly forward
# (toward the camera), with the shaft leaning ~30 deg inward over the head.  In a fist the shaft runs across the palm at
# roughly a right angle to the forearm (87 deg in the idle grip), and the wrist can only tilt it ~20 deg either way, so the
# shaft is kept ~70 deg from the forearm.  Pointing the shaft along the forearm needed a ~70 deg sideways wrist bend and
# read as an impossible grip.  The butt end then hangs outward-down, away from the face.
D_NET_UP = Vector((.50, -.06, .86)).normalized()
R_UPPER = Vector((-.70, -.08, .71)).normalized()
R_LOWER = Vector((-.62, -.10, .78)).normalized()
# Left (free) arm: thrown overhead with the jump, then pumped down: elbow below the shoulder and out to the side,
# forearm up with the fist in front of the shoulder, so it reads as a fist pump from the front camera.
L_UPPER_HIGH = Vector((.62, -.30, .72)).normalized()
L_LOWER_HIGH = Vector((.15, -.35, .92)).normalized()
L_UPPER_PUMP = Vector((.66, -.22, -.42)).normalized()
L_LOWER_PUMP = Vector((-.12, -.30, .95)).normalized()


def left_arm_dirs(t):
    """Upper/lower arm directions of the free arm: idle -> overhead (with the hop) -> pump (on landing) -> hold."""
    up = smooth(.10, .32, t)
    pump = smooth(T_PUMP[0], T_PUMP[1], t)
    upper = slerp_vec(slerp_vec(idle_dir('upperarm_l'), L_UPPER_HIGH, up), L_UPPER_PUMP, pump)
    lower = slerp_vec(slerp_vec(idle_dir('lowerarm_l'), L_LOWER_HIGH, up), L_LOWER_PUMP, pump)
    # a small second pump during the hold keeps the pose alive without stealing focus from the raised net
    bob = math.radians(9) * math.sin(math.pi * smooth(.84, 1.02, t))
    return Quaternion(Vector((1, 0, 0)), bob) @ upper, lower


def pose_frame(t):
    for pb in rig.pose.bones:
        pb.matrix_basis = base[pb.name]
    upd()
    dz = pelvis_dz(t)
    pb = rig.pose.bones['pelvis']
    pb.matrix = Matrix.Translation((0, 0, dz)) @ pb.matrix
    upd()
    crouch = max(0.0, -dz) / CROUCH_DEPTH if t < T_TAKEOFF + .05 or t > T_LAND else 0.0
    # forward into the crouches, back (chest up) in the air, then a slightly proud upright hold
    lean = (math.radians(9) * crouch - math.radians(6) * smooth(T_TAKEOFF, T_APEX, t) * (1 - smooth(T_LAND, T_PUMP[1], t))
            - math.radians(3) * smooth(T_PUMP[1], T_SETTLE, t))
    for n, w in (('spine_01', .3), ('spine_02', .35), ('spine_03', .35)):
        rotate_about(n, Quaternion(Vector((1, 0, 0)), lean * w))
    # legs: planted feet, lifted/tucked in air
    lift = foot_lift(t)
    for s, side in (('l', 1), ('r', -1)):
        target = foot0[s] + Vector((0, 0, lift))
        hint = (FWD + Vector((side * .15, 0, 0))).normalized()
        two_bone('thigh_' + s, 'calf_' + s, target, hint)
        toe = 0.0
        if T_TAKEOFF - .06 < t < T_LAND:
            toe = math.radians(28) * math.sin(math.pi * min(1, (t - (T_TAKEOFF - .06)) / (T_LAND - T_TAKEOFF + .06)))
        set_world_rotation('foot_' + s, Matrix.Rotation(-toe, 3, 'X') @ footrot0[s])
    # arms
    r = raise_amount(t)
    wave = math.radians(4) * math.sin((t - .9) * 2 * math.pi / .9) * smooth(.85, 1.1, t)
    up_r = slerp_vec(idle_dir('upperarm_r'), R_UPPER, r)
    aim('upperarm_r', up_r)
    aim('lowerarm_r', slerp_vec(idle_dir('lowerarm_r'), R_LOWER, r))
    l_upper, l_lower = left_arm_dirs(t)
    aim('upperarm_l', l_upper)
    aim('lowerarm_l', l_lower)
    # net shaft toward D_NET_UP within a real arm's range: first roll the whole (nearly straight) arm about the
    # shoulder-to-wrist line (shoulder rotation, at most ARM_ROLL_MAX), then tilt the wrist (at most WRIST_TILT_MAX).
    # An unlimited shortest-arc rotation of the hand alone bent the wrist ~70 deg sideways / twisted it ~90 deg and
    # read as an impossible grip.
    want = slerp_vec(net_dir0, Quaternion(Vector((0, 1, 0)), wave) @ D_NET_UP, r)
    shoulder = rig.pose.bones['upperarm_r'].head.copy()
    axis = (rig.pose.bones['hand_r'].head - shoulder).normalized()
    cur = shaft_dir()
    a = (cur - axis * cur.dot(axis)).normalized()
    b = (want - axis * want.dot(axis)).normalized()
    roll = math.atan2(axis.dot(a.cross(b)), a.dot(b)) * r
    rotate_about('upperarm_r', Quaternion(axis, max(-ARM_ROLL_MAX, min(ARM_ROLL_MAX, roll))), shoulder)
    cur = shaft_dir()
    tilt = min(cur.angle(want), WRIST_TILT_MAX)
    if tilt > 1e-4:
        rotate_about('hand_r', Quaternion(cur.cross(want).normalized(), tilt))
    # head looks up at the raised net with the hop, nods with the pump, then faces forward (toward the camera)
    rotate_about('head', Quaternion(Vector((1, 0, 0)), -math.radians(10) * smooth(.12, .36, t)
                                    + math.radians(7) * smooth(T_PUMP[0], T_PUMP[1], t) - math.radians(4) * smooth(T_PUMP[1], T_SETTLE, t)))


_idle_dirs = {}
ARM_ROLL_MAX = math.radians(100)     # roll of the straight arm at the shoulder
WRIST_TILT_MAX = math.radians(20)    # extra wrist bend allowed beyond the idle grip


def shaft_dir():
    g, h = [W2A @ p for p in net_points_world(net)]
    return (h - g).normalized()


def idle_dir(n):
    return _idle_dirs[n]


def slerp_vec(a, b, t):
    q = a.rotation_difference(b)
    return Quaternion().slerp(q, t) @ a



for n in ['upperarm_r', 'lowerarm_r', 'upperarm_l', 'lowerarm_l']:
    _idle_dirs[n] = (rig.pose.bones[n].matrix.to_3x3() @ Vector((0, 1, 0))).normalized()

# ---------------- bake ----------------
act = bpy.data.actions.new('Player_Victory_NetRaise')
act.use_fake_user = True
rig.animation_data.action = None
assign_action(rig, act)
keyed = [pb for pb in rig.pose.bones]
report = []
body_bvh = None
for f in range(0, NFRAMES + 1):
    t = f / FPS
    pose_frame(t)
    for pb in keyed:
        pb.keyframe_insert('location', frame=f, group=pb.name)
        pb.keyframe_insert('rotation_quaternion', frame=f, group=pb.name)
    if f % 3 == 0:
        dg = bpy.context.evaluated_depsgraph_get()
        bm_body = BVHTree.FromObject(body, dg)
        ev = net.evaluated_get(dg)
        # Net vs deformed body: count net vertices inside the body (normal test) and the closest clearance (cm).
        inside, clearance = 0, 1e9
        inv = body.matrix_world.inverted()
        for v in net.data.vertices:
            lv = inv @ (net.matrix_world @ v.co)
            loc, nrm, idx, dist = bm_body.find_nearest(lv)
            if loc is None:
                continue
            if (lv - loc).dot(nrm) < 0 and dist < .2:
                inside += 1
            clearance = min(clearance, dist)
        g, h = net_points_world(net)
        report.append((f, round(t, 2), round(pelvis_dz(t), 1), inside, round(clearance * 100, 1), tuple(round(x, 2) for x in h)))
for fc in act.fcurves if hasattr(act, 'fcurves') else []:
    for k in fc.keyframe_points:
        k.interpolation = 'LINEAR'
scn.frame_start, scn.frame_end = 0, NFRAMES
scn.render.fps, scn.render.fps_base = FPS, 1.0  # FBX import of the idle clip can reset the scene rate
for r in report:
    print('FRAME f=%d t=%.2f dz=%.1f netVertsInsideBody=%d minClearanceCm=%.1f netHead=%s' % r)

bpy.ops.wm.save_as_mainfile(filepath=ROOT + 'Player_Victory_NetRaise.blend')

if DO_RENDER:
    floor = min((body.matrix_world @ v.co).z for v in body.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh().vertices)
    scn.frame_set(0); upd()
    floor = min((A2W @ head('ball_l')).z, (A2W @ head('ball_r')).z) - .005
    cam = setup_preview(floor, res=(560, 700))
    views = {'front': ((2.2, -6.4, floor + 1.7), (0, 0, floor + 1.55)), 'side': ((6.6, -.6, floor + 1.7), (0, 0, floor + 1.55)),
             'game': ((2.6, -5.0, floor + 1.4), (0, 0, floor + 1.4))}
    for name, (loc, tgt) in views.items():
        aim_camera(cam, loc, tgt)
        for f in [0, 6, 10, 16, 20, 24, 28, 36, 50]:
            scn.frame_set(f)
            render(ROOT + 'Preview/victory_%s_f%02d.png' % (name, f))

# ---------------- export FBX (armature + animation only) ----------------
bpy.ops.object.select_all(action='DESELECT')
rig.select_set(True)
bpy.context.view_layer.objects.active = rig
bpy.ops.export_scene.fbx(filepath=ROOT + 'Player_Victory_NetRaise.fbx', use_selection=True, object_types={'ARMATURE'},
                         add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                         bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0, use_armature_deform_only=False)
print('EXPORTED', ROOT + 'Player_Victory_NetRaise.fbx')
