"""BP_NetGadget（プレイヤーが持つアミ）の見た目を SK_NetGear に差し替える。何度実行しても同じ結果になる。

- Component（mushitoriami）の名前・Transform（スケール 0.63）・Socket・捕獲判定（CaptureCollision）は変えない。
  SK_NetGear は既存アミと同じ Skeleton・原点・輪と袋の位置なので、見た目と判定の関係は変わらない。
- 旧モデル（/Game/REBoarGetch/Art/Meshes/Net/mushitoriami）は削除しない。BP_Display_Net・L_Title は差し替えない。
- 差し替え前後で、Actor 空間の輪の中心（Mesh の Bounds の中心）と捕獲判定の中心・半径を比べて記録する。

Editorを閉じた状態で、Git Bashでプロジェクトのルートから実行する：
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/NetGear/Scripts/ue_apply_net_gear.py"
結果：SourceArt/NetGear/Logs/ue_apply_net_gear.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BP = '/Game/REBoarGetch/BP/Gadget/BP_NetGadget'
OLD = '/Game/REBoarGetch/Art/Meshes/Net/mushitoriami'
NEW = '/Game/REBoarGetch/Art/Meshes/NetGear/SK_NetGear'
E = unreal.EditorAssetLibrary
rep = {}


def vec(v):
    return [round(v.x, 2), round(v.y, 2), round(v.z, 2)]


def describe(mesh, comp):
    """Actor 空間での Mesh の Bounds（中心・大きさ）。Component は回転なし・一様スケールなので掛けるだけでよい。"""
    b = mesh.get_bounds()
    s = comp.get_editor_property('relative_scale3d').x
    loc = comp.get_editor_property('relative_location')
    return {'mesh': mesh.get_path_name(), 'materials': len(mesh.get_editor_property('materials')),
            'center_actor_cm': vec(loc + b.origin * s), 'size_actor_cm': vec(b.box_extent * 2 * s),
            'skeleton': mesh.get_editor_property('skeleton').get_path_name()}


try:
    bp = unreal.load_asset(BP)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    comps = [lib.get_object(lib.get_data(h)) for h in sds.k2_gather_subobject_data_for_blueprint(bp)]
    mesh_comp = next(c for c in comps if isinstance(c, unreal.SkeletalMeshComponent))
    capture = next(c for c in comps if isinstance(c, unreal.SphereComponent))
    old_mesh, new_mesh = unreal.load_asset(OLD), unreal.load_asset(NEW)
    assert old_mesh and new_mesh
    assert old_mesh.get_editor_property('skeleton') == new_mesh.get_editor_property('skeleton'), 'skeleton differs'
    rep['component'] = mesh_comp.get_name()
    rep['before'] = describe(mesh_comp.get_editor_property('skeletal_mesh_asset'), mesh_comp)
    rep['capture'] = {'center_actor_cm': vec(capture.get_editor_property('relative_location')),
                      'radius_cm': round(capture.get_editor_property('sphere_radius') * capture.get_editor_property('relative_scale3d').x, 2)}
    mesh_comp.set_editor_property('skeletal_mesh_asset', new_mesh)
    # 旧アミ用に Material を上書きしていた場合は、SK_NetGear の5スロットを使うため外す
    mesh_comp.set_editor_property('override_materials', [])
    rep['after'] = describe(mesh_comp.get_editor_property('skeletal_mesh_asset'), mesh_comp)
    rep['transform_kept'] = {'loc': vec(mesh_comp.get_editor_property('relative_location')),
                             'scale': vec(mesh_comp.get_editor_property('relative_scale3d'))}
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    rep['saved'] = E.save_loaded_asset(bp, only_if_is_dirty=False)
    rep['old_kept'] = E.does_asset_exist(OLD)
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_apply_net_gear.json'), 'w', encoding='utf-8').write(json.dumps(rep, indent=1, default=str, ensure_ascii=False))
unreal.log_warning('[NetGear] apply COMPLETE')
