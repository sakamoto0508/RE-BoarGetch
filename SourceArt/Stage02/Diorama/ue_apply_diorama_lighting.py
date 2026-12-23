"""Stage選択ジオラマの陰影（疑似ライティング）を作り直す。headless commandlet:
  sh Tools/Verification/run_ue_py.sh C:/UnrealGames/REBoarGetch/SourceArt/Stage02/Diorama/ue_apply_diorama_lighting.py

1. /Game/REBoarGetch/UI/StagePreview/M_Preview_VertexColor: Unlit。頂点カラー × (環境光 + 主光 + 補助光) × 下端の陰り。
   向き・強さ・色はすべてParameter。ゲーム本編・ロビーの照明を使わず、ジオラマだけで陰影が完結する。
   Assetは削除せずグラフだけ作り直す（Static Mesh既定マテリアル・MI・BPからの参照を保つ）。
2. /Game/REBoarGetch/UI/StagePreview/MI_Preview_Diorama: 上のInstance。Editorでの調整はここで行い、Stage 1・2で共有する。
3. BP_Stage01_Diorama / BP_Stage02_Diorama: Partsのマテリアルを MI_Preview_Diorama へ差し替える（配置は変えない）。
結果: SourceArt/Stage02/Logs/ue_apply_diorama_lighting.json
build_material() は ue_apply_diorama.py（ジオラマの再取り込み）からも使う。"""
import json, os, traceback
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), 'Logs', 'ue_apply_diorama_lighting.json')
BASE = '/Game/REBoarGetch/UI/StagePreview'
MATERIAL = BASE + '/M_Preview_VertexColor'
INSTANCE = BASE + '/MI_Preview_Diorama'
DIORAMAS = (BASE + '/BP_Stage01_Diorama', BASE + '/BP_Stage02_Diorama')
ML = unreal.MaterialEditingLibrary
AS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
AT = unreal.AssetToolsHelpers.get_asset_tools()

# 既定値。カメラはActorローカルのYaw 45°方向（-X-Y側から+X+Y側）を俯角30°で見下ろし、ジオラマ側が回る。
# 主光は画面の左上手前から当て、上面 > 左側面 > 右側面の3段の明暗を作る。補助光は右側の影を潰さない程度。
# 計算例（頂点カラーへの倍率）: 上面 約0.95、主光側の側面 約0.85、カメラ正面 約0.7、影側 約0.55。
DEFAULTS = {
    'KeyDirection': (0.06, -0.69, 0.72),    # 主光の来る向き（World、正規化して使う）
    'KeyColor': (1.0, 0.97, 0.92),          # 主光の色（わずかに暖色。ジオラマの色を変えない範囲）
    'KeyIntensity': 0.62,
    'FillDirection': (-0.08, 0.91, 0.40),   # 補助光の来る向き（主光の反対側の低い位置）
    'FillColor': (0.82, 0.90, 1.0),         # 補助光の色（わずかに寒色）
    'FillIntensity': 0.2,
    'Ambient': 0.42,                        # 全方向からの明るさ。影側が黒く潰れない下限
    'BaseShadeAmount': 0.72,                # 島の下端の明るさの倍率。接地感と厚みを出す
    'BaseShadeBottom': -45.0,               # 部品の原点からの高さ（cm）。ここから下が最も暗い
    'BaseShadeTop': 10.0,                   # この高さより上は陰らない（草地・建物には掛からない）
}


def log(m):
    unreal.log_warning('[DioramaLighting] ' + m)


