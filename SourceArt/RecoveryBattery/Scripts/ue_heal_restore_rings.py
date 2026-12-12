"""回復VFX NS_HealPickupRestore を「体を囲む緑のリング＋立ち上る四角い光の粒」に組み替えます。
headless commandlet、Editorを閉じて実行、再実行可。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/RecoveryBattery/Scripts/ue_heal_restore_rings.py"

見た目（取得したPlayerの足元に付けて出す。C++ UHealPickupPresentationComponent が大きさ・色・長さを渡す）:
  - Ring   : User.RingCount 本の水平リングが、足元・腰・胸の高さに少しずつ遅れて現れ、少し昇りながら広がって消える。
             リングは M_HealPickupRing（芯が明るく、外側へ柔らかく光る太めの輪、Additive）。
  - Sparkle: 体の周りの円柱状の範囲に四角い光の粒（M_CageDataBit）が現れ、昇って消える。
  位置は毎フレーム Engine.Owner.Position（＝Playerの足元）から計算するので、走ってもPlayerに付いて行く（World Spaceのまま）。

User変数（C++が出すたびに渡す。既定値はNiagara Editorで見た目を確かめる用）:
  Scale, FrameHalfExtent（リング半径cm）, FrameHeight（体の高さcm）, BaseHeight, Duration（秒）, RingColor, RingStart/RingEnd（半径の倍率）,
  SparkleCount, SparkleColor, RingCount, RingStagger（リングごとの遅れ秒）, RingRise（リングが昇る高さcm）
Log: SourceArt/RecoveryBattery/Logs/ue_heal_restore_rings.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TS = 'NiagaraToolsets.NiagaraToolset_System'
VFX_DIR = '/Game/REBoarGetch/Art/VFX/HealPickup'
PATH = VFX_DIR + '/NS_HealPickupRestore'
SYS = {'refPath': PATH + '.NS_HealPickupRestore'}
RING_MAT = 'M_HealPickupRing'
BIT_MAT = '/Game/REBoarGetch/Art/VFX/Cage/M_CageDataBit.M_CageDataBit'
FLOAT = '/Script/Niagara.NiagaraFloat'
INT = '/Script/Niagara.NiagaraInt32'
COLOR = '/Script/CoreUObject.LinearColor'
POS = '/Script/Niagara.NiagaraPosition'
VEC2 = '/Script/CoreUObject.Vector2f'
VEC3 = '/Script/CoreUObject.Vector3f'
ML = unreal.MaterialEditingLibrary
rep = {'steps': []}

# ---------------------------------------------------------------- 式の部品
OWNER = 'Engine.Owner.Position'
E = '(User.FrameHalfExtent * User.Scale)'
H = '(User.FrameHeight * User.Scale)'
B = '(User.BaseHeight * User.Scale)'
# VectorVM の frac は負の入力で負を返すので abs で 0〜1 にそろえる。
HASH = 'abs(frac(sin((float)Particles.UniqueID * 12.9898 + %s * 78.233 + Engine.Time * 3.71) * 43758.5453))'
# リングごとの進み具合（0→1）。RingIndex番目のリングは RingIndex*RingStagger 秒遅れて始まり、全リングが寿命内に終わる。
TI = ('saturate((Particles.Age - Particles.RingIndex * User.RingStagger)'
      ' / max(Particles.Lifetime - (float)(User.RingCount - 1) * User.RingStagger, 0.05))')
EASE = '(1.0 - pow(1.0 - %s, 2.0))' % TI
# リングの高さの並び：足元(8%)から胸(70%)まで等間隔。
SLOT = '(Particles.RingIndex / max((float)(User.RingCount - 1), 1.0))'

RING_CODE = r'''
// Heal pickup ring: bright thin core with a soft, wide green glow around it (additive).
float2 d = UV - 0.5;
float r = length(d) * 2.0;
float R = 0.82;
float core = saturate(1.0 - abs(r - R) / 0.07);
float glow = saturate(1.0 - abs(r - R) / 0.34);
glow = glow * glow;
float3 c = C * glow * 1.2 + lerp(C, float3(1.0, 1.0, 1.0), 0.12) * core * core * 1.6;
return float4(c * Boost * A, saturate(glow + core) * A);
'''


def call(tool, args):
    r = unreal.ToolsetRegistry.execute_tool(TS, tool, json.dumps(args))
    err = r.get_editor_property('error')
    val = r.get_value_as_json_string()
    data = json.loads(val) if val else None
    if isinstance(data, str):
        try:
            data = json.loads(data)
        except Exception:
            pass
    if str(err):
        raise RuntimeError('%s: %s' % (tool, err))
    return data


def ref(em='', script='', module='', inputs=None, renderer=-1):
    return {'system': SYS, 'emitterName': em, 'scriptName': script, 'moduleName': module, 'rendererIndex': renderer,
            'inputNameStack': inputs or []}


def h(expr):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression'}, 'value': {'hlslExpression': expr}}


def f(v):
    return {'struct': {'refPath': FLOAT}, 'value': {'value': v}}


def i(v):
    return {'struct': {'refPath': INT}, 'value': {'value': v}}


def vec3(x, y, z):
    return {'struct': {'refPath': VEC3}, 'value': {'x': x, 'y': y, 'z': z}}


def link(name, t):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_Linked'},
            'value': {'linkedVariable': {'name': name, 'type': {'classStructOrEnum': {'refPath': t}}}}}


def setin(em, script, module, name, data):
    call('SetStackInputData', {'stackInputRef': ref(em, script, module, [name]), 'inputData': data})


def set_modules(em, attr):
    """attr を書く SetVariables のモジュール名（Spawn → Update の順。GetEmitterInputValues はScript名を返さない）。"""
    out = []
    for m in call('GetEmitterInputValues', {'emitterRef': ref(em)}).get('returnValue', []):
        if m.get('moduleName', '').startswith('SetVariables') and any(inp.get('name') == attr for inp in m.get('inputs', [])):
            out.append(m['moduleName'])
    return out


def add_param(em, script, attr, t, default, expr):
    r = call('AddSetParametersModule', {'moduleLocationRef': ref(em, script), 'parameters': [
        {'variable': {'name': attr, 'type': {'classStructOrEnum': {'refPath': t}}}, 'defaultValue': {'struct': {'refPath': t}, 'value': default}}]})
    mod = r['returnValue'] if isinstance(r.get('returnValue'), str) else r['returnValue'].get('moduleName')
    setin(em, script, mod, attr, h(expr))
    return mod


def set_param(em, script, attr, t, default, expr, index=None):
    """attr の SetVariables を式で上書きする。index 指定（0=Spawn側, -1=Update側）が無いか、その数が足りなければ script へ足す。"""
    mods = set_modules(em, attr)
    if mods and index is not None and (len(mods) >= 2 or index == 0):
        mod = mods[index]
        setin(em, script, mod, attr, h(expr))
    elif mods and index is None:
        mod = mods[0]
        setin(em, script, mod, attr, h(expr))
    else:
        mod = add_param(em, script, attr, t, default, expr)
    rep['steps'].append([em, attr, mod])


def renderer_material(em, material, **extra):
    r = call('GetRendererData', {'rendererRef': ref(em, renderer=0)})
    props = json.loads(r['returnValue']['propertyValues'])
    props['Material'] = {'refPath': material}
    props.update(extra)
    call('SetRendererData', {'renderer': ref(em, renderer=0), 'rendererData': {'propertyValues': json.dumps(props)}})


def ensure_user_vars():
    have = json.dumps(call('GetUserVariables', {'system': SYS}))
    add = []
    for name, desc, t, default in (
            ('RingCount', 'number of rings around the body', INT, i(3)),
            ('RingStagger', 'delay between rings (s)', FLOAT, f(0.08)),
            ('RingRise', 'how far each ring rises (cm, before Scale)', FLOAT, f(30.0)),
            ('RingNormal', 'ring plane normal (up, tilted toward the camera by C++)', VEC3, vec3(0.0, 0.0, 1.0)),
            ('RingAxis', 'ring width direction, perpendicular to RingNormal (set by C++)', VEC3, vec3(1.0, 0.0, 0.0))):
        if 'User.' + name not in have:
            add.append({'name': 'User.' + name, 'description': desc, 'type': {'classStructOrEnum': {'refPath': t}}, 'defaultValue': default})
    if add:
        call('AddUserVariables', {'system': SYS, 'variablesToAdd': add})
    rep['user_vars_added'] = [a['name'] for a in add]


def ensure_ring_material():
    path = VFX_DIR + '/' + RING_MAT
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        # 光り方を変えるときは、実行前に M_HealPickupRing.uasset をディスクから消す（同じプロセスで消して作り直すと保存で落ちるため）。
        rep['ring_material'] = 'kept'
        return path + '.' + RING_MAT
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(RING_MAT, VFX_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('used_with_niagara_sprites', True)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    X = lambda cls, x, y: ML.create_material_expression(mat, cls, x, y)
    node = X(unreal.MaterialExpressionCustom, -300, 0)
    node.set_editor_property('code', RING_CODE)
    node.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n in ('UV', 'C', 'A', 'Boost'):
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    node.set_editor_property('inputs', ins)
    uvn = X(unreal.MaterialExpressionTextureCoordinate, -900, -200)
    pc = X(unreal.MaterialExpressionParticleColor, -900, -60)
    boost = X(unreal.MaterialExpressionScalarParameter, -900, 120)
    boost.set_editor_property('parameter_name', 'EmissiveBoost')
    boost.set_editor_property('default_value', 4.0)
    ML.connect_material_expressions(uvn, '', node, 'UV')
    ML.connect_material_expressions(pc, '', node, 'C')
    ML.connect_material_expressions(pc, 'A', node, 'A')
    ML.connect_material_expressions(boost, '', node, 'Boost')
    rgb = X(unreal.MaterialExpressionComponentMask, 300, -60)
    for k, v in (('r', True), ('g', True), ('b', True), ('a', False)):
        rgb.set_editor_property(k, v)
    ML.connect_material_expressions(node, '', rgb, '')
    ML.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ML.recompile_material(mat)
    assert unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False), 'save ' + path
    rep['ring_material'] = 'created'
    return path + '.' + RING_MAT


def build_ring(ring_mat):
    em = 'Ring'
    setin(em, 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Count', link('User.RingCount', INT))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', link('User.Duration', FLOAT))
    # 1回のBurstで RingCount 個ずつ出るので、UniqueID の剰余がリング番号（Poolで使い回しても揃う）。
    set_param(em, 'ParticleSpawnScript', 'Particles.RingIndex', FLOAT, {'value': 0},
              'fmod((float)Particles.UniqueID, max((float)User.RingCount, 1.0))', index=0)
    set_param(em, 'ParticleUpdateScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              '%s + float3(0.0, 0.0, %s + %s * lerp(0.08, 0.7, %s) + User.RingRise * User.Scale * %s)' % (OWNER, B, H, SLOT, EASE),
              index=-1)
    set_param(em, 'ParticleUpdateScript', 'Particles.SpriteSize', VEC2, {'x': 100, 'y': 100},
              'float2(1.0, 1.0) * (2.0 * %s / 0.82) * lerp(User.RingStart, User.RingEnd, %s)' % (E, EASE))
    # 素早く現れて、終わりにかけて消える。始まる前（遅れ中）は見せない。
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha',
          h('step(Particles.RingIndex * User.RingStagger, Particles.Age) * saturate(%s * 7.0) * (1.0 - pow(%s, 2.2))' % (TI, TI)))
    # リングの面：上向きを、出した瞬間のカメラ側へ少し傾けた向き（低いカメラでも線にならず、体を囲む輪に見える）。
    # 向き(SpriteFacing)だけだと幅の向きが決まらず潰れて描かれないので、幅の向き(SpriteAlignment)も渡す。
    set_param(em, 'ParticleSpawnScript', 'Particles.SpriteFacing', VEC3, {'x': 0, 'y': 0, 'z': 1}, 'User.RingNormal', index=0)
    set_param(em, 'ParticleSpawnScript', 'Particles.SpriteAlignment', VEC3, {'x': 1, 'y': 0, 'z': 0}, 'User.RingAxis', index=0)
    renderer_material(em, ring_mat, Alignment='CustomAlignment', FacingMode='CustomFacingVector')


def build_sparkle():
    em = 'Sparkle'
    set_param(em, 'ParticleSpawnScript', 'Particles.Rnd', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'float3(%s, %s, %s)' % (HASH % '1.0', HASH % '2.0', HASH % '3.0'), index=0)
    setin(em, 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Count', link('User.SparkleCount', INT))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', h('User.Duration * lerp(0.7, 1.15, %s)' % (HASH % '21.0')))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size', h('lerp(8.0, 14.0, %s) * User.Scale' % (HASH % '31.0')))
    # 体の周りの円柱：角度 Rnd.x、半径はリングの0.6〜1.3倍、高さは足元〜頭。
    set_param(em, 'ParticleSpawnScript', 'Particles.StartPos', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'float3(cos(Particles.Rnd.x * 6.2831853) * %s * lerp(0.6, 1.3, Particles.Rnd.y),'
              ' sin(Particles.Rnd.x * 6.2831853) * %s * lerp(0.6, 1.3, Particles.Rnd.y),'
              ' %s + %s * lerp(0.0, 0.95, Particles.Rnd.z))' % (E, E, B, H))
    set_param(em, 'ParticleUpdateScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              '%s + Particles.StartPos + float3(0.0, 0.0, lerp(50.0, 120.0, Particles.Rnd.y) * User.Scale * Particles.Age)' % OWNER)
    # 少し遅れて点き、点滅しながら消える（デジタルな粒らしく）。
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha',
          h('saturate(Particles.NormalizedAge * 8.0) * (1.0 - Particles.NormalizedAge)'
            ' * lerp(0.55, 1.0, step(0.5, frac(Particles.Age * 9.0 + Particles.Rnd.z)))'))
    renderer_material(em, BIT_MAT)


try:
    ensure_user_vars()
    ring_mat = ensure_ring_material()
    build_ring(ring_mat)
    build_sparkle()
    for em in ('Ring', 'Sparkle'):
        call('SetEmitterData', {'emitter': ref(em), 'emitterData': {'propertyValues': json.dumps({'bLocalSpace': False})}})
    assert unreal.EditorAssetLibrary.save_asset(PATH, False), 'save ' + PATH
    after = {}
    for em in ('Ring', 'Sparkle'):
        after[em] = call('GetEmitterInputValues', {'emitterRef': ref(em)})
    rep['after'] = after
    rep['compile'] = call('GetSystemCompileState', {'system': SYS})
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
with open(os.path.join(ROOT, 'Logs', 'ue_heal_restore_rings.json'), 'w', encoding='utf-8') as fp:
    json.dump(rep, fp, ensure_ascii=False, indent=1, default=str)
