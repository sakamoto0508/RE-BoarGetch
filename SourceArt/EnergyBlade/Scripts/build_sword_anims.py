"""剣の構え・握り・攻撃アニメーションを新しく作る（Blender 5.x）。

実行（リポジトリのルート）：
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python SourceArt/EnergyBlade/Scripts/build_sword_anims.py -- [--only=名前] [--export] [--video] [--combo]

入力：Radar/Animation/BoarRadarAnims.blend（プレイヤーの Rig・体・待機と走りの姿勢）、EnergyBlade.blend
出力（50fps、Root は動かさない。前進は C++ が担当する前提）：
  - Animation/<名前>.fbx（--export）、Animation/SwordAnims.blend（--export）
  - Logs/build_sword_anims.json：コマごとの剣の位置、腕の伸び、手首の曲がり、体への貫通
  - Screenshots/anim/<名前>.png（コマ一覧）、<名前>_*.mp4（--video。等速と 1/4 速）、Combo_*.mp4（--combo。1→2→3段目）

姿勢は待機の1コマ目を土台に、骨盤 → 胴 → 頭 → 足（IK）→ 腕（IK）の順に組み立てる。
右手は「剣の位置と向き」から逆算するので、握りは BP_SwordGadget の GripRoot と必ず一致する。
角度は度、0 = 正面、+ = プレイヤーの左。長さは m。プレイヤーの正面は Blender の -Y、右手側は -X。
"""
import bpy, json, math, os, sys
from mathutils import Matrix, Vector, Quaternion
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
ART = os.path.dirname(ROOT)
OUT, SHOTS = os.path.join(ROOT, 'Animation'), os.path.join(ROOT, 'Screenshots', 'anim')
ARGS = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
FPS = 50

# BP_SwordGadget の GripRoot（hand_r 局所、Blender の軸。UE とは Y が反対）。
# ue_setup_sword_gadget.py の GRIP_LOC / GRIP_QUAT と同じ値を、Y を反転して使う。
GRIP_LOC, GRIP_QUAT = (-0.28, -4.51, 4.98), (-0.251846, 0.575787, -0.660737, 0.41045)
BLADE_OFFSET, BLADE_LENGTH, POMMEL = 0.2452, 0.68, -0.1845
CHEST = Vector((-0.02, -0.12, 0.0))      # 手の円運動の中心（骨盤の移動に付いて動く）
FOREARM_TWIST = 0.6                      # 手首のねじれのうち前腕へ移す割合

# ---------------------------------------------------------------- 動きの設計
# spin: 全身の回転 / tilt: 回転軸を横へ倒す角度（+ = 左が低い）（他の値はすべて、回転する前の体を基準に書く）
# pelvis: 骨盤の向き・前への移動・上下 / spine: 胴のひねり・前傾・横傾き / head: 頭の向き
# hand: 握りの方位・中心からの距離・高さ / sword: 刃の方位・仰角・刃筋（0 = 下向き、1 = 振る方向、-1 = その反対。刃は左右対称なので、手首が楽な側へ返す）
# elbow: 右肘の高さ（0 = 下げる、1 = 肩の高さへ張る）。振り抜きで張ると手首が折れない
# left: 左手の方位・距離・高さ / lf, rf: 足（つま先の付け根）の前への移動・外への移動・向き・かかとの上がり・浮き
CH = {'spin': 1, 'tilt': 1, 'pelvis': 3, 'spine': 3, 'head': 1, 'hand': 3, 'sword': 3, 'elbow': 1, 'left': 3, 'lf': 5, 'rf': 5}
READY = dict(spin=(0,), tilt=(0,), pelvis=(-14, 0.0, -0.025), spine=(-12, 3, 0), head=(4,), hand=(-76, 0.37, 0.90), sword=(-66, 30, 0.0), elbow=(0,),
             left=(38, 0.30, 0.90), lf=(0.03, 0.02, 0, 0, 0), rf=(-0.03, 0.02, 0, 0, 0))


def key(f, **kw):
    k = dict(READY)
    k.update(kw)
    return f, k