def build_material(R=None):
    """M_Preview_VertexColor を（無ければ作って）疑似ライティングのグラフへ作り直し、保存して返す。"""
    m = unreal.load_asset(MATERIAL)
    if not m:
        m = AT.create_asset('M_Preview_VertexColor', BASE, unreal.Material, unreal.MaterialFactoryNew())
    ML.delete_all_material_expressions(m)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)

    def node(cls, x, y, **props):
        e = ML.create_material_expression(m, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def vec(name, x, y):
        r, g, b = DEFAULTS[name]
        return node(unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(r, g, b, 1))

    def scalar(name, x, y):
        return node(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=DEFAULTS[name])

    def link(a, b, pin, out=''):
        assert ML.connect_material_expressions(a, out, b, pin), (a, b, pin)

    def binary(cls, a, b, x, y):
        e = node(cls, x, y)
        link(a, e, 'A')
        link(b, e, 'B')
        return e

    normal = node(unreal.MaterialExpressionPixelNormalWS, -1600, 0)

    def light(prefix, y):
        # saturate(dot(N, normalize(Direction))) × Color × Intensity
        d = node(unreal.MaterialExpressionNormalize, -1400, y)
        link(vec(prefix + 'Direction', -1600, y), d, 'VectorInput')
        lambert = node(unreal.MaterialExpressionSaturate, -1000, y)
        link(binary(unreal.MaterialExpressionDotProduct, normal, d, -1200, y), lambert, '')
        color = binary(unreal.MaterialExpressionMultiply, vec(prefix + 'Color', -1200, y + 120), scalar(prefix + 'Intensity', -1200, y + 240), -1000, y + 160)
        return binary(unreal.MaterialExpressionMultiply, lambert, color, -800, y)

    key = light('Key', -300)
    fill = light('Fill', 150)
    lit = binary(unreal.MaterialExpressionAdd, binary(unreal.MaterialExpressionAdd, key, fill, -600, -100), scalar('Ambient', -800, 450), -450, 0)

    # 下端の陰り: 部品原点からの高さで、島の側面の下ほど暗くする。回転は水平なので高さは変わらない。
    world_z = node(unreal.MaterialExpressionComponentMask, -1400, 700, r=False, g=False, b=True, a=False)
    link(node(unreal.MaterialExpressionWorldPosition, -1600, 700), world_z, '')
    object_z = node(unreal.MaterialExpressionComponentMask, -1400, 820, r=False, g=False, b=True, a=False)
    link(node(unreal.MaterialExpressionObjectPositionWS, -1600, 820), object_z, '')
    height = binary(unreal.MaterialExpressionSubtract, world_z, object_z, -1200, 760)
    bottom = scalar('BaseShadeBottom', -1200, 900)
    span = binary(unreal.MaterialExpressionSubtract, scalar('BaseShadeTop', -1200, 1000), bottom, -1000, 960)
    ratio = node(unreal.MaterialExpressionSaturate, -600, 800)
    link(binary(unreal.MaterialExpressionDivide, binary(unreal.MaterialExpressionSubtract, height, bottom, -1000, 800), span, -800, 800), ratio, '')
    base = node(unreal.MaterialExpressionLinearInterpolate, -400, 700)
    link(scalar('BaseShadeAmount', -600, 650), base, 'A')
    base.set_editor_property('const_b', 1.0)
    link(ratio, base, 'Alpha')

    vc = node(unreal.MaterialExpressionVertexColor, -450, -300)
    shaded = binary(unreal.MaterialExpressionMultiply, binary(unreal.MaterialExpressionMultiply, vc, lit, -250, -150), base, -100, 0)
    ML.connect_material_property(shaded, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ML.recompile_material(m)
    assert AS.save_loaded_asset(m, False), MATERIAL
    if R is not None:
        R.setdefault('saved', []).append(MATERIAL)
        R['parameters'] = {'scalar': [str(n) for n in ML.get_scalar_parameter_names(m)], 'vector': [str(n) for n in ML.get_vector_parameter_names(m)]}
    return m


def build_instance(m, R):
    mi = unreal.load_asset(INSTANCE)
    if not mi:
        mi = AT.create_asset('MI_Preview_Diorama', BASE, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    ML.set_material_instance_parent(mi, m)
    assert AS.save_loaded_asset(mi, False), INSTANCE
    R['saved'].append(INSTANCE)
    return mi


def assign(mi, R):
    for path in DIORAMAS:
        bp = unreal.load_asset(path)
        cdo = unreal.get_default_object(bp.generated_class())
        parts = list(cdo.get_editor_property('parts'))
        for p in parts:
            p.set_editor_property('material', mi)
        cdo.set_editor_property('parts', parts)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        assert AS.save_loaded_asset(bp, False), path
        R['saved'].append(path)
        R.setdefault('parts', {})[path] = [(p.get_editor_property('mesh').get_name(), p.get_editor_property('material').get_path_name()) for p in parts]


if __name__ == '__main__':
    R = {'saved': []}
    try:
        material = build_material(R)
        assign(build_instance(material, R), R)
        R['status'] = 'COMPLETE'
    except Exception:
        R['error'] = traceback.format_exc()
        unreal.log_error(R['error'])
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8') as f:
        json.dump(R, f, indent=1, ensure_ascii=False)
    log(R.get('status', 'ERROR'))
