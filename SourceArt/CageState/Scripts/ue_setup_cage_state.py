"""檻の破壊（電気ショートによる機能停止）・復旧（ホログラムによるデジタル再構築）の演出Assetを作る。

使い方（Editorを閉じて実行。1手順ずつ別プロセス）:
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/CageState/Scripts/ue_setup_cage_state.py" -cagestep=materials
  同じコマンドを -cagestep=niagara / -cagestep=inspect で実行する。
  ログ: Saved/CageState_<step>.txt

materials:
  /Game/REBoarGetch/Art/Materials/Cage/M_CageFrameState（+ MI_CageFrameState）
    M_Cage_Navyを複製して作る（RetroRenderの頂点スナップ MF_RetroVertexSnap の配線と、Tint・Roughnessをそのまま引き継ぐため）。
    Masked・両面。破壊中だけUCageVisualComponentが檻の全Mesh・全SlotへMIDとして差し替える。
    Actor原点からの高さ（BaseZ基準、cm）で実体を切り取り、その上をホログラム（4x4の固定スクリーンドア＋走査線）で描く。
    C++が毎フレーム渡す値: BaseZ, CutHeight, HologramHeight, HologramOpacity, ShortCircuit, Disabled, Warning, Reboot, CutEdge
    C++が差し替え時に渡す値: Tint, IsLamp, IsWarningLamp, LampTint, LampIntensity
    MIで調整する値: 電気（ShortColor/ShortIntensity/ShortFlickerRate/ShortBandSize）、切断線（EdgeColor/EdgeWidth/EdgeIntensity）、
      ホログラム（HoloColor/HoloIntensity/HoloCoverage/ScanDensity/ScanSpeed）、警告灯（WarnColor/WarnIntensity/WarnPeriod）、
      再起動（RebootColor/RebootIntensity）、機能停止の暗さ（DisabledDarken）
    警告灯の点滅はMaterialのTimeで動かす（C++のTickで点滅させない）。Pause中はTimeも止まる。
  /Game/REBoarGetch/Art/VFX/Cage/M_CageElectricArc（ジグザグの放電。Particles.MaterialRandomで形が変わる）
  /Game/REBoarGetch/Art/VFX/Cage/M_CageDataBit（四角いデータ粒子）
  Materialは既にあれば作り直さない。作り直すときは.uassetをディスクから消してから実行する。

niagara（World Space。檻のActor原点に出し、檻の大きさはC++がUser変数で渡す）:
  NS_CageShortCircuit  Arcs（柱と上下の枠に沿う青白い放電、0～FlashTimeで走り出しArcDurationまで明滅）、
                       Flash（FlashTimeの短い発光）、Sparks（FlashTimeの火花）、Light（青白い明滅光）、
                       Bits（DissolveStartから、上から下へ下がる消失ラインに沿ってデータ粒子が散る）
  NS_CageReconstruct   Bits（Delay後、Durationで下から上へ上がる実体化ラインに沿ってシアンの粒子が昇る）
  NS_CageRestoreRing   Ring（台座から広がる青白いリング、Duration）、Sparkle（台座の外周から昇る小さな粒子）
  M_CageExplosionFlash / Spark / Shock（既存、NS_CageBreak用）は色を変えて再利用する。
"""
import unreal, json, sys

LOG = []
TS = 'NiagaraToolsets.NiagaraToolset_System'
STEP = 'inspect'
for a in sys.argv[1:] + unreal.SystemLibrary.get_command_line().split():
    if a.lower().startswith('-cagestep='):
        STEP = a.split('=', 1)[1].lower()

ML = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
DIR_FRAME = '/Game/REBoarGetch/Art/Materials/Cage'
DIR_VFX = '/Game/REBoarGetch/Art/VFX/Cage'
FRAME_SOURCE = DIR_FRAME + '/M_Cage_Navy'
M_FRAME, MI_FRAME = 'M_CageFrameState', 'MI_CageFrameState'
M_ARC, M_BIT = 'M_CageElectricArc', 'M_CageDataBit'
M_FLASH, M_SPARK, M_SHOCK = 'M_CageExplosionFlash', 'M_CageExplosionSpark', 'M_CageExplosionShock'

SHORT = (DIR_VFX, 'NS_CageShortCircuit')
RECON = (DIR_VFX, 'NS_CageReconstruct')
RING = (DIR_VFX, 'NS_CageRestoreRing')
SYSTEMS = {SHORT: ['Arcs', 'Flash', 'Sparks', 'Light', 'Bits'], RECON: ['Bits'], RING: ['Ring', 'Sparkle']}

FLOAT = '/Script/Niagara.NiagaraFloat'
INT = '/Script/Niagara.NiagaraInt32'
COLOR = '/Script/CoreUObject.LinearColor'
VEC2 = '/Script/CoreUObject.Vector2f'
VEC3 = '/Script/CoreUObject.Vector3f'
POS = '/Script/Niagara.NiagaraPosition'
CUR = {'sys': SHORT}


def log(msg):
    LOG.append(msg)


# ------------------------------------------------------------------ material helpers
def X(mat, cls, x, y):
    return ML.create_material_expression(mat, cls, x, y)


