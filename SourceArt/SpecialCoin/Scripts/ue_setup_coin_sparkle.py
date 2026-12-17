"""特別コインの待機中のきらきら（まわりの星＋面の反射）のUE側Assetを作成・設定します（headless commandlet、再実行可）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/SpecialCoin/Scripts/ue_setup_coin_sparkle.py" -sparklestep=<step>

step
  vfx  : M_SpecialCoinSparkle（4つ角の星、半透明・Unlit）、NS_SpecialCoinSparkle（まわりで出続ける星）、
         NS_SpecialCoinShineFlare（反射の帯が抜けるふちの星3粒）を作成・設定
  wire : M_SpecialCoin へ反射の帯を足し、BP_SpecialCoin の Visual に2つのSystemを設定（Editorを閉じて実行）
Log: SourceArt/SpecialCoin/Logs/ue_setup_coin_sparkle_<step>.json

調整する場所
  星の量・大きさ・範囲・寿命 : 各NSの User Parameter（cmは等倍のコインでの値。コインの拡大率が自動で掛かる）
  星のふちの色               : BP_SpecialCoin の Visual → TwinkleColor
  星の中心の色・明るさ       : M_SpecialCoinSparkle の MidColor／CoreColor／CoreStart（大きいほど白い芯が小さい）／Brightness
  反射の帯の色・幅・強さ     : MI_SpecialCoin_* の Shine〜（既定値は M_SpecialCoin）
  反射の間隔・速さ           : Visual の TwinkleInterval〜／ShineMotion
明るい草地・空の上では加算合成だと白く飛ぶため、半透明にしてふちを濃い金色にしている。
"""
import json
import os
import traceback

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STEP = next((a.split('=', 1)[1] for a in unreal.SystemLibrary.get_command_line().split() if a.startswith('-sparklestep=')), 'vfx')
E, ML = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
TS = 'NiagaraToolsets.NiagaraToolset_System'
TPL = '/Niagara/DefaultAssets/Templates/Emitters/'
VFX = '/Game/REBoarGetch/Art/VFX/SpecialCoin'
MAT = 'M_SpecialCoinSparkle'
SPARKLE, FLARE = 'NS_SpecialCoinSparkle', 'NS_SpecialCoinShineFlare'
COIN_MAT = '/Game/REBoarGetch/Art/Meshes/SpecialCoin/M_SpecialCoin'
COIN_BP = '/Game/REBoarGetch/BP/SpecialCoin/BP_SpecialCoin'
FLOAT, COLOR = '/Script/Niagara.NiagaraFloat', '/Script/CoreUObject.LinearColor'
VEC2, VEC3, POS = '/Script/CoreUObject.Vector2f', '/Script/CoreUObject.Vector3f', '/Script/Niagara.NiagaraPosition'
EDGE = (1.0, 0.3, 0.0)
"""NiagaraのEditorプレビュー用の既定色。実行時はBPのTwinkleColorが入る。"""
rep = {'step': STEP}
CUR = {'ns': SPARKLE}

STAR_CODE = r'''
// Four-pointed star: white core -> MidColor -> edge colour C, with a soft glow of C around it.
float2 p = abs(UV - 0.5) * 2.0;
float s = 1.0 - (pow(p.x, Sharpness) + pow(p.y, Sharpness)) / 0.97;
float k1 = saturate((s - 0.12) / 0.25);
float k2 = saturate((s - CoreStart) / 0.2);
float3 col = lerp(lerp(C, MidColor, k1), CoreColor, k2) * Brightness;
float glow = saturate(1.0 - length(p) / 0.62);
float a = max(saturate(s / 0.05), glow * glow * GlowAmount);
return float4(col, a * A);
'''


# ---------------------------------------------------------------- Niagaraツール
def call(tool, args):
    r = unreal.ToolsetRegistry.execute_tool(TS, tool, json.dumps(args))
    err = str(r.get_editor_property('error'))
    if err:
        raise RuntimeError('%s: %s %s' % (tool, err, json.dumps(args)[:400]))
    val = r.get_value_as_json_string()
    data = json.loads(val) if val else None
    return json.loads(data) if isinstance(data, str) and data[:1] in '{[' else data


def sysref():
    return {'refPath': '%s/%s.%s' % (VFX, CUR['ns'], CUR['ns'])}


def ref(em='', script='', module='', inputs=None, renderer=-1):
    return {'system': sysref(), 'emitterName': em, 'scriptName': script, 'moduleName': module, 'rendererIndex': renderer,
            'inputNameStack': inputs or []}


