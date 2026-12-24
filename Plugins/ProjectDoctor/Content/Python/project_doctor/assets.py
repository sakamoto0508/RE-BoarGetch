"""パスの抽出と判定。Unrealに依存しないので、エディタなしでテストできる。"""
import re
from collections import defaultdict
from dataclasses import dataclass, field
from itertools import combinations
from pathlib import Path

ERROR, WARNING, INFO = "エラー", "警告", "情報"

_CPP_TOKENS = re.compile(
    r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.DOTALL)
_DYNAMIC = re.compile(r"[%{}*?]|UEDPIE_")


@dataclass(frozen=True)
class CodeReference:
    """C++か設定ファイルに書かれたアセットパス。"""
    file: str
    line: int
    path: str

    @property
    def is_folder(self):
        return self.path.endswith("/")

    @property
    def is_dynamic(self):
        """実行時に組み立てるパス。静的には存在を確かめられない。"""
        return bool(_DYNAMIC.search(self.path))

    @property
    def is_test(self):
        parts = self.file.replace("\\", "/").split("/")
        return "Tests" in parts[:-1] or bool(re.search(r"Tests?\.(cpp|h)$", parts[-1]))


@dataclass
class Asset:
    package: str
    class_name: str
    referencers: list = field(default_factory=list)
    redirect_to: str = ""

    @property
    def name(self):
        return self.package.rsplit("/", 1)[-1]

    @property
    def is_redirector(self):
        return self.class_name == "ObjectRedirector"


@dataclass(frozen=True)
class Issue:
    severity: str
    category: str
    target: str
    message: str


def _path_pattern(roots):
    names = "|".join(re.escape(r) for r in sorted(roots, key=len, reverse=True))
    # 直前が英数字なら、別のパスの途中なので除く
    return re.compile(rf"(?<![\w/])/(?:{names})/[^\s\"'`:;,()<>|\\]*")


def _to_package(path):
    """/Game/A/B.B_C を /Game/A/B にする。フォルダ指定は末尾の / を残す。"""
    folder, _, name = path.rpartition("/")
    return f"{folder}/{name.split('.', 1)[0]}"


def extract_cpp(text, file, roots):
    """文字列リテラルの中だけを調べる。コメント内のパスは実行されないので無視する。"""
    pattern = _path_pattern(roots)
    result = []
    for token in _CPP_TOKENS.finditer(text):
        if not token.group().startswith('"'):
            continue
        line = text.count("\n", 0, token.start()) + 1
        for match in pattern.finditer(token.group()):
            result.append(CodeReference(file, line, _to_package(match.group())))
    return result


def extract_ini(text, file, roots):
    pattern = _path_pattern(roots)
    result = []
    for number, line in enumerate(text.splitlines(), 1):
        # Redirectsの行は移動前の名前を書くものなので、存在しなくて正しい
        if line.lstrip().startswith(";") or re.match(r"\s*[+.\-!]?\w*Redirects\s*=", line):
            continue
        for match in pattern.finditer(line):
            result.append(CodeReference(file, number, _to_package(match.group())))
    return result


def find_content_roots(project_dir):
    """Gameと、コンテンツを持つプロジェクト内プラグインのマウント名。"""
    roots = {"Game"}
    for plugin in Path(project_dir, "Plugins").rglob("*.uplugin"):
        if (plugin.parent / "Content").is_dir():
            roots.add(plugin.stem)
    return roots


def scan_project(project_dir, roots):
    project = Path(project_dir)
    files = []
    for source in [project / "Source", *sorted((project / "Plugins").glob("**/Source"))]:
        files += [p for p in source.rglob("*") if p.suffix in (".h", ".cpp", ".inl")]
    files += (project / "Config").glob("Default*.ini")

    references = []
    for path in sorted(set(files)):
        if "Intermediate" in path.parts:
            continue
        raw = path.read_bytes()
        try:
            text = raw.decode("utf-8-sig")
        except UnicodeDecodeError:
            text = raw.decode("cp932", errors="replace")  # 古いVisual Studioで保存した日本語ファイル
        extract = extract_ini if path.suffix == ".ini" else extract_cpp
        references += extract(text, path.relative_to(project).as_posix(), roots)
    return references


# 参照されていなくても正常な種類
_ROOT_CLASSES = {"World", "ObjectRedirector", "MapBuildDataRegistry", "PrimaryAssetLabel", "EditorUtilityWidgetBlueprint",
                 "EditorUtilityBlueprint"}