ANIMS = {
    # 構え：呼吸だけのループ（2秒）。
    'A_Player_Sword_Ready': dict(loop=True, sheet=(0, 25, 50, 75), keys=[
        key(0),
        key(50, pelvis=(-14, 0.0, -0.033), spine=(-13, 4.5, 0), hand=(-76, 0.37, 0.885), sword=(-65, 28, 0.0), left=(38, 0.30, 0.885)),
        key(100)]),
    # 通常1段目：右から左への素早い横斬り。0.12秒で刃が当たり始め、0.46秒（23コマ）で行動できる。
    # 23コマ以降は構えへ戻るだけの余り。次の行動が来たら途中で切ってよい。
    'A_Player_Sword_Attack1': dict(active=(6, 10), free=23, chain=16, sheet=(0, 2, 4, 5, 6, 7, 8, 9, 10, 12, 18, 23, 29, 36), keys=[
        key(0),
        key(3, pelvis=(-30, -0.02, -0.05), spine=(-34, 4, -3), head=(6,), hand=(-104, 0.44, 1.02), sword=(-134, 22, 0.95),
            left=(22, 0.34, 1.02), lf=(0.05, 0.02, 0, 0, 0.03), rf=(-0.03, 0.02, 0, 0, 0)),
        key(5, pelvis=(-20, 0.03, -0.07), spine=(-34, 6, -4), head=(4,), hand=(-94, 0.48, 1.03), sword=(-122, 8, 0.9),
            left=(40, 0.33, 1.00), lf=(0.17, 0.02, 0, 0, 0.02), rf=(-0.03, 0.02, 10, 10, 0)),
        key(6, pelvis=(-4, 0.07, -0.085), spine=(-18, 8, -2), head=(2,), hand=(-68, 0.51, 1.03), sword=(-84, 3, 0.85), elbow=(0.2,),
            left=(62, 0.32, 0.97), lf=(0.20, 0.02, 0, 0, 0), rf=(-0.03, 0.02, 20, 18, 0)),
        key(8, pelvis=(20, 0.10, -0.095), spine=(18, 9, 2), head=(-4,), hand=(4, 0.52, 1.01), sword=(4, 0, 0.78), elbow=(0.5,),
            left=(98, 0.34, 0.92), lf=(0.20, 0.02, 0, 0, 0), rf=(-0.03, 0.02, 34, 28, 0)),
        key(10, pelvis=(30, 0.10, -0.09), spine=(36, 8, 4), head=(-6,), hand=(46, 0.47, 0.99), sword=(76, -2, 0.75), elbow=(0.75,),
            left=(122, 0.36, 0.90), lf=(0.20, 0.02, 0, 0, 0), rf=(-0.03, 0.02, 40, 32, 0)),
        key(12, pelvis=(33, 0.095, -0.085), spine=(42, 7, 4), head=(-6,), hand=(60, 0.44, 0.98), sword=(106, 2, 0.5), elbow=(0.95,),
            left=(128, 0.36, 0.90), lf=(0.20, 0.02, 0, 0, 0), rf=(-0.03, 0.02, 40, 32, 0)),
        key(16, pelvis=(31, 0.085, -0.075), spine=(39, 6, 3), head=(-5,), hand=(59, 0.43, 0.96), sword=(104, 6, 0.3), elbow=(1,),
            left=(122, 0.35, 0.90), lf=(0.19, 0.02, 0, 0, 0), rf=(-0.03, 0.02, 38, 28, 0)),
        key(23, pelvis=(22, 0.065, -0.06), spine=(26, 5, 2), head=(-2,), hand=(42, 0.39, 0.93), sword=(80, 14, 0.25), elbow=(0.9,),
            left=(95, 0.33, 0.90), lf=(0.15, 0.02, 0, 0, 0.0), rf=(-0.03, 0.02, 24, 14, 0)),
        key(30, pelvis=(0, 0.02, -0.03), spine=(-2, 3.5, 0), head=(2,), hand=(-24, 0.35, 0.90), sword=(-6, 26, 0.1), elbow=(0.35,),
            left=(55, 0.31, 0.90), lf=(0.06, 0.02, 0, 0, 0.02), rf=(-0.03, 0.02, 7, 2, 0)),
        key(36)]),
    # ここから下は粗い段階。時間は仮で、操作を付けて調整してから仕上げる。
    # start: 前の段の「次の段へつなげるコマ」（chain）の姿勢から始める（つなぎ目で姿勢が飛ばない）。
    # 通常2段目：左下へ深く沈み、伸び上がりながら右上へ斬り上げる。0.16秒（8コマ）で当たり始め、0.50秒（25コマ）で行動できる。
    'A_Player_Sword_Attack2': dict(start=('A_Player_Sword_Attack1', 16), active=(8, 11), free=25, chain=18, sheet=(0, 2, 4, 6, 7, 8, 9, 10, 11, 13, 18, 25, 32, 38), keys=[
        key(4, pelvis=(40, 0.05, -0.17), spine=(44, 20, 8), head=(-4,), hand=(61, 0.36, 0.90), sword=(126, -25, 0.21), elbow=(1.04,),
            left=(118, 0.34, 0.92), lf=(0.19, 0.02, 0, 0, 0), rf=(-0.03, 0.02, 34, 24, 0)),
        key(7, pelvis=(37, 0.08, -0.19), spine=(40, 21, 8), head=(-3,), hand=(61, 0.40, 0.87), sword=(117, -22, 0.40), elbow=(0.75,),
            left=(116, 0.34, 0.93), lf=(0.19, 0.02, 0, 0, 0), rf=(0.02, 0.03, 26, 24, 0.03)),
        key(8, pelvis=(22, 0.12, -0.14), spine=(22, 13, 3), head=(0,), hand=(36, 0.46, 0.96), sword=(58, -14, 0.45), elbow=(0.60,),
            left=(92, 0.34, 0.95), lf=(0.19, 0.02, 0, 0, 0), rf=(0.14, 0.04, 12, 14, 0.04)),
        key(9, pelvis=(0, 0.16, -0.07), spine=(0, 4, -2), head=(3,), hand=(-6, 0.43, 1.07), sword=(2, 15, 0.45), elbow=(0.60,),
            left=(66, 0.34, 0.95), lf=(0.19, 0.02, 0, 6, 0), rf=(0.26, 0.04, 2, 4, 0.01)),
        key(11, pelvis=(-30, 0.18, 0.0), spine=(-38, -8, -6), head=(6,), hand=(-87, 0.40, 1.27), sword=(-46, 43, 0.34), elbow=(0.60,),
            left=(24, 0.34, 0.90), lf=(0.19, 0.02, 0, 24, 0), rf=(0.27, 0.04, 0, 0, 0)),
        key(13, pelvis=(-36, 0.18, 0.01), spine=(-46, -11, -7), head=(7,), hand=(-104, 0.42, 1.39), sword=(-104, 62, 0.40), elbow=(0.67,),
            left=(16, 0.34, 0.88), lf=(0.19, 0.02, 0, 30, 0), rf=(0.27, 0.04, 0, 4, 0)),
        key(18, pelvis=(-34, 0.17, 0.0), spine=(-43, -10, -6), head=(6,), hand=(-100, 0.43, 1.38), sword=(-111, 67, 0.54), elbow=(0.18,),
            left=(18, 0.33, 0.89), lf=(0.18, 0.02, 0, 26, 0), rf=(0.26, 0.04, 0, 2, 0)),
        key(25, pelvis=(-26, 0.12, -0.02), spine=(-31, -3, -3), head=(5,), hand=(-81, 0.46, 1.18), sword=(-93, 57, 0.58), elbow=(0.17,),
            left=(30, 0.31, 0.92), lf=(0.13, 0.02, 0, 10, 0), rf=(0.15, 0.03, 0, 0, 0)),
        key(38)]),
    # 通常3段目：大きく反って溜め、踏み込みながら右上から左下へ叩きつける。0.26秒（13コマ）で当たり始め、0.72秒（36コマ）で行動できる。
    # 溜め（6〜11コマ）はほぼ止め、振りは3コマで終える。叩きつけた後は少し沈み込んで跳ね返り、止まる。
    'A_Player_Sword_Attack3': dict(start=('A_Player_Sword_Attack2', 18), active=(13, 16), free=36, sheet=(0, 3, 6, 9, 11, 12, 13, 14, 15, 16, 18, 24, 36, 50), keys=[
        key(6, pelvis=(-34, 0.08, 0.02), spine=(-42, -14, -5), head=(4,), hand=(-115, 0.38, 1.36), sword=(34, 124, 0.00), elbow=(0.10,),
            left=(12, 0.36, 1.16), lf=(0.20, 0.02, 0, 0, 0.14), rf=(0.10, 0.04, -10, 8, 0)),
        key(10, pelvis=(-37, 0.07, 0.03), spine=(-46, -18, -6), head=(4,), hand=(-119, 0.35, 1.37), sword=(50, 131, 0.00), elbow=(0.05,),
            left=(8, 0.38, 1.20), lf=(0.26, 0.02, 0, -8, 0.17), rf=(0.08, 0.04, -10, 14, 0)),
        key(12, pelvis=(-22, 0.17, -0.04), spine=(-30, -4, -2), head=(2,), hand=(-77, 0.43, 1.32), sword=(-10, 93, 0.00), elbow=(0.72,),
            left=(30, 0.36, 1.08), lf=(0.40, 0.02, 0, 0, 0.05), rf=(0.02, 0.04, 0, 26, 0)),
        key(13, pelvis=(-6, 0.24, -0.12), spine=(-10, 12, 0), head=(0,), hand=(-22, 0.45, 1.24), sword=(-4, 47, 0.35), elbow=(0.56,),
            left=(62, 0.34, 1.00), lf=(0.42, 0.02, 0, 0, 0), rf=(0.0, 0.04, 14, 34, 0)),
        key(15, pelvis=(18, 0.28, -0.22), spine=(22, 30, 4), head=(-2,), hand=(20, 0.50, 0.87), sword=(31, -18, 0.57), elbow=(0.33,),
            left=(118, 0.38, 1.00), lf=(0.42, 0.02, 0, 0, 0), rf=(-0.02, 0.04, 30, 44, 0)),
        key(16, pelvis=(23, 0.29, -0.25), spine=(29, 34, 6), head=(-3,), hand=(32, 0.45, 0.88), sword=(46, -28, 0.40), elbow=(0.40,),
            left=(128, 0.40, 1.04), lf=(0.42, 0.02, 0, 0, 0), rf=(-0.02, 0.04, 34, 46, 0)),
        key(18, pelvis=(23, 0.28, -0.225), spine=(28, 30, 6), head=(-3,), hand=(35, 0.45, 0.87), sword=(49, -18, 0.46), elbow=(0.50,),
            left=(128, 0.39, 1.00), lf=(0.42, 0.02, 0, 0, 0), rf=(-0.02, 0.04, 34, 44, 0)),
        key(26, pelvis=(21, 0.27, -0.22), spine=(26, 28, 5), head=(-2,), hand=(33, 0.45, 0.88), sword=(47, -20, 0.44), elbow=(0.45,),
            left=(122, 0.37, 0.96), lf=(0.42, 0.02, 0, 0, 0), rf=(-0.02, 0.04, 32, 40, 0)),
        key(36, pelvis=(8, 0.17, -0.12), spine=(10, 15, 2), head=(0,), hand=(4, 0.41, 0.90), sword=(20, -6, 0.25), elbow=(0.61,),
            left=(90, 0.33, 0.91), lf=(0.27, 0.02, 0, 0, 0.02), rf=(-0.03, 0.03, 18, 18, 0)),
        key(50)]),
    # ダッシュ攻撃：左腰に引きつけた剣を、右足で踏み抜けながら左から右へ一気に抜く。0.10秒（5コマ）で当たり始め、0.56秒（28コマ）で行動できる。
    # 振り終わり（9〜18コマ）は右後ろへ腕を伸ばしたまま低く滑り抜ける。
    'A_Player_Sword_DashAttack': dict(active=(5, 8), free=28, sheet=(0, 2, 4, 5, 6, 7, 8, 9, 11, 14, 18, 24, 28, 40), keys=[
        key(0, pelvis=(26, 0.06, -0.10), spine=(32, 18, 4), head=(-3,), hand=(64, 0.31, 0.88), sword=(122, 7, 0.41), elbow=(0.87,),
            left=(104, 0.45, 0.80), lf=(0.20, 0.02, 0, 0, 0), rf=(-0.14, 0.02, 20, 30, 0.02)),
        key(4, pelvis=(36, 0.12, -0.17), spine=(44, 26, 6), head=(-5,), hand=(80, 0.35, 0.96), sword=(136, 1, 0.68), elbow=(1.04,),
            left=(114, 0.45, 0.84), lf=(0.24, 0.02, 0, 0, 0), rf=(-0.06, 0.02, 18, 34, 0.08)),
        key(5, pelvis=(18, 0.17, -0.17), spine=(24, 25, 3), head=(-3,), hand=(48, 0.44, 0.96), sword=(84, 0, 0.50), elbow=(0.70,),
            left=(92, 0.42, 0.94), lf=(0.18, 0.02, 0, 6, 0), rf=(0.14, 0.03, 8, 16, 0.08)),
        key(6, pelvis=(-4, 0.21, -0.18), spine=(-2, 22, 0), head=(0,), hand=(-19, 0.47, 1.00), sword=(-8, -3, 0.80), elbow=(0.39,),
            left=(46, 0.43, 1.06), lf=(0.06, 0.02, 0, 22, 0), rf=(0.34, 0.03, 0, 0, 0.03)),
        key(8, pelvis=(-22, 0.23, -0.20), spine=(-28, 18, -4), head=(5,), hand=(-92, 0.51, 1.03), sword=(-104, 5, 0.77), elbow=(0.15,),
            left=(2, 0.36, 1.12), lf=(-0.10, 0.03, -24, 44, 0), rf=(0.42, 0.03, 0, 0, 0)),
        key(10, pelvis=(-26, 0.23, -0.21), spine=(-32, 17, -5), head=(7,), hand=(-103, 0.51, 0.92), sword=(-127, 6, 0.64), elbow=(0.03,),
            left=(-6, 0.37, 1.13), lf=(-0.14, 0.03, -30, 48, 0), rf=(0.42, 0.03, 0, 0, 0)),
        key(18, pelvis=(-25, 0.21, -0.18), spine=(-30, 15, -4), head=(6,), hand=(-102, 0.50, 1.02), sword=(-124, 10, 0.74), elbow=(0.16,),
            left=(-3, 0.36, 1.11), lf=(-0.12, 0.03, -28, 42, 0), rf=(0.40, 0.03, 0, 0, 0)),
        key(28, pelvis=(-19, 0.10, -0.08), spine=(-20, 9, -2), head=(5,), hand=(-89, 0.42, 0.94), sword=(-98, 22, 0.54), elbow=(0.00,),
            left=(20, 0.34, 1.02), lf=(-0.02, 0.02, -10, 16, 0.02), rf=(0.18, 0.02, 0, 0, 0)),
        key(40)]),
    # 空中攻撃：脚をたたみ、軸を横へ傾けて右回りに2回転し、伸ばした剣で周囲を薙ぐ。0.14秒（7コマ）で当たり始め、0.52秒（26コマ）で行動できる。
    # 軸を前へ傾けると、TPS カメラからは剣の輪が真横になって線に見える。横へ傾けて斜めの輪に見せる。
    # 足は最後まで浮かせたまま。着地は既存の落下・着地の動きへ渡す。
    'A_Player_Sword_AirAttack': dict(active=(7, 19), free=26, sheet=(0, 4, 6, 7, 8, 9, 10, 11, 12, 14, 16, 18, 20, 23, 26, 34), keys=[
        key(0, lf=(0.05, 0.02, 0, 14, 0.09), rf=(-0.06, 0.02, 0, 24, 0.07)),
        key(4, spin=(24,), tilt=(4,), pelvis=(18, 0.0, 0.03), spine=(42, 10, 6), head=(6,), hand=(64, 0.42, 1.08), sword=(120, 14, 0.4), elbow=(0.9,),
            left=(108, 0.40, 0.88), lf=(0.08, 0.0, 0, 14, 0.27), rf=(0.0, 0.0, 0, 34, 0.27)),
        key(6, spin=(4,), tilt=(10,), pelvis=(14, 0.0, 0.04), spine=(34, 9, 6), head=(0,), hand=(58, 0.39, 1.07), sword=(97, 13, 0.17), elbow=(1.02,),
            left=(110, 0.40, 0.94), lf=(0.06, -0.02, 0, 18, 0.33), rf=(0.0, -0.02, 0, 40, 0.33)),
        key(8, spin=(-96,), tilt=(17,), pelvis=(0, 0.0, 0.05), spine=(4, 6, 2), head=(-14,), hand=(3, 0.47, 1.16), sword=(20, -12, 0.6), elbow=(0.8,),
            left=(98, 0.42, 1.08), lf=(0.03, -0.03, 0, 24, 0.36), rf=(-0.02, -0.03, 0, 46, 0.36)),
        key(11, spin=(-276,), tilt=(20,), pelvis=(-10, 0.0, 0.05), spine=(-24, 3, -4), head=(-26,), hand=(-70, 0.52, 1.07), sword=(-78, 0, 0.82), elbow=(0.45,),
            left=(62, 0.46, 1.12), lf=(0.0, -0.03, 0, 28, 0.37), rf=(-0.03, -0.03, 0, 50, 0.37)),
        key(17, spin=(-620,), tilt=(16,), pelvis=(-12, 0.0, 0.03), spine=(-30, 3, -5), head=(-22,), hand=(-80, 0.52, 1.03), sword=(-94, -2, 0.6), elbow=(0.2,),
            left=(54, 0.46, 1.12), lf=(-0.01, 0.0, 0, 28, 0.30), rf=(0.0, 0.0, 0, 46, 0.31)),
        key(20, spin=(-712,), tilt=(7,), pelvis=(-20, 0.0, 0.0), spine=(-40, 6, -5), head=(2,), hand=(-95, 0.50, 0.97), sword=(-117, -6, 0.52), elbow=(0.46,),
            left=(38, 0.42, 1.04), lf=(-0.08, 0.05, 0, 34, 0.15), rf=(0.12, 0.05, 0, 16, 0.17)),
        key(23, spin=(-720,), tilt=(3,), pelvis=(-20, 0.0, 0.0), spine=(-36, 6, -4), head=(4,), hand=(-96, 0.50, 0.97), sword=(-109, -3, 0.46), elbow=(0.2,),
            left=(38, 0.38, 1.00), lf=(-0.07, 0.04, 0, 32, 0.12), rf=(0.11, 0.04, 0, 16, 0.13)),
        key(26, spin=(-720,), pelvis=(-17, 0.0, 0.0), spine=(-26, 5, -2), head=(4,), hand=(-88, 0.43, 0.95), sword=(-92, 10, 0.5), elbow=(0.22,),
            left=(40, 0.34, 0.95), lf=(-0.02, 0.03, 0, 24, 0.10), rf=(0.04, 0.03, 0, 20, 0.10)),
        key(34, spin=(-720,), lf=(0.05, 0.02, 0, 14, 0.09), rf=(-0.06, 0.02, 0, 24, 0.07))]),
}
# つながり確認用：1 → 2 → 3段目を「次の段へつなげるコマ」で切ってつなぐ（書き出さない）。
COMBO = ('A_Player_Sword_Attack1', 'A_Player_Sword_Attack2', 'A_Player_Sword_Attack3')


