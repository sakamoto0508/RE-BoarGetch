"""HLSL式が取りうる値の範囲を求める。

寿命などは「User.Lifetime * lerp(0.5, 1.0, 乱数)」のように書かれることが多い。
乱数の値は分からなくても、範囲なら計算できる。範囲は (最小, 最大) のタプルで表し、求められなければNoneを返す。
"""
import ast
import re

_CAST = re.compile(r"\(\s*(?:float|int|half)\s*\)")
_FLOAT_SUFFIX = re.compile(r"(?<=[\d.])f\b")


def evaluate(expression, variables):
    """variables: 「User.Lifetime」のような名前から値への辞書。"""
    text = _FLOAT_SUFFIX.sub("", _CAST.sub("", expression)).strip().rstrip(";")
    try:
        return _visit(ast.parse(text, mode="eval").body, variables)
    except (SyntaxError, ValueError, RecursionError):
        return None  # 三項演算子など、対応していない書き方


def _visit(node, variables):
    if isinstance(node, ast.Constant) and isinstance(node.value, (int, float)) and not isinstance(node.value, bool):
        return float(node.value), float(node.value)
    if isinstance(node, (ast.Name, ast.Attribute)):
        name = ast.unparse(node)
        if name in variables:
            return variables[name], variables[name]
        return (0.0, 1.0) if name in ("Particles.NormalizedAge", "Emitter.NormalizedLoopAge") else None
    if isinstance(node, ast.UnaryOp) and isinstance(node.op, (ast.USub, ast.UAdd)):
        value = _visit(node.operand, variables)
        return (-value[1], -value[0]) if value and isinstance(node.op, ast.USub) else value
    if isinstance(node, ast.BinOp):
        return _binary(node.op, _visit(node.left, variables), _visit(node.right, variables))
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name):
        return _call(node.func.id, [_visit(a, variables) for a in node.args])
    return None


def _binary(op, a, b):
    if a is None or b is None:
        return None
    if isinstance(op, ast.Add):
        return a[0] + b[0], a[1] + b[1]
    if isinstance(op, ast.Sub):
        return a[0] - b[1], a[1] - b[0]
    if isinstance(op, ast.Mult):
        products = [x * y for x in a for y in b]
        return min(products), max(products)
    if isinstance(op, ast.Div) and not b[0] <= 0.0 <= b[1]:
        quotients = [x / y for x in a for y in b]
        return min(quotients), max(quotients)
    return None


def _call(name, args):
    if name in ("sin", "cos"):
        return -1.0, 1.0
    if name == "frac":
        return 0.0, 1.0
    if name == "saturate" and len(args) == 1:
        return tuple(min(max(v, 0.0), 1.0) for v in args[0]) if args[0] else (0.0, 1.0)
    if name == "lerp" and len(args) == 3 and args[0] and args[1]:
        # 割合が分からなければ、0から1とみなす
        t = args[2] or (0.0, 1.0)
        ends = [a + (b - a) * u for a in args[0] for b in args[1] for u in t]
        return min(ends), max(ends)
    if name in ("max", "min") and len(args) == 2 and all(args):
        pick = max if name == "max" else min
        return pick(args[0][0], args[1][0]), pick(args[0][1], args[1][1])
    if name == "clamp" and len(args) == 3 and args[1] and args[2]:
        value = args[0] or (args[1][0], args[2][1])
        return max(value[0], args[1][0]), min(value[1], args[2][1])
    return None
