"""python -m unittest discover -s Tests で実行する。Unrealは不要。"""
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Content" / "Python"))
from project_doctor import motion as core  # noqa: E402


def rot(degrees):
    half = math.radians(degrees) / 2
    return math.sin(half), 0.0, 0.0, math.cos(half)


def smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


def build(count=31, joint=lambda i: rot(0), root=lambda i: (0, 0, 0), hip=lambda i: (0, 0, 60), feet=None, loop=False, fps=30):
    r = range(count)
    return core.Motion("test", [i / fps for i in r], {"spine": [joint(i) for i in r]},
                       {"root": [root(i) for i in r], "pelvis": [hip(i) for i in r]},
                       [root(i) for i in r], "root", {k: [f(i) for i in r] for k, f in (feet or {}).items()}, loop)


def found(motion):
    return [i.category for i in core.analyze(motion) if i.severity == core.WARNING]


def gait(speed, stance, phase, fps=30, slip=0.0):
    """1周期1秒のその場歩き。接地中はspeedで後ろへ流れ、残りで前へ戻る。"""
    def foot(i):
        c = (i / fps + phase) % 1.0
        travel = speed * stance
        if c < stance:
            return travel / 2 - speed * c + slip * smooth(c / stance), 0.0, 0.0
        s = (c - stance) / (1 - stance)
        return -travel / 2 + travel * smooth(s) + slip * (1 - s), 0.0, 8.0 * math.sin(math.pi * s)
    return foot


class NameTest(unittest.TestCase):
    def test_loop(self):
        for name, expected in {"A_Boar_Walk": True, "A_Boar_Trot": True, "A_Boar_Walk_Fixed": True, "MM_Idle": True, "JumpLoop": True,
                               "A_Boar_PivotTurn_L": False, "RunAttack": False, "A_Boar_TiredRecover": False, "Trunk": False}.items():
            self.assertEqual(core.looks_like_loop(name), expected, name)

    def test_feet(self):
        self.assertEqual(core.find_feet(["root", "foot_l", "ball_l", "foot_r", "ball_r", "ik_foot_l", "VB foot_r"]), ["ball_l", "ball_r"])
        self.assertEqual(core.find_feet(["Hoof_FL", "Hoof_FR", "Hoof_BL", "Hoof_BR", "Ankle_FL"]), ["Hoof_FL", "Hoof_FR", "Hoof_BL", "Hoof_BR"])
        self.assertEqual(core.find_feet(["spine_01", "head", "eyeball_l"]), [])


class AnalyzeTest(unittest.TestCase):
    def test_still_is_clean(self):
        self.assertEqual(found(build(loop=True, feet={"foot_l": lambda i: (0, 0, 0)})), [])

    def test_glitch_and_step(self):
        self.assertEqual(found(build(joint=lambda i: rot(i + (15 if i == 15 else 0)))), ["関節の跳ね"])
        self.assertEqual(found(build(joint=lambda i: rot(0 if i < 15 else 30))), ["関節の跳ね"])

    def test_fast_swing_and_sign_flip_are_clean(self):
        self.assertEqual(found(build(joint=lambda i: rot(150 * smooth((i - 10) / 10)))), [])
        self.assertEqual(found(build(joint=lambda i: tuple((-1) ** i * v for v in rot(i)))), [])

    def test_loop_pose_position_and_speed(self):
        self.assertEqual(found(build(joint=lambda i: rot(i / 2), loop=True)), ["ループの継ぎ目"])
        self.assertEqual(found(build(joint=lambda i: rot(i / 2))), [])
        self.assertEqual(found(build(hip=lambda i: (0, 0, 60 + i / 10), loop=True)), ["ループの継ぎ目"])
        issues = core.analyze(build(joint=lambda i: rot(5 * (15 - abs(i - 15))), loop=True))
        self.assertIn("回転速度が急変", issues[0].message)

    def test_clean_loop_with_root_motion(self):
        self.assertEqual(found(build(joint=lambda i: rot(30 * math.sin(math.tau * i / 30)), root=lambda i: (i * 5, 0, 0), loop=True)), [])

    def test_root_jump(self):
        self.assertEqual(found(build(root=lambda i: (0 if i < 15 else 50, 0, 0))), ["ルートの飛び"])

    def test_planted_foot_slide(self):
        issue = core.analyze(build(feet={"foot_l": lambda i: (8 * min(max((i - 12) / 6, 0), 1), 0, 2)}))[0]
        self.assertEqual(issue.category, "足滑り")
        self.assertIn("8.0cm", issue.message)

    def test_in_place_quadruped_walk(self):
        for fps in (30, 60):
            for speed in (60, 150, 400):
                feet = {f"hoof_{n}": gait(speed, 0.6, p, fps) for n, p in (("fl", 0), ("fr", .5), ("bl", .25), ("br", .75))}
                issues = core.analyze(build(fps + 1, feet=feet, loop=True, fps=fps))
                self.assertEqual([i.category for i in issues if i.severity == core.WARNING], [], (fps, speed))
                text = next(i.message for i in issues if i.category == "移動速度の目安")
                value = int(text.split("約")[1].split("cm")[0])
                self.assertAlmostEqual(value, speed, delta=speed * 0.05)

    def test_one_slipping_hoof_is_found(self):
        feet = {f"hoof_{n}": gait(150, 0.6, p, slip=15 if n == "fr" else 0) for n, p in (("fl", 0), ("fr", .5), ("bl", .25), ("br", .75))}
        issues = [i for i in core.analyze(build(31, feet=feet, loop=True)) if i.category == "足滑り"]
        self.assertTrue(issues)
        self.assertTrue(all("hoof_fr" in i.message for i in issues), issues)

    def test_too_short(self):
        self.assertEqual(core.analyze(build(2))[0].category, "対象外")


if __name__ == "__main__":
    unittest.main()