def f(v):
    return {'struct': {'refPath': FLOAT}, 'value': {'value': v}}


def i32(v):
    return {'struct': {'refPath': '/Script/Niagara.NiagaraInt32'}, 'value': {'value': v}}


def h(expr):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression'}, 'value': {'hlslExpression': expr}}


def enum(path, value):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum'}, 'value': {'enum': {'refPath': path}, 'enumName': value}}


def setin(em, script, module, name, data):
    call('SetStackInputData', {'stackInputRef': ref(em, script, module, [name]), 'inputData': data})


def modules(em):
    return call('GetEmitterInputValues', {'emitterRef': ref(em)})['returnValue']


def set_parameters(em, script, attrs):
    """Set Parametersを1つ置き（既にあれば使い回し）、HLSLで値を与える。attrs: [(名前, 型, 既定値, 式)]"""
    found = [m['moduleName'] for m in modules(em) if m['moduleName'].startswith('SetVariables')
             and any(i.get('name') == attrs[0][0] for i in m.get('inputs', []))]
    if found:
        mod = found[0]
    else:
        mod = call('AddSetParametersModule', {'moduleLocationRef': ref(em, script), 'parameters': [
            {'variable': {'name': n, 'type': {'classStructOrEnum': {'refPath': t}}},
             'defaultValue': {'struct': {'refPath': t}, 'value': d}} for n, t, d, _ in attrs]})['returnValue']['moduleName']
    for n, _, _, expr in attrs:
        setin(em, script, mod, n, h(expr))


def build_system(name, em, template, variables):
    CUR['ns'] = name
    path = VFX + '/' + name
    if not E.does_asset_exist(path):
        call('CreateNiagaraSystem', {'assetName': name, 'assetPath': VFX,
                                     'templateSystem': {'refPath': '/Niagara/DefaultAssets/Templates/Systems/RadialBurst.RadialBurst'}})
    names = [e.get('emitterName') or e.get('name') for e in call('GetSystemSummary', {'system': sysref()})['returnValue']['emitters']]
    if em not in names:
        call('AddEmitter', {'system': sysref(), 'templateEmitter': {'refPath': TPL + template + '.' + template}, 'emitterName': em})
    for n in names:
        if n != em:
            call('RemoveEmitter', {'emitterToRemove': ref(n)})
    # 既存の値はEditorで調整されている可能性があるので、足りない変数だけを足す。
    have = json.dumps(call('GetUserVariables', {'system': sysref()}))
    todo = [{'name': n, 'description': d, 'type': {'classStructOrEnum': {'refPath': t}}, 'defaultValue': {'struct': {'refPath': t}, 'value': v}}
            for n, t, v, d in variables if '"%s"' % n not in have]
    if todo:
        call('AddUserVariables', {'system': sysref(), 'variablesToAdd': todo})


def finish_system(em):
    r = call('GetRendererData', {'rendererRef': ref(em, renderer=0)})
    props = json.loads(r['returnValue']['propertyValues'])
    props.update({'Material': {'refPath': '%s/%s.%s' % (VFX, MAT, MAT)}, 'Alignment': 'Unaligned', 'FacingMode': 'FaceCamera',
                  'bCastShadows': False})
    call('SetRendererData', {'renderer': ref(em, renderer=0), 'rendererData': {'propertyValues': json.dumps(props)}})
    call('SetEmitterData', {'emitter': ref(em), 'emitterData': {'propertyValues': json.dumps({'bLocalSpace': False})}})
    path = VFX + '/' + CUR['ns']
    assert E.save_asset(path, False), 'save ' + path
    rep[CUR['ns']] = {'compile': call('GetSystemCompileState', {'system': sysref()}), 'modules': [m['moduleName'] for m in modules(em)]}


# ---------------------------------------------------------------- 星
def v3(x, y, z):
    return {'x': x, 'y': y, 'z': z}


def fv(name, value, desc):
    return ('User.' + name, FLOAT, {'value': value}, desc)


COMMON = [('User.Color', COLOR, {'r': EDGE[0], 'g': EDGE[1], 'b': EDGE[2], 'a': 1.0}, 'star edge colour (C++ sets TwinkleColor)'),
          ('User.ToCamera', VEC3, v3(-1, 0, 0), 'horizontal unit vector from the coin to the camera (C++)')]
