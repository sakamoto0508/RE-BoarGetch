"""タイトルムービー（LS_Title_Intro / LS_Title_IdleLoop）の振り付け・カメラ・タイミングの定義と、経路の計算。

Unrealに依存しない純粋なPython。build_title_movie.py がこのモジュールを読み、地面の高さ（Trace）だけを足して
Level Sequenceへキーを書き込む。演出の調整はこのファイルの定数を変えて build を再実行する。

座標はL_Stage01（=L_Title）のワールド座標（cm）。向き（yaw）は度で、0=+X、90=+Y（北は-Y、西は-X）。
時間は秒。フレームは FPS 基準。
"""
import math

# ---------------------------------------------------------------- 共通

FPS = 30
"""Level Sequenceの表示フレームレート（fps）。キーは1フレームごとに打つ。"""

INTRO_LENGTH = 15.0
"""イントロの長さ（秒）。"""

LOOP_LENGTH = 20.0
"""背景ループの長さ（秒）。風車の羽根（4枚・90度対称）が1周期で整数回そろう長さにしてある。"""

ANIM_BLEND = 0.15
"""アニメーション区間をつなぐクロスフェードの長さ（秒）。"""

# 等倍再生のときに足が地面を後ろへ送る速さ（cm/s）。移動速度÷この値＝再生速度にすると足が滑らない。
# 値はアニメーション制作時の設計値・実測値（SourceArt/Boar/README.md、SourceArt/Player/README.md）。
FOOT_SPEED = {
    'boar_trot': 450.0,   # A_Boar_Trot 4.5m/s
    'boar_run': 675.0,    # A_Boar_Run 6.75m/s
    'boar_charge': 1000.0,  # A_Boar_Charge 10m/s
    'player_run': 435.0,  # A_Player_Run_Net（ゲームのダッシュ900cm/sで×2.069）
}

PIVOT_TURN_RATE = 150.0
"""A_Boar_PivotTurn / PivotSwing を等倍で再生したときの、Actor原点回りの旋回速度（度/秒）。"""

# アニメーションの論理名 → アセット。長さはUEから読む（ここでは持たない）。
ANIMS = {
    'boar_trot': '/Game/REBoarGetch/Animation/Boar/A_Boar_Trot',
    'boar_run': '/Game/REBoarGetch/Animation/Boar/A_Boar_Run',
    'boar_charge': '/Game/REBoarGetch/Animation/Boar/A_Boar_Charge',
    'boar_alert': '/Game/REBoarGetch/Animation/Boar/A_Boar_Alert',
    'boar_brace': '/Game/REBoarGetch/Animation/Boar/A_Boar_PivotBrace',
    'boar_turn_l': '/Game/REBoarGetch/Animation/Boar/A_Boar_PivotTurn_L',
    'boar_turn_r': '/Game/REBoarGetch/Animation/Boar/A_Boar_PivotTurn_R',
    'boar_walk': '/Game/REBoarGetch/Animation/Boar/A_Boar_Walk',
    'player_idle': '/Game/REBoarGetch/Animation/Imported/A_Player_Idle',
    'player_run': '/Game/REBoarGetch/Animation/Imported/A_Player_Run_Net',
    'player_swing': '/Game/REBoarGetch/Animation/Imported/A_Player_NetSwing',
}

# ---------------------------------------------------------------- 小さな数学


def vdir(yaw_deg):
    """yaw（度）の水平単位ベクトル。"""
    r = math.radians(yaw_deg)
    return (math.cos(r), math.sin(r))


def vadd(a, b, k=1.0):
    return (a[0] + b[0] * k, a[1] + b[1] * k)


def yaw_of(v):
    return math.degrees(math.atan2(v[1], v[0]))


def smoothstep(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3.0 - 2.0 * x)


class SpeedProfile:
    """区分線形の速度 v(t)（cm/s）を積分して進んだ距離 s(t) を返す。keys は (時刻, 速度) の昇順。"""

    def __init__(self, keys):
        self.keys = keys

    def v(self, t):
        k = self.keys
        if t <= k[0][0]:
            return k[0][1]
        for (t0, v0), (t1, v1) in zip(k, k[1:]):
            if t <= t1:
                return v0 + (v1 - v0) * (t - t0) / max(t1 - t0, 1e-6)
        return k[-1][1]

    def s(self, t):
        k = self.keys
        total = 0.0
        if t <= k[0][0]:
            return k[0][1] * (t - k[0][0])
        for (t0, v0), (t1, v1) in zip(k, k[1:]):
            if t <= t0:
                break
            te = min(t, t1)
            ve = v0 + (v1 - v0) * (te - t0) / max(t1 - t0, 1e-6)
            total += 0.5 * (v0 + ve) * (te - t0)
            if t <= t1:
                return total
        return total + k[-1][1] * (t - k[-1][0])