# ---------------------------------------------------------------- 補間
def pchip(ts, vs, t, loop):
    """行き過ぎの出ない3次補間。タメや止めのコマで剣が勝手に戻らないようにする。"""
    n = len(ts)
    if t <= ts[0]:
        return vs[0]
    if t >= ts[-1]:
        return vs[-1]
    h = [ts[i + 1] - ts[i] for i in range(n - 1)]
    d = [(vs[i + 1] - vs[i]) / h[i] for i in range(n - 1)]

    def slope(i):
        if i in (0, n - 1):
            if not loop:
                return 0.0
            a, b, ha, hb = d[-1], d[0], h[-1], h[0]
        else:
            a, b, ha, hb = d[i - 1], d[i], h[i - 1], h[i]
        if a * b <= 0:
            return 0.0
        w1, w2 = 2 * hb + ha, hb + 2 * ha
        return (w1 + w2) / (w1 / a + w2 / b)
    i = next(k for k in range(n - 1) if t <= ts[k + 1])
    s = (t - ts[i]) / h[i]
    return (vs[i] * (1 + 2 * s) * (1 - s) ** 2 + slope(i) * h[i] * s * (1 - s) ** 2
            + vs[i + 1] * s * s * (3 - 2 * s) + slope(i + 1) * h[i] * s * s * (s - 1))