# コインの拡大率（BPのVisualのScale）。大きさ・位置の式に掛けて、コインを大きくしても見た目の比率を保つ。
SCALE = 'Engine.Owner.Scale.x'
# カメラから見た右方向（UEは左手系：Up x Forward、Forward = -ToCamera）。
RIGHT = 'float3(User.ToCamera.y, -User.ToCamera.x, 0.0)'
# 素早く開いて（寿命の30%）、ゆっくり閉じる。
POP = ('(Particles.NormalizedAge < 0.3 ? sin(1.5707963 * Particles.NormalizedAge / 0.3)'
       ' : cos(1.5707963 * (Particles.NormalizedAge - 0.3) / 0.7))')


def rnd(seed):
    """VectorVMのfracは負の入力で負を返すのでabsで0〜1にそろえる。"""
    return 'abs(frac(sin((float)Particles.UniqueID * 12.9898 + %s * 78.233 + Engine.Time * 3.71) * 43758.5453))' % seed


def star_particles(em, size, lifetime, start, rise):
    """1粒の見た目と動き。start（World、コイン中心から）は発生時に決めて固定し、浮遊だけコインに付いて行く。"""
    have = [m['moduleName'] for m in modules(em)]
    for mn in ('GravityForce', 'Drag', 'AddVelocity'):
        if mn in have:
            script = 'ParticleSpawnScript' if mn == 'AddVelocity' else 'ParticleUpdateScript'
            call('SetModuleEnabled', {'moduleRef': ref(em, script, mn), 'bEnabled': False})
    set_parameters(em, 'ParticleSpawnScript', [
        ('Particles.StartPos', VEC3, v3(0, 0, 0), start),
        ('Particles.StarSize', FLOAT, {'value': 10.0}, size),
        ('Particles.Lifetime', FLOAT, {'value': 0.6}, lifetime)])
    set_parameters(em, 'ParticleUpdateScript', [
        ('Particles.Position', POS, v3(0, 0, 0),
         'Engine.Owner.Position + (Particles.StartPos + float3(0.0, 0.0, %s * Particles.Age)) * %s' % (rise, SCALE)),
        ('Particles.SpriteSize', VEC2, {'x': 10, 'y': 10}, 'float2(1.0, 1.0) * max(Particles.StarSize * %s * %s, 0.01)' % (SCALE, POP)),
        ('Particles.SpriteRotation', FLOAT, {'value': 0.0}, '(Particles.MaterialRandom - 0.5) * 24.0 + (Particles.NormalizedAge - 0.3) * 20.0'),
        ('Particles.Color', COLOR, {'r': 1, 'g': 1, 'b': 1, 'a': 1},
         'float4(User.Color.rgb, saturate((1.0 - Particles.NormalizedAge) / 0.12))')])


