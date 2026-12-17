"""BP_Cageの見た目Component（UCageVisualComponent）が状態演出の既定Assetを参照しているかを確かめ、BP_Cageを保存し直す。

使い方（Editorを閉じて、ue_setup_cage_state.pyのmaterials・niagaraの後に実行）:
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/CageState/Scripts/ue_wire_cage_state.py"
  結果: SourceArt/CageState/Logs/ue_wire_cage_state.json
保存し直すのは、削除した旧爆発VFXのプロパティ（NS_CageBreakへの参照）をBP_Cageのデータから外すため。値は変えない。
"""
import os, json, traceback, unreal
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BP = '/Game/REBoarGetch/BP/Cage/BP_Cage'
PROPS = ['frame_state_material', 'short_circuit_vfx', 'reconstruct_vfx', 'restore_ring_vfx', 'reconstruct_sound',
         'lamp_material_slots', 'warning_lamp_material_slots', 'disabled_base_height', 'keep_visible_when_broken_tag',
         'source_color_parameter_names', 'state_vfx_scale', 'timings', 'break_camera_effect', 'break_camera_effect_scale']
rep = {}


def show(v):
    if isinstance(v, unreal.Object):
        return v.get_path_name()
    if isinstance(v, (list, tuple, unreal.Array)):
        return [show(x) for x in v]
    return str(v)


try:
    deps = unreal.AssetRegistryHelpers.get_asset_registry().get_dependencies(
        BP, unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True))
    rep['deps_before'] = [str(d) for d in deps or []]
    bp = unreal.load_asset(BP)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    found = []
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        c = lib.get_object(lib.get_data(h))
        if isinstance(c, unreal.CageVisualComponent):
            found.append({'name': c.get_name(), **{p: show(c.get_editor_property(p)) for p in PROPS}})
    rep['visual'] = found
    rep['saved'] = unreal.EditorAssetLibrary.save_asset(BP, only_if_is_dirty=False)
    deps = unreal.AssetRegistryHelpers.get_asset_registry().get_dependencies(
        BP, unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True))
    rep['deps_after'] = [str(d) for d in deps or []]
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_wire_cage_state.json'), 'w', encoding='utf-8').write(json.dumps(rep, indent=1, default=str, ensure_ascii=False))
unreal.log_warning('[CageState] wire COMPLETE')