def sample(anim, f):
    ts = [k[0] for k in anim['keys']]
    return {c: [pchip(ts, [k[1][c][i] for k in anim['keys']], f, anim.get('loop', False)) for i in range(n)] for c, n in CH.items()}


for _a in ANIMS.values():
    if 'start' in _a:
        _a['keys'].insert(0, (0, sample(ANIMS[_a['start'][0]], _a['start'][1])))


# ---------------------------------------------------------------- 姿勢
def rz(a):
    return Matrix.Rotation(math.radians(a), 3, 'Z')


def heading(yaw, elev=0.0):
    e = math.radians(elev)
    return rz(yaw) @ Vector((0, -math.cos(e), math.sin(e)))


def mat(rot, loc):
    m = rot.to_4x4()
    m.translation = loc
    return m


class Player:
    def __init__(self):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        self.scn = bpy.context.scene
        self.scn.render.fps = FPS
        with bpy.data.libraries.load(os.path.join(ART, 'Radar', 'Animation', 'BoarRadarAnims.blend')) as (src, dst):
            dst.objects, dst.actions = ['root', 'PlayerBody'], ['A_Player_Idle', 'A_Player_Run']
        self.rig, self.body = dst.objects
        with bpy.data.libraries.load(os.path.join(ROOT, 'Blend', 'EnergyBlade.blend')) as (src, dst2):
            dst2.objects = ['SM_EnergyBlade_Handle', 'SM_EnergyBlade_Blade']
        self.handle, self.blade = dst2.objects
        for o in (self.rig, self.body, self.handle, self.blade):
            self.scn.collection.objects.link(o)
            o.hide_viewport = o.hide_render = False
            o.hide_set(False)
        bpy.context.view_layer.update()      # matrix_world は評価後でないと単位行列のまま
        self.pb, self.W = self.rig.pose.bones, self.rig.matrix_world.copy()
        self.unit = self.W.to_scale().x
        idle, run = self.pose_of(dst.actions[0], 1), self.pose_of(dst.actions[1], 1)
        # 指は走りの握りこぶし。待機の指は開いていて柄を握らない。
        self.fingers = {n: m for n, m in run.items() if n.endswith('_r') and n.split('_')[0] in ('thumb', 'index')}
        self.base = dict(idle)
        self.base.update(self.fingers)
        self.set(self.base)
        self.ref = {p.name: self.world(p.name) for p in self.pb}
        q = Quaternion((GRIP_QUAT[3], *GRIP_QUAT[:3])).to_matrix()
        fy = Matrix.Diagonal((1, -1, 1))
        self.G = mat(fy @ q @ fy, fy @ Vector(GRIP_LOC) * 0.01)
        names = {g.index: g.name for g in self.body.vertex_groups}
        self.dom = [names[max(v.groups, key=lambda g: g.weight).group] if v.groups else '' for v in self.body.data.vertices]
        own = [n == 'hand_r' or n == 'lowerarm_r' or (n.endswith('_r') and n[:5] in ('thumb', 'index')) for n in self.dom]
        self.polys = [tuple(p.vertices) for p in self.body.data.polygons if not any(own[i] for i in p.vertices)]

    def pose_of(self, act, f):
        ad = self.rig.animation_data or self.rig.animation_data_create()
        ad.action = act
        ad.action_slot = act.slots[0]
        self.scn.frame_set(f)
        out = {p.name: p.matrix_basis.copy() for p in self.pb}
        ad.action = None
        self.rig.matrix_world = self.W      # アニメーションが動かした Root の位置・回転が Rig に残ると、体と剣がずれる
        return out

    def set(self, bases):
        for n, m in bases.items():
            self.pb[n].matrix_basis = m
        bpy.context.view_layer.update()

    def world(self, n):
        return (self.W @ self.pb[n].matrix).normalized()

    def put(self, n, m):
        self.pb[n].matrix = self.W.inverted() @ m @ Matrix.Scale(self.unit, 4)
        bpy.context.view_layer.update()

    def turn(self, n, rot, pivot=None):
        m = self.world(n)
        self.put(n, mat(rot @ m.to_3x3(), m.translation))

    def limb(self, a, b, c, target, pole):
        """2ボーンIK。a の付け根から c の付け根を target へ。戻り値は伸び率。"""
        A, B, C = (self.world(n).translation for n in (a, b, c))
        la, lb = (B - A).length, (C - B).length
        v = target - A
        reach = v.length / (la + lb)
        dist = min(v.length, (la + lb) * 0.995)
        n = v.normalized()
        x = (la * la + dist * dist - lb * lb) / (2 * dist)
        u = (pole - n * pole.dot(n)).normalized()
        E = A + n * x + u * math.sqrt(max(0.0, la * la - x * x))
        self.turn(a, (B - A).rotation_difference(E - A).to_matrix())
        B, C = self.world(b).translation, self.world(c).translation
        self.turn(b, (C - B).rotation_difference(A + n * dist - B).to_matrix())
        return reach

    def apply(self, k):
        self.set(self.base)
        info = {}
        yaw, fwd, up = k['pelvis']
        shift = Vector((0, -fwd, up))
        ref = self.ref['pelvis']
        self.put('pelvis', mat(rz(yaw) @ ref.to_3x3(), ref.translation + shift))
        syaw, lean, side = k['spine']
        for i, n in enumerate(('spine_01', 'spine_02', 'spine_03')):
            t = rz(yaw + syaw * (i + 1) / 3)      # 前傾・横傾きは、その骨の向いている方向を基準にかける
            r = t @ Matrix.Rotation(math.radians(lean / 3), 3, 'X') @ Matrix.Rotation(math.radians(side / 3), 3, 'Y') @ t.inverted()
            self.turn(n, r @ rz(syaw / 3))
        torso = yaw + syaw
        # 頭は狙う方向を見続ける
        self.turn('neck_01', rz((k['head'][0] - torso) * 0.5))
        h = self.world('head')
        self.put('head', mat(rz(k['head'][0]) @ self.ref['head'].to_3x3(), h.translation))
        for s, sign in (('l', 1), ('r', -1)):
            f, o, fy, heel, lift = k[s + 'f']
            ball, foot = self.ref['ball_' + s], self.ref['foot_' + s]
            toe = ball.to_3x3().col[1].copy()
            toe.z = 0
            turn = rz(fy)
            toe = (turn @ toe).normalized()
            pitch = Matrix.Rotation(math.radians(-heel), 3, toe.cross(Vector((0, 0, 1))).normalized())
            R = pitch @ turn
            bp = ball.translation + Vector((sign * o, -f, lift))
            ankle = bp + R @ (foot.translation - ball.translation)
            info['leg_' + s] = round(self.limb('thigh_' + s, 'calf_' + s, 'foot_' + s, ankle, toe + Vector((0, 0, 0.2))), 3)
            self.put('foot_' + s, mat(R @ foot.to_3x3(), ankle))
            self.put('ball_' + s, mat(turn @ ball.to_3x3(), bp))
        T = rz(torso)
        # 左腕
        az, r, z = k['left']
        t = CHEST + shift * 1.0 + heading(az) * r
        t.z = z + up
        sh, el, wr = (self.world(n).translation for n in ('upperarm_l', 'lowerarm_l', 'hand_l'))
        far = ((el - sh).length + (wr - el).length) * 0.96      # 左手は届く範囲へ収める（肘が伸び切らない）
        if (t - sh).length > far:
            t = sh + (t - sh).normalized() * far
        info['arm_l'] = round(self.limb('upperarm_l', 'lowerarm_l', 'hand_l', t, T @ Vector((0.5, 0.4, -0.5))), 3)
        # 剣 → 右手 → 右腕
        az, r, z = k['hand']
        grip = CHEST + shift + heading(az) * r
        grip.z = z + up
        sy, se, edge = k['sword']
        d = heading(sy, se)
        down = heading(sy, se - 90) if se > 90 else heading(sy) * 0.4 + Vector((0, 0, -1))      # 剣先が真上を越えても刃の向きが反転しない
        e = heading(sy + 90) * edge + down * (1 - abs(edge))
        x = (e - d * e.dot(d)).normalized()
        S = mat(Matrix((x, d.cross(x), d)).transposed(), grip)
        H = S @ self.G.inverted()
        info['arm_r'] = round(self.limb('upperarm_r', 'lowerarm_r', 'hand_r', H.translation, T @ Vector((-0.5, 0.35, -0.6)).lerp(Vector((-0.5, 0.2, 0.4)), k['elbow'][0])), 3)
        at = self.world('hand_r').translation
        H = mat(H.to_3x3(), at)
        self.put('hand_r', H)
        q = self.pb['hand_r'].matrix_basis.to_quaternion()
        tw = (math.degrees(2 * math.atan2(q.y, q.w)) + 60) % 360 - 60      # 剣の姿勢では 80〜200度に入る。180度をまたいでも前腕が反転しない範囲で表す
        self.pb['lowerarm_r'].matrix_basis = self.pb['lowerarm_r'].matrix_basis @ Matrix.Rotation(math.radians(tw * FOREARM_TWIST), 4, 'Y')
        bpy.context.view_layer.update()
        self.put('hand_r', H)
        info['twist'] = round(tw)
        info['bend'] = round(math.degrees(self.world('lowerarm_r').to_3x3().col[1].angle(H.to_3x3().col[1])))
        if k['spin'][0] or k['tilt'][0]:
            m = self.world('pelvis')
            c = m.translation.copy()
            self.put('pelvis', Matrix.Translation(c) @ Matrix.Rotation(math.radians(k['tilt'][0]), 4, 'Y') @ rz(k['spin'][0]).to_4x4() @ Matrix.Translation(-c) @ m)
        for ik, real in (('ik_foot_l', 'foot_l'), ('ik_foot_r', 'foot_r'), ('ik_hand_gun', 'hand_r'), ('ik_hand_l', 'hand_l'), ('ik_hand_r', 'hand_r')):
            self.put(ik, self.world(real))
        self.place_sword()
        return info

    def place_sword(self):
        S = self.world('hand_r') @ self.G
        self.handle.matrix_world = S
        self.blade.matrix_world = S @ Matrix.Translation((0, 0, BLADE_OFFSET))
        bpy.context.view_layer.update()
        return S

    def inside(self):
        """剣の中心線のうち、体（右の前腕と手を除く）の中にある長さ（cm）。刃・柄頭の順。"""
        ev = self.body.evaluated_get(bpy.context.evaluated_depsgraph_get())
        me = ev.to_mesh()
        tree = BVHTree.FromPolygons([ev.matrix_world @ v.co for v in me.vertices], self.polys)
        ev.to_mesh_clear()
        S, ray = self.world('hand_r') @ self.G, Vector((.123, .456, .881)).normalized()

        def hit(z):
            p, c = S @ Vector((0, 0, z)), 0
            for _ in range(40):
                h = tree.ray_cast(p, ray)
                if h[0] is None:
                    break
                c, p = c + 1, h[0] + ray * 1e-4
            return c % 2
        return [2 * sum(hit(.07 + i * .02) for i in range(43)), 2 * sum(hit(-.18 + i * .02) for i in range(6))]


