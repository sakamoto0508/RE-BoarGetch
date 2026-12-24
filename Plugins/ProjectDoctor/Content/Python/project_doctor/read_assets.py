"""Asset Registryからアセットの一覧と参照関係を読み取る。"""
import unreal

from .assets import Asset


def load_assets(roots):
    """中断されたらNoneを返す。"""
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    # 起動直後は読み込みが終わっておらず、存在するアセットを「ない」と誤判定してしまう
    registry.wait_for_completion()
    # コマンドレットでは、プラグインのContentが自動では登録されず、存在するアセットまで「ない」と誤判定してしまう
    plugins = [f"/{root}" for root in sorted(roots) if root != "Game"]
    if plugins:
        registry.scan_paths_synchronous(plugins, True)

    found = {}
    for root in sorted(roots):
        for data in registry.get_assets_by_path(f"/{root}", True, True) or []:
            package = str(data.package_name)
            # World Partitionの内部ファイルは、人が直接扱うアセットではない
            if "/__External" not in package:
                found.setdefault(package, data)

    options = unreal.AssetRegistryDependencyOptions(
        include_soft_package_references=True, include_hard_package_references=True)
    assets = []
    with unreal.ScopedSlowTask(max(len(found), 1), "アセットの参照を調べています") as task:
        task.make_dialog(True)
        for package, data in found.items():
            if task.should_cancel():
                return None
            task.enter_progress_frame(1)
            class_name = str(data.asset_class_path.asset_name)
            target = data.get_tag_value("DestinationObject") if class_name == "ObjectRedirector" else None
            assets.append(Asset(
                package=package,
                class_name=class_name,
                referencers=[str(r) for r in registry.get_referencers(package, options) or []],
                redirect_to=_clean_target(target)))
    return assets


def _clean_target(value):
    """Class'/Game/A/B.B' の形も /Game/A/B にする。"""
    if not value:
        return ""
    text = str(value)
    if "'" in text:
        text = text.split("'")[1]
    return text.split(".", 1)[0]
