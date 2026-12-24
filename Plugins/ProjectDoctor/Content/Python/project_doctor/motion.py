"""モーションの解析。Unrealに依存しないので、エディタなしでテストできる。

単位は cm / 度 / 秒、Zが上。回転は (x, y, z, w)、位置は (x, y, z) のタプル。
"""
import math
import re
from dataclasses import dataclass, field
from statistics import median

WARNING, INFO = "警告", "情報"


@dataclass(frozen=True)
class Limits:
    """初期値は仮の値。良いと判断したモーションを先に検査し、警告が出すぎないように調整する。"""
    pop_degrees: float = 6.0          # 前後フレームの中間姿勢からの最小のズレ
    pop_ratio: float = 4.0            # 周辺フレームの中央値に対する倍率
    loop_degrees: float = 3.0
    loop_distance: float = 2.0
    loop_speed: float = 180.0         # 継ぎ目での回転速度の差 (度/秒)
    contact_height: float = 3.0
    contact_speed: float = 100.0      # これより速い足は振り足とみなす (cm/秒)
    contact_vertical_speed: float = 40.0
    contact_seconds: float = 0.1
    slide_distance: float = 3.0
    root_pop_distance: float = 5.0


@dataclass
class Motion:
    name: str
    times: list
    rotations: dict                                  # ボーン名 -> ローカル回転の列
    translations: dict                               # ボーン名 -> ローカル位置の列
    root: list                                       # ルートボーンの位置の列
    root_bone: str = ""
    feet: dict = field(default_factory=dict)         # ボーン名 -> コンポーネント空間の位置の列
    is_loop: bool = False
    path: str = ""                                   # 同じ名前のコピーを見分けるため


@dataclass(frozen=True)
class Issue:
    severity: str
    category: str
    start: int
    end: int
    message: str

    @property
    def frames(self):
        return f"{self.start}F" if self.start == self.end else f"{self.start}-{self.end}F"


# ---- 名前からの判定 ----

_LOOP_WORDS = {"idle", "walk", "run", "trot", "gallop", "jog", "sprint", "strafe", "fly", "swim", "hover", "loop"}
_ONE_SHOT_WORDS = {"start", "stop", "end", "turn", "attack", "hit", "jump", "land", "death", "dodge", "roll", "to", "recover"}
_FOOT_WORDS = ("toe", "ball", "hoof", "paw", "foot", "ankle")  # 前にあるものほど接地点に近い


def split_words(name):
    return [w.lower() for w in re.findall(r"[A-Z]+(?![a-z])|[A-Z]?[a-z]+|\d+", name)]


def looks_like_loop(name):
    words = set(split_words(name))
    return "loop" in words or bool(words & _LOOP_WORDS) and not words & _ONE_SHOT_WORDS


def find_feet(bones):
    """足ごとに1本、最も接地点に近いボーンを選ぶ。四足にも使える。"""
    best = {}
    for bone in bones:
        lower = bone.lower()
        if is_helper(bone) or "eye" in lower:  # eyeballを足のballと間違えない
            continue
        for rank, word in enumerate(_FOOT_WORDS):
            if word in lower:
                # foot_front_l と toe_front_l を、同じ「front_l」の足とみなす
                limb = re.sub(r"[^a-z]", "", lower.replace(word, ""))
                if limb not in best or rank < best[limb][0]:
                    best[limb] = (rank, bone)
                break
    return [bone for _, bone in best.values()]


def is_helper(bone):
    """IK用や仮想ボーンは見た目に直接出ない。"""
    lower = bone.lower()
    return lower.startswith(("ik_", "vb ", "vb_")) or "_ik" in lower


# ---- 計算 ----

def _relative(a, b):
    """aから見たbの回転 (aの共役 * b)。"""
    ax, ay, az, aw = -a[0], -a[1], -a[2], a[3]
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def angle(a, b):
    x, y, z, w = _relative(a, b)
    return math.degrees(2.0 * math.atan2(math.sqrt(x * x + y * y + z * z), abs(w)))