# ---------------------------------------------------------------- 書き出し
def bake(P, name, anim):
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    end, rows, prev = anim['keys'][-1][0], [], {}
    poses = []
    for f in range(end + 1):
        info = P.apply(sample(anim, f))
        S = P.world('hand_r') @ P.G
        info.update(f=f, grip=[round(x, 3) for x in S.translation], tip=[round(x, 3) for x in S @ Vector((0, 0, BLADE_OFFSET + BLADE_LENGTH))],
                    inside=P.inside())
        rows.append(info)
        poses.append({p.name: p.matrix_basis.copy() for p in P.pb})
    ad = P.rig.animation_data or P.rig.animation_data_create()
    ad.action = act
    for f, pose in enumerate(poses):
        for n, m in pose.items():
            p = P.pb[n]
            p.matrix_basis = m
            if n in prev and prev[n].dot(p.rotation_quaternion) < 0:
                p.rotation_quaternion.negate()
            prev[n] = p.rotation_quaternion.copy()
            for c in ('location', 'rotation_quaternion', 'scale'):
                p.keyframe_insert(c, frame=f)
    ad.action = None
    return act, rows, poses


def export(P, act, name, end):
    os.makedirs(OUT, exist_ok=True)
    ad = P.rig.animation_data
    ad.action = act
    ad.action_slot = act.slots[0]
    P.scn.frame_start, P.scn.frame_end = 0, end
    bpy.ops.object.select_all(action='DESELECT')
    P.rig.select_set(True)
    bpy.context.view_layer.objects.active = P.rig
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + '.fbx'), use_selection=True, object_types={'ARMATURE'},
                             add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0, use_armature_deform_only=False)
    ad.action = None