def check(assets, references):
    """assets: Assetのリスト、references: CodeReferenceのリスト。"""
    # Unrealのパスは大文字小文字を区別しない
    by_package = {a.package.lower(): a for a in assets}
    folders = set()
    for package in by_package:
        parts = package.split("/")
        folders.update("/".join(parts[:i]) + "/" for i in range(2, len(parts)))

    issues = []
    issues += _check_code(by_package, folders, references)
    issues += _check_redirectors(assets)
    issues += _check_duplicates(assets)
    issues += _check_unused(by_package, assets, references)
    order = {ERROR: 0, WARNING: 1, INFO: 2}
    return sorted(issues, key=lambda i: (order[i.severity], i.category, i.target.lower()))


def _check_code(by_package, folders, references):
    issues = []
    for r in references:
        if r.is_dynamic:
            continue
        where = f"{r.file}:{r.line}"
        key = r.path.lower()
        asset = by_package.get(key)
        if asset is None:
            if key in folders or key + "/" in folders:
                continue
            # テストには、存在しないパスをわざと渡すものがある
            severity = INFO if r.is_test else WARNING if r.file.endswith(".ini") else ERROR
            issues.append(Issue(severity, "見つからないパス", where, f"{r.path} がありません。"))
        elif asset.is_redirector:
            to = f" 移動先: {asset.redirect_to}" if asset.redirect_to else ""
            issues.append(Issue(WARNING, "古いパスの直書き", where,
                                f"{r.path} は移動済みです。リダイレクタを消すと読み込めなくなります。{to}"))
    return issues


def _check_redirectors(assets):
    issues = []
    for a in assets:
        if a.is_redirector:
            to = f"移動先: {a.redirect_to} / " if a.redirect_to else ""
            issues.append(Issue(WARNING, "残っているリダイレクタ", a.package, f"{to}参照元 {len(a.referencers)}件"))
    return issues


_COPIED_FOLDER_COUNT = 10  # これ以上の同名アセットを持つフォルダの組は、丸ごとコピーとみなす


def _differing_folders(a, b):
    """末尾の共通部分を除いた、食い違いの始まるフォルダの組。"""
    left, right = a.split("/"), b.split("/")
    while len(left) > 2 and len(right) > 2 and left[-1].lower() == right[-1].lower():
        left.pop()
        right.pop()
    # どちらを先に調べても同じ組になるようにする
    return tuple(sorted(("/".join(left), "/".join(right))))


def _check_duplicates(assets):
    groups = defaultdict(list)
    for a in assets:
        if not a.is_redirector and a.class_name != "MapBuildDataRegistry":
            groups[a.name.lower(), a.class_name].append(a.package)
    groups = [sorted(packages) for packages in groups.values() if len(packages) > 1]

    pairs = defaultdict(list)
    for packages in groups:
        for a, b in combinations(packages, 2):
            pairs[_differing_folders(a, b)].append((a, b))
    copied = {pair: found for pair, found in pairs.items() if len(found) >= _COPIED_FOLDER_COUNT}
    covered = {frozenset(ab) for found in copied.values() for ab in found}

    issues = [Issue(WARNING, "重複したフォルダ", a, f"{b} と、同じ名前・種類のアセットが{len(found)}組あります。例: {found[0][0]}")
              for (a, b), found in copied.items()]
    for packages in groups:
        # まとめて報告した組だけでできているなら、個別には出さない
        if any(frozenset(ab) not in covered for ab in combinations(packages, 2)):
            issues.append(Issue(INFO, "同じ名前のアセット", packages[0].rsplit("/", 1)[-1], " / ".join(packages)))
    return issues


def _check_unused(by_package, assets, references):
    # "/Game/" のようなルートだけの文字列は、特定のアセットを指していない。含めると全アセットが使用中になる
    used = {r.path.lower() for r in references if "/" in r.path.strip("/")}
    used_folders = tuple(p if p.endswith("/") else p + "/" for p in used)
    issues = []
    for a in assets:
        key = a.package.lower()
        if a.class_name in _ROOT_CLASSES or key in used or key.startswith(used_folders):
            continue
        # リダイレクタだけに参照されている場合も、実際には使われていない
        users = [u for u in a.referencers
                 if u.lower() != key and not (u.lower() in by_package and by_package[u.lower()].is_redirector)]
        redirected = any(b.is_redirector and b.redirect_to.lower() == key and (b.referencers or b.package.lower() in used)
                         for b in (by_package.get(u.lower()) for u in a.referencers) if b)
        if not users and not redirected:
            issues.append(Issue(INFO, "未使用の候補", a.package, a.class_name))
    return issues