def _middle(a, b):
    sign = 1.0 if sum(p * q for p, q in zip(a, b)) >= 0.0 else -1.0  # q と -q は同じ回転
    m = [p + sign * q for p, q in zip(a, b)]
    length = math.sqrt(sum(v * v for v in m)) or 1.0
    return tuple(v / length for v in m)


def _angular_velocity(a, b, dt):
    x, y, z, w = _relative(a, b)
    if w < 0.0:
        x, y, z, w = -x, -y, -z, -w
    length = math.sqrt(x * x + y * y + z * z)
    if length < 1e-9:
        return 0.0, 0.0, 0.0
    scale = math.degrees(2.0 * math.atan2(length, w)) / dt / length
    return x * scale, y * scale, z * scale


def find_outliers(values, minimum, ratio, radius=5):
    """周辺から浮いた値の区間を返す。絶対値だけで切ると、速い攻撃まで拾ってしまう。"""
    flags = [False] * len(values)
    for i in range(1, len(values) - 1):
        if values[i] < minimum:
            continue
        # 隣のフレームは同じ異常の影響を受けるので、比較に使わない
        around = [values[n] for n in range(max(1, i - radius), min(len(values) - 1, i + radius + 1)) if abs(n - i) > 1]
        flags[i] = values[i] >= (median(around) if around else 0.0) * ratio
    return _runs(flags)


def _runs(flags):
    runs, start = [], None
    for i, flag in enumerate([*flags, False]):
        if flag and start is None:
            start = i
        elif not flag and start is not None:
            runs.append((start, i - 1))
            start = None
    return runs


# ---- 検査 ----

def analyze(motion, limits=Limits()):
    if len(motion.times) < 3:
        return [Issue(INFO, "対象外", 0, max(len(motion.times) - 1, 0), "3フレーム未満なので検査できません。")]
    issues = _check_pops(motion, limits) + _check_root(motion, limits)
    if motion.is_loop:
        issues += _check_loop(motion, limits)
    issues += _check_feet(motion, limits)
    return sorted(issues, key=lambda i: (i.severity != WARNING, i.start, i.category))


def _check_pops(motion, limits):
    issues = []
    for bone, q in motion.rotations.items():
        deviation = [0.0] * len(q)
        for i in range(1, len(q) - 1):
            deviation[i] = angle(q[i], _middle(q[i - 1], q[i + 1]))
        for start, end in find_outliers(deviation, limits.pop_degrees, limits.pop_ratio):
            peak = max(deviation[start:end + 1])
            issues.append(Issue(WARNING, "関節の跳ね", start, end, f"{bone}の回転が前後の流れから最大{peak:.1f}度外れています。"))
    return issues


def _check_root(motion, limits):
    p, last = motion.root, len(motion.root) - 1
    path = sum(math.dist(p[i], p[i + 1]) for i in range(last))
    net = [b - a for a, b in zip(p[0], p[last])]
    duration = motion.times[last] - motion.times[0]
    issues = [Issue(INFO, "ルート移動", 0, last,
                    f"水平{math.hypot(net[0], net[1]):.0f}cm、上下{net[2]:+.0f}cm、平均{path / duration:.0f}cm/秒")]
    deviation = [0.0] * len(p)
    for i in range(1, last):
        deviation[i] = math.dist(p[i], [(a + b) / 2 for a, b in zip(p[i - 1], p[i + 1])])
    for start, end in find_outliers(deviation, limits.root_pop_distance, limits.pop_ratio):
        peak = max(deviation[start:end + 1])
        issues.append(Issue(WARNING, "ルートの飛び", start, end, f"ルートの位置が前後の流れから最大{peak:.1f}cm外れています。"))
    return issues