VIEWS = {   # 視点, 注視点, レンズ
    'front34': ((-1.7, -3.0, 1.5), (0, -.3, .78), 46), 'right': ((-3.5, -.3, 1.1), (0, -.35, .80), 46),
    'tps': ((.25, 3.2, 1.9), (0, -.5, .80), 46), 'top': ((0, -.35, 4.6), (0, -.3501, 0), 40)}


def setup_render(P):
    s = P.scn
    s.render.engine = 'BLENDER_WORKBENCH'
    s.display.shading.light = 'STUDIO'
    s.display.shading.color_type = 'MATERIAL'
    s.display.shading.show_object_outline = True
    s.display.shading.show_cavity = True
    s.view_settings.view_transform = 'Standard'
    s.world = bpy.data.worlds.new('Preview')
    s.world.color = (.30, .36, .42)

    def m(n, c):
        x = bpy.data.materials.new(n)
        x.diffuse_color = (*c, 1)
        return x
    look = [('skin', (.93, .70, .50)), ('hair', (.95, .74, .12)), ('shirt', (.75, .12, .08)), ('pants', (.07, .10, .24)), ('shoe', (.80, .22, .14))]
    P.body.data.materials.clear()
    for n, c in look:
        P.body.data.materials.append(m('Preview_' + n, c))

    def slot(b):
        b = b.rsplit('_', 1)[0] if b[-2:] in ('_l', '_r') else b
        return {'head': 1, 'neck_01': 2, 'upperarm': 2, 'clavicle': 2, 'pelvis': 3, 'thigh': 3, 'foot': 4, 'ball': 4, 'calf': 0}.get(b, 2 if b.startswith('spine') else 0)
    for p in P.body.data.polygons:
        p.material_index = slot(P.dom[p.vertices[0]])
    P.blade.data.materials.clear()
    P.blade.data.materials.append(m('Preview_blade', (.35, .9, 1)))
    P.handle.data.materials.clear()
    P.handle.data.materials.append(m('Preview_handle', (.12, .16, .35)))
    bpy.ops.mesh.primitive_plane_add(size=9)
    bpy.context.object.data.materials.append(m('Preview_floor', (.55, .60, .62)))
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    s.collection.objects.link(cam)
    s.camera = cam
    return cam


