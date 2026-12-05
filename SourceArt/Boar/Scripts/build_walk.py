"""A_Boar_Walk：徘徊の常歩（なみあし）ループ。Normalの徘徊速度 150cm/s（BaseWalkSpeed）を等倍で足滑り0。
元のA_Boar_Walk_Fixed（Meshy原本の補正版）は等倍で蹄が約84cm/sしか進まず、BlendSpaceで1.786倍に速めて使っていた。
さらに接地の直後に蹄が体に対して止まる瞬間があり、その間は地面の上を体と一緒に前へ滑っていた。
ここでは立脚中の蹄を一定速度で後方へ流す。歩幅（立脚中に蹄が動く距離）は脚の届く範囲（速歩と同程度の約0.46m）に収める。
歩容は側対歩順の常歩（後左→前左→後右→前右）で、常に2〜3本が接地する。
Run: blender -b --python build_walk.py [-- --sheet]"""
import sys; sys.path.append('C:/UnrealGames/REBoarGetch/SourceArt/Boar/Scripts')
from boar_motion import *
S = lambda u, p=0.0: math.sin(2 * math.pi * (u - p))
C = lambda u, p=0.0: math.cos(2 * math.pi * (u - p))
P = dict(
    frames=28, speed=1.5, duty=0.60,
    phase={'HL': 0.0, 'FL': 0.25, 'HR': 0.5, 'FR': 0.75},
    reach_f=-0.10, reach_h=-0.10, lift_f=0.055, lift_h=0.045, narrow=0.008,
    hoof_curl=60, pastern_curl=30, toe_push=10, height=-0.012,
    # 後脚の着地ごとに腰が少し沈む（1周期に2回）。
    bob=lambda u: 0.006 * C(2 * u, 0.1),
    pitch=lambda u: 0.6 * S(2 * u, 0.2),
    roll=lambda u: 1.0 * S(u, 0.1),
    chest=lambda u: 0.6 * S(2 * u, 0.35),
    # 前脚の着地に合わせて頭がうなずく。
    head=lambda u: 2.0 - 2.0 * S(2 * u, 0.3),
    head_yaw=lambda u: 2.0 * S(u, 0.2),
    tail=lambda u, i: (4 if i == 0 else 1) + 3 * S(u, i * 0.15),
)
reset()
b = Boar()
rep, stride = build_loop(b, 'A_Boar_Walk', P)
print('STRIDE', stride)
rep.save({'speed': P['speed']})
b.export('A_Boar_Walk', P['frames'])
if '--sheet' in sys.argv:
    setup_preview(b)
    contact_sheet(b, 'A_Boar_Walk', [0, 4, 8, 12, 16, 20, 24, 28], views=('side',), cols=4)
bpy.ops.wm.save_as_mainfile(filepath=ROOT + 'Blend/A_Boar_Walk.blend')