def scalar(mat, name, value, x, y):
    e = X(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('default_value', value)
    return e


def vector(mat, name, value, x, y):
    e = X(mat, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('default_value', unreal.LinearColor(*value))
    return e


def custom(mat, code, names, x, y, out):
    e = X(mat, unreal.MaterialExpressionCustom, x, y)
    e.set_editor_property('code', code)
    e.set_editor_property('output_type', out)
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    e.set_editor_property('inputs', ins)
    return e


def mask(mat, src, channels, x, y):
    m = X(mat, unreal.MaterialExpressionComponentMask, x, y)
    for k in ('r', 'g', 'b', 'a'):
        m.set_editor_property(k, k in channels)
    ML.connect_material_expressions(src, '', m, '')
    return m


# 状態表示Materialの発光とOpacity Mask（float4: rgb = Emissive, a = Mask）。
FRAME_EMISSIVE_CODE = r'''
// Cage state frame: height cut (solid below CutHeight), hologram above it up to HologramHeight (stable 4x4 screen-door + scanlines),
// cut-line glow, electric short flicker, lamps, red warning lamp blink (Material Time, no C++ tick) and the base reboot flicker.
float h = WP.z - BaseZ;
float solid = h <= CutHeight ? 1.0 : 0.0;
float holoZone = (h > CutHeight && h <= HologramHeight) ? 1.0 : 0.0;
uint2 p = uint2(fmod(floor(Parameters.SvPosition.xy), 4.0));
uint a = p.x ^ p.y;
uint b = p.y;
float bayer = (float(((b & 1u) << 3) | ((a & 1u) << 2) | ((b >> 1) << 1) | (a >> 1)) + 0.5) / 16.0;
float scan = 0.5 + 0.5 * sin(h * ScanDensity - T * ScanSpeed);
float holoA = saturate(HologramOpacity) * HoloCoverage * (0.6 + 0.4 * scan);
float holoVis = holoZone * (bayer < holoA ? 1.0 : 0.0);
float3 e = float3(0.0, 0.0, 0.0);
float edge = saturate(1.0 - abs(h - CutHeight) / max(EdgeWidth, 0.01)) * CutEdge;
e += EdgeColor.rgb * EdgeIntensity * edge;
float tick = floor(T * ShortFlickerRate);
float band = frac(sin(floor(h / max(ShortBandSize, 1.0)) * 12.9898 + tick * 78.233) * 43758.5453);
float flick = frac(sin(tick * 37.719) * 43758.5453);
e += ShortColor.rgb * ShortIntensity * ShortCircuit * solid * (0.04 + step(0.72, band) * step(0.25, flick));
e += IsLamp * LampTint.rgb * LampIntensity * (1.0 - saturate(Disabled)) * solid;
float blink = saturate((0.5 + 0.5 * cos(6.2831853 * T / max(WarnPeriod, 0.05))) * 3.0 - 1.0);
e += IsWarningLamp * Warning * WarnColor.rgb * WarnIntensity * blink * solid;
float rflick = 0.6 + 0.4 * step(0.35, frac(sin(floor(T * 24.0) * 91.17) * 43758.5453));
e += RebootColor.rgb * RebootIntensity * sin(3.14159265 * saturate(Reboot)) * rflick * solid * (0.12 + 0.88 * max(IsLamp, IsWarningLamp));
e += holoVis * (1.0 - solid) * HoloColor.rgb * HoloIntensity * (0.55 + 0.45 * scan);
return float4(e, max(solid, holoVis));
'''

# 状態表示MaterialのBase Color（ホログラム部分は黒＝発光だけで見せる）。
FRAME_BASE_CODE = r'''
// Cage state frame base colour: the original tint, darkened while disabled; the warning lamp turns dark red; hologram pixels are black.
float h = WP.z - BaseZ;
float solid = h <= CutHeight ? 1.0 : 0.0;
float3 c = Tint.rgb * lerp(1.0, DisabledDarken, saturate(Disabled));
c = lerp(c, WarnColor.rgb * 0.35, IsWarningLamp * saturate(Warning));
return c * solid;
'''


def build_frame_material():
    path = DIR_FRAME + '/' + M_FRAME
    if EAL.does_asset_exist(path):
        log('MATERIAL %s exists, kept' % M_FRAME)
        mat = unreal.load_asset(path)
    else:
        if not EAL.duplicate_asset(FRAME_SOURCE, path):
            log('ERROR duplicate %s failed' % FRAME_SOURCE)
            return None
        mat = unreal.load_asset(path)
        tint = ML.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        log('source base colour node: %s (%s)' % (tint.get_name() if tint else None,
                                                  tint.get_editor_property('parameter_name') if tint else None))
        mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property('two_sided', True)
        mat.set_editor_property('opacity_mask_clip_value', 0.5)

        wp = X(mat, unreal.MaterialExpressionWorldPosition, -1400, -400)
        wp.set_editor_property('world_position_shader_offset', unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
        tm = X(mat, unreal.MaterialExpressionTime, -1400, -340)

        y = -280
        params = {}

        def sp(name, value):
            nonlocal y
            params[name] = scalar(mat, name, value, -1400, y)
            y += 60

        def vp(name, value):
            nonlocal y
            params[name] = vector(mat, name, value, -1400, y)
            y += 60

        # C++（UCageVisualComponent）が渡す値。既定は「通常の檻と同じ見た目」。
        sp('BaseZ', 0.0)
        sp('CutHeight', 100000.0)
        sp('HologramHeight', 0.0)
        sp('HologramOpacity', 0.0)
        sp('ShortCircuit', 0.0)
        sp('Disabled', 0.0)
        sp('Warning', 0.0)
        sp('Reboot', 0.0)
        sp('CutEdge', 0.0)
        sp('IsLamp', 0.0)
        sp('IsWarningLamp', 0.0)
        vp('LampTint', (0.01, 0.65, 1.0, 1.0))
        sp('LampIntensity', 1.2)
        # MIで調整する見た目。
        vp('ShortColor', (0.35, 0.72, 1.0, 1.0))
        sp('ShortIntensity', 3.0)
        sp('ShortFlickerRate', 30.0)
        sp('ShortBandSize', 22.0)
        vp('EdgeColor', (0.3, 0.95, 1.0, 1.0))
        sp('EdgeWidth', 3.0)
        sp('EdgeIntensity', 10.0)
        vp('HoloColor', (0.1, 0.85, 1.0, 1.0))
        sp('HoloIntensity', 2.5)
        sp('HoloCoverage', 0.75)
        sp('ScanDensity', 0.25)
        sp('ScanSpeed', 6.0)
        vp('WarnColor', (1.0, 0.02, 0.01, 1.0))
        sp('WarnIntensity', 2.2)
        sp('WarnPeriod', 1.0)
        vp('RebootColor', (0.3, 0.9, 1.0, 1.0))
        sp('RebootIntensity', 3.0)
        sp('DisabledDarken', 0.45)

        em_names = ['WP', 'T', 'BaseZ', 'CutHeight', 'HologramHeight', 'HologramOpacity', 'ShortCircuit', 'Disabled', 'Warning',
                    'Reboot', 'CutEdge', 'IsLamp', 'IsWarningLamp', 'LampTint', 'LampIntensity', 'ShortColor', 'ShortIntensity',
                    'ShortFlickerRate', 'ShortBandSize', 'EdgeColor', 'EdgeWidth', 'EdgeIntensity', 'HoloColor', 'HoloIntensity',
                    'HoloCoverage', 'ScanDensity', 'ScanSpeed', 'WarnColor', 'WarnIntensity', 'WarnPeriod', 'RebootColor',
                    'RebootIntensity']
        em = custom(mat, FRAME_EMISSIVE_CODE, em_names, -700, -200, unreal.CustomMaterialOutputType.CMOT_FLOAT4)
        base_names = ['WP', 'BaseZ', 'CutHeight', 'Tint', 'Disabled', 'DisabledDarken', 'IsWarningLamp', 'Warning', 'WarnColor']
        base = custom(mat, FRAME_BASE_CODE, base_names, -700, -500, unreal.CustomMaterialOutputType.CMOT_FLOAT3)

        def feed(node, name):
            if name == 'WP':
                ML.connect_material_expressions(wp, '', node, 'WP')
            elif name == 'T':
                ML.connect_material_expressions(tm, '', node, 'T')
            elif name == 'Tint':
                ML.connect_material_expressions(tint, '', node, 'Tint')
            else:
                ML.connect_material_expressions(params[name], '', node, name)

        for n in em_names:
            feed(em, n)
        for n in base_names:
            feed(base, n)

        ML.connect_material_property(base, '', unreal.MaterialProperty.MP_BASE_COLOR)
        ML.connect_material_property(mask(mat, em, 'rgb', -300, -200), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        ML.connect_material_property(mask(mat, em, 'a', -300, -100), '', unreal.MaterialProperty.MP_OPACITY_MASK)
        ML.recompile_material(mat)
        EAL.save_asset(path, only_if_is_dirty=False)
        log('MATERIAL %s created' % M_FRAME)

    wpo = ML.get_material_property_input_node(mat, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    log('WPO node: %s fn=%s' % (wpo.get_name() if wpo else None,
                                 wpo.get_editor_property('material_function').get_path_name() if wpo else None))

    mi_path = DIR_FRAME + '/' + MI_FRAME
    if not EAL.does_asset_exist(mi_path):
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(MI_FRAME, DIR_FRAME, unreal.MaterialInstanceConstant,
                                                                     unreal.MaterialInstanceConstantFactoryNew())
        ML.set_material_instance_parent(mi, mat)
        EAL.save_asset(mi_path, only_if_is_dirty=False)
        log('MI %s created' % MI_FRAME)
    else:
        log('MI %s exists, kept' % MI_FRAME)
    return mat


ARC_CODE = r'''
// Cage electric arc: jagged blue-white bolt along the sprite V axis (custom alignment), re-shaped by Seed (Particles.MaterialRandom).
float s = Seed * 43.0;
float v = UV.y;
float seg = 7.0;
float k = floor(v * seg);
float f = frac(v * seg);
float h0 = frac(sin((k + s) * 12.9898) * 43758.5453) * 2.0 - 1.0;
float h1 = frac(sin((k + 1.0 + s) * 12.9898) * 43758.5453) * 2.0 - 1.0;
float taper = saturate(min(v, 1.0 - v) * 6.0);
float off = lerp(h0, h1, f) * 0.3 * taper;
float d = abs(UV.x - 0.5 - off);
float core = saturate(1.0 - d / 0.035);
float glow = saturate(1.0 - d / 0.16);
glow *= glow;
float3 c = lerp(C, float3(1.0, 1.0, 1.0), core);
return float4(c * Boost, saturate(core + glow * 0.5) * taper * A);
'''

BIT_CODE = r'''
// Cage data bit: small square pixel with a brighter rim (digital fragment of the cage).
float2 d = abs(UV - 0.5) * 2.0;
float m = max(d.x, d.y);
float fill = step(m, 0.8);
float rim = step(0.5, m) * fill;
float3 c = lerp(C * 0.75, C + 0.3, rim);
return float4(c * Boost, fill * A * (0.6 + 0.4 * rim));
'''


def build_vfx_material(name, code, boost):
    path = DIR_VFX + '/' + name
    if EAL.does_asset_exist(path):
        log('MATERIAL %s exists, kept' % name)
        return
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DIR_VFX, unreal.Material, unreal.MaterialFactoryNew())
    # Niagara Spriteの使用フラグが無いと、Rendererは何も言わずに既定の灰色Materialへ落ちる。
    mat.set_editor_property('used_with_niagara_sprites', True)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    node = custom(mat, code, ['UV', 'C', 'A', 'Seed', 'Boost'], -300, 0, unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    uvn = X(mat, unreal.MaterialExpressionTextureCoordinate, -900, -200)
    pc = X(mat, unreal.MaterialExpressionParticleColor, -900, -60)
    ML.connect_material_expressions(uvn, '', node, 'UV')
    ML.connect_material_expressions(pc, '', node, 'C')
    ML.connect_material_expressions(pc, 'A', node, 'A')
    ML.connect_material_expressions(X(mat, unreal.MaterialExpressionParticleRandom, -900, 120), '', node, 'Seed')
    ML.connect_material_expressions(scalar(mat, 'EmissiveBoost', boost, -900, 300), '', node, 'Boost')
    ML.connect_material_property(mask(mat, node, 'rgb', 300, -60), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ML.connect_material_property(mask(mat, node, 'a', 300, 80), '', unreal.MaterialProperty.MP_OPACITY)
    ML.recompile_material(mat)
    EAL.save_asset(path, only_if_is_dirty=False)
    log('MATERIAL %s created' % name)


# ------------------------------------------------------------------ niagara helpers (same JSON tool usage as SourceArt/VFXPolish)
def sysref(target=None):
    d, n = target or CUR['sys']
    return {'refPath': d + '/' + n + '.' + n}


def call(tool, args, quiet=False):
    r = unreal.ToolsetRegistry.execute_tool(TS, tool, json.dumps(args))
    err = r.get_editor_property('error')
    val = r.get_value_as_json_string()
    data = json.loads(val) if val else None
    if isinstance(data, str):
        try:
            data = json.loads(data)
        except Exception:
            pass
    if tool == 'GetEmitterInputValues' and data and not err and not quiet:
        log('### %s %s' % (tool, args['emitterRef']['emitterName']))
        for m in data['returnValue']:
            log('  MODULE %s' % m.get('moduleName'))
            for inp in m.get('inputs', []):
                v = json.dumps(inp.get('value'))
                if 'Unsupported' not in v:
                    log('     %s = %s' % (inp.get('name'), v[:220]))
    elif not quiet or err:
        log('### %s %s\nERR=%s\n%s' % (tool, json.dumps(args)[:400], err, (val or '')[:2500]))
    return data


def ref(emitter='', script='', module='', inputs=None, renderer=-1):
    return {'system': sysref(), 'emitterName': emitter, 'scriptName': script, 'moduleName': module,
            'rendererIndex': renderer, 'inputNameStack': inputs or []}


def h(expr):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression'}, 'value': {'hlslExpression': expr}}


def f(v):
    return {'struct': {'refPath': FLOAT}, 'value': {'value': v}}


def i(v):
    return {'struct': {'refPath': INT}, 'value': {'value': v}}


def col(r, g, bl, a=1.0):
    return {'struct': {'refPath': COLOR}, 'value': {'r': r, 'g': g, 'b': bl, 'a': a}}


def link(name, tname):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_Linked'},
            'value': {'linkedVariable': {'name': name, 'type': {'classStructOrEnum': {'refPath': tname}}}}}


def enum(path, value):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum'},
            'value': {'enum': {'refPath': path}, 'enumName': value}}


ONCE = enum('/Niagara/Enums/ENiagara_EmitterStateOptions.ENiagara_EmitterStateOptions', 'ENiagara_EmitterStateOptions::NewEnumerator1')
DIRECT_COLOR = enum('/Niagara/Enums/ENiagara_ColorInitializationMode.ENiagara_ColorInitializationMode',
                    'ENiagara_ColorInitializationMode::NewEnumerator1')


def setin(emitter, script, module, name, data):
    call('SetStackInputData', {'stackInputRef': ref(emitter, script, module, [name]), 'inputData': data})


def set_param(emitter, script, attr, tref, default, expr):
    """属性ごとにSet Parametersを1つ（呼んだ順に末尾へ追加。後のものは前のものを読める）。再実行しても増えない。"""
    data = call('GetEmitterInputValues', {'emitterRef': ref(emitter)}, quiet=True)
    for m in (data or {}).get('returnValue', []):
        if m.get('moduleName', '').startswith('SetVariables') and any(inp.get('name') == attr for inp in m.get('inputs', [])):
            r = unreal.ToolsetRegistry.execute_tool(TS, 'SetStackInputData', json.dumps(
                {'stackInputRef': ref(emitter, script, m['moduleName'], [attr]), 'inputData': h(expr)}))
            if not r.get_editor_property('error'):
                return
    r = call('AddSetParametersModule', {'moduleLocationRef': ref(emitter, script), 'parameters': [
        {'variable': {'name': attr, 'type': {'classStructOrEnum': {'refPath': tref}}}, 'defaultValue': {'struct': {'refPath': tref}, 'value': default}}]},
        quiet=True)
    try:
        mod = r['returnValue']['moduleName']
    except Exception:
        log('SETPARAM FAILED %s %s %s' % (emitter, attr, json.dumps(r)[:400]))
        return
    setin(emitter, script, mod, attr, h(expr))


def renderer_props(emitter):
    r = unreal.ToolsetRegistry.execute_tool(TS, 'GetRendererData', json.dumps({'rendererRef': ref(emitter, renderer=0)}))
    v = json.loads(r.get_value_as_json_string())
    if isinstance(v, str):
        v = json.loads(v)
    return json.loads(v['returnValue']['propertyValues'])


def sprite_renderer(emitter, material, alignment='Unaligned', facing='FaceCamera', sort_order=0):
    props = renderer_props(emitter)
    props['Material'] = {'refPath': material}
    props['Alignment'] = alignment
    props['FacingMode'] = facing
    props['bCastShadows'] = False
    props['SortOrderHint'] = sort_order
    call('SetRendererData', {'renderer': ref(emitter, renderer=0), 'rendererData': {'propertyValues': json.dumps(props)}})


def light_renderer(emitter):
    call('AddRenderer', {'newRendererLocation': ref(emitter), 'rendererClass': {'refPath': '/Script/Niagara.NiagaraLightRendererProperties'}})
    call('RemoveRenderer', {'rendererToRemove': ref(emitter, renderer=0)})
    try:
        props = renderer_props(emitter)
        for k, v in (('bUseInverseSquaredFalloff', False), ('bAffectsTranslucency', True), ('RadiusScale', 1.0), ('DefaultExponent', 1.5)):
            if k in props:
                props[k] = v
        call('SetRendererData', {'renderer': ref(emitter, renderer=0), 'rendererData': {'propertyValues': json.dumps(props)}})
    except Exception as e:
        log('LIGHT PROPS FAILED %s' % e)


def uv(name, desc, t, default):
    return {'name': 'User.' + name, 'description': desc, 'type': {'classStructOrEnum': {'refPath': t}}, 'defaultValue': default}


def ensure_system(target, emitters):
    CUR['sys'] = target
    d, n = target
    if not EAL.does_asset_exist(d + '/' + n):
        call('CreateNiagaraSystem', {'assetName': n, 'assetPath': d,
                                     'templateSystem': {'refPath': '/Niagara/DefaultAssets/Templates/Systems/MinimalLightweight.MinimalLightweight'}})
    summ = call('GetSystemSummary', {'system': sysref()}, quiet=True)
    have = [e.get('emitterName') or e.get('name') for e in (summ or {}).get('returnValue', {}).get('emitters', [])] if summ else []
    for em in emitters:
        if em not in have:
            call('AddEmitter', {'system': sysref(), 'emitterName': em,
                                'templateEmitter': {'refPath': '/Niagara/DefaultAssets/Templates/Emitters/SimpleSpriteBurst.SimpleSpriteBurst'}})
    for x in have:
        if x not in emitters:
            call('RemoveEmitter', {'emitterToRemove': ref(x)})


HASH = 'frac(sin((float)Particles.UniqueID * 12.9898 + %s * 78.233 + Engine.Time * 3.71) * 43758.5453)'
T = 'Particles.NormalizedAge'
AGE = 'Particles.Age'
# 檻の寸法（User変数はScale前の値。C++がScaleで割って渡す）。
E = '(User.FrameHalfExtent * User.Scale)'
H = '(User.FrameHeight * User.Scale)'
B = '(User.BaseHeight * User.Scale)'
# 檻の外周上の点（Rnd.xで辺、Rnd.yで辺上の位置を選ぶ）。
PERIM = ('(Particles.Rnd.x < 0.25 ? float2(%(E)s, (Particles.Rnd.y * 2.0 - 1.0) * %(E)s)'
         ' : Particles.Rnd.x < 0.5 ? float2(-%(E)s, (Particles.Rnd.y * 2.0 - 1.0) * %(E)s)'
         ' : Particles.Rnd.x < 0.75 ? float2((Particles.Rnd.y * 2.0 - 1.0) * %(E)s, %(E)s)'
         ' : float2((Particles.Rnd.y * 2.0 - 1.0) * %(E)s, -%(E)s))') % {'E': E}
CORNER = 'float2(Particles.Rnd.x < 0.5 ? -1.0 : 1.0, Particles.Rnd.y < 0.5 ? -1.0 : 1.0) * %s * 0.96' % E


def rnd(em, name='Particles.Rnd', salt=1.0):
    set_param(em, 'ParticleSpawnScript', name, VEC3, {'x': 0, 'y': 0, 'z': 0},
              'float3(%s, %s, %s)' % (HASH % repr(salt), HASH % repr(salt + 1.0), HASH % repr(salt + 2.0)))


def once(em, count, loop=2.0, spawn_time=None):
    setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Behavior', ONCE)
    setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Duration', f(loop))
    setin(em, 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Count', count)
    setin(em, 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Time', spawn_time or f(0.0))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Color Mode', DIRECT_COLOR)


def mpath(d, name):
    return d + '/' + name + '.' + name


def save_system(target):
    EAL.save_asset(target[0] + '/' + target[1], only_if_is_dirty=False)


# ------------------------------------------------------------------ NS_CageShortCircuit
def build_short_circuit():
    ensure_system(SHORT, SYSTEMS[SHORT])
    call('AddUserVariables', {'system': sysref(), 'variablesToAdd': [
        uv('Scale', 'overall scale (UCageVisualComponent::StateVFXScale)', FLOAT, f(1.0)),
        uv('FrameHalfExtent', 'cage half width (cm, before Scale; set by C++)', FLOAT, f(280.0)),
        uv('FrameHeight', 'cage top height above the root (cm, before Scale; set by C++)', FLOAT, f(545.0)),
        uv('BaseHeight', 'remaining base height (cm, before Scale; set by C++)', FLOAT, f(64.0)),
        uv('FlashTime', 'electricity has run through the frame; flash + sparks (s; set by C++)', FLOAT, f(0.15)),
        uv('ArcDuration', 'arcs flicker until this time (s; set by C++)', FLOAT, f(0.25)),
        uv('DissolveStart', 'frame starts disappearing from the top (s; set by C++)', FLOAT, f(0.25)),
        uv('DissolveDuration', 'time for the disappearing line to reach the base (s; set by C++)', FLOAT, f(0.35)),
        uv('ArcCount', 'number of arcs along the pillars and rails', INT, i(18)),
        uv('ArcColor', 'arc tint (blue-white)', COLOR, col(0.6, 0.88, 1.0)),
        uv('FlashColor', 'short flash tint', COLOR, col(0.75, 0.95, 1.0)),
        uv('FlashSize', 'short flash sprite size (cm)', FLOAT, f(190.0)),
        uv('SparkCount', 'number of sparks', INT, i(26)),
        uv('SparkColor', 'spark tint (white / pale yellow)', COLOR, col(1.0, 0.95, 0.72)),
        uv('SparkSpeed', 'spark speed (cm/s)', FLOAT, f(700.0)),
        uv('LightColor', 'flicker light colour', COLOR, col(0.45, 0.82, 1.0)),
        uv('LightIntensity', 'flicker light brightness multiplier', FLOAT, f(22.0)),
        uv('LightRadius', 'flicker light radius (cm)', FLOAT, f(900.0)),
        uv('BitCount', 'number of data bits released by the disappearing line', INT, i(48)),
        uv('BitColor', 'data bit tint', COLOR, col(0.35, 0.88, 1.0)),
        uv('BitSize', 'data bit size (cm)', FLOAT, f(14.0)),
    ]})

    # ---- Arcs: 柱（縦）と上下の枠（横）に沿う放電。0～FlashTimeの間に順に走り出し、ArcDurationまで明滅して消える。
    em = 'Arcs'
    once(em, link('User.ArcCount', INT))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', h('User.ArcDuration + 0.02'))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Color', link('User.ArcColor', COLOR))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size', h('40.0 * User.Scale'))
    rnd(em)
    rnd(em, 'Particles.Rnd2', 4.0)
    # Rnd2.x < 0.55: 柱（縦）。それ以外は上端か台座の枠（横、Rnd2.yでX/Y方向）。Rnd2.zは走り出す時刻。
    vertical = 'Particles.Rnd2.x < 0.55'
    rail_z = '(%s > 0.4 ? %s * 0.97 : %s)' % (HASH % '7.0', H, B)
    set_param(em, 'ParticleSpawnScript', 'Particles.StartPos', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + (%s ? float3(%s, lerp(%s, %s * 0.95, Particles.Rnd.z))'
              ' : Particles.Rnd2.y < 0.5 ? float3((Particles.Rnd.z * 2.0 - 1.0) * %s, (Particles.Rnd.y < 0.5 ? -1.0 : 1.0) * %s * 0.96, %s)'
              ' : float3((Particles.Rnd.x < 0.5 ? -1.0 : 1.0) * %s * 0.96, (Particles.Rnd.z * 2.0 - 1.0) * %s, %s))'
              % (vertical, CORNER, B, H, E, E, rail_z, E, E, rail_z))
    set_param(em, 'ParticleSpawnScript', 'Particles.Axis', VEC3, {'x': 0, 'y': 0, 'z': 1},
              '%s ? float3(0.0, 0.0, 1.0) : Particles.Rnd2.y < 0.5 ? float3(1.0, 0.0, 0.0) : float3(0.0, 1.0, 0.0)' % vertical)
    set_param(em, 'ParticleUpdateScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0}, 'Particles.StartPos')
    set_param(em, 'ParticleUpdateScript', 'Particles.SpriteAlignment', VEC3, {'x': 0, 'y': 0, 'z': 1}, 'Particles.Axis')
    set_param(em, 'ParticleUpdateScript', 'Particles.SpriteSize', VEC2, {'x': 40, 'y': 120},
              'float2(lerp(30.0, 50.0, Particles.Rnd.x), lerp(90.0, 170.0, Particles.Rnd.y)) * User.Scale')
    # 形は毎秒30回作り直してバチバチさせる。
    set_param(em, 'ParticleUpdateScript', 'Particles.MaterialRandom', FLOAT, {'value': 0},
              'frac(sin((float)Particles.UniqueID * 12.9898 + floor(%s * 30.0) * 78.233) * 43758.5453)' % AGE)
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha',
          h('(%s >= Particles.Rnd2.z * User.FlashTime ? 1.0 : 0.0)'
            ' * step(0.3, frac(sin((float)Particles.UniqueID * 3.1 + floor(%s * 22.0) * 17.7) * 43758.5453))'
            ' * (1.0 - 0.6 * saturate((%s - User.FlashTime) / max(User.ArcDuration - User.FlashTime, 0.01)))' % (AGE, AGE, AGE)))
    sprite_renderer(em, mpath(DIR_VFX, M_ARC), alignment='CustomAlignment', facing='FaceCamera', sort_order=6)

    # ---- Flash: 電気が回り切った瞬間（FlashTime）の短い青白い発光を四隅に。
    em = 'Flash'
    once(em, i(4), spawn_time=link('User.FlashTime', FLOAT))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', f(0.1))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Color', link('User.FlashColor', COLOR))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size', h('User.FlashSize * User.Scale'))
    rnd(em)
    set_param(em, 'ParticleSpawnScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + float3(%s, lerp(%s, %s * 0.9, Particles.Rnd.z))' % (CORNER, B, H))
    set_param(em, 'ParticleSpawnScript', 'Particles.MaterialRandom', FLOAT, {'value': 0}, HASH % '9.0')
    set_param(em, 'ParticleUpdateScript', 'Particles.SpriteSize', VEC2, {'x': 190, 'y': 190},
              'float2(1.0, 1.0) * User.FlashSize * User.Scale * lerp(0.6, 1.2, sqrt(%s))' % T)
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha', h('pow(1.0 - %s, 1.5)' % T))
    sprite_renderer(em, mpath(DIR_VFX, M_FLASH), sort_order=7)

    # ---- Sparks: FlashTimeに柱から弾ける白～淡い黄色の火花（短い放物線）。
    em = 'Sparks'
    once(em, link('User.SparkCount', INT), spawn_time=link('User.FlashTime', FLOAT))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', h('lerp(0.28, 0.55, %s)' % (HASH % '11.0')))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Color', link('User.SparkColor', COLOR))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size', f(5.0))
    rnd(em)
    set_param(em, 'ParticleSpawnScript', 'Particles.StartPos', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + float3(%s, lerp(%s, %s * 0.95, Particles.Rnd.z))' % (CORNER, B, H))
    set_param(em, 'ParticleSpawnScript', 'Particles.V0', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'normalize(float3((Particles.Rnd.x < 0.5 ? -1.0 : 1.0) * %s, (Particles.Rnd.y < 0.5 ? -1.0 : 1.0) * %s, %s)'
              ' + float3(0.0001, 0.0, 0.0)) * User.SparkSpeed * User.Scale * lerp(0.4, 1.0, %s)'
              % (HASH % '12.0', HASH % '13.0', HASH % '14.0', HASH % '15.0'))
    set_param(em, 'ParticleUpdateScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              'Particles.StartPos + Particles.V0 * %s + float3(0.0, 0.0, -0.5 * 1400.0 * User.Scale * %s * %s)' % (AGE, AGE, AGE))
    set_param(em, 'ParticleUpdateScript', 'Particles.SpriteAlignment', VEC3, {'x': 0, 'y': 0, 'z': 1},
              'normalize(Particles.V0 - float3(0.0, 0.0, 1400.0 * User.Scale * %s) + float3(0.0001, 0.0, 0.0))' % AGE)
    set_param(em, 'ParticleUpdateScript', 'Particles.SpriteSize', VEC2, {'x': 5, 'y': 40},
              'float2(lerp(4.0, 6.0, Particles.Rnd.y), lerp(25.0, 55.0, Particles.Rnd.z) * (1.0 - 0.7 * %s)) * User.Scale' % T)
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha', h('1.0 - pow(%s, 3.0)' % T))
    sprite_renderer(em, mpath(DIR_VFX, M_SPARK), alignment='CustomAlignment', facing='FaceCamera', sort_order=6)

    # ---- Light: 放電中だけ青白く明滅する光。Burst（FlashTime～ArcDuration）で強まり、すぐ消える。
    em = 'Light'
    once(em, i(1))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', h('User.ArcDuration + 0.12'))
    set_param(em, 'ParticleSpawnScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + float3(0.0, 0.0, %s * 0.5)' % H)
    set_param(em, 'ParticleUpdateScript', 'Particles.Color', COLOR, {'r': 1, 'g': 1, 'b': 1, 'a': 1},
              'float4(User.LightColor.rgb * User.LightIntensity'
              ' * saturate(%(a)s / max(User.FlashTime, 0.01)) * (1.0 - saturate((%(a)s - User.ArcDuration) / 0.12))'
              ' * lerp(1.0, 1.8, step(User.FlashTime, %(a)s) * step(%(a)s, User.ArcDuration))'
              ' * (0.4 + 0.6 * step(0.4, frac(sin(floor(%(a)s * 25.0) * 12.9898) * 43758.5453))), 1.0)' % {'a': AGE})
    set_param(em, 'ParticleUpdateScript', 'Particles.LightRadius', FLOAT, {'value': 900}, 'User.LightRadius * User.Scale')
    light_renderer(em)

    # ---- Bits: 上から下へ下がる消失ライン（DissolveStart～+DissolveDuration）の位置で、外周からデータ粒子が散って昇る。
    em = 'Bits'
    once(em, link('User.BitCount', INT), spawn_time=link('User.DissolveStart', FLOAT))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', h('User.DissolveDuration + 0.4'))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Color', link('User.BitColor', COLOR))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size', h('User.BitSize * User.Scale'))
    rnd(em)
    # Rnd.zは消失ラインのどこで出るか（0=上端、1=台座）。その時刻まで見せない。
    set_param(em, 'ParticleSpawnScript', 'Particles.StartPos', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + float3(%s, lerp(%s, %s, Particles.Rnd.z))' % (PERIM, H, B))
    set_param(em, 'ParticleSpawnScript', 'Particles.Delay', FLOAT, {'value': 0}, 'Particles.Rnd.z * User.DissolveDuration')
    set_param(em, 'ParticleUpdateScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              'Particles.StartPos + float3(0.0, 0.0, 70.0 * User.Scale * max(%s - Particles.Delay, 0.0))' % AGE)
    set_param(em, 'ParticleUpdateScript', 'Particles.SpriteSize', VEC2, {'x': 14, 'y': 14},
              'float2(1.0, 1.0) * User.BitSize * User.Scale * lerp(0.6, 1.2, %s)' % (HASH % '16.0').replace(' + Engine.Time * 3.71', ''))
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha',
          h('step(Particles.Delay, %s) * (1.0 - saturate((%s - Particles.Delay) / 0.4))' % (AGE, AGE)))
    sprite_renderer(em, mpath(DIR_VFX, M_BIT), sort_order=5)

    save_system(SHORT)


# ------------------------------------------------------------------ NS_CageReconstruct
def build_reconstruct():
    ensure_system(RECON, SYSTEMS[RECON])
    call('AddUserVariables', {'system': sysref(), 'variablesToAdd': [
        uv('Scale', 'overall scale (UCageVisualComponent::StateVFXScale)', FLOAT, f(1.0)),
        uv('FrameHalfExtent', 'cage half width (cm, before Scale; set by C++)', FLOAT, f(280.0)),
        uv('FrameHeight', 'cage top height above the root (cm, before Scale; set by C++)', FLOAT, f(545.0)),
        uv('BaseHeight', 'remaining base height (cm, before Scale; set by C++)', FLOAT, f(64.0)),
        uv('Delay', 'time until the hologram appears and the build line starts rising (s; set by C++)', FLOAT, f(0.2)),
        uv('Duration', 'time for the build line to reach the top (s; set by C++)', FLOAT, f(0.5)),
        uv('BitCount', 'number of rising data bits', INT, i(56)),
        uv('BitColor', 'data bit tint (cyan)', COLOR, col(0.2, 0.85, 1.0)),
        uv('BitSize', 'data bit size (cm)', FLOAT, f(12.0)),
    ]})

    # ---- Bits: 実体化ライン（台座→上端、Delay後にDurationで上がる）が通る高さで外周に現れ、少し昇って消える。
    em = 'Bits'
    once(em, link('User.BitCount', INT), spawn_time=link('User.Delay', FLOAT))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', h('User.Duration + 0.35'))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Color', link('User.BitColor', COLOR))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size', h('User.BitSize * User.Scale'))
    rnd(em)
    set_param(em, 'ParticleSpawnScript', 'Particles.StartPos', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + float3(%s, lerp(%s, %s, Particles.Rnd.z))' % (PERIM, B, H))
    set_param(em, 'ParticleSpawnScript', 'Particles.Delay', FLOAT, {'value': 0}, 'Particles.Rnd.z * User.Duration')
    set_param(em, 'ParticleUpdateScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              'Particles.StartPos + float3(0.0, 0.0, 50.0 * User.Scale * max(%s - Particles.Delay, 0.0))' % AGE)
    set_param(em, 'ParticleUpdateScript', 'Particles.SpriteSize', VEC2, {'x': 12, 'y': 12},
              'float2(1.0, 1.0) * User.BitSize * User.Scale * (1.0 - 0.5 * saturate((%s - Particles.Delay) / 0.35))' % AGE)
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha',
          h('step(Particles.Delay, %s) * (1.0 - saturate((%s - Particles.Delay) / 0.35))' % (AGE, AGE)))
    sprite_renderer(em, mpath(DIR_VFX, M_BIT), sort_order=5)

    save_system(RECON)


# ------------------------------------------------------------------ NS_CageRestoreRing
def build_restore_ring():
    ensure_system(RING, SYSTEMS[RING])
    call('AddUserVariables', {'system': sysref(), 'variablesToAdd': [
        uv('Scale', 'overall scale (UCageVisualComponent::StateVFXScale)', FLOAT, f(1.0)),
        uv('FrameHalfExtent', 'cage half width (cm, before Scale; set by C++)', FLOAT, f(280.0)),
        uv('FrameHeight', 'cage top height above the root (cm, before Scale; set by C++)', FLOAT, f(545.0)),
        uv('BaseHeight', 'remaining base height (cm, before Scale; set by C++)', FLOAT, f(64.0)),
        uv('Duration', 'ring lifetime (s; set by C++)', FLOAT, f(0.25)),
        uv('RingColor', 'ring tint (blue-white)', COLOR, col(0.6, 0.92, 1.0)),
        uv('RingStart', 'ring start radius as a multiple of the half width', FLOAT, f(1.0)),
        uv('RingEnd', 'ring end radius as a multiple of the half width', FLOAT, f(2.1)),
        uv('SparkleCount', 'number of small rising sparkles', INT, i(20)),
        uv('SparkleColor', 'sparkle tint', COLOR, col(0.55, 0.95, 1.0)),
    ]})

    # ---- Ring: 台座の上面から水平に広がる青白いリング（M_CageExplosionShockの輪は半径0.8）。
    em = 'Ring'
    once(em, i(1))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', link('User.Duration', FLOAT))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Color', link('User.RingColor', COLOR))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size', h('100.0 * User.Scale'))
    set_param(em, 'ParticleSpawnScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + float3(0.0, 0.0, %s + 4.0 * User.Scale)' % B)
    set_param(em, 'ParticleSpawnScript', 'Particles.SpriteFacing', VEC3, {'x': 0, 'y': 0, 'z': 1}, 'float3(0.0, 0.0, 1.0)')
    set_param(em, 'ParticleUpdateScript', 'Particles.SpriteSize', VEC2, {'x': 100, 'y': 100},
              'float2(1.0, 1.0) * (2.0 * %s / 0.8) * lerp(User.RingStart, User.RingEnd, 1.0 - pow(1.0 - %s, 3.0))' % (E, T))
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha', h('1.0 - pow(%s, 1.8)' % T))
    sprite_renderer(em, mpath(DIR_VFX, M_SHOCK), facing='CustomFacingVector', sort_order=4)

    # ---- Sparkle: 台座の外周から少し昇る小さな粒子（復旧の瞬間だけ）。
    em = 'Sparkle'
    once(em, link('User.SparkleCount', INT))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', h('User.Duration + 0.2 * %s' % (HASH % '21.0')))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Color', link('User.SparkleColor', COLOR))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size', h('10.0 * User.Scale'))
    rnd(em)
    set_param(em, 'ParticleSpawnScript', 'Particles.StartPos', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + float3(%s, %s)' % (PERIM, B))
    set_param(em, 'ParticleUpdateScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              'Particles.StartPos + float3(0.0, 0.0, lerp(120.0, 260.0, Particles.Rnd.z) * User.Scale * %s)' % AGE)
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha', h('1.0 - %s' % T))
    sprite_renderer(em, mpath(DIR_VFX, M_BIT), sort_order=5)

    save_system(RING)


def dump(target):
    CUR['sys'] = target
    call('GetSystemSummary', {'system': sysref()}, quiet=True)
    for em in SYSTEMS[target]:
        call('GetEmitterInputValues', {'emitterRef': ref(em)})
    call('GetUserVariables', {'system': sysref()})
    call('GetSystemCompileState', {'system': sysref()})


if STEP == 'materials':
    build_frame_material()
    build_vfx_material(M_ARC, ARC_CODE, 3.0)
    build_vfx_material(M_BIT, BIT_CODE, 2.5)
elif STEP == 'niagara':
    build_short_circuit()
    build_reconstruct()
    build_restore_ring()
    # 最初の保存は非同期Compileの完了前なので、Compile後にもう一度保存する（古いCompile結果だとPIEの初回再生が遅れる）。
    for target in SYSTEMS:
        CUR['sys'] = target
        call('GetSystemCompileState', {'system': sysref()}, quiet=True)
        unreal.load_asset(target[0] + '/' + target[1]).modify()
        save_system(target)
    for target in SYSTEMS:
        dump(target)
elif STEP == 'inspect':
    for target in SYSTEMS:
        dump(target)

open(unreal.Paths.project_saved_dir() + 'CageState_%s.txt' % STEP, 'w', encoding='utf-8').write('\n'.join(LOG))
unreal.log_warning('[CageState] COMPLETE %s' % STEP)
