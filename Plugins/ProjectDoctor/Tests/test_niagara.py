"""python -m unittest discover -s Tests で実行する。Unrealは不要。"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Content" / "Python"))
from project_doctor import niagara as core  # noqa: E402
from project_doctor.expression import evaluate  # noqa: E402

# NiagaraToolsets (UE 5.8) が返す形
number = lambda v: {"struct": {"refPath": "/Script/Niagara.NiagaraFloat"}, "value": {"value": v}}
hlsl = lambda e: {"struct": {"refPath": "/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression"}, "value": {"hlslExpression": e}}
link = lambda n: {"value": {"linkedVariable": {"name": n, "type": {}}}}
loop = lambda n: {"value": {"enum": {"refPath": "x"}, "enumName": f"ENiagara_EmitterStateOptions::NewEnumerator{n}"}}
user = lambda n, v: {"name": f"User.{n}", "type": {}, "defaultValue": number(v)}


def module(name, **inputs):
    return {"moduleName": name, "inputs": [{"name": k.replace("_", " "), "value": v} for k, v in inputs.items()]}


def emitter(name="E", behavior=1, count=number(20), life=number(0.5), extra=(), **kwargs):
    return core.Emitter(name, [module("EmitterState", Loop_Behavior=loop(behavior), Loop_Duration=number(1)),
                               module("SpawnBurst_Instantaneous", Spawn_Count=count, Spawn_Time=number(0)),
                               module("InitializeParticle", Lifetime=life), *extra], **kwargs)


def check(*emitters, name="NS_Hit", variables=(), **kwargs):
    return core.check(core.System(name, "/Game/" + name, list(emitters), list(variables), **kwargs))


def messages(result, severity=None):
    return [i.message for i in result.issues if severity in (None, i.severity)]


class ExpressionTest(unittest.TestCase):
    def assertRange(self, expression, low, high, **variables):
        value = evaluate(expression, {f"User.{k}": v for k, v in variables.items()})
        self.assertIsNotNone(value, expression)
        self.assertAlmostEqual(value[0], low)
        self.assertAlmostEqual(value[1], high)

    def test_ranges(self):
        self.assertRange("User.Lifetime * 0.8", 0.4, 0.4, Lifetime=0.5)
        noise = "frac(sin((float)Particles.UniqueID * 12.9898 + 21.0 * 78.233 + Engine.Time * 3.71) * 43758.5453)"
        self.assertRange(f"User.Lifetime * lerp(0.5, 0.72, {noise})", 0.5, 0.72, Lifetime=1)
        self.assertRange(f"User.Duration + 0.2 * {noise}", 1.0, 1.2, Duration=1)
        self.assertRange("max(User.A, 0.0) - 1.0f", 1, 1, A=2)
        self.assertRange("-lerp(1, 3, 0.5)", -2, -2)
        self.assertRange("clamp(Particles.X, 0.2, 0.4) / 2", 0.1, 0.2)

    def test_unknown(self):
        for text in ("Particles.Foo", "float3(1,2,3)", "a ? b : c", "1 / Particles.NormalizedAge", "__import__('os').system('x')", "User.B"):
            self.assertIsNone(evaluate(text, {"User.A": 1.0}), text)


class CheckTest(unittest.TestCase):
    def test_good_hit(self):
        result = check(emitter(), emitter("F", count=link("User.Count"), life=hlsl("User.Life * 0.5")), variables=[user("Count", 11), user("Life", 2)])
        self.assertEqual(result.issues, [])
        self.assertEqual(result.summary, "エミッター 2 / 粒子 最大約31個 / 表示 約1.00秒 / 出始め 0F / マテリアル 0種")

    def test_loop_depends_on_name(self):
        self.assertIn("自然に消えません", messages(check(emitter(behavior=0)))[0])
        self.assertEqual(messages(check(emitter(behavior=0), name="NS_CampFire")), [])
        self.assertEqual(messages(check(emitter(behavior=0), name="NS_SpecialCoinTwinkle")), [])

    def test_spawn_rate_counts_lifetime(self):
        rate = module("SpawnRate002", SpawnRate=number(200))
        result = check(emitter(behavior=0, extra=[rate], life=number(2)), name="NS_CampFire")
        self.assertIn("最大420個", messages(result)[0])

    def test_once_stops_spawning_after_duration(self):
        # 1秒で出し終わるので、寿命が2秒でも 20 + 200 * 1
        rate = module("SpawnRate", SpawnRate=number(200))
        self.assertIn("最大約220個", check(emitter(extra=[rate], life=number(2))).summary)

    def test_system_life_cycle_overrides_emitter_loop(self):
        def run(mode, system_behavior):
            e = emitter(behavior=0)
            e.modules[0]["inputs"].append({"name": "Life Cycle Mode", "value": loop(mode)})
            return check(e, modules=[module("SystemState", Loop_Behavior=loop(system_behavior), Loop_Duration=number(1))])
        self.assertEqual(messages(run(0, 1)), [])
        self.assertIn("自然に消えません", messages(run(0, 0))[0])
        self.assertIn("自然に消えません", messages(run(1, 1))[0])

    def test_long_and_late(self):
        self.assertIn("約5.0秒", messages(check(emitter(life=number(5))))[0])
        late = core.Emitter("E", [module("SpawnBurst_Instantaneous", Spawn_Count=number(5), Spawn_Time=number(0.1)), module("InitializeParticle", Lifetime=number(0.5))])
        self.assertIn("6Fかかります", messages(check(late))[0])
        self.assertEqual(messages(check(late, emitter("F"))), [])

    def test_undefined_user_parameter(self):
        result = check(emitter(life=hlsl("User.Life * 0.5 + User.Color.r")), variables=[user("Color", 1)])
        self.assertEqual(messages(result, core.ERROR), ["User.Life を使っていますが、User Parameterに定義されていません。"])

    def test_unreadable_user_parameters_are_not_errors(self):
        result = core.check(core.System("NS_Hit", "/Game/NS_Hit", [emitter(life=link("User.Life"))], None))
        self.assertEqual(messages(result, core.ERROR), [])

    def test_unknown_values_are_reported_not_guessed(self):
        result = check(emitter(count={"value": {"Unsupported": 1}}))
        self.assertIn("一部は計算外", result.summary)
        self.assertEqual([i.severity for i in result.issues], [core.INFO])

    def test_renderer_and_bounds(self):
        bad = emitter(renderers=[core.Renderer("sprite", problem="マテリアルが設定されていません。")],
                      properties={"SimTarget": "GPUComputeSim", "CalculateBoundsMode": "Dynamic"})
        self.assertEqual([i.severity for i in check(bad).issues], [core.ERROR, core.WARNING])
        fixed = emitter(properties={"SimTarget": "GPUComputeSim", "CalculateBoundsMode": "Fixed"})
        self.assertEqual(check(fixed).issues, [])


if __name__ == "__main__":
    unittest.main()
