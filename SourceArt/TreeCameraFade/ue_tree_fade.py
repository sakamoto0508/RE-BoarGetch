"""カメラが木の葉や枝に入ったときに画面が緑で埋まるのを防ぐ、近距離フェード材質を作り、ステージの木へ適用する。
UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this> [materials] [levels] [check]" -unattended -AllowCommandletRendering

materials: LPRiverForestの木の材質を /Game/REBoarGetch/Art/TreeCameraFade へ複製し、カメラに近い部分をディザで抜く。
levels   : L_Stage01 / L_Stage02 の木（SM_LPTree* / SM_LPPineTree*）の材質だけを差し替えて保存する。位置や形は変えない。
check    : 差し替え漏れを数えるだけ（保存しない）。
フェード距離は MI_TreeCameraFade_LowPoly の CameraFadeStart / CameraFadeEnd（cm）で調整する。"""
import sys, unreal

SRC = '/Game/ThirdParty/LPRiverForest/Materials/'
DST = '/Game/REBoarGetch/Art/TreeCameraFade/'
BASE, INST = 'M_TreeCameraFade', 'MI_TreeCameraFade_LowPoly'
LEAVES = {'MI_TreeLeaves': 'MI_TreeCameraFade_Leaves', 'MI_TreeTrunk': 'MI_TreeCameraFade_Trunk',
          'MI_PineTreeLeaves': 'MI_TreeCameraFade_PineLeaves', 'MI_PineTreeTrunk': 'MI_TreeCameraFade_PineTrunk'}
LEVELS = ['/Game/REBoarGetch/Levels/Stage01/L_Stage01', '/Game/REBoarGetch/Levels/Stage02/L_Stage02']
MESHES = ['SM_LPTree0%d' % i for i in range(1, 6)] + ['SM_LPPineTree0%d' % i for i in range(1, 4)]
E, M, P = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty


def log(*a):
    unreal.log_warning('[TreeFade] ' + ' '.join(str(x) for x in a))


def materials():
    if E.does_asset_exist(DST + BASE):
        log('材質は作成済み（調整値を残すため作り直さない）')
        return
    mat = E.duplicate_asset(SRC + 'M_LowPoly', DST + BASE)
    add = lambda cls, x, y: M.create_material_expression(mat, cls, x, y)
    pos, cam = add(unreal.MaterialExpressionWorldPosition, -1400, 1600), add(unreal.MaterialExpressionCameraPositionWS, -1400, 1700)
    dist = add(unreal.MaterialExpressionDistance, -1150, 1640)
    M.connect_material_expressions(pos, '', dist, 'A')
    M.connect_material_expressions(cam, '', dist, 'B')
    ends = []
    for i, (name, value) in enumerate((('CameraFadeStart', 380.0), ('CameraFadeEnd', 520.0))):
        n = add(unreal.MaterialExpressionScalarParameter, -1150, 1760 + 100 * i)
        n.set_editor_property('parameter_name', name)
        n.set_editor_property('default_value', value)
        n.set_editor_property('group', 'CameraFade')
        ends.append(n)
    step = add(unreal.MaterialExpressionSmoothStep, -900, 1700)
    M.connect_material_expressions(ends[0], '', step, 'Min')
    M.connect_material_expressions(ends[1], '', step, 'Max')
    M.connect_material_expressions(dist, '', step, 'Value')
    dither = add(unreal.MaterialExpressionMaterialFunctionCall, -650, 1700)
    dither.set_material_function(unreal.load_asset('/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA'))
    assert M.connect_material_expressions(step, '', dither, 'Alpha Threshold')
    # 影は抜かない。カメラが近づいても木漏れ日や地面の影が変わらないようにする。
    one, shadow = add(unreal.MaterialExpressionConstant, -650, 1880), add(unreal.MaterialExpressionShadowReplace, -350, 1740)
    one.set_editor_property('r', 1.0)
    assert M.connect_material_expressions(dither, '', shadow, 'Default')
    assert M.connect_material_expressions(one, '', shadow, 'Shadow')
    assert M.connect_material_property(shadow, '', P.MP_OPACITY_MASK)
    M.recompile_material(mat)
    E.save_loaded_asset(mat, False)

    inst = E.duplicate_asset(SRC + 'Common/MI_LowPoly', DST + INST)
    M.set_material_instance_parent(inst, mat)
    # 元の親材質は「Maskedでも不透明扱い」の内部フラグを持ち、親をMaskedにしても抜けない。インスタンス側で上書きする。
    o = inst.get_editor_property('base_property_overrides')
    o.set_editor_property('override_blend_mode', True)
    o.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    inst.set_editor_property('base_property_overrides', o)
    for n, v in (('CameraFadeStart', 380.0), ('CameraFadeEnd', 520.0)):
        M.set_material_instance_scalar_parameter_value(inst, n, v)
    M.update_material_instance(inst)
    E.save_loaded_asset(inst, False)
    for s, d in LEAVES.items():
        src, m = unreal.load_asset(SRC + 'Trees/' + s), E.duplicate_asset(SRC + 'Trees/' + s, DST + d)
        M.set_material_instance_parent(m, inst)
        M.update_material_instance(m)
        E.save_loaded_asset(m, False)
        # 親を替えても見た目の値が元と同じことを確かめる。
        for k in M.get_scalar_parameter_names(src):
            a, b = (M.get_material_instance_scalar_parameter_value(x, k) for x in (src, m))
            assert abs(a - b) < 1e-4, (s, k, a, b)
        for k in M.get_vector_parameter_names(src):
            a, b = (M.get_material_instance_vector_parameter_value(x, k) for x in (src, m))
            assert a.is_near_equal(b, 1e-4), (s, k, a, b)
        for k in M.get_static_switch_parameter_names(src):
            a, b = (M.get_material_instance_static_switch_parameter_value(x, k) for x in (src, m))
            assert a == b, (s, k, a, b)
        assert m.get_blend_mode() == unreal.BlendMode.BLEND_MASKED, d
        log('作成', d, m.get_blend_mode())


def levels(save):
    new = {k: unreal.load_asset(DST + v) for k, v in LEAVES.items()}
    assert all(new.values())
    for path in LEVELS:
        unreal.EditorLoadingAndSavingUtils.load_map(path)
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        assert world.get_path_name().startswith(path)
        trees = done = left = 0
        for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                if not c.static_mesh or c.static_mesh.get_name() not in MESHES:
                    continue
                trees += 1
                for i, m in enumerate(c.get_materials()):
                    if m and m.get_name() in new:
                        left += 1
                        if save:
                            c.modify()
                            c.set_material(i, new[m.get_name()])
                            done += 1
        if done:
            assert unreal.EditorLoadingAndSavingUtils.save_packages([world.get_outermost()], False), path
        log(path, '木', trees, '差し替え', done, '未適用', left - done)


args = [a for a in sys.argv[1:]] or ['materials', 'levels']
if 'materials' in args: materials()
if 'levels' in args: levels(True)
if 'check' in args: levels(False)
log('COMPLETE')