class Polyline:
    """Catmull-Rom曲線（通過点 points）を弧長で引けるようにしたもの。closed=True なら閉曲線。"""

    def __init__(self, points, closed=False, samples_per_seg=48):
        self.closed = closed
        pts = list(points)
        n = len(pts)
        dense = []
        segs = n if closed else n - 1
        for i in range(segs):
            p0 = pts[(i - 1) % n] if closed else pts[max(i - 1, 0)]
            p1 = pts[i % n]
            p2 = pts[(i + 1) % n] if closed else pts[min(i + 1, n - 1)]
            p3 = pts[(i + 2) % n] if closed else pts[min(i + 2, n - 1)]
            for j in range(samples_per_seg):
                u = j / samples_per_seg
                dense.append(tuple(0.5 * ((2 * p1[c]) + (-p0[c] + p2[c]) * u + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * u * u
                                          + (-p0[c] + 3 * p1[c] - 3 * p2[c] + p3[c]) * u * u * u) for c in range(2)))
        dense.append(pts[0] if closed else pts[-1])
        self.pts = dense
        self.cum = [0.0]
        for a, b in zip(dense, dense[1:]):
            self.cum.append(self.cum[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
        self.length = self.cum[-1]

    def at(self, s):
        """弧長 s の点と接線のyaw。開曲線は端の先へ直線で延長する。"""
        if self.closed:
            s %= self.length
        if s <= 0 and not self.closed:
            a, b = self.pts[0], self.pts[1]
            d = (b[0] - a[0], b[1] - a[1])
            l = math.hypot(*d)
            return vadd(a, (d[0] / l, d[1] / l), s), yaw_of(d)
        if s >= self.length and not self.closed:
            a, b = self.pts[-2], self.pts[-1]
            d = (b[0] - a[0], b[1] - a[1])
            l = math.hypot(*d)
            return vadd(b, (d[0] / l, d[1] / l), s - self.length), yaw_of(d)
        lo, hi = 0, len(self.cum) - 1
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if self.cum[mid] <= s:
                lo = mid
            else:
                hi = mid
        a, b = self.pts[lo], self.pts[hi]
        seg = max(self.cum[hi] - self.cum[lo], 1e-6)
        u = (s - self.cum[lo]) / seg
        return (a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u), yaw_of((b[0] - a[0], b[1] - a[1]))


def ellipse_points(center, rx, ry, count=24, reverse=False):
    pts = [(center[0] + rx * math.cos(2 * math.pi * i / count), center[1] + ry * math.sin(2 * math.pi * i / count)) for i in range(count)]
    return list(reversed(pts)) if reverse else pts


class Motion:
    """1体のキャラクターの、ある時間帯の動き。経路 path の上を speed で進み、yaw_override(t) があれば向きを上書きする。
    lateral(t) は進行方向の右手側への横ずれ（cm）。s0 は t0 での経路上の位置（cm）。"""

    def __init__(self, t0, t1, path, speed, s0=0.0, yaw_override=None, lateral=None):
        self.t0, self.t1, self.path, self.speed, self.s0 = t0, t1, path, speed, s0
        self.yaw_override, self.lateral = yaw_override, lateral

    def pose(self, t):
        s = self.s0 + self.speed.s(t) - self.speed.s(self.t0)
        p, yaw = self.path.at(s)
        if self.lateral:
            off = self.lateral(t)
            if off:
                p = vadd(p, vdir(yaw + 90.0), off)
                # 横ずれの変化も向きに反映する（数値微分）。
                dt = 1.0 / FPS
                s2 = self.s0 + self.speed.s(t + dt) - self.speed.s(self.t0)
                p2, yaw2 = self.path.at(s2)
                p2 = vadd(p2, vdir(yaw2 + 90.0), self.lateral(t + dt))
                if math.hypot(p2[0] - p[0], p2[1] - p[1]) > 1e-3:
                    yaw = yaw_of((p2[0] - p[0], p2[1] - p[1]))
        if self.yaw_override:
            y = self.yaw_override(t)
            if y is not None:
                yaw = y
        return p, yaw


class Actor:
    """キャラクター1体の時間軸。
    motions: 時間帯ごとの Motion。
    anims: (論理名, 開始, 終了, 再生速度, 開始位相 秒) のアニメーション区間。finalize_anims() で開始位相を埋める。
    dust: 走りの土煙を出す (開始, 終了) の区間。brakes: 踏ん張りの土煙を出す時刻。hidden: 画面から消しておく (開始, 終了) の区間。"""

    def __init__(self, key, motions, anims, dust=(), brakes=(), hidden=()):
        self.key, self.motions, self.anims = key, motions, anims
        self.dust, self.brakes, self.hidden = list(dust), list(brakes), list(hidden)

    def pose(self, t):
        for m in self.motions:
            if m.t0 <= t < m.t1:
                return m.pose(t)
        return (self.motions[-1] if t >= self.motions[-1].t0 else self.motions[0]).pose(t)


def bump(t_start, t_peak, t_end, amp):
    """t_startで0、t_peakでamp、t_endで0に戻るなめらかな山（横ずれ用）。"""
    def f(t):
        if t <= t_start or t >= t_end:
            return 0.0
        if t <= t_peak:
            return amp * smoothstep((t - t_start) / (t_peak - t_start))
        return amp * (1.0 - smoothstep((t - t_peak) / (t_end - t_peak)))
    return f


def yaw_turn(t_start, t_end, yaw_from, yaw_to):
    """t_start〜t_end で向きを yaw_from→yaw_to へ一定速度で回す（その外はNone＝経路の向き）。"""
    def f(t):
        if t < t_start or t > t_end:
            return None
        return yaw_from + (yaw_to - yaw_from) * (t - t_start) / (t_end - t_start)
    return f


def finalize_anims(segments, anim_len):
    """開始位相が None の区間を埋める。直前に同じアニメーションの区間が隙間なく続いていれば位相を引き継ぎ、
    そうでなければ0から再生する（走りの周期が区間の境目で飛ばないようにする）。"""
    out = []
    for key, t0, t1, rate, offset in segments:
        if offset is None:
            prev = out[-1] if out else None
            if prev and prev[0] == key and abs(prev[2] - t0) < 1e-6:
                offset = (prev[4] + prev[3] * (prev[2] - prev[1])) % anim_len[key]
            else:
                offset = 0.0
        out.append((key, t0, t1, rate, offset))
    return out


def phase_at(segments, t, anim_len):
    """時刻 t に再生しているアニメーション区間と、その位相（秒）。"""
    for key, t0, t1, rate, offset in segments:
        if t0 <= t < t1 or (t == t1 and (key, t0, t1, rate, offset) == segments[-1]):
            return key, (offset + rate * (t - t0)) % anim_len[key]
    raise ValueError('no animation at %.3f' % t)


def anim_event_times(segments, key, event_time, anim_len):
    """アニメーション key の位相 event_time（秒）を通過する時刻を、区間の再生速度とループを含めてすべて返す。
    足音などAnimNotifyの時刻を、Sequence上の時刻へ置き換えるのに使う。区間の終端ちょうどは次の区間に任せる。"""
    out = []
    for k, t0, t1, rate, offset in segments:
        if k != key or rate <= 0.0:
            continue
        t = t0 + ((event_time - offset) % anim_len) / rate
        while t < t1 - 1e-6:
            out.append(t)
            t += anim_len / rate
    return out


def lerp_speed_rate(avg_speed, key):
    """平均の移動速度から、足が滑らない再生速度を求める。"""
    return avg_speed / FOOT_SPEED[key]


# ---------------------------------------------------------------- 背景ループ（LS_Title_IdleLoop）

LOOP_CENTER = (100.0, 0.0)
"""追いかけっこの周回コース（楕円）の中心。タイトルカメラの正面の平らな草原。
北の研究資材の箱（750, -750）・西の池・南東の木（1650, 1000）（1900, 880）を避ける。"""

BOAR_KEYS = ('BoarHero', 'BoarNormal', 'BoarNormal2')
"""演出に出るボア（3体とも通常のボアの見た目）。BoarHero が先頭で、顔のアップ・発見・突進を受け持つ。"""

LOOP_RX, LOOP_RY = 1400.0, 650.0
"""周回コースの半径（cm）。東端はタイトルカメラの画面の右外に出て、反対側から戻ってくる。
両端の曲がりの半径（RY²/RX ≒ 3m）が、網をかわす横跳びの幅より大きくなる形にする。"""

LOOP_LAPS = 2
"""ループ1回（LOOP_LENGTH）で周回コースを回る数。整数にして、開始と終了の位置をそろえる。"""

LOOP_BOAR_GAIT = 'boar_run'
"""周回コースのボアの走り方（速さに合う A_Boar_Run）。"""

LOOP_SWING_TIME = 8.0
"""ループ内でプレイヤーが網を振り始める時刻（秒）。"""

LOOP_PLAYER_GAP0 = 600.0
"""ループ開始時の、プレイヤーと先頭ボアの経路上の距離（cm）。網を振る直前に約2mまで詰まる。"""

LOOP_DODGE_SIDESTEP = -170.0
"""網をかわすときに先頭ボアが横へ跳ぶ幅（cm、正＝進行方向の右）。カメラから遠ざかる側（左）へ跳ばせる。"""

LOOP_START_ARC = 6000.0
"""ループ開始時のプレイヤーの、周回コース上の位置（cm、楕円の東端から）。網を振る場面がカメラに近い直線に来るよう調整する。"""


def build_loop(anim_len):
    """背景ループの全キャラクター。anim_len は {論理名: 秒} 。
    全員がLOOP_LENGTHでちょうどLOOP_LAPS周し、開始と終了の位置・向き・アニメーションの位相を一致させる。"""
    T = LOOP_LENGTH
    main = Polyline(ellipse_points(LOOP_CENTER, LOOP_RX, LOOP_RY, reverse=True), closed=True)
    L = main.length * LOOP_LAPS
    swing = anim_len['player_swing']
    t_sw0, t_sw1 = LOOP_SWING_TIME, LOOP_SWING_TIME + swing
    # プレイヤー：網を振る間は止まり、それ以外は一定の速さで走る。
    p_speed = _close_lap(SpeedProfile([(0, 1.0), (t_sw0 - 0.15, 1.0), (t_sw0 + 0.05, 0.0), (t_sw1 - 0.2, 0.0), (t_sw1 + 0.15, 1.0), (T, 1.0)]), L, T)
    # 先頭ボア：網が来る直前に踏ん張って横へ跳び、すぐ走り直す。
    t_dodge = t_sw0 + 0.25
    b_speed = _close_lap(SpeedProfile([(0, 1.0), (t_dodge - 0.1, 1.0), (t_dodge + 0.15, 0.35), (t_dodge + 0.45, 0.35), (t_dodge + 0.8, 1.0), (T, 1.0)]), L, T)
    const = SpeedProfile([(0, L / T), (T, L / T)])
    gait = LOOP_BOAR_GAIT

    def run_rate(speed, key, t0, t1):
        return lerp_speed_rate((speed.s(t1) - speed.s(t0)) / (t1 - t0), key)

    lap = main.length
    hero = Actor('BoarHero', [Motion(0, T, main, b_speed, s0=LOOP_START_ARC + LOOP_PLAYER_GAP0,
                                     lateral=bump(t_dodge, t_dodge + 0.45, t_dodge + 2.0, LOOP_DODGE_SIDESTEP))],
                 [(gait, 0, t_dodge, run_rate(b_speed, gait, 0, t_dodge), 0.0),
                  ('boar_brace', t_dodge, t_dodge + 0.3, anim_len['boar_brace'] / 0.3, 0.0),
                  (gait, t_dodge + 0.3, T, run_rate(b_speed, gait, t_dodge + 0.3, T), 0.0)],
                 dust=[(0, T)], brakes=[t_dodge + 0.05])
    player = Actor('Player', [Motion(0, T, main, p_speed, s0=LOOP_START_ARC)],
                   [('player_run', 0, t_sw0, run_rate(p_speed, 'player_run', 0, t_sw0), 0.0),
                    ('player_swing', t_sw0, t_sw1, 1.0, 0.0),
                    ('player_run', t_sw1, T, run_rate(p_speed, 'player_run', t_sw1, T), 0.0)],
                   dust=[(0, t_sw0), (t_sw1, T)])
    normal2 = Actor('BoarNormal2', [Motion(0, T, main, const, s0=LOOP_START_ARC + LOOP_PLAYER_GAP0 + lap / 3.0)],
                [(gait, 0, T, run_rate(const, gait, 0, T), 0.0)], dust=[(0, T)])
    normal = Actor('BoarNormal', [Motion(0, T, main, const, s0=LOOP_START_ARC + LOOP_PLAYER_GAP0 + 2.0 * lap / 3.0)],
                   [(gait, 0, T, run_rate(const, gait, 0, T), 0.0)], dust=[(0, T)])
    actors = {a.key: a for a in (player, hero, normal2, normal)}
    for a in actors.values():
        a.anims = _close_anim_loop(a.anims, anim_len, T)
    return actors


def _close_lap(profile, L, T):
    """速度プロファイルを、T秒でちょうどLだけ進むよう一様に拡大する。"""
    k = L / profile.s(T)
    return SpeedProfile([(t, v * k) for t, v in profile.keys])


def _close_anim_loop(segments, anim_len, T):
    """位相を引き継いで埋め、最後の区間の再生速度を微調整して、ループ終了時の位相を開始時の位相にそろえる。
    最初と最後が同じ周期アニメーションのときだけ行う（再生速度の変化は数%以内）。"""
    segs = finalize_anims([s[:4] + (None if i else s[4],) for i, s in enumerate(segments)], anim_len)
    first, last = segs[0], segs[-1]
    if first[0] != last[0]:
        return segs
    length = anim_len[last[0]]
    dur = last[2] - last[1]
    cycles = (last[4] + last[3] * dur - first[4]) / length
    n = max(1, round(cycles))
    rate = (n * length + first[4] - last[4]) / dur
    return segs[:-1] + [(last[0], last[1], last[2], rate, last[4])]


# ---------------------------------------------------------------- イントロ（LS_Title_Intro）

INTRO_STOP_POINT = (300.0, 700.0)
"""CUT03で先頭ボアが立ち止まる地点。プレイヤーはこの南東に立つ。"""

INTRO_TOWARD = 45.0
"""ボアの群れが走ってくる向き（南東）。"""

INTRO_FLEE = INTRO_TOWARD - 180.0
"""プレイヤーに気付いたボアが逃げる向き（北西＝風車の方向）。左回りに180度向きを変える。"""

INTRO_PLAYER_DISTANCE = 480.0
"""立ち止まったボアからプレイヤーまでの距離（cm）。"""

HERD_WALK_SPEED = 84.0
"""群れが最初に歩いている速さ（cm/s）＝A_Boar_Walkの等倍（実測）。"""
T_HERD_GO = 1.3
"""群れが歩きからトロットに切り替える時刻（CUT01の途中で走り出す）。"""
HERD_ACCEL_TIME = 0.3
"""歩きからトロットの速さに達するまでの時間（秒）。"""
HERD_TROT_SPEED = 450.0
"""群れがトロットで走ってくる速さ（cm/s）＝A_Boar_Trotの等倍。"""

T_STOP = 5.05
"""先頭ボアが止まりきる時刻。"""
BRACE_TIME = 0.3
"""踏ん張って止まるのにかける時間（秒）。A_Boar_PivotBraceをこの長さに縮めて再生する。"""
T_ALERT = T_STOP
"""警戒（驚き）アニメーションの開始時刻。発見SEもここから。"""
T_ICON = T_STOP + 0.07
"""発見アイコンの表示開始時刻（警戒の頭の跳ね上がりに合わせる）。"""
T_TURN = 5.45
"""逃げるための旋回を始める時刻。"""
TURN_RATE_SCALE = 2.0
"""旋回アニメーションの再生速度（等倍の旋回150度/秒→300度/秒）。"""
T_PLAYER_GO = 5.75
"""プレイヤーが走り出す時刻。"""
PLAYER_ACCEL_TIME = 0.35
"""プレイヤーが走り出してから最高速に達するまでの時間（秒）。"""
PLAYER_CHASE_SPEED = 690.0
"""追いかけるプレイヤーの速さ（cm/s）。ボアの逃走675cm/sよりわずかに速く、網を振るときに約2mまで詰まる。"""
BOAR_FLEE_SPEED = 675.0
"""逃げるボアの速さ（cm/s）＝A_Boar_Runの等倍。"""
BOAR_ACCEL_TIME = 0.3
"""ボアが旋回し終えてから全力になるまでの時間（秒）。"""
T_SWING = 9.5
"""プレイヤーが網を振り始める時刻。"""
T_DODGE = 9.7
"""ボアが右へ切り返して網をかわす時刻。"""
DODGE_TURN = 75.0
"""切り返しで向きを変える角度（度、右回り）。"""
DODGE_SLOW_SPEED = 480.0
"""切り返しの瞬間に落ちる速さ（cm/s）。"""
SCATTER_STOP_TIME = 0.25
"""ほかのボアが散る前に止まるのにかける時間（秒）。"""

CUT_TIMES = [0.0, 3.0, 5.0, 6.15, 7.9, 9.45, 11.0, 12.9, INTRO_LENGTH]
"""カットの切り替え時刻（秒）。CUT01, 02, 03, 04a, 04b, 04c, 05, 06 の開始と、イントロの終わり。"""

CHARGE_START = CUT_TIMES[6]
"""CUT05（突進のワイプ）の開始時刻。"""
CHARGE_SPEED = 810.0
"""CUT05でカメラへ突っ込んでくるボアの速さ（cm/s）。A_Boar_Runを1.2倍で再生する。"""
CHARGE_CUT_DISTANCE = 110.0
"""CUT06へ切り替えるときの、ボアの体の中心からカメラまでの距離（cm）。顔で画面が埋まる近さ。"""
CHARGE_CAMERA_DISTANCE = 2100.0
"""網を振り終えたプレイヤーから、CUT05のカメラまでの距離（cm）。"""
CHARGE_YAW = INTRO_TOWARD + 10.0
"""CUT05でボアが走る向き（南東寄り）。カメラは逆向き（北西＝風車の方向）を向く。"""
CHARGE_PLAYER_SIDE = 180.0
"""CUT05でプレイヤーがカメラの横を抜ける距離（cm）。"""
HIDE_SCATTERED_AT = CUT_TIMES[4]
"""散ったボアを画面から消す時刻（カットの切り替わりで、もう画面外に出ている）。"""


def herd_speed(t_brake, t_stop):
    """群れの速さ：歩き→トロット→t_brakeから踏ん張ってt_stopで止まる。"""
    return SpeedProfile([(0, HERD_WALK_SPEED), (T_HERD_GO, HERD_WALK_SPEED), (T_HERD_GO + HERD_ACCEL_TIME, HERD_TROT_SPEED),
                         (t_brake, HERD_TROT_SPEED), (t_stop, 0.0), (LOOP_LENGTH, 0.0)])


def build_intro(anim_len, loop):
    """イントロの全キャラクターと、CUT05のカメラ位置、CUT06の開始時刻。
    CUT06（最後の約2秒）は背景ループの最後の2秒と同じ動きにし、ループの先頭へそのままつながるようにする。"""
    A = INTRO_STOP_POINT
    d_in = vdir(INTRO_TOWARD)
    perp = vdir(INTRO_TOWARD + 90.0)
    cut06 = CUT_TIMES[7]
    shift = LOOP_LENGTH - INTRO_LENGTH  # イントロの時刻 t ↔ ループの時刻 t + shift
    still = SpeedProfile([(0.0, 0.0), (LOOP_LENGTH, 0.0)])

    # ---- 先頭ボア（Hero）：南東へトロットしてAで止まり、気付いて左回りに振り向き、北西へ逃げる。
    approach = herd_speed(T_STOP - BRACE_TIME, T_STOP)
    hero_in = Polyline([vadd(A, d_in, -approach.s(T_STOP)), A])
    t_run0 = T_TURN + 180.0 / (PIVOT_TURN_RATE * TURN_RATE_SCALE)
    flee_pts = [A]
    for i in range(1, 8):  # 少し蛇行させる
        base = vadd(A, vdir(INTRO_FLEE), 320.0 * i)
        flee_pts.append(vadd(base, vdir(INTRO_FLEE + 90.0), 60.0 * math.sin(i * 1.3)))
    flee_line = Polyline(flee_pts)
    flee_speed = SpeedProfile([(t_run0, 0.0), (t_run0 + BOAR_ACCEL_TIME, BOAR_FLEE_SPEED), (T_DODGE - 0.05, BOAR_FLEE_SPEED),
                               (T_DODGE + 0.15, DODGE_SLOW_SPEED), (T_DODGE + 0.5, BOAR_FLEE_SPEED), (CHARGE_START, BOAR_FLEE_SPEED)])
    flee = Motion(t_run0, T_DODGE, flee_line, flee_speed)
    p_dodge, yaw_dodge = flee.pose(T_DODGE)
    dodge_yaw = yaw_dodge + DODGE_TURN
    dodge_line = Polyline([p_dodge, vadd(p_dodge, vdir(yaw_dodge + 25.0), 120.0), vadd(p_dodge, vdir(dodge_yaw), 600.0), vadd(p_dodge, vdir(dodge_yaw), 2400.0)])
    hero_motions = [
        Motion(0.0, T_TURN, hero_in, approach),
        Motion(T_TURN, t_run0, Polyline([A, vadd(A, d_in, 10.0)]), still, yaw_override=yaw_turn(T_TURN, t_run0, INTRO_TOWARD, INTRO_FLEE)),
        flee,
        Motion(T_DODGE, CHARGE_START, dodge_line, flee_speed, s0=0.0),
    ]

    # ---- プレイヤー：Aの南東に立ち、ボアが振り向いたら北西へ追いかけ、T_SWINGで網を振る。
    P0 = vadd(A, d_in, INTRO_PLAYER_DISTANCE)
    chase_line = Polyline([P0, vadd(P0, vdir(INTRO_FLEE), 4000.0)])
    p_speed = SpeedProfile([(0, 0.0), (T_PLAYER_GO, 0.0), (T_PLAYER_GO + PLAYER_ACCEL_TIME, PLAYER_CHASE_SPEED), (T_SWING - 0.1, PLAYER_CHASE_SPEED),
                            (T_SWING + 0.15, 0.0), (LOOP_LENGTH, 0.0)])
    chase = Motion(0.0, CHARGE_START, chase_line, p_speed, yaw_override=lambda t: INTRO_FLEE)
    p_stop, _ = chase.pose(CHARGE_START)

    # ---- CUT05：網を逃れたボアがカメラへ突っ込み、その後ろをプレイヤーが追う。
    cam5 = vadd(p_stop, vdir(CHARGE_YAW), CHARGE_CAMERA_DISTANCE)
    t_pass = cut06 + CHARGE_CUT_DISTANCE / CHARGE_SPEED  # ボアの中心がカメラに達する（はずの）時刻
    charge_start = vadd(cam5, vdir(CHARGE_YAW), -CHARGE_SPEED * (t_pass - CHARGE_START))
    charge_line = Polyline([charge_start, cam5])
    hero_motions.append(Motion(CHARGE_START, cut06, charge_line, SpeedProfile([(0.0, CHARGE_SPEED), (LOOP_LENGTH, CHARGE_SPEED)])))
    player_target = vadd(cam5, vdir(CHARGE_YAW + 90.0), CHARGE_PLAYER_SIDE)
    player_line = Polyline([p_stop, vadd(p_stop, (player_target[0] - p_stop[0], player_target[1] - p_stop[1]), 1.3)])
    player_motions = [chase, Motion(CHARGE_START, cut06, player_line, SpeedProfile([(0.0, PLAYER_CHASE_SPEED), (LOOP_LENGTH, PLAYER_CHASE_SPEED)]))]

    swing_rate = anim_len['player_swing'] / (CHARGE_START - T_SWING)
    hero = Actor('BoarHero', hero_motions,
                 [('boar_walk', 0.0, T_HERD_GO + HERD_ACCEL_TIME / 2, 1.0, None),
                  ('boar_trot', T_HERD_GO + HERD_ACCEL_TIME / 2, T_STOP - BRACE_TIME, 1.0, None),
                  ('boar_brace', T_STOP - BRACE_TIME, T_ALERT, anim_len['boar_brace'] / BRACE_TIME, None),
                  ('boar_alert', T_ALERT, T_TURN, anim_len['boar_alert'] / (T_TURN - T_ALERT), None),
                  ('boar_turn_l', T_TURN, t_run0, TURN_RATE_SCALE, None),
                  ('boar_run', t_run0, T_DODGE, 1.0, None),
                  ('boar_brace', T_DODGE, T_DODGE + BRACE_TIME, anim_len['boar_brace'] / BRACE_TIME, None),
                  ('boar_run', T_DODGE + BRACE_TIME, CHARGE_START, 1.0, None),
                  ('boar_run', CHARGE_START, cut06, CHARGE_SPEED / FOOT_SPEED['boar_run'], None)],
                 dust=[(T_HERD_GO + HERD_ACCEL_TIME, T_STOP - BRACE_TIME), (t_run0 + 0.15, T_DODGE), (T_DODGE + BRACE_TIME, CHARGE_START), (CHARGE_START, cut06)],
                 brakes=[T_STOP - BRACE_TIME + 0.05, T_DODGE + 0.03])
    player = Actor('Player', player_motions,
                   [('player_idle', 0.0, T_PLAYER_GO, 1.0, None),
                    ('player_run', T_PLAYER_GO, T_SWING, PLAYER_CHASE_SPEED / FOOT_SPEED['player_run'], None),
                    ('player_swing', T_SWING, CHARGE_START, swing_rate, None),
                    ('player_run', CHARGE_START, cut06, PLAYER_CHASE_SPEED / FOOT_SPEED['player_run'], None)],
                   dust=[(T_PLAYER_GO + 0.2, T_SWING), (CHARGE_START, cut06)])

    # ---- ほかのボア：群れの一部としてトロットし、プレイヤーに気付いて別々の方向へ散る。
    spec = {  # key: (横のずれ cm（＋＝南西側）, 前後のずれ cm, 散る向き, 散り始めの遅れ 秒)
        'BoarNormal': (300.0, -220.0, INTRO_TOWARD + 150.0, 0.25),
        'BoarNormal2': (-280.0, 120.0, INTRO_TOWARD - 95.0, 0.1),
    }
    actors = {'Player': player, 'BoarHero': hero}
    for key, (side, ahead, scatter_yaw, delay) in spec.items():
        stop = vadd(vadd(A, perp, side), d_in, ahead)
        t_turn = T_STOP + delay
        turn = _wrap(scatter_yaw - INTRO_TOWARD)
        t_go = t_turn + abs(turn) / (PIVOT_TURN_RATE * TURN_RATE_SCALE)
        sp_in = herd_speed(t_turn - SCATTER_STOP_TIME, t_turn)
        line_in = Polyline([vadd(stop, d_in, -sp_in.s(t_turn)), stop])
        # 画面から消したあとは止めておく（見えない所で丘や柵を登らせない）。
        sp_out = SpeedProfile([(t_go, 0.0), (t_go + BOAR_ACCEL_TIME, BOAR_FLEE_SPEED), (HIDE_SCATTERED_AT, BOAR_FLEE_SPEED),
                               (HIDE_SCATTERED_AT + 1.0 / FPS, 0.0), (LOOP_LENGTH, 0.0)])
        motions = [Motion(0.0, t_turn, line_in, sp_in),
                   Motion(t_turn, t_go, Polyline([stop, vadd(stop, vdir(scatter_yaw), 5.0)]), still,
                          yaw_override=yaw_turn(t_turn, t_go, INTRO_TOWARD, INTRO_TOWARD + turn)),
                   Motion(t_go, cut06, Polyline([stop, vadd(stop, vdir(scatter_yaw), 4000.0)]), sp_out)]
        anims = [('boar_walk', 0.0, T_HERD_GO + HERD_ACCEL_TIME / 2, 1.0, None),
                 ('boar_trot', T_HERD_GO + HERD_ACCEL_TIME / 2, t_turn - SCATTER_STOP_TIME, 1.0, None),
                 ('boar_brace', t_turn - SCATTER_STOP_TIME, t_turn, anim_len['boar_brace'] / SCATTER_STOP_TIME, None),
                 ('boar_turn_l' if turn < 0 else 'boar_turn_r', t_turn, t_go, TURN_RATE_SCALE, None),
                 ('boar_run', t_go, cut06, 1.0, None)]
        actors[key] = Actor(key, motions, anims, dust=[(T_HERD_GO + HERD_ACCEL_TIME, t_turn - SCATTER_STOP_TIME), (t_go + 0.15, HIDE_SCATTERED_AT)],
                            brakes=[t_turn - SCATTER_STOP_TIME + 0.05], hidden=[(HIDE_SCATTERED_AT, cut06)])

    # ---- CUT06：背景ループの最後の部分をそのまま再生する（同じActorなので、ループの先頭へ切れ目なくつながる）。
    for key, la in loop.items():
        a = actors[key]
        a.anims = finalize_anims(a.anims, anim_len)
        a.motions.append(_ShiftedMotion(la, cut06, INTRO_LENGTH + 1.0, shift))
        a.anims = a.anims + _shift_segments(la.anims, cut06 + shift, LOOP_LENGTH, -shift)
        a.dust = [(t0, min(t1, cut06)) for t0, t1 in a.dust if t0 < cut06] + [(max(t0 - shift, cut06), t1 - shift) for t0, t1 in la.dust if t1 - shift > cut06]
        a.brakes = [t for t in a.brakes if t < cut06] + [t - shift for t in la.brakes if cut06 <= t - shift < INTRO_LENGTH]
    return actors, cut06, cam5


class _ShiftedMotion(Motion):
    """別の Actor（背景ループ）の動きを、時刻をずらして再生する。"""

    def __init__(self, src, t0, t1, shift):
        self.src, self.t0, self.t1, self.shift = src, t0, t1, shift

    def pose(self, t):
        return self.src.pose(t + self.shift)


def _shift_segments(segments, t_from, t_to, shift):
    """アニメーション区間を [t_from, t_to] で切り出して shift だけ時刻をずらす。切った先頭は位相を進めておく。"""
    out = []
    for key, t0, t1, rate, offset in segments:
        if t1 <= t_from or t0 >= t_to:
            continue
        a = max(t0, t_from)
        out.append((key, a + shift, min(t1, t_to) + shift, rate, offset + rate * (a - t0)))
    return out


def _wrap(a):
    while a > 180.0:
        a -= 360.0
    while a < -180.0:
        a += 360.0
    return a


# ---------------------------------------------------------------- カメラ

CAMERA_FOCAL = {
    # カメラ名: 焦点距離(mm)。位置と向きは camera_shots() で時刻ごとに計算する。
    'CUT01_Establish': 18.0,
    'CUT02_RunAlong': 20.0,
    'CUT03_Discover': 26.0,
    'CUT04a_Follow': 24.0,
    'CUT04b_Side': 26.0,
    'CUT04c_NearMiss': 20.0,
    'CUT05_Wipe': 18.0,
    'CUT06_Title': 20.0,
}

CUT01_CRANE = (((3300.0, 3300.0, 2600.0), (-900.0, -2400.0, 200.0)), ((1650.0, 1150.0, 650.0), (-550.0, -1150.0, 120.0)))
"""CUT01のクレーンダウン（開始の位置・注視点, 終了の位置・注視点）。Zは地面からではなくワールドの高さ。
経路の下にステージ手前の木（松2本・広葉樹1本、梢の高さ約750～1360cm）があるので、終点はその内側に置く。"""
CUT01_DESCENT_POWER = 2.5
"""CUT01で高さだけを遅れて下げる度合い（水平の進み具合のこの乗で下がる）。木の上を通る間は梢より高く保つ。"""

CUT06_CAMERA = ((1400.0, 1200.0, 360.0), (-528.0, -1098.0, 150.0))
"""タイトル表示とループのカメラ（位置, 注視点、ワールド座標）。南東の木が画面に入らない位置（エディタで候補を撮り比べて決めた）。
4度見下ろし、上半分は空・風車（左）・研究施設（右）、下半分で追いかけっこが回る。"""

LOOP_CAMERA_SWAY = (60.0, 18.0)
"""ループカメラのゆっくりした揺れ（横cm, 縦cm）。周期はループの長さと同じなので継ぎ目は出ない。"""


def camera_shots(actors, cut06, cam5):
    """イントロのカメラ (名前, 開始, 終了, pose(t, g)) の並びと、ループのカメラ pose(τ, g)。
    pose は (位置xyz, 注視点xyz) を返す。g(xy) はその地点の地面の高さ。"""
    hero, player = actors['BoarHero'], actors['Player']
    A = INTRO_STOP_POINT
    c = CUT_TIMES

    def lerp3(a, b, u):
        return tuple(a[i] + (b[i] - a[i]) * u for i in range(3))

    def establish(t, g):
        u = smoothstep((t - c[0]) / (c[1] - c[0]))
        (p0, l0), (p1, l1) = CUT01_CRANE
        pos = lerp3(p0, p1, u)
        z = p0[2] + (p1[2] - p0[2]) * u ** CUT01_DESCENT_POWER
        return (pos[0], pos[1], z), lerp3(l0, l1, u)

    herd = [actors[k] for k in BOAR_KEYS]

    def run_along(t, g):
        # 群れ全体の中心と並走する。横から見て、手前から奥まで3体のボアが入る距離。
        ps = [a.pose(t)[0] for a in herd]
        mid = (sum(p[0] for p in ps) / len(ps), sum(p[1] for p in ps) / len(ps))
        pos = vadd(vadd(mid, vdir(INTRO_TOWARD + 90.0), 900.0), vdir(INTRO_TOWARD), -100.0 + 60.0 * (t - c[1]))
        look = vadd(mid, vdir(INTRO_TOWARD), 120.0)
        return (pos[0], pos[1], g(pos) + 90.0), (look[0], look[1], g(look) + 40.0)

    def discover(t, g):
        # 顔と、頭の上に出る「！」が両方入る距離・高さ。
        pos = vadd(vadd(A, vdir(INTRO_TOWARD), 330.0), vdir(INTRO_TOWARD + 90.0), 110.0)
        pos = vadd(pos, vdir(INTRO_TOWARD), -15.0 * (t - c[2]))
        look = vadd(A, vdir(INTRO_TOWARD), 30.0)
        return (pos[0], pos[1], g(pos) + 75.0), (look[0], look[1], g(look) + 100.0)

    def follow(t, g):
        p, _ = player.pose(t)
        h, _ = hero.pose(t)
        pos = vadd(vadd(p, vdir(INTRO_FLEE), -330.0), vdir(INTRO_FLEE + 90.0), 70.0)
        look = ((p[0] + h[0]) / 2, (p[1] + h[1]) / 2)
        return (pos[0], pos[1], g(pos) + 150.0), (look[0], look[1], g(look) + 70.0)

    def side(t, g):
        p, _ = player.pose(t)
        h, _ = hero.pose(t)
        mid = ((p[0] + h[0]) / 2, (p[1] + h[1]) / 2)
        pos = vadd(vadd(mid, vdir(INTRO_FLEE), -380.0), vdir(INTRO_FLEE - 90.0), 430.0)
        look = vadd(mid, vdir(INTRO_FLEE), 120.0)
        return (pos[0], pos[1], g(pos) + 75.0), (look[0], look[1], g(look) + 55.0)

    p_dodge = hero.pose(T_DODGE)[0]

    def near_miss(t, g):
        pos = vadd(p_dodge, vdir(INTRO_FLEE), 400.0 - 30.0 * (t - c[5]))
        pos = vadd(pos, vdir(INTRO_FLEE + 90.0), 40.0)
        look = vadd(p_dodge, vdir(INTRO_FLEE), -90.0)
        return (pos[0], pos[1], g(pos) + 52.0), (look[0], look[1], g(look) + 70.0)

    def wipe(t, g):
        look = vadd(cam5, vdir(CHARGE_YAW + 180.0 - 4.0), 1000.0)
        return (cam5[0], cam5[1], g(cam5) + 45.0), (look[0], look[1], g(look) + 80.0)

    def title(tau, g):
        ph = 2.0 * math.pi * tau / LOOP_LENGTH
        p, l = CUT06_CAMERA
        side_v = vdir(yaw_of((l[0] - p[0], l[1] - p[1])) + 90.0)
        dx, dz = LOOP_CAMERA_SWAY[0] * math.sin(ph), LOOP_CAMERA_SWAY[1] * math.sin(2.0 * ph)
        return (p[0] + side_v[0] * dx, p[1] + side_v[1] * dx, p[2] + dz), l

    shots = [('CUT01_Establish', c[0], c[1], establish), ('CUT02_RunAlong', c[1], c[2], run_along), ('CUT03_Discover', c[2], c[3], discover),
             ('CUT04a_Follow', c[3], c[4], follow), ('CUT04b_Side', c[4], c[5], side), ('CUT04c_NearMiss', c[5], c[6], near_miss),
             ('CUT05_Wipe', c[6], cut06, wipe),
             ('CUT06_Title', cut06, INTRO_LENGTH, lambda t, g: title(t + LOOP_LENGTH - INTRO_LENGTH, g))]
    return shots, title


# ---------------------------------------------------------------- 発見アイコン（ゲームの FBoarDiscoveryIconCurve と同じ式）

ICON_TIMELINE = dict(pop_end=0.10, settle_end=0.24, fade_start=0.62, duration=0.80, start_scale=0.5, pop_scale=1.3, end_scale=0.6,
                     pop_rise=6.0, settle_cycles=0.75)
"""BP_NormalBoarのDiscoveryIconComponent.Timeline（既定値）と同じ時間配分。"""

ICON_HEIGHT = 40.0
"""等倍時のアイコン画像全体の高さ（cm）。ゲームのIconHeightと同じ。"""
ICON_ASPECT = 0.5
"""アイコン画像の幅÷高さ。ゲームのIconAspectRatioと同じ。"""
ICON_HEAD_OFFSET = 20.0
"""頭頂からアイコン下端までの高さ（cm）。ゲームのHeadTopOffsetと同じ。"""


def icon_board_half():
    tl = ICON_TIMELINE
    mx = max(tl['pop_scale'], tl['start_scale'], 1.0, tl['end_scale'])
    return 0.5 * max(ICON_HEIGHT * mx + tl['pop_rise'], ICON_HEIGHT * ICON_ASPECT * mx, 1.0)


def icon_pose(e):
    """表示開始から e 秒の (表示中か, IconRect(u0,v0,u1,v1), 不透明度)。"""
    tl = ICON_TIMELINE
    if e < 0 or e >= tl['duration']:
        return False, (0.5, 1.0, 0.5, 1.0), 0.0
    scale, rise, op = 1.0, tl['pop_rise'], 1.0
    if e < tl['pop_end']:
        a = e / tl['pop_end']
        eased = 1 - (1 - a) ** 2
        scale = tl['start_scale'] + (tl['pop_scale'] - tl['start_scale']) * eased
        rise = tl['pop_rise'] * eased
    elif e < tl['settle_end']:
        a = (e - tl['pop_end']) / (tl['settle_end'] - tl['pop_end'])
        scale = 1 + (tl['pop_scale'] - 1) * math.cos(a * 2 * math.pi * tl['settle_cycles']) * (1 - a) ** 2
    elif e >= tl['fade_start']:
        a = (e - tl['fade_start']) / (tl['duration'] - tl['fade_start'])
        scale = 1 + (tl['end_scale'] - 1) * a * a
        op = 1 - a
    board = max(2 * icon_board_half(), 1.0)
    h = ICON_HEIGHT * scale / board
    w = ICON_HEIGHT * ICON_ASPECT * scale / board
    v1 = 1 - rise / board
    return True, (0.5 - 0.5 * w, v1 - h, 0.5 + 0.5 * w, v1), op