def build_vfx():
    build_material()
    em = 'Stars'
    build_system(SPARKLE, em, 'Fountain', COMMON + [
        fv('SpawnRate', 6.5, 'stars per second'),
        fv('SizeMin', 14.0, 'smallest star (cm at coin scale 1, tip to tip)'),
        fv('SizeMax', 34.0, 'largest star (cm at coin scale 1, tip to tip)'),
        fv('LifetimeMin', 0.5, 'seconds'), fv('LifetimeMax', 0.85, 'seconds'),
        fv('RadiusMin', 23.0, 'nearest distance from the coin centre, seen from the camera (cm at coin scale 1)'),
        fv('RadiusMax', 36.0, 'farthest distance from the coin centre, seen from the camera (cm at coin scale 1)'),
        fv('DepthFront', 16.0, 'how far in front of the coin stars may appear (cm at coin scale 1)'),
        fv('DepthBack', 10.0, 'how far behind the coin stars may appear (cm at coin scale 1)'),
        fv('RiseSpeed', 5.0, 'upward drift (cm/s at coin scale 1)')])
    setin(em, 'EmitterUpdateScript', 'SpawnRate', 'SpawnRate', h('User.SpawnRate'))
    # 黄金角（2.4rad）ずつずらし、同じ場所へ続けて出ないようにする。大きさは小さい星を多めにする。
    angle = '((float)Particles.UniqueID * 2.4 + %s * 1.0)' % rnd('1.0')
    radius = 'lerp(User.RadiusMin, User.RadiusMax, %s)' % rnd('2.0')
    star_particles(em, 'lerp(User.SizeMin, User.SizeMax, pow(%s, 1.6))' % rnd('3.0'),
                   'lerp(User.LifetimeMin, User.LifetimeMax, %s)' % rnd('4.0'),
                   'User.ToCamera * lerp(-User.DepthBack, User.DepthFront, %s) + (%s * cos(%s) + float3(0.0, 0.0, 1.0) * sin(%s)) * %s'
                   % (rnd('5.0'), RIGHT, angle, angle, radius), 'User.RiseSpeed')
    finish_system(em)

    build_system(FLARE, em, 'SimpleSpriteBurst', COMMON + [
        fv('RimRadius', 21.0, 'distance of the main star from the coin centre (cm at coin scale 1, C++ sets TwinkleRadius)'),
        fv('SurfaceOffset', 7.0, 'offset toward the camera (cm at coin scale 1, C++ sets TwinkleSurfaceOffset)'),
        fv('MainSize', 32.0, 'main star (cm at coin scale 1, tip to tip)'),
        fv('CompanionSize', 12.0, 'the two small stars (cm at coin scale 1, tip to tip)'),
        fv('Duration', 0.6, 'main star lifetime (s); the small ones live 75% of it')])
    setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Behavior',
          enum('/Niagara/Enums/ENiagara_EmitterStateOptions.ENiagara_EmitterStateOptions', 'ENiagara_EmitterStateOptions::NewEnumerator1'))
    setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Duration', h('User.Duration'))
    setin(em, 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Count', i32(3))
    # 0番＝右上のふちの大きな星、1番＝その右下、2番＝その左上の小さな星。Poolで使い回してもUniqueIDの剰余で揃う。
    index = 'fmod((float)Particles.UniqueID, 3.0)'
    main = '(%s < 0.5)' % index
    second = '(%s < 1.5)' % index
    star_particles(em, '(%s ? User.MainSize : User.CompanionSize)' % main, '(%s ? User.Duration : User.Duration * 0.75)' % main,
                   'User.ToCamera * User.SurfaceOffset + (%s * (%s ? 0.75 : (%s ? 1.22 : 0.35)) + float3(0.0, 0.0, 1.0) * (%s ? 0.75 : (%s ? 0.35 : 1.22)))'
                   ' * User.RimRadius' % (RIGHT, main, second, main, second), '0.0')
    finish_system(em)


def expression(m, cls, x, y, **props):
    e = ML.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def custom_node(m, code, names, x, y, out):
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    return expression(m, unreal.MaterialExpressionCustom, x, y, code=code, output_type=out, inputs=ins)


def params(m, node, scalars, vectors, x, y):
    for i, (n, v) in enumerate(scalars):
        ML.connect_material_expressions(expression(m, unreal.MaterialExpressionScalarParameter, x, y + i * 90, parameter_name=n, default_value=v), '', node, n)
    for i, (n, v) in enumerate(vectors):
        ML.connect_material_expressions(
            expression(m, unreal.MaterialExpressionVectorParameter, x - 250, y + i * 200, parameter_name=n, default_value=unreal.LinearColor(*v, 1.0)), '', node, n)


def build_material():
    path = VFX + '/' + MAT
    if E.does_asset_exist(path):
        rep['material'] = 'kept'  # 作り直すときは .uasset をディスクから消して実行する
        return
    m = TOOLS.create_asset(MAT, VFX, unreal.Material, unreal.MaterialFactoryNew())
    for k, v in (('used_with_niagara_sprites', True), ('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT),
                 ('shading_model', unreal.MaterialShadingModel.MSM_UNLIT), ('two_sided', True)):
        m.set_editor_property(k, v)
    scalars = [('Sharpness', 0.55), ('GlowAmount', 0.45), ('Brightness', 1.1), ('CoreStart', 0.45)]
    vectors = [('MidColor', (1.0, 0.45, 0.01)), ('CoreColor', (1.0, 1.0, 0.85))]
    node = custom_node(m, STAR_CODE, ['UV', 'C', 'A'] + [n for n, _ in scalars + vectors], -300, 0, unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    pc = expression(m, unreal.MaterialExpressionParticleColor, -900, -100)
    ML.connect_material_expressions(expression(m, unreal.MaterialExpressionTextureCoordinate, -900, -250), '', node, 'UV')
    ML.connect_material_expressions(pc, '', node, 'C')
    ML.connect_material_expressions(pc, 'A', node, 'A')
    params(m, node, scalars, vectors, -900, 100)
    for prop, keep, y in ((unreal.MaterialProperty.MP_EMISSIVE_COLOR, 'rgb', -60), (unreal.MaterialProperty.MP_OPACITY, 'a', 80)):
        mask = expression(m, unreal.MaterialExpressionComponentMask, 0, y, **{k: k in keep for k in 'rgba'})
        ML.connect_material_expressions(node, '', mask, '')
        ML.connect_material_property(mask, '', prop)
    ML.recompile_material(m)
    assert E.save_asset(path, False), 'save ' + path
    rep['material'] = 'created'


# ---------------------------------------------------------------- コイン本体
SHINE_CODE = r'''
// Light band sweeping across the face, lower left to upper right as seen from the camera.
// P = mesh local position (cm). ShineSide: -1 / 1 = which face is seen, 0 = no band.
float d = P.z * 0.6 + P.y * ShineSide * 0.8;
float centre = lerp(-ShineTravel, ShineTravel, ShinePosition);
return saturate((ShineWidth - abs(d - centre)) / max(ShineSoftness, 0.1)) * saturate(abs(ShineSide)) * ShineAmount;
'''


def add_shine(m):
    """既存のノードは変えず、BaseColorとEmissiveの直前に反射の帯を挟む。"""
    if 'ShinePosition' in [str(n) for n in ML.get_scalar_parameter_names(m)]:
        return 'kept'
    base = ML.get_material_property_input_node(m, unreal.MaterialProperty.MP_BASE_COLOR)
    emissive = ML.get_material_property_input_node(m, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert base and emissive, 'unexpected M_SpecialCoin graph'
    scalars = [('ShineTravel', 38.0), ('ShineWidth', 7.5), ('ShineSoftness', 6.0), ('ShineAmount', 0.6)]
    node = custom_node(m, SHINE_CODE, ['P', 'ShinePosition', 'ShineSide'] + [n for n, _ in scalars], -900, 1500, unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ML.connect_material_expressions(expression(m, unreal.MaterialExpressionLocalPosition, -1400, 1300), '', node, 'P')
    for i, n in enumerate(('ShinePosition', 'ShineSide')):
        e = expression(m, unreal.MaterialExpressionScalarParameter, -1400, 1400 + i * 100, parameter_name=n, default_value=0.0,
                       use_custom_primitive_data=True, primitive_data_index=1 + i)  # C++ の ShinePrimitiveDataIndex と同じ番号
        ML.connect_material_expressions(e, '', node, n)
    params(m, node, scalars, [], -1400, 1650)
    color = expression(m, unreal.MaterialExpressionVectorParameter, -900, 1800, parameter_name='ShineColor',
                       default_value=unreal.LinearColor(1.0, 0.88, 0.5, 1.0))
    strength = expression(m, unreal.MaterialExpressionScalarParameter, -900, 2000, parameter_name='ShineEmissive', default_value=0.35)
    glow = expression(m, unreal.MaterialExpressionMultiply, -600, 1850)
    ML.connect_material_expressions(color, '', glow, 'A')
    ML.connect_material_expressions(strength, '', glow, 'B')
    for src, dst, prop, y in ((base, color, unreal.MaterialProperty.MP_BASE_COLOR, 300), (emissive, glow, unreal.MaterialProperty.MP_EMISSIVE_COLOR, 800)):
        mix = expression(m, unreal.MaterialExpressionLinearInterpolate, -200, y)
        ML.connect_material_expressions(src, '', mix, 'A')
        ML.connect_material_expressions(dst, '', mix, 'B')
        ML.connect_material_expressions(node, '', mix, 'Alpha')
        ML.connect_material_property(mix, '', prop)
    ML.recompile_material(m)
    assert E.save_loaded_asset(m, False), 'save M_SpecialCoin'
    return 'added'


def wire():
    rep['coin_material'] = add_shine(unreal.load_asset(COIN_MAT))
    bp = unreal.load_asset(COIN_BP)
    subs, lib = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
    vis = next(o for o in (lib.get_object(lib.get_data(s)) for s in subs.k2_gather_subobject_data_for_blueprint(bp))
               if isinstance(o, unreal.SpecialCoinPresentationComponent))
    vis.set_editor_property('sparkle_effect', unreal.load_asset(VFX + '/' + SPARKLE))
    vis.set_editor_property('twinkle_effect', unreal.load_asset(VFX + '/' + FLARE))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert E.save_loaded_asset(bp, False), 'save BP'
    rep['visual'] = {k: str(vis.get_editor_property(k)) for k in (
        'sparkle_effect', 'twinkle_effect', 'twinkle_color', 'collect_effect', 'collect_sound', 'relative_scale3d')}


try:
    build_vfx() if STEP == 'vfx' else wire()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
    unreal.log_error('[SpecialCoin] ' + rep['error'])
with open(os.path.join(ROOT, 'Logs', 'ue_setup_coin_sparkle_%s.json' % STEP), 'w', encoding='utf-8') as fp:
    json.dump(rep, fp, ensure_ascii=False, indent=1, default=str)
unreal.log_warning('[SpecialCoin] sparkle COMPLETE ' + STEP)
