"""研究所の展示台（中央の研究ステーション）に、試用対象ガジェットを3Dホログラムで出す設定をします（commandlet、何度実行しても同じ結果）。

  sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/GadgetHologram/Scripts/setup_gadget_hologram.py"   （エディタを閉じた状態で）

作るもの・変えるもの
  /Game/REBoarGetch/Art/VFX/GadgetHologram/M_GadgetHologram   3D用のホログラムMaterial（Surface・Translucent・Unlit、Shaders/GadgetHologram.hlsl）
  /Game/REBoarGetch/Art/VFX/GadgetHologram/MI_GadgetHologram  色・走査線・縁の光などの見た目の値（調整はここ）
  /Game/REBoarGetch/BP/GadgetLab/BP_GadgetHologramDisplay      展示Actor（親 ABoarGadgetHologramDisplay）。浮遊・回転・切替の時間はClass Defaults
  GadgetCatalogの各GadgetDataAsset                            HologramDisplay（展示するMeshと置き方。DISPLAYの値）
  BP_GadgetLab_LoadoutTerminal                                 StationDisplay（固定のアミの展示）を BP_GadgetHologramDisplay へ差し替え
  L_GadgetLab_Redesign_ArtPass                                 差し替えた展示を作り直して保存（配置は変えない）
-HologramLookOnly を付けると、見た目の値（MI_GadgetHologram）と展示Actorの既定値だけを更新します（他のアセットとLevelは保存しない）。
-HologramStationOnly を付けると、端末BPの展示の差し替えとLevelの保存だけを行います（Material・Data Asset・展示Actorは保存しない）。
-HologramSignOnly を付けると、展示Actorの名前表示の有無（SHOW_SIGN）だけを更新します（他のアセットとLevelは保存しない）。
結果は Saved/Verification/GadgetHologram/setup_gadget_hologram.json。
"""
import json
import pathlib
import sys
import traceback
import unreal

ROOT = pathlib.Path(unreal.Paths.project_dir()).resolve()
sys.path.insert(0, str(ROOT / 'SourceArt/CRTUI/Scripts'))
import crt_common as C  # noqa: E402

SRC = ROOT / 'SourceArt/GadgetHologram'
MAT_DIR = '/Game/REBoarGetch/Art/VFX/GadgetHologram'
BP_DIR = '/Game/REBoarGetch/BP/GadgetLab'
BP_NAME = 'BP_GadgetHologramDisplay'
TERMINAL = '/Game/REBoarGetch/BP/GadgetLab/BP_GadgetLab_LoadoutTerminal'
LEVEL = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
OUT_DIR = ROOT / 'Saved/Verification/GadgetHologram'

# 研究ステーションのTrigger（ワールドZ 195）からの位置。投影の渦の中央、天面から浮いた高さに置きます。
STATION_OFFSET = (0.0, 0.0, 55.0)
# 展示Actorの既定値（BPのClass Defaultsへ）。
DISPLAY_DEFAULTS = {
    'fit_size': 155.0, 'rotation_period': 16.0, 'bob_amplitude': 7.0, 'bob_period': 2.6,
    'dissolve_duration': 0.2, 'form_duration': 0.4,
}
# ホログラムの上の名前表示を出すか。Falseなら看板のActorを作りません（ほかの施設サインには影響しない）。
SHOW_SIGN = False
SIGN_HEIGHT = 128.0
# 名前表示の初期の向き（文字面は+X）。入口側（-X）へ向けておき、ゲーム中はカメラの方へ水平に向き直ります。
SIGN_YAW = 180.0
# GadgetId: 展示用のMeshと置き方。Mesh以外は既定（Bounds合わせ・倍率1）からの補正だけ書きます。
DISPLAY = {
    'Net': {'mesh': '/Game/REBoarGetch/Art/Meshes/NetGear/SK_NetGear', 'scale': 1.3, 'rotation': (-55.0, 0.0, 0.0)},
    'BoarRadar': {'mesh': '/Game/REBoarGetch/Art/Meshes/BoarRadar/SM_BoarRadar', 'scale': 0.85, 'rotation': (0.0, 0.0, 0.0)},
}
SCALARS = {
    # 背景は白い壁・水色のゲート・水色の渦で、どれも明るい。ゲーム画面（PS1+CRTの低解像度）では明るい水色のモデルは
    # 背景に溶けて見えないため、本体は濃い青でほぼ不透明（Opacityは陰影・走査線で減る分を見込んで1より大きく）にし、縁だけを光らせます。
    'Opacity': 1.9, 'RimOpacity': 1.0, 'RimPower': 2.6, 'RimGlow': 3.0, 'Brightness': 1.5, 'ShadeContrast': 0.5,
    'ScanlineDensity': 30.0, 'ScanlineSpeed': 0.8, 'ScanlineStrength': 0.35,
    'SweepPeriod': 3.2, 'SweepWidth': 6.0, 'SweepStrength': 0.8,
    'NoiseStrength': 0.08, 'FlickerStrength': 0.06, 'DepthBias': 1.0,
    'FormBandWidth': 4.0, 'FormGlow': 10.0,
}
STATE_SCALARS = {'FormProgress': 1.0, 'Fade': 1.0, 'FormBaseZ': 0.0, 'FormTopZ': 100.0}
VECTORS = {
    'HologramColor': (0.01, 0.1, 0.7, 1.0),
    'RimColor': (0.3, 0.95, 1.0, 1.0),
}
OUT = {'errors': [], 'definitions': {}}


