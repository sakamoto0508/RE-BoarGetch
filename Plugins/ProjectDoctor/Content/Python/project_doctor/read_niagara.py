"""NiagaraToolsetsの読み取り用ツールで、Niagara Systemの設定を読み取る。"""
import json

import unreal

from . import niagara as core

_TOOLSET = "NiagaraToolsets.NiagaraToolset_System"
_MAX_RENDERERS = 16


class ToolError(RuntimeError):
    pass


def _call(tool, arguments):
    result = unreal.ToolsetRegistry.execute_tool(_TOOLSET, tool, json.dumps(arguments))
    error = result.get_editor_property("error")
    if error:
        raise ToolError(f"{tool}: {error}")
    data = json.loads(result.get_value_as_json_string() or "null")
    if isinstance(data, str):  # JSON文字列が、さらに文字列として包まれていることがある
        data = json.loads(data)
    return (data or {}).get("returnValue")


def read(asset, raw):
    path = asset.get_path_name()
    reference = {"refPath": path}
    summary = _call("GetSystemSummary", {"system": reference}) or {}
    system = core.System(name=asset.get_name(), path=path.split(".", 1)[0])
    record = raw[system.path] = {"summary": summary, "emitters": {}}

    try:
        variables = _call("GetUserVariables", {"system": reference}) or {}
        system.user_variables = variables.get("userVariables", [])
        record["userVariables"] = system.user_variables
    except ToolError as error:
        system.user_variables = None
        system.unread.append(str(error))
    system.has_effect_type = asset.get_editor_property("effect_type") is not None
    system.warmup_seconds = float(asset.get_editor_property("warmup_time"))

    try:
        system.modules = _call("GetScriptStackInputValues", {"scriptRef": {
            "system": reference, "emitterName": "", "scriptName": "SystemUpdateScript", "moduleName": "",
            "rendererIndex": -1, "inputNameStack": []}}) or []
        record["systemModules"] = system.modules
    except ToolError as error:
        system.unread.append(f"システム側のループ設定 ({error})")

    for entry in summary.get("emitters", []):
        name = entry.get("emitterName") or entry.get("name")
        if name and entry.get("bEnabled", True):  # 無効なエミッターは粒子を出さない
            system.emitters.append(_read_emitter(reference, name, system, record))
    return system


def _read_emitter(reference, name, system, record):
    def ref(renderer=-1):
        return {"system": reference, "emitterName": name, "scriptName": "", "moduleName": "",
                "rendererIndex": renderer, "inputNameStack": []}

    emitter = core.Emitter(name)
    data = record["emitters"][name] = {"renderers": []}
    try:
        emitter.modules = _call("GetEmitterInputValues", {"emitterRef": ref()}) or []
        data["modules"] = emitter.modules
    except ToolError as error:
        system.unread.append(f"{name} の入力値 ({error})")
    try:
        properties = _call("GetEmitterData", {"emitterRef": ref()}) or {}
        emitter.properties = json.loads(properties.get("propertyValues") or "{}")
        data["properties"] = emitter.properties
    except (ToolError, ValueError) as error:
        system.unread.append(f"{name} のエミッター設定 ({error})")

    for index in range(_MAX_RENDERERS):
        try:
            properties = json.loads((_call("GetRendererData", {"rendererRef": ref(index)}) or {}).get("propertyValues") or "{}")
        except (ToolError, ValueError):
            break  # 番号が最後のRendererを超えた
        if not properties:
            break
        data["renderers"].append(properties)
        emitter.renderers.append(_read_renderer(properties))
    return emitter


def _read_renderer(properties):
    shadow = bool(properties.get("bCastShadows"))
    if "Meshes" in properties:
        renderer = core.Renderer("mesh", casts_shadow=shadow)
        meshes = [_path(m.get("mesh")) for m in properties["Meshes"] or []]
        if not any(meshes):
            renderer.problem = "メッシュが設定されていません。"
        elif missing := [m for m in meshes if m and not _exists(m)]:
            renderer.problem = f"メッシュがありません: {missing[0]}"
        elif properties.get("bOverrideMaterials"):
            override = (properties.get("OverrideMaterials") or [{}])[0]
            renderer.material = _path(override.get("explicitMat"))
            if renderer.material:
                renderer.problem = _find_material_problem(renderer.material, "used_with_niagara_mesh_particles")
        return renderer
    if "Material" in properties:
        is_sprite = "Alignment" in properties
        renderer = core.Renderer("sprite" if is_sprite else "other", _path(properties["Material"]), casts_shadow=shadow)
        # User ParameterでマテリアルをC++から渡す設定なら、未設定でも正しい
        is_bound = "User." in json.dumps(properties.get("MaterialUserParamBinding") or "")
        if renderer.material:
            renderer.problem = _find_material_problem(renderer.material, "used_with_niagara_sprites" if is_sprite else None)
        elif not is_bound:
            renderer.problem = "マテリアルが設定されていません。"
        return renderer
    return core.Renderer("other", casts_shadow=shadow)


def _path(reference):
    path = reference.get("refPath", "") if isinstance(reference, dict) else str(reference or "")
    return "" if path == "None" else path


def _exists(path):
    return unreal.EditorAssetLibrary.does_asset_exist(path)


def _find_material_problem(path, usage):
    if not _exists(path):
        return f"マテリアルがありません: {path}"
    material = unreal.load_asset(path)
    base = material.get_base_material() if material else None
    if base is None:
        return f"マテリアルを読み込めません: {path}"
    if usage and not base.get_editor_property(usage):
        return f"{base.get_name()} がNiagara用に設定されていません ({usage})。灰色の既定マテリアルで表示されます。"
    return ""
