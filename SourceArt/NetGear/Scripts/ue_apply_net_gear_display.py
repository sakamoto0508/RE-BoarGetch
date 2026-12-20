"""SK_NetGear をゲーム中・展示で表示できるようにする（headless commandlet、再実行可）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/NetGear/Scripts/ue_apply_net_gear_display.py"

1. SK_NetGear が使う親 Material に「Skeletal Mesh で使う」（bUsedWithSkeletalMesh）を付けて保存する。
   - 対象：M_RecoveryBatteryCell（白・青・黄の親）、M_BoarRadarSignal（発光の親）、M_NetGearMesh（網）
   - Editor では足りない Usage を自動で付けてその場で描くが、保存はされない。
   - -game やパッケージでは付け足せないので、Default Material（灰色のチェッカー）で描かれてしまう。
2. ガジェットエリアの展示 BP_Display_Net の Mesh を SK_NetGear に差し替える。
   - 旧アミ用の Material 上書き（マテリアル）は外す。Transform はそのまま。
   - SK_NetGear は旧アミと同じ Skeleton・原点・寸法なので、置き場所はずれない。
3. BP_Display_Net を置いている Level を探し、置いた Actor が Mesh・Material を個別に上書きしていないか調べる。
   - 上書きがあれば、新しい Mesh に合わせて外し、その Level を保存する。
- 旧モデル mushitoriami は削除しない。L_Title（タイトル演出）は対象外。
Log: SourceArt/NetGear/Logs/ue_apply_net_gear_display.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NEW = '/Game/REBoarGetch/Art/Meshes/NetGear/SK_NetGear'
OLD = '/Game/REBoarGetch/Art/Meshes/Net/mushitoriami'
DISPLAY_BP = '/Game/REBoarGetch/BP/Lobby/BP_Display_Net'
E, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
rep = {}


def base_materials(sk):
    out = {}
    for m in sk.get_editor_property('materials'):
        mi = m.get_editor_property('material_interface')
        base = mi.get_base_material() if mi else None
        if base:
            out[base.get_path_name().split('.')[0]] = base
    return out


def ensure_skeletal_usage(sk):
    res = {}
    for path, base in base_materials(sk).items():
        had = base.get_editor_property('used_with_skeletal_mesh')
        if not had:
            base.set_editor_property('used_with_skeletal_mesh', True)
            MEL.recompile_material(base)
            res[path] = {'had_flag': False, 'saved': E.save_loaded_asset(base, False)}
        else:
            res[path] = {'had_flag': True}
    return res


def mesh_component_of_bp(bp):
    cdo = unreal.get_default_object(bp.generated_class())
    comp = cdo.get_editor_property('skeletal_mesh_component')
    return cdo, comp


def comp_state(c):
    sk = c.get_editor_property('skeletal_mesh_asset')
    return {'mesh': sk.get_path_name() if sk else None,
            'override_materials': [m.get_path_name() if m else None for m in c.get_editor_property('override_materials')],
            'scale': [round(v, 3) for v in (c.get_editor_property('relative_scale3d').x,
                                            c.get_editor_property('relative_scale3d').y,
                                            c.get_editor_property('relative_scale3d').z)]}


def apply_display_bp(new_mesh):
    bp = unreal.load_asset(DISPLAY_BP)
    _, comp = mesh_component_of_bp(bp)
    before = comp_state(comp)
    comp.set_editor_property('skeletal_mesh_asset', new_mesh)
    comp.set_editor_property('override_materials', [])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = E.save_loaded_asset(bp, False)
    bp = unreal.load_asset(DISPLAY_BP)
    _, comp = mesh_component_of_bp(bp)
    return {'before': before, 'after': comp_state(comp), 'saved': saved}


def display_levels():
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
    refs = [str(p) for p in reg.get_referencers(DISPLAY_BP, opt) or []]
    levels = [p for p in refs if E.does_asset_exist(p) and
              isinstance(unreal.EditorAssetLibrary.find_asset_data(p).get_asset(), unreal.World)]
    return refs, levels


def fix_instances(level, new_mesh, cls):
    unreal.EditorLoadingAndSavingUtils.load_map(level)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    out, changed = [], False
    for a in eas.get_all_level_actors():
        if a.get_class() != cls:
            continue
        c = a.get_component_by_class(unreal.SkeletalMeshComponent)
        st = comp_state(c)
        t = a.get_actor_transform()
        st.update({'actor': a.get_actor_label(),
                   'loc': [round(t.translation.x, 1), round(t.translation.y, 1), round(t.translation.z, 1)],
                   'actor_scale': [round(t.scale3d.x, 3), round(t.scale3d.y, 3), round(t.scale3d.z, 3)]})
        if st['mesh'] != new_mesh.get_path_name() or st['override_materials']:
            c.set_editor_property('skeletal_mesh_asset', new_mesh)
            c.set_editor_property('override_materials', [])
            st['fixed_instance_override'] = True
            changed = True
        out.append(st)
    saved = unreal.EditorLoadingAndSavingUtils.save_current_level() if changed else None
    return {'actors': out, 'level_saved': saved}


def main():
    try:
        new_mesh = unreal.load_asset(NEW)
        assert new_mesh and E.does_asset_exist(OLD)
        rep['skeletal_usage'] = ensure_skeletal_usage(new_mesh)
        rep['display_bp'] = apply_display_bp(new_mesh)
        refs, levels = display_levels()
        rep['display_referencers'] = refs
        cls = unreal.load_asset(DISPLAY_BP).generated_class()
        rep['levels'] = {lv: fix_instances(lv, new_mesh, cls) for lv in levels}
        rep['old_kept'] = E.does_asset_exist(OLD)
        rep['ok'] = True
    except Exception:
        rep['ok'] = False
        rep['error'] = traceback.format_exc()
        unreal.log_error(rep['error'])
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_apply_net_gear_display.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, indent=1, ensure_ascii=False, default=str)
    unreal.log_warning('[NetGear] display COMPLETE ok=%s' % rep.get('ok'))


main()