def aim(cam, view):
    eye, tgt, lens = VIEWS[view]
    cam.location, cam.data.lens = Vector(eye), lens
    cam.rotation_euler = (Vector(tgt) - cam.location).to_track_quat('-Z', 'Y').to_euler()


def still(P, path, w, h):
    P.scn.render.resolution_x, P.scn.render.resolution_y = w, h
    P.scn.render.filepath = path
    bpy.ops.render.render(write_still=True)


def sheet(P, cam, name, poses, frames, w=260, h=300):
    import numpy as np
    out = np.zeros((h * len(VIEWS), w * len(frames), 4), np.float32)
    tmp = os.path.join(SHOTS, '_%s.png' % name)
    for r, view in enumerate(VIEWS):
        aim(cam, view)
        for c, f in enumerate(frames):
            P.set(poses[f])
            P.place_sword()
            still(P, tmp, w, h)
            im = bpy.data.images.load(tmp)
            px = np.empty(w * h * 4, np.float32)
            im.pixels.foreach_get(px)
            bpy.data.images.remove(im)
            y = h * (len(VIEWS) - 1 - r)
            out[y:y + h, c * w:(c + 1) * w] = px.reshape(h, w, 4)
    os.remove(tmp)
    im = bpy.data.images.new(name, w * len(frames), h * len(VIEWS))
    im.pixels.foreach_set(out.ravel())
    im.filepath_raw, im.file_format = os.path.join(SHOTS, name + '.png'), 'PNG'
    im.save()


