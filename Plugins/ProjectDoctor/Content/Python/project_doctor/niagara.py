"""NiagaraToolsetsが返すJSONを読み取り、判定する。Unrealに依存しない。"""
import re
from dataclasses import dataclass, field

from .expression import evaluate

ERROR, WARNING, INFO = "エラー", "警告", "情報"


@dataclass(frozen=True)
class Limits:
    """初期値は仮の値。対象機種でNiagara Debuggerなどを使って測り、プロジェクトに合わせて決める。"""
    particles: int = 300
    seconds: float = 3.0
    delay_frames: int = 2     # 60fps換算
    materials: int = 4


@dataclass
class Renderer:
    kind: str                 # sprite / mesh / other
    material: str = ""
    problem: str = ""         # マテリアルかメッシュの不備。なければ空
    casts_shadow: bool = False


@dataclass
class Emitter:
    name: str
    modules: list = field(default_factory=list)      # GetEmitterInputValuesのreturnValue
    properties: dict = field(default_factory=dict)   # GetEmitterDataのpropertyValues
    renderers: list = field(default_factory=list)


@dataclass
class System:
    name: str
    path: str
    emitters: list = field(default_factory=list)
    user_variables: list = field(default_factory=list)  # 読み取れなければNone
    has_effect_type: bool = True
    warmup_seconds: float = 0.0
    unread: list = field(default_factory=list)       # 読み取れなかった項目
    modules: list = field(default_factory=list)      # システム側 (SystemUpdateScript) の入力値


@dataclass(frozen=True)
class Issue:
    severity: str
    target: str
    message: str


@dataclass
class Result:
    system: System
    is_loop: bool
    summary: str
    issues: list


_AMBIENT_WORDS = {"loop", "aura", "fire", "flame", "ambient", "idle", "orbit", "trail", "smoke", "rain", "snow", "fog", "twinkle", "sparkle"}


def looks_ambient(name):
    words = {w.lower() for w in re.findall(r"[A-Z]+(?![a-z])|[A-Z]?[a-z]+", name)}
    return bool(words & _AMBIENT_WORDS)


# ---- 値の読み取り ----

def user_defaults(variables):
    """数値のUser Parameterの初期値。"""
    result = {}
    for v in variables or []:
        value = ((v.get("defaultValue") or {}).get("value") or {})
        number = value.get("value") if isinstance(value, dict) else None
        if isinstance(number, (int, float)) and not isinstance(number, bool):
            result[v.get("name", "")] = float(number)
    return result


def value_range(data, defaults):
    """入力値が取りうる (最小, 最大)。動的入力など、求められないものはNone。"""
    value = (data or {}).get("value")
    if not isinstance(value, dict):
        return None
    if isinstance(value.get("value"), (int, float)):
        return float(value["value"]), float(value["value"])
    if "hlslExpression" in value:
        return evaluate(value["hlslExpression"], defaults)
    linked = (value.get("linkedVariable") or {}).get("name")
    return (defaults[linked], defaults[linked]) if linked in defaults else None


def find_inputs(emitter, module, name):
    """同じモジュールを複数置くと、名前の末尾に番号が付く (SpawnRate001など)。"""
    pattern = re.compile(rf"{module}\d*$")
    return [i.get("value") for m in emitter.modules if pattern.match(m.get("moduleName", ""))
            for i in m.get("inputs", []) if i.get("name") == name]


def _largest(values, defaults):
    """最大値の合計用。(合計, すべて計算できたか) を返す。"""
    ranges = [value_range(v, defaults) for v in values]
    return sum(r[1] for r in ranges if r), all(r is not None for r in ranges)


def _enum(owner, module, name):
    for data in find_inputs(owner, module, name):
        value = ((data or {}).get("value") or {}).get("enumName", "")
        if value:
            return value.rsplit("::", 1)[-1]
    return ""


def _life_cycle(emitter, system):
    """ループの設定を持つ側の (持ち主, モジュール名)。Life Cycle ModeがSystemなら、エミッター側の値は使われない。"""
    if (_enum(emitter, "EmitterState", "Life Cycle Mode") == "NewEnumerator0"  # NewEnumerator0がSystem
            and system and find_inputs(system, "SystemState", "Loop Behavior")):
        return system, "SystemState"
    return emitter, "EmitterState"


def loops_forever(emitter, system=None):
    """Loop BehaviorがOnce以外ならTrue。入力がなければFalse。"""
    return _enum(*_life_cycle(emitter, system), "Loop Behavior") not in ("", "NewEnumerator1")  # NewEnumerator1がOnce


@dataclass
class Estimate:
    particles: float
    end: float
    start: float
    is_complete: bool


