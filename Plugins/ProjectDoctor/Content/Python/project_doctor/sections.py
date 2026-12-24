"""3種類の検査結果を、レポート用の共通の形に揃える。"""
from dataclasses import dataclass, field
from itertools import groupby

from . import assets, motion, niagara

ERROR, WARNING, INFO = "エラー", "警告", "情報"


@dataclass(frozen=True)
class Row:
    severity: str
    label: str
    message: str


@dataclass
class Group:
    title: str
    note: str = ""
    rows: list = field(default_factory=list)

    def count(self, severity):
        return sum(r.severity == severity for r in self.rows)

    @property
    def problems(self):
        return self.count(ERROR) + self.count(WARNING)


@dataclass
class Section:
    title: str
    summary: str = ""
    groups: list = field(default_factory=list)
    failures: list = field(default_factory=list)   # 検査できなかったものと、その理由

    def count(self, severity):
        return sum(g.count(severity) for g in self.groups)


_ASSET_NOTES = {
    "見つからないパス": "使われる時点で読み込みに失敗します。テスト内のものは、わざと存在しないパスを使っている場合があります。",
    "古いパスの直書き": "今は動きますが、リダイレクタを消す前に新しいパスへ直してください。",
    "残っているリダイレクタ": "Content Browserでフォルダを右クリックし、リダイレクタの更新を実行すると整理できます。先に「古いパスの直書き」を直してください。",
    "重複したフォルダ": "フォルダを移動したつもりで、コピーが残っている可能性があります。どちらが使われているかを確認してください。",
    "同じ名前のアセット": "コピーの消し忘れか、意図したものかを確認してください。",
    "未使用の候補": "他のアセットからも、C++と設定ファイルからも参照が見つかりません。文字列を組み立てて読み込むもの、Asset Managerで集めるものも含まれるので、消す前に必ず確認してください。",
}


def from_assets(asset_list, references):
    groups = []
    for category, items in groupby(assets.check(asset_list, references), key=lambda i: (i.severity, i.category)):
        groups.append(Group(category[1], _ASSET_NOTES[category[1]], [Row(i.severity, i.target, i.message) for i in items]))
    return Section("アセット参照", f"アセット {len(asset_list)}個、C++と設定ファイルに書かれたパス {len(references)}箇所", groups)


def from_motions(motions, failures=()):
    groups = []
    for m in motions:
        feet = ", ".join(m.feet) or "見つからないため、足滑りは未検査"
        note = (f"{m.path}\n0-{len(m.times) - 1}F / {m.times[-1] - m.times[0]:.2f}秒 / "
                f"ループとして検査: {'はい' if m.is_loop else 'いいえ'} / 足: {feet}")
        groups.append(Group(m.name, note, [Row(i.severity, f"{i.category} {i.frames}", i.message) for i in motion.analyze(m)]))
    return Section("モーション", f"Anim Sequence {len(motions)}本", _worst_first(groups), list(failures))


def from_niagara(systems, failures=()):
    groups = []
    for system in systems:
        result = niagara.check(system)
        groups.append(Group(system.name, f"{system.path}\n{result.summary}", [Row(i.severity, i.target, i.message) for i in result.issues]))
    return Section("Niagara", f"Niagara System {len(systems)}個", _worst_first(groups), list(failures))


def _worst_first(groups):
    return sorted(groups, key=lambda g: (-g.count(ERROR), -g.problems, g.title))