def build_material():
    mel = C.MEL
    mat = C.ensure_asset('M_GadgetHologram', MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_SURFACE)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', False)
    # 展示はStatic MeshとSkeletal Meshの両方に使う（使用フラグが無いと実行時に描けない）。
    mat.set_editor_property('used_with_skeletal_mesh', True)
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property('code', (SRC / 'Shaders/GadgetHologram.hlsl').read_text(encoding='utf-8'))
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property('description', 'Gadget Hologram (SourceArt/GadgetHologram/Shaders/GadgetHologram.hlsl)')
    scalars = list(STATE_SCALARS.items()) + list(SCALARS.items())
    names = ['WorldZ', 'Normal', 'CameraVec', 'PixelDepth', 'CustomDepth', 'Time'] + [n for n, _ in scalars] + list(VECTORS)
    inputs = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        inputs.append(ci)
    custom.set_editor_property('inputs', inputs)

    def mask(src, out, channels, x, y):
        m = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
        for c in 'rgba':
            m.set_editor_property(c, c in channels)
        mel.connect_material_expressions(src, out, m, '')
        return m

    y = -1200
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1100, y)
    mel.connect_material_expressions(mask(wp, '', 'b', -900, y), '', custom, 'WorldZ')
    y += 90
    for n, cls in (('Normal', unreal.MaterialExpressionVertexNormalWS), ('CameraVec', unreal.MaterialExpressionCameraVectorWS),
                   ('PixelDepth', unreal.MaterialExpressionPixelDepth), ('Time', unreal.MaterialExpressionTime)):
        e = mel.create_material_expression(mat, cls, -900, y)
        mel.connect_material_expressions(e, '', custom, n)
        y += 90
    cd = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -1100, y)
    cd.set_editor_property('scene_texture_id', unreal.SceneTextureId.PPI_CUSTOM_DEPTH)
    mel.connect_material_expressions(mask(cd, 'Color', 'r', -900, y), '', custom, 'CustomDepth')
    y += 120
    for n, default in scalars:
        e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', default)
        mel.connect_material_expressions(e, '', custom, n)
        y += 70
    for n, default in VECTORS.items():
        e = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', unreal.LinearColor(*default))
        mel.connect_material_expressions(e, '', custom, n)
        y += 130
    mel.connect_material_property(mask(custom, '', 'rgb', 0, -60), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(mask(custom, '', 'a', 0, 60), '', unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    OUT['material'] = C.E.save_loaded_asset(mat, False)

    return build_instance(mat)


def build_instance(mat):
    mel = C.MEL
    mi = C.ensure_asset('MI_GadgetHologram', MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', mat)
    mel.clear_all_material_instance_parameters(mi)
    for k, v in SCALARS.items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in VECTORS.items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    mel.update_material_instance(mi)
    OUT['instance'] = C.E.save_loaded_asset(mi, False)
    return mi


def set_definitions():
    gi = unreal.get_default_object(unreal.load_class(None, '/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C'))
    for cls in gi.get_editor_property('gadget_catalog'):
        d = unreal.get_default_object(cls).get_editor_property('gadget_definition')
        gid = str(d.get_editor_property('gadget_id'))
        conf = DISPLAY.get(gid)
        if conf is None:
            OUT['definitions'][gid] = 'no display data (not shown)'
            continue
        s = unreal.BoarGadgetHologramSettings()
        s.set_editor_property('mesh', unreal.load_asset(conf['mesh']))
        s.set_editor_property('mesh_transform', unreal.Transform())
        s.set_editor_property('fit_to_bounds', True)
        s.set_editor_property('scale', conf['scale'])
        s.set_editor_property('offset', unreal.Vector(*conf.get('offset', (0.0, 0.0, 0.0))))
        p, yw, r = conf['rotation']
        s.set_editor_property('initial_rotation', unreal.Rotator(roll=r, pitch=p, yaw=yw))
        s.set_editor_property('pivot_offset', unreal.Vector(*conf.get('pivot', (0.0, 0.0, 0.0))))
        d.set_editor_property('hologram_display', s)
        OUT['definitions'][gid] = C.E.save_loaded_asset(d, False)


def apply_sign(bp, cdo):
    cdo.set_editor_property('face_sign_to_camera', SHOW_SIGN)
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    found = 0
    for h in sub.k2_gather_subobject_data_for_blueprint(bp):
        comp = lib.get_object(lib.get_data(h))
        if isinstance(comp, unreal.ChildActorComponent) and comp.get_name().startswith('NameSign'):
            comp.set_editor_property('child_actor_class', unreal.FacilitySign if SHOW_SIGN else None)
            comp.set_editor_property('relative_location', unreal.Vector(0, 0, SIGN_HEIGHT))
            comp.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=0.0, yaw=SIGN_YAW))
            if SHOW_SIGN:
                comp.get_editor_property('child_actor_template').set_editor_property('tier', unreal.FacilitySignTier.FACILITY_LABEL)
            found += 1
    if found == 0:
        raise C.SetupError('NameSign not found in ' + BP_NAME)


def update_sign_only():
    path = BP_DIR + '/' + BP_NAME
    bp = unreal.load_asset(path)
    apply_sign(bp, unreal.get_default_object(unreal.load_class(None, path + '.' + BP_NAME + '_C')))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    OUT['display_bp'] = C.E.save_loaded_asset(bp, False)


def build_display(mi):
    path = BP_DIR + '/' + BP_NAME
    if not C.E.does_asset_exist(path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property('parent_class', unreal.BoarGadgetHologramDisplay)
        C.TOOLS.create_asset(BP_NAME, BP_DIR, unreal.Blueprint, factory)
    bp = unreal.load_asset(path)
    cls = unreal.load_class(None, path + '.' + BP_NAME + '_C')
    cdo = unreal.get_default_object(cls)
    cdo.set_editor_property('hologram_material', mi)
    for k, v in DISPLAY_DEFAULTS.items():
        cdo.set_editor_property(k, v)
    apply_sign(bp, cdo)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    OUT['display_bp'] = C.E.save_loaded_asset(bp, False)
    return cls


def attach_to_station(display_cls):
    bp = unreal.load_asset(TERMINAL)
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    found = None
    for h in sub.k2_gather_subobject_data_for_blueprint(bp):
        comp = lib.get_object(lib.get_data(h))
        if isinstance(comp, unreal.ChildActorComponent) and comp.get_name().startswith('StationDisplay'):
            found = comp
    if found is None:
        raise C.SetupError('StationDisplay not found in ' + TERMINAL)
    found.set_editor_property('child_actor_class', display_cls)
    found.set_editor_property('relative_location', unreal.Vector(*STATION_OFFSET))
    found.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    found.set_editor_property('relative_scale3d', unreal.Vector(1, 1, 1))
    # クラスを差し替えても、ひな形は以前の展示の「ゲーム中は非表示」を引き継ぐ。エディタの撮影では見えるのにゲームでは出なくなるため外す。
    template = found.get_editor_property('child_actor_template')
    template.set_editor_property('hidden', False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    OUT['terminal'] = C.E.save_loaded_asset(bp, False)


def resave_level():
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    shown = []
    for a in sub.get_all_level_actors():
        if isinstance(a, unreal.BoarGadgetHologramDisplay):
            l = a.get_actor_location()
            a.set_editor_property('hidden', False)
            shown.append('%s @(%d,%d,%d)' % (a.get_actor_label(), l.x, l.y, l.z))
    OUT['level_displays'] = shown
    if len(shown) != 1:
        raise C.SetupError('expected one hologram display in the level, got %s' % shown)
    OUT['level'] = unreal.EditorLoadingAndSavingUtils.save_map(unreal.EditorLevelLibrary.get_editor_world(), LEVEL)


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    try:
        if '-HologramSignOnly' in unreal.SystemLibrary.get_command_line():
            update_sign_only()
            return
        if '-HologramLookOnly' in unreal.SystemLibrary.get_command_line():
            build_display(build_instance(unreal.load_asset(MAT_DIR + '/M_GadgetHologram')))
            return
        if '-HologramStationOnly' in unreal.SystemLibrary.get_command_line():
            attach_to_station(unreal.load_class(None, '%s/%s.%s_C' % (BP_DIR, BP_NAME, BP_NAME)))
            resave_level()
            return
        mi = build_material()
        set_definitions()
        attach_to_station(build_display(mi))
        resave_level()
    except Exception as e:  # noqa: BLE001
        OUT['errors'].append('%s\n%s' % (e, traceback.format_exc()))
    finally:
        write_result()


def write_result():
    (OUT_DIR / 'setup_gadget_hologram.json').write_text(json.dumps(OUT, ensure_ascii=False, indent=2), encoding='utf-8')
    unreal.log_warning('[GadgetHologramSetup] COMPLETE errors=%d' % len(OUT['errors']))


main()