def video(P, cam, name, poses, loop):
    """TPS と斜め前を、等速2回 → 1/4速1回の順に1本へまとめる。"""
    s = P.scn
    ad = P.rig.animation_data
    hold = [0] * 15
    order = list(range(len(poses)))
    seq = order * 2 if loop else (hold + order) * 2 + hold + [f for f in order for _ in range(4)] + hold
    ad.action = None
    act = bpy.data.actions.new('_video')
    ad.action = act
    for i, f in enumerate(seq):
        for n, m in poses[f].items():
            P.pb[n].matrix_basis = m
            for c in ('location', 'rotation_quaternion'):
                P.pb[n].keyframe_insert(c, frame=i)
        P.place_sword()
        for o in (P.handle, P.blade):
            o.rotation_mode = 'QUATERNION'
            o.keyframe_insert('location', frame=i)
            o.keyframe_insert('rotation_quaternion', frame=i)
    s.frame_start, s.frame_end = 0, len(seq) - 1
    s.render.resolution_x, s.render.resolution_y = 720, 720
    st = s.render.image_settings
    for view in ('tps', 'front34'):
        aim(cam, view)
        st.media_type = 'VIDEO'
        st.file_format = 'FFMPEG'
        s.render.ffmpeg.format, s.render.ffmpeg.codec = 'MPEG4', 'H264'
        s.render.ffmpeg.constant_rate_factor = 'HIGH'
        s.render.filepath = os.path.join(SHOTS, '%s_%s.mp4' % (name, view))
        bpy.ops.render.render(animation=True)
    st.media_type = 'IMAGE'
    st.file_format = 'PNG'
    for o in (P.handle, P.blade):
        o.animation_data_clear()
    ad.action = None
    bpy.data.actions.remove(act)


def main():
    only = [a[7:] for a in ARGS if a.startswith('--only=')]
    os.makedirs(SHOTS, exist_ok=True)
    P = Player()
    log, baked = {}, {}
    for name, anim in ANIMS.items():
        if only and name not in only:
            continue
        act, rows, poses = bake(P, name, anim)
        log[name], baked[name] = rows, (act, poses)
        step = 10 if anim.get('loop') else 1
        for r in rows[::step]:
            print('ROW', name[15:], json.dumps(r))
        if '--export' in ARGS:
            export(P, act, name, anim['keys'][-1][0])
    with open(os.path.join(ROOT, 'Logs', 'build_sword_anims.json'), 'w') as fp:
        json.dump(log, fp)
    if '--export' in ARGS:
        bpy.context.preferences.filepaths.save_version = 0
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, 'SwordAnims.blend'))
    cam = setup_render(P)
    for name, (act, poses) in baked.items():
        sheet(P, cam, name, poses, ANIMS[name]['sheet'])
        if '--video' in ARGS:
            video(P, cam, name, poses, ANIMS[name].get('loop', False))
    if '--combo' in ARGS and all(n in baked for n in COMBO):
        chain = []
        for n in COMBO:
            chain += baked[n][1][:None if n == COMBO[-1] else ANIMS[n]['chain']]
        video(P, cam, 'Combo', chain, False)
    print('ROW COMPLETE')


if __name__ == '__main__':
    main()