def _check_loop(motion, limits):
    t, last = motion.times, len(motion.times) - 1

    def report(label, values, limit, unit, digits):
        found = sorted(((v, b) for b, v in values.items() if v > limit), reverse=True)
        if not found:
            return []
        worst = ", ".join(f"{b} {v:.{digits}f}{unit}" for v, b in found[:3])
        return [Issue(WARNING, "ループの継ぎ目", last, last, f"{label} ({len(found)}本): {worst}")]

    pose = {b: angle(q[last], q[0]) for b, q in motion.rotations.items()}
    # ルートは移動して当然なので、位置の比較から外す
    place = {b: math.dist(p[last], p[0]) for b, p in motion.translations.items() if b != motion.root_bone}
    speed = {b: math.dist(_angular_velocity(q[0], q[1], t[1] - t[0]),
                          _angular_velocity(q[last - 1], q[last], t[last] - t[last - 1]))
             for b, q in motion.rotations.items()}
    return (report("終端と先頭で向きが違います", pose, limits.loop_degrees, "度", 1)
            + report("終端と先頭で位置が違います", place, limits.loop_distance, "cm", 1)
            + report("継ぎ目で回転速度が急変します", speed, limits.loop_speed, "度/秒", 0))


def _velocity(p, t, i):
    a, b = max(i - 1, 0), min(i + 1, len(p) - 1)
    return [(y - x) / (t[b] - t[a]) for x, y in zip(p[a], p[b])]


def _check_feet(motion, limits):
    if not motion.feet:
        return []
    t = motion.times
    heights = sorted(p[2] for track in motion.feet.values() for p in track)
    ground = heights[int((len(heights) - 1) * 0.05)]  # 最小値だと、1フレームのめり込みで地面が下がる

    issues, shift = [], (0.0, 0.0)
    in_place = math.dist(motion.root[0][:2], motion.root[-1][:2]) < 5.0
    if motion.is_loop and in_place:
        shift = _estimate_ground_velocity(motion, ground, limits)
        speed = math.hypot(*shift)
        if speed > 0.0:
            issues.append(Issue(INFO, "移動速度の目安", 0, len(t) - 1,
                                f"約{speed:.0f}cm/秒で動かすと、接地中の足が最も滑りにくくなります。足滑りはこの速度を前提に判定しています。"))

    for bone, track in motion.feet.items():
        p = [(x + shift[0] * t[i], y + shift[1] * t[i], z) for i, (x, y, z) in enumerate(track)]
        contact = []
        for i in range(len(p)):
            vx, vy, vz = _velocity(p, t, i)
            contact.append(p[i][2] <= ground + limits.contact_height and abs(vz) <= limits.contact_vertical_speed
                           and math.hypot(vx, vy) <= limits.contact_speed)
        for first, end in _runs(contact):
            # 着地直前と離地直後の動きを、滑りに数えない
            first += first > 0
            end -= end < len(p) - 1
            if end <= first or t[end] - t[first] < limits.contact_seconds:
                continue
            distance = max(math.dist(p[first][:2], q[:2]) for q in p[first:end + 1])
            if distance >= limits.slide_distance:
                issues.append(Issue(WARNING, "足滑り", first, end, f"{bone}が接地中に{distance:.1f}cm滑っています。"))
    return issues


def _estimate_ground_velocity(motion, ground, limits):
    """その場で足踏みするモーションで、接地中の足が流れる速度の逆を求める。"""
    samples = []
    for p in motion.feet.values():
        for i in range(len(p)):
            vx, vy, vz = _velocity(p, motion.times, i)
            if p[i][2] <= ground + limits.contact_height and abs(vz) <= limits.contact_vertical_speed:
                samples.append((vx, vy))
    if not samples:
        return 0.0, 0.0
    # 平均ではなく中央値を使う。逆向きに速く動く振り足が少し混ざっても、ほとんど影響を受けない
    velocity = -median(s[0] for s in samples), -median(s[1] for s in samples)
    return velocity if math.hypot(*velocity) >= 10.0 else (0.0, 0.0)