def estimate(emitter, defaults, system=None):
    """最大の粒子数と、出始め・消え終わりの時刻を見積もる。"""
    burst, burst_known = _largest(find_inputs(emitter, "SpawnBurst_Instantaneous", "Spawn Count"), defaults)
    rate, rate_known = _largest(find_inputs(emitter, "SpawnRate", "SpawnRate"), defaults)

    lifetimes = [value_range(v, defaults) for n in ("Lifetime", "Lifetime Max")
                 for v in find_inputs(emitter, "InitializeParticle", n)]
    lifetime = max((r[1] for r in lifetimes if r), default=0.0)
    lifetime_known = any(lifetimes)

    times = [value_range(v, defaults) for v in find_inputs(emitter, "SpawnBurst_Instantaneous", "Spawn Time")]
    times = [t for t in times if t]
    durations = [value_range(v, defaults) for v in find_inputs(*_life_cycle(emitter, system), "Loop Duration")]
    duration = max((d[1] for d in durations if d), default=0.0)

    start = 0.0 if rate > 0.0 else min((t[0] for t in times), default=0.0)
    last_spawn = duration if rate > 0.0 else max((t[1] for t in times), default=0.0)
    # 1回だけなら、寿命が長くても、出し続ける時間の分しか粒子は増えない
    spawning = lifetime if loops_forever(emitter, system) or duration <= 0.0 else min(lifetime, duration)
    return Estimate(burst + rate * spawning, last_spawn + lifetime, start,
                    burst_known and rate_known and lifetime_known and burst + rate > 0.0)


# ---- 判定 ----

def check(system, limits=Limits()):
    issues = []

    def add(severity, target, message):
        issues.append(Issue(severity, target, message))

    defaults = user_defaults(system.user_variables)
    looping = [e for e in system.emitters if loops_forever(e, system)]
    ambient = looks_ambient(system.name)
    estimates = {e.name: estimate(e, defaults, system) for e in system.emitters}
    known = [v for v in estimates.values() if v.is_complete]
    unknown = [n for n, v in estimates.items() if not v.is_complete]

    if not system.emitters:
        add(ERROR, system.name, "エミッターがありません。")
    for e in looping:
        if not ambient:
            add(WARNING, e.name, "Loop BehaviorがOnce以外です。1回だけ出すエフェクトなら、自然に消えません。")

    particles = sum(v.particles for v in known)
    if particles > limits.particles:
        add(WARNING, system.name, f"粒子数の見積もりが最大{particles:.0f}個です (上限{limits.particles})。")
    end = max((v.end for v in known), default=0.0)
    if not looping and end > limits.seconds:
        add(WARNING, system.name, f"最後の粒子が消えるまで約{end:.1f}秒かかります (上限{limits.seconds:.1f}秒)。")
    delay = round(min((v.start for v in known), default=0.0) * 60)
    if not looping and not unknown and delay > limits.delay_frames:
        add(WARNING, system.name, f"最初の粒子が出るまで{delay}Fかかります。ヒットの瞬間からずれて見えます (上限{limits.delay_frames}F)。")

    declared = None if system.user_variables is None else {v.get("name") for v in system.user_variables}
    for e in system.emitters:
        for name in sorted(_used_user_parameters(e) - declared) if declared is not None else ():
            add(ERROR, e.name, f"{name} を使っていますが、User Parameterに定義されていません。")
        for index, r in enumerate(e.renderers):
            if r.problem:
                add(ERROR, f"{e.name} / Renderer {index}", r.problem)
            if r.casts_shadow and not ambient:
                add(INFO, f"{e.name} / Renderer {index}", "影を落とす設定です。短いエフェクトなら切ると負荷を減らせます。")
        # GPUの粒子は位置をCPUで読めないため、動的な範囲計算ができない
        if "GPU" in str(e.properties.get("SimTarget", "")) and str(e.properties.get("CalculateBoundsMode", "")).endswith("Dynamic"):
            add(WARNING, e.name, "GPUシミュレーションなのに、描画範囲 (Bounds) が固定されていません。画面内でも消えることがあります。")

    materials = {r.material for e in system.emitters for r in e.renderers if r.material}
    if len(materials) > limits.materials:
        add(WARNING, system.name, f"マテリアルを{len(materials)}種類使っています (上限{limits.materials})。")
    if system.warmup_seconds > 0.0 and not ambient:
        add(WARNING, system.name, f"Warmupが{system.warmup_seconds:.2f}秒あります。出始めが飛ばされ、生成時の負荷も増えます。")
    if not system.has_effect_type:
        add(INFO, system.name, "Effect Typeが未設定です。距離や同時数による自動の間引きが、個別設定以外では効きません。")
    if unknown:
        add(INFO, system.name, f"粒子数か寿命を計算できず、見積もりに含めていないエミッター: {', '.join(unknown)}")
    for item in system.unread:
        add(INFO, system.name, f"読み取れなかった項目: {item}")

    order = {ERROR: 0, WARNING: 1, INFO: 2}
    issues.sort(key=lambda i: order[i.severity])
    life = "繰り返し" if looping else f"約{end:.2f}秒"
    summary = (f"エミッター {len(system.emitters)} / 粒子 最大約{particles:.0f}個 / 表示 {life} / "
               f"出始め {delay}F / マテリアル {len(materials)}種{' (一部は計算外)' if unknown else ''}")
    return Result(system, bool(looping), summary, issues)


def _used_user_parameters(emitter):
    names = set()
    for m in emitter.modules:
        for i in m.get("inputs", []):
            value = (i.get("value") or {}).get("value")
            if not isinstance(value, dict):
                continue
            linked = (value.get("linkedVariable") or {}).get("name", "")
            if linked.startswith("User."):
                names.add(linked)
            # 成分の指定 (User.Color.r) は、変数名に含めない
            names.update(re.findall(r"\bUser\.\w+", value.get("hlslExpression", "")))
    return names
