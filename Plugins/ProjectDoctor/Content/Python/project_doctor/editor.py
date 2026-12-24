"""メニューと検査の実行。アセットは読み取るだけで、変更しない。"""
import json
import os
import webbrowser
from pathlib import Path

import unreal

from . import assets, read_assets, read_motion, read_niagara, report, sections


class _Cancelled(Exception):
    pass


def register_menu():
    menus = unreal.ToolMenus.get()
    menu = menus.extend_menu("LevelEditor.MainMenu.Tools")
    menu.add_section("ProjectDoctor", "Project Doctor")
    for name, label, tip, function in (
            ("All", "プロジェクト全体を検査", "アセット参照、モーション、Niagaraをまとめて調べます。", "run_all"),
            ("Selected", "選択中のアセットを検査", "Content Browserで選んだAnim SequenceとNiagara Systemだけを調べます。", "run_selected")):
        entry = unreal.ToolMenuEntry(name=f"ProjectDoctor.{name}", type=unreal.MultiBlockType.MENU_ENTRY)
        entry.set_label(label)
        entry.set_tool_tip(tip)
        entry.set_string_command(unreal.ToolMenuStringCommandType.PYTHON, "", f"from project_doctor import editor; editor.{function}()")
        menu.add_menu_entry("ProjectDoctor", entry)
    menus.refresh_all_widgets()


def run_all(show=True):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    # 起動直後は読み込みが終わっておらず、存在するアセットを「ない」と誤判定してしまう
    registry.wait_for_completion()
    # まとめて読み込むとメモリを圧迫するため、get_assetは1個ずつ検査の直前に呼ぶ
    motions = [(str(d.package_name), d.get_asset) for d in _find(registry, "/Script/Engine", "AnimSequence")]
    systems = [(str(d.package_name), d.get_asset) for d in _find(registry, "/Script/Niagara", "NiagaraSystem")]
    raw = {}
    return _run([("アセット参照", _check_assets),
                 ("モーション", lambda: _check_motions(motions)),
                 ("Niagara", lambda: _check_niagara(systems, raw))], raw, show)


def run_selected(show=True):
    selected = list(unreal.EditorUtilityLibrary.get_selected_assets())
    motions = [(a.get_path_name(), lambda a=a: a) for a in selected if isinstance(a, unreal.AnimSequence)]
    systems = [(a.get_path_name(), lambda a=a: a) for a in selected if isinstance(a, unreal.NiagaraSystem)]
    raw, checks = {}, []
    if motions:
        checks.append(("モーション", lambda: _check_motions(motions)))
    if systems:
        checks.append(("Niagara", lambda: _check_niagara(systems, raw)))
    if not checks:
        unreal.EditorDialog.show_message(
            "Project Doctor", "Content BrowserでAnim SequenceかNiagara Systemを選んでから実行してください。", unreal.AppMsgType.OK)
        return None
    return _run(checks, raw, show)


def _find(registry, module, class_name):
    asset_filter = unreal.ARFilter(
        class_paths=[unreal.TopLevelAssetPath(module, class_name)], package_paths=["/Game"], recursive_paths=True)
    return list(registry.get_assets(asset_filter) or [])


def _run(checks, raw, show):
    results = []
    for title, check in checks:
        try:
            results.append(check())
        except _Cancelled:
            unreal.log("[ProjectDoctor] 中断しました。")
            return None
        except Exception as error:  # 1種類の検査が失敗しても、残りは続ける
            unreal.log_warning(f"[ProjectDoctor] {title}の検査に失敗しました: {error}")
            results.append(sections.Section(title, "検査に失敗しました。", failures=[f"{type(error).__name__}: {error}"]))

    folder = Path(_full_path(unreal.Paths.project_saved_dir()), "ProjectDoctor")
    folder.mkdir(parents=True, exist_ok=True)
    project = next((p.stem for p in Path(_full_path(unreal.Paths.project_dir())).glob("*.uproject")), "Project")
    page = folder / "report.html"
    page.write_text(report.to_html(project, results), encoding="utf-8")
    (folder / "report.md").write_text(report.to_text(project, results), encoding="utf-8")
    # NiagaraToolsetsは実験的機能で、形式が変わりうる。調査用に、読み取った元の値も残す
    (folder / "niagara_raw.json").write_text(json.dumps(raw, ensure_ascii=False, indent=1), encoding="utf-8")
    unreal.log(f"[ProjectDoctor] {report.summary(results)} -> {page}")
    if show:
        if hasattr(os, "startfile"):
            os.startfile(str(page))
        else:
            webbrowser.open(page.as_uri())
    return str(page)


def _full_path(path):
    return unreal.Paths.convert_relative_path_to_full(path)


def _check_assets():
    project_dir = _full_path(unreal.Paths.project_dir())
    roots = assets.find_content_roots(project_dir)
    loaded = read_assets.load_assets(roots)
    if loaded is None:
        raise _Cancelled
    return sections.from_assets(loaded, assets.scan_project(project_dir, roots))


def _check_motions(loaders):
    return sections.from_motions(*_read_each(loaders, read_motion.sample, "モーションを読み取っています"))


def _check_niagara(loaders, raw):
    return sections.from_niagara(*_read_each(loaders, lambda a: read_niagara.read(a, raw), "Niagaraを読み取っています"))


def _read_each(loaders, read, label):
    """loadersは (パス, 読み込む関数) のリスト。1個ずつ読み取り、(読み取れたもの, 失敗の説明) を返す。"""
    found, failures = [], []
    with unreal.ScopedSlowTask(max(len(loaders), 1), label) as task:
        task.make_dialog(True)
        for path, load in loaders:
            if task.should_cancel():
                raise _Cancelled
            task.enter_progress_frame(1)
            # Skeletonのないアニメーションは読み込みの時点で例外になる。1個の失敗で残りを止めない
            try:
                asset = load()
                if asset is None:
                    raise RuntimeError("アセットを読み込めません")
                found.append(read(asset))
            except Exception as error:
                failures.append(f"{path}: {error}")
    return found, failures
