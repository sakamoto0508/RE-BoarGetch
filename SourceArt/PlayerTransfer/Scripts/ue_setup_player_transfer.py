"""プレイヤーの転送・実体化演出（ロビー到着とステージ開始で共通）のUE側Assetを作成・設定します。
headless commandlet。Editorを閉じて実行します。再実行しても同じ結果になります（既存Assetは作り直さず値だけ更新）。

  bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/PlayerTransfer/Scripts/ue_setup_player_transfer.py" -ptstep=<step>

step
  voxels  : 圧縮後の残留粒子専用MaterialとMotesの描画設定だけ更新
  materials : 転送専用Materialと光のMIのみ更新
  vfx     : M_PlayerTransferRing（白い芯＋シアンの光の整った円のリング。足元・拡がるリング・スキャンのリングで使用）、
            M_PlayerTransferForm（グリッド状に現れる輪郭。代理Meshへ掛ける）、M_PlayerTransferScan（頭から足元へのスキャンで
            実体化するOverlay。線より下はグリッドの輪郭、通った所は残留の発光）、
            MI_PlayerTransferRing（旧リング、既存 M_PlayerHitShockRing の子。いまは未使用だが削除しない）と
            NS_PlayerTransfer（足元リング・渦を巻いて集まる光の筋と粒・光柱・フラッシュ・拡がるリング・スキャンのリング・
            飛び散る光・残留粒子）を作成・設定。
            消える側（ステージクリア）用に M_PlayerTransferData（データ片・データの塊の四角いSprite）と
            NS_PlayerTransferCompress（潰れながらはがれるデータ片・データの塊・弾ける光・上空へのビーム・送られるデータ片）も作成・設定
  assets  : DA_PlayerTransfer（UBoarPlayerTransferProfile）を作成して VFX・Material・SE・区間の割合を設定、
            BP_LobbyArrivalPresentation（ALobbyArrivalPresentationDirector）を作成、
            BP_StageIntroductionPresentation・BP_StageClearPresentation の TransferProfile と、BP_BoarPlayerController の
            LobbyArrivalPresentation.DirectorClass を設定
  inspect : NS_PlayerTransfer（-ptsystem=NS_PlayerTransferCompress で圧縮側）の現在値を Logs/ue_setup_player_transfer_inspect.txt へ
Log: SourceArt/PlayerTransfer/Logs/ue_setup_player_transfer_<step>.json

NS_PlayerTransfer の時刻は C++（FBoarPlayerMaterialization）が User Parameter で渡します（秒、実時間、転送開始=0）：
  User.FormTime     : 輪郭形成の開始時刻（転送区間 × Timing.FormStart）。それまでがエネルギー収束
  User.FlashTime    : フラッシュ・実体化スキャンの開始時刻（転送区間 × Timing.SolidifyStart）
  User.ScanTime     : スキャンのリングが下り始める時刻。到着では FlashTime と同じ。消える側（ステージクリア）は輪郭のスキャンの開始で、
                      光柱と収束の光の筋はここで引き、フラッシュ（FlashTime）はデータの塊が弾ける瞬間になる
  User.ScanDuration : 実体化スキャン（頭→足元）の長さ（転送区間の残り）
  User.TailDuration : フラッシュ後、残留粒子と光が消えるまで（スキャン＋残留）
  User.Radius / User.Height : プレイヤーの Capsule 半径・Mesh の高さ（cm、VFXScale 適用済み）
  User.Color / User.CoreColor : シアン / 白に近い青白
見た目の強さ・量（Converge の数、リングの大きさなど）は NS_PlayerTransfer の User Parameter で Editor から調整します。
"""
import os
import sys
import json
import traceback
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
_ARGS = sys.argv[1:] + unreal.SystemLibrary.get_command_line().split()
STEP = next((a.split('=', 1)[1] for a in _ARGS if a.startswith('-ptstep=')), 'inspect')

E = unreal.EditorAssetLibrary
ML = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
TS = 'NiagaraToolsets.NiagaraToolset_System'
TPL = '/Niagara/DefaultAssets/Templates/Emitters/'

VFX_DIR = '/Game/REBoarGetch/Art/VFX/PlayerTransfer'
NS = 'NS_PlayerTransfer'
NS_COMPRESS = 'NS_PlayerTransferCompress'
NS_EXPAND = 'NS_PlayerTransferExpand'
M_VOXEL = VFX_DIR + '/M_PlayerTransferVoxel'
M_DATA = VFX_DIR + '/M_PlayerTransferData'
# 以下のNiagaraツールの対象System（build_system / configure_* の前に切り替える）。
CURRENT = {'system': NS}
MI_RING = VFX_DIR + '/MI_PlayerTransferRing'
M_TRANSFER_RING = VFX_DIR + '/M_PlayerTransferRing'
RING_PARENT = '/Game/REBoarGetch/Art/VFX/Player/M_PlayerHitShockRing'
# 転送専用の光のMaterial。明るい草地・土の上では加算合成の青や緑が背景と足されて白になるため、半透明（上から塗る）で色を保つ。
M_GLOW = VFX_DIR + '/M_PlayerTransferGlow'
MI_GLOW = VFX_DIR + '/MI_PlayerTransferGlow'
MI_STREAK = VFX_DIR + '/MI_PlayerTransferStreak'
MI_PILLAR = VFX_DIR + '/MI_PlayerTransferPillar'
CAPTURE_VFX = '/Game/REBoarGetch/Art/VFX/Capture/MI_CaptureTeleport_'

# 転送の色（リニア値）。DA_PlayerTransfer へ書き込み、Niagara側の同名User Parameterの既定値（Editorプレビュー用）にも使う。
# 主役でない成分が0.3を超えると、画面上では淡く白っぽい色になる。
PALETTE = {
    'Color': (0.0, 0.7, 1.0), 'CoreColor': (0.3, 1.0, 0.75),
    'DeepColor': (0.0, 0.27, 1.0), 'SkyColor': (0.1, 0.65, 1.0),
    'GreenColor': (0.0, 0.6, 0.14), 'LightGreenColor': (0.12, 1.0, 0.16),
}

# 演出の時間配分（秒）：収束 0～0.30 → 輪郭形成 0.30～0.55 → フラッシュ・実体化 0.55～0.70 → 残留 0.70～1.20。
# 転送区間の長さ（0.7秒）は各Director（ロビー到着・ステージ開始）が持ち、ここでは区間の中の割合と残留の長さを決める。
TRANSFER_SECONDS = 0.70
FORM_SECONDS = 0.30
FLASH_SECONDS = 0.55
TAIL_SECONDS = 0.50
# 開始：既存の転送音（ステージ開始演出で使用済み）。実体化：Stage Clearの「転送完了」音（同じ転送技術の到着として再利用）。
START_SOUND = '/Game/REBoarGetch/Audio/SE/Capture/SFX_Capture_Transfer'
MATERIALIZE_SOUND = '/Game/REBoarGetch/Audio/SE/Cyber15-4__mp3cut_net_'

DA_DIR, DA_NAME = '/Game/REBoarGetch/DataAssets/Presentation', 'DA_PlayerTransfer'
BP_DIR = '/Game/REBoarGetch/BP/Presentation'
LOBBY_BP = 'BP_LobbyArrivalPresentation'
STAGE_BP = BP_DIR + '/BP_StageIntroductionPresentation'
STAGE_CLEAR_BP = BP_DIR + '/BP_StageClearPresentation'
CONTROLLER = '/Game/REBoarGetch/BP/Player/BP_BoarPlayerController'
# Boarの捕獲演出（CapturePresentationComponent）を持つController。捕獲のデータ化も同じ潰れる転送にする。
CAPTURE_CONTROLLERS = [CONTROLLER, '/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby']

FLOAT, INT, COLOR = '/Script/Niagara.NiagaraFloat', '/Script/Niagara.NiagaraInt32', '/Script/CoreUObject.LinearColor'
VEC3 = '/Script/CoreUObject.Vector3f'
POSITION = '/Script/Niagara.NiagaraPosition'

# (Emitter名, 雛形)。消える側の圧縮は COMPRESS_EMITTERS。
EMITTERS = [('GroundRing', 'SimpleSpriteBurst'), ('BaseDisc', 'SimpleSpriteBurst'), ('Converge', 'Fountain'),
            ('Gather', 'Fountain'), ('Pillar', 'SimpleSpriteBurst'), ('Flash', 'SimpleSpriteBurst'),
            ('FlashRing', 'SimpleSpriteBurst'), ('ScanRing', 'SimpleSpriteBurst'), ('ScanRingOuter', 'SimpleSpriteBurst'), ('Sparks', 'OmnidirectionalBurst'),
            ('Motes', 'OmnidirectionalBurst')]
# 圧縮しきった輪郭はそのまま弾ける（四角いデータの塊のSpriteは出さない）。
# 弾けた後の残留：縦の光の筋が昇る → 中心の光の点 → 膨らむ光の玉 → 上空へ伸びる細い光の柱。
COMPRESS_EMITTERS = [('Shed', 'Fountain'), ('Streaks', 'Fountain'), ('Core', 'SimpleSpriteBurst'), ('Orb', 'SimpleSpriteBurst'), ('OrbCore', 'SimpleSpriteBurst'),
                     ('Beam', 'SimpleSpriteBurst'), ('BeamGlow', 'SimpleSpriteBurst'),
                     ('Motes', 'Fountain')]
# 現れる側の展開（消える側の逆）：上空からのビーム・降りてくるデータ片・データの塊・広がる体へ集まるデータ片。
EXPAND_EMITTERS = [('BeamIn', 'SimpleSpriteBurst'), ('PacketsIn', 'Fountain'), ('Core', 'SimpleSpriteBurst'),
                   ('Settle', 'Fountain')]

rep = {'step': STEP, 'log': []}
LOG = rep['log']


class SetupError(Exception):
    pass


# ---------------------------------------------------------------- Niagara tool helpers
def sysref():
    ns = CURRENT['system']
    return {'refPath': '%s/%s.%s' % (VFX_DIR, ns, ns)}


def call(tool, args, quiet=False):
    r = unreal.ToolsetRegistry.execute_tool(TS, tool, json.dumps(args))
    err = r.get_editor_property('error')
    val = r.get_value_as_json_string()
    data = None
    try:
        data = json.loads(val) if val else None
        if isinstance(data, str):
            data = json.loads(data)
    except Exception:
        data = val
    if err or not quiet:
        LOG.append('%s %s ERR=%s %s' % (tool, json.dumps(args, ensure_ascii=False)[:300], err, (val or '')[:600]))
    return data


def ref(emitter='', script='', module='', inputs=None, renderer=-1):
    return {'system': sysref(), 'emitterName': emitter, 'scriptName': script, 'moduleName': module,
            'rendererIndex': renderer, 'inputNameStack': inputs or []}


def f(v):
    return {'struct': {'refPath': FLOAT}, 'value': {'value': v}}


def vec3(x, y, z):
    return {'struct': {'refPath': VEC3}, 'value': {'x': x, 'y': y, 'z': z}}


def b(v):
    return {'struct': {'refPath': '/Script/Niagara.NiagaraBool'}, 'value': {'value': -1 if v else 0}}


def h(expr):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression'}, 'value': {'hlslExpression': expr}}


def link(name, tname):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_Linked'},
            'value': {'linkedVariable': {'name': name, 'type': {'classStructOrEnum': {'refPath': tname}}}}}


def enum(path, value):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum'},
            'value': {'enum': {'refPath': path}, 'enumName': value}}


ROT_UNSET = enum('/Niagara/Enums/ENiagara_SpriteRotationMode.ENiagara_SpriteRotationMode', 'ENiagara_SpriteRotationMode::NewEnumerator0')
SIZE_UNIFORM = enum('/Niagara/Enums/SpriteRenderer/ENiagara_ScaleSpriteSize.ENiagara_ScaleSpriteSize', 'ENiagara_ScaleSpriteSize::NewEnumerator0')
LOOP_ONCE = enum('/Niagara/Enums/ENiagara_EmitterStateOptions.ENiagara_EmitterStateOptions', 'ENiagara_EmitterStateOptions::NewEnumerator1')


def setin(emitter, script, module, names, data):
    if isinstance(names, str):
        names = [names]
    call('SetStackInputData', {'stackInputRef': ref(emitter, script, module, names), 'inputData': data}, quiet=True)


def module_names(emitter):
    r = call('GetEmitterInputValues', {'emitterRef': ref(emitter)}, quiet=True)
    try:
        return [m['moduleName'] for m in r['returnValue']]
    except Exception:
        return []


def ensure_module(emitter, script, asset, base):
    for n in module_names(emitter):
        if n == base or n.startswith(base):
            return n
    r = call('AddModule', {'moduleLocationRef': ref(emitter, script), 'moduleAsset': {'refPath': asset}}, quiet=True)
    try:
        return r['returnValue']['moduleName']
    except Exception:
        raise SetupError('AddModule failed %s %s' % (emitter, asset))


def set_parameters(emitter, script, attrs):
    """Spawn/UpdateにSet Parametersを1つだけ置き、HLSLで値を与える。attrs: [(name, typePath, default, expr)]"""
    # SetVariablesはSpawn・Updateの両方に置くことがあるため、最初の変数を持つものを選ぶ（ツールの結果にScript名は無い）。
    r = call('GetEmitterInputValues', {'emitterRef': ref(emitter)}, quiet=True)
    existing = [m['moduleName'] for m in (r or {}).get('returnValue', [])
                if m['moduleName'].startswith('SetVariables') and any(i.get('name') == attrs[0][0] for i in m.get('inputs', []))]
    if existing:
        mod = existing[0]
    else:
        r = call('AddSetParametersModule', {'moduleLocationRef': ref(emitter, script), 'parameters': [
            {'variable': {'name': n, 'type': {'classStructOrEnum': {'refPath': t}}},
             'defaultValue': {'struct': {'refPath': t}, 'value': d}} for n, t, d, _ in attrs]})
        mod = r['returnValue']['moduleName']
    for n, _, _, expr in attrs:
        call('SetStackInputData', {'stackInputRef': ref(emitter, script, mod, [n]), 'inputData': h(expr)}, quiet=True)
    return mod


def renderer(emitter, material, alignment='Unaligned', facing='FaceCamera', order=0):
    """order：同じSystemの中の描画順（大きいほど手前。半透明なので白い芯を色の光より後に描く）。"""
    r = unreal.ToolsetRegistry.execute_tool(TS, 'GetRendererData', json.dumps({'rendererRef': ref(emitter, renderer=0)}))
    v = json.loads(r.get_value_as_json_string())
    if isinstance(v, str):
        v = json.loads(v)
    props = json.loads(v['returnValue']['propertyValues'])
    props['Material'] = {'refPath': material + '.' + material.split('/')[-1]}
    props['Alignment'] = alignment
    props['FacingMode'] = facing
    props['bCastShadows'] = False
    props['SortMode'] = 'None'
    props['SortOrderHint'] = order
    call('SetRendererData', {'renderer': ref(emitter, renderer=0), 'rendererData': {'propertyValues': json.dumps(props)}}, quiet=True)


def uvar(name, tname, value, desc):
    return {'name': name, 'description': desc, 'type': {'classStructOrEnum': {'refPath': tname}},
            'defaultValue': {'struct': {'refPath': tname}, 'value': value}}


def ensure_user(variables):
    """既定値を毎回そろえるため、Int（Linkで参照）以外は作り直す（HLSLは名前で参照するので影響しない）。"""
    have = json.dumps(call('GetUserVariables', {'system': sysref()}, quiet=True))
    old = [{'name': v['name'], 'type': v['type']} for v in variables
           if ('"%s"' % v['name']) in have and v['type']['classStructOrEnum']['refPath'] != INT]
    if old:
        call('RemoveUserVariables', {'system': sysref(), 'variablesToRemove': old}, quiet=True)
    have = json.dumps(call('GetUserVariables', {'system': sysref()}, quiet=True))
    todo = [v for v in variables if ('"%s"' % v['name']) not in have]
    if todo:
        call('AddUserVariables', {'system': sysref(), 'variablesToAdd': todo}, quiet=True)


def emitter_names():
    summ = call('GetSystemSummary', {'system': sysref()}, quiet=True)
    try:
        return [e.get('emitterName') or e.get('name') for e in summ['returnValue']['emitters']]
    except Exception:
        return []


# ---------------------------------------------------------------- vfx
def save_transfer_material(path):
    """保存に失敗した場合は後続の更新を止め、失敗したパスを記録する。"""
    if not E.save_asset(path, only_if_is_dirty=False):
        raise SetupError('転送Materialの保存に失敗: ' + path)


# ロビーと屋外の露出差を転送の発光だけで吸収する。暗所では過度な増幅を避ける。
TRANSFER_EXPOSURE = r'''
float transferScale = max(0.65, View.OneOverPreExposure * 0.85);
'''

# リングの発光は粒子色を土台にし、局所的に白い芯を重ねる。
TRANSFER_RING_CODE = TRANSFER_EXPOSURE + r'''
float2 d = UV - 0.5;
float r = length(d) * 2.0;
float dd = r - Radius;
float core = exp(-(dd * dd) / max(CoreWidth * CoreWidth, 1e-5));
float halo = exp(-abs(dd) / max(GlowWidth, 1e-4)) + 0.35 * exp(-abs(dd) / max(GlowWidth * 3.0, 1e-4));
float fill = saturate(1.0 - r / Radius) * InnerFill;
float edge = saturate((1.0 - r) / 0.04);
// リングの対向する2か所だけ白い芯を出し、残りは粒子色を保つ。
float2 axis = d / max(length(d), 0.001);
float arc = saturate(abs(dot(axis, float2(0.8, 0.6))));
arc *= arc; arc *= arc; arc *= arc;
float hot = core * core * (0.12 + 0.88 * arc) * saturate(A);
float power = max(C.r, max(C.g, C.b));
float3 col = C.rgb * (core * 1.8 + halo * 0.8 + fill) + power * hot * float3(3.6, 4.8, 5.2);
return float4(col * Intensity * transferScale, saturate(core + halo * 0.62 + fill) * edge * saturate(A));
'''


def build_transfer_ring_material():
    """M_PlayerTransferRing のノードを構築する。"""
    # 既存のときは中身（ノード）だけを作り直す（アセットは消さない）。
    if E.does_asset_exist(M_TRANSFER_RING):
        mat = unreal.load_asset(M_TRANSFER_RING)
        ML.delete_all_material_expressions(mat)
    else:
        mat = TOOLS.create_asset(M_TRANSFER_RING.split('/')[-1], VFX_DIR, unreal.Material, unreal.MaterialFactoryNew())
    # Niagara Spriteの使用フラグが無いと既定Material（灰色）になる。
    mat.set_editor_property('used_with_niagara_sprites', True)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    node = ML.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    node.set_editor_property('code', TRANSFER_RING_CODE)
    node.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    names = ['UV', 'C', 'A', 'Radius', 'CoreWidth', 'GlowWidth', 'InnerFill', 'Intensity']
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    node.set_editor_property('inputs', ins)
    ML.connect_material_expressions(ML.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, -200), '', node, 'UV')
    pc = ML.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -900, -60)
    ML.connect_material_expressions(pc, '', node, 'C')
    ML.connect_material_expressions(pc, 'A', node, 'A')
    # 既定値：リングの半径（UV比）、白い芯の幅、シアンの光の広がり、内側の光の強さ、全体の明るさ。
    for i, (n, v) in enumerate([('Radius', 0.72), ('CoreWidth', 0.035), ('GlowWidth', 0.06), ('InnerFill', 0.15), ('Intensity', 1.5)]):
        e = ML.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 80 + i * 90)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', v)
        ML.connect_material_expressions(e, '', node, n)
    rgb = ML.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, -60)
    alpha = ML.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, 80)
    for k in 'rgba':
        rgb.set_editor_property(k, k != 'a')
        alpha.set_editor_property(k, k == 'a')
    ML.connect_material_expressions(node, '', rgb, '')
    ML.connect_material_expressions(node, '', alpha, '')
    ML.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ML.connect_material_property(alpha, '', unreal.MaterialProperty.MP_OPACITY)
    ML.recompile_material(mat)
    save_transfer_material(M_TRANSFER_RING)
    LOG.append('MATERIAL %s' % M_TRANSFER_RING)


# ---------------------------------------------------------------- 輪郭形成・実体化スキャンのMaterial
# 共通のグリッド：ワールド座標の立方格子（GridCell cm）の境界線。体の表面では縦横の細い線の網に見える。
GRID_HLSL = TRANSFER_EXPOSURE + r'''
float3 cellPos = WP / max(GridCell, 0.5);
float3 g = abs(frac(cellPos) - 0.5);
float lw = 0.5 - LineWidth;
float gridLine = saturate(max(max(g.x, g.y), g.z) - lw) / max(LineWidth, 1e-4);
gridLine = gridLine * gridLine;
float3 cellId = floor(cellPos);
float rnd = frac(sin(dot(cellId, float3(12.9898, 78.233, 37.719))) * 43758.5453);
float fres = pow(1.0 - saturate(abs(dot(normalize(N), normalize(V)))), 2.0);
float h = saturate((WP.z - MinZ) / max(HeightRange, 1.0));
'''

# 輪郭形成（代理Mesh）：Progress 0→1 でグリッドのセルが上寄りから順不同に点き、輪郭（フレネル）と格子に圧縮率に応じた強弱を付ける。
FORM_CODE = GRID_HLSL + r'''
float thr = rnd * 0.55 + (1.0 - h) * 0.45;
float cellOn = saturate((Progress * 1.2 - thr) / 0.12);
float outline = fres * saturate(Progress * 3.0);
// 圧縮率に沿ってセルごとに一度だけ白いハイライトが通る。
float charge = saturate((Amount - 1.0) * 0.5);
float spark = saturate(1.0 - abs(charge - rnd) * 5.0);
float pulse = 0.88 + 0.12 * sin(T * 13.0 + rnd * 6.28 + h * 8.0);
float wire = gridLine * (0.45 + rnd * 0.95);
float a = saturate(cellOn * (0.2 + wire) + outline) * pulse * saturate(Amount);
float3 col = Color.rgb * (0.7 + 3.4 * wire + 2.0 * fres);
col += float3(1.0, 1.45, 1.32) * (wire + fres) * (0.12 + spark * spark * 3.2 + charge * charge);
return float4(col * pulse * Amount * transferScale, a);
'''

# 実体化スキャン（元Meshへ重ねるOverlay）：頭から足元へ下りる白い線。線より下はグリッドの輪郭で覆い、
# 通った所（実体化済み）は白に近い発光（Amount）で包む。Scan=1、Amount=0 で何も描かない。
# Reverse=1 では線より上（通った所）がグリッドの輪郭になる（ステージクリアの転送で消える側）。
SCAN_CODE = GRID_HLSL + r'''
float scanZ = MinZ + HeightRange * (1.0 - Scan);
float d = WP.z - scanZ;
float bandOn = saturate((1.0 - Scan) * 25.0);
float band = exp(-abs(d) / max(BandWidth, 0.5)) * bandOn;
float below = saturate(lerp(-d, d, Reverse) / 2.0) * bandOn;
float wire = gridLine * (0.55 + 0.85 * rnd);
float3 grid = GridColor.rgb * (0.55 + 3.6 * wire + 2.0 * fres);
float3 glow = Color.rgb * (0.85 + 2.4 * fres) + GridColor.rgb * wire * 1.5;
float aboveA = Amount * saturate(0.25 + 0.6 * fres + 0.4 * gridLine);
float3 rim = GridColor.rgb * band * 2.5 + float3(6.0, 7.0, 6.8) * band * band;
float3 col = lerp(glow * Amount, grid, below) + rim;
return float4(col * transferScale, saturate(lerp(aboveA, 0.92, below) + band));
'''

M_FORM = VFX_DIR + '/M_PlayerTransferForm'
M_SCAN = VFX_DIR + '/M_PlayerTransferScan'


def build_mesh_material(path, code, scalars, vectors):
    """Skeletal/Static Mesh用の半透明・Unlit Material を作る（既存ならCustom式だけ更新）。
    scalars / vectors: [(Custom入力名, パラメータ名, 既定値)]。WP・N・V・T は位置・法線・視線・時刻。"""
    if E.does_asset_exist(path):
        mat = unreal.load_asset(path)
        node, = [n for n in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if n.get_outer() == mat]
        if node.get_editor_property('code') != code:
            node.set_editor_property('code', code)
            ML.recompile_material(mat)
            save_transfer_material(path)
            LOG.append('MATERIAL updated %s' % path)
        else:
            LOG.append('MATERIAL kept %s' % path)
        return
    name = path.split('/')[-1]
    mat = TOOLS.create_asset(name, VFX_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', False)
    # 代理Mesh（Skeletal・Static）とOverlayの両方で使うため、使用フラグを先に立てる（無いと既定Materialになる）。
    mat.set_editor_property('used_with_skeletal_mesh', True)
    node = ML.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    node.set_editor_property('code', code)
    node.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    names = ['WP', 'N', 'V', 'T'] + [n for n, _, _ in scalars] + [n for n, _, _ in vectors]
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    node.set_editor_property('inputs', ins)
    for i, (n, cls) in enumerate([('WP', unreal.MaterialExpressionWorldPosition), ('N', unreal.MaterialExpressionVertexNormalWS),
                                  ('V', unreal.MaterialExpressionCameraVectorWS), ('T', unreal.MaterialExpressionTime)]):
        ML.connect_material_expressions(ML.create_material_expression(mat, cls, -900, -400 + i * 90), '', node, n)
    for i, (n, param, value) in enumerate(scalars):
        e = ML.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, i * 90)
        e.set_editor_property('parameter_name', param)
        e.set_editor_property('default_value', value)
        ML.connect_material_expressions(e, '', node, n)
    for i, (n, param, value) in enumerate(vectors):
        e = ML.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1200, i * 120)
        e.set_editor_property('parameter_name', param)
        e.set_editor_property('default_value', unreal.LinearColor(*value))
        ML.connect_material_expressions(e, '', node, n)
    rgb = ML.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, -60)
    alpha = ML.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, 80)
    for k in 'rgba':
        rgb.set_editor_property(k, k != 'a')
        alpha.set_editor_property(k, k == 'a')
    ML.connect_material_expressions(node, '', rgb, '')
    ML.connect_material_expressions(node, '', alpha, '')
    ML.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ML.connect_material_property(alpha, '', unreal.MaterialProperty.MP_OPACITY)
    ML.recompile_material(mat)
    save_transfer_material(path)
    LOG.append('MATERIAL %s skeletal=%s' % (path, mat.get_editor_property('used_with_skeletal_mesh')))


# パラメータ名はC++（FBoarPlayerMaterialization）が設定する名前に合わせる：
#   GlowColor / GridColor / GlowAmount / DissolveProgress / ScanProgress / CaptureMinZ / CaptureHeight
GRID_SCALARS = [('GridCell', 'GridCell', 7.0), ('LineWidth', 'LineWidth', 0.11)]


def build_form_materials():
    build_mesh_material(M_FORM, FORM_CODE,
                        GRID_SCALARS + [('Progress', 'DissolveProgress', 0.0), ('Amount', 'GlowAmount', 1.0),
                                        ('MinZ', 'CaptureMinZ', 0.0), ('HeightRange', 'CaptureHeight', 180.0)],
                        [('Color', 'GlowColor', (0.02, 0.8, 1.0, 1.0))])
    build_mesh_material(M_SCAN, SCAN_CODE,
                        GRID_SCALARS + [('Scan', 'ScanProgress', 0.0), ('Reverse', 'ScanReverse', 0.0), ('Amount', 'GlowAmount', 1.0),
                                        ('BandWidth', 'BandWidth', 3.0),
                                        ('MinZ', 'CaptureMinZ', 0.0), ('HeightRange', 'CaptureHeight', 180.0)],
                        [('Color', 'GlowColor', (0.75, 1.0, 1.0, 1.0)), ('GridColor', 'GridColor', (0.02, 0.8, 1.0, 1.0))])


def build_ring_mi():
    if not E.does_asset_exist(MI_RING):
        TOOLS.create_asset(MI_RING.split('/')[-1], VFX_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi = unreal.load_asset(MI_RING)
    ML.set_material_instance_parent(mi, unreal.load_asset(RING_PARENT))
    # 研究所の転送装置らしい整った細いリング：揺らぎを止め、外縁はオレンジではなく淡いシアン。
    ML.set_material_instance_scalar_parameter_value(mi, 'RingWidth', 0.07)
    ML.set_material_instance_scalar_parameter_value(mi, 'EdgeNoise', 0.0)
    ML.set_material_instance_scalar_parameter_value(mi, 'EmissiveBoost', 1.8)
    ML.set_material_instance_vector_parameter_value(mi, 'RimColor', unreal.LinearColor(0.55, 0.95, 1.0, 1.0))
    E.save_asset(MI_RING, only_if_is_dirty=False)
    LOG.append('MI %s' % MI_RING)


def build_system(name=NS, emitters=EMITTERS):
    CURRENT['system'] = name
    path = VFX_DIR + '/' + name
    if not E.does_asset_exist(path):
        call('CreateNiagaraSystem', {'assetName': name, 'assetPath': VFX_DIR,
                                     'templateSystem': {'refPath': '/Niagara/DefaultAssets/Templates/Systems/RadialBurst.RadialBurst'}})
    old = emitter_names()
    for em, tpl in emitters:
        if em not in old:
            call('AddEmitter', {'system': sysref(), 'templateEmitter': {'refPath': TPL + tpl + '.' + tpl}, 'emitterName': em}, quiet=True)
    keep = [e for e, _ in emitters]
    for n in old:
        if n not in keep:
            call('RemoveEmitter', {'emitterToRemove': ref(n)}, quiet=True)
    E.save_asset(path, only_if_is_dirty=False)
    rep['emitters_' + name] = emitter_names()
    if sorted(rep['emitters_' + name]) != sorted(keep):
        raise SetupError('emitters mismatch: %s' % rep['emitters_' + name])


D = 'Player transfer'
FT = 'User.FlashTime'
END = '(User.FlashTime + User.TailDuration)'
# 転送開始から強まる包絡（予兆 0～FlashTime）。
RAMP = 'saturate(Emitter.Age / max(0.05, User.FlashTime))'
# フラッシュの後、余韻の前半で消える包絡。
FADE = '(1.0 - saturate((Emitter.Age - User.FlashTime) / max(0.05, User.TailDuration * 0.6)))'
# フラッシュの後、残留区間の終わり（FlashTime + TailDuration）までかけて消える包絡。
TAIL_FADE = '(1.0 - saturate((Emitter.Age - User.FlashTime) / max(0.05, User.TailDuration)))'


# ---- 色の混ぜ方：粒ごとの乱数で 濃い水色・白・水色・緑系 を振り分け、色にメリハリを付ける。
# 色は DA_PlayerTransfer の色（C++ が UBoarPlayerTransferProfile::ApplyColors で毎回渡す）、混ぜる割合は各SystemのUser Parameter。
# ここに書く色の既定値はNiagara Editorのプレビュー用で、実行時はProfileの値で上書きされる。
WHITE = 'float4(1.0, 1.0, 1.0, 1.0)'
GREENS = 'lerp(User.GreenColor, User.LightGreenColor, frac(Particles.MaterialRandom * 7.3))'


def palette(seed, parts):
    """parts = [(割合の式, 色の式), ...]。粒ごとの乱数で、割合（合計で正規化）に従って色を選ぶHLSL式。"""
    r = 'frac(Particles.MaterialRandom * %s)' % seed
    total = 'max(0.0001, %s)' % ' + '.join('(%s)' % share for share, _ in parts)
    expr, acc = parts[-1][1], []
    bounds = []
    for share, _ in parts[:-1]:
        acc.append('(%s)' % share)
        bounds.append('(%s) / %s' % (' + '.join(acc), total))
    for (share, col), b in reversed(list(zip(parts[:-1], bounds))):
        expr = '((%s < %s) ? %s : %s)' % (r, b, col, expr)
    return expr


# 光の筋・データ片：濃い水色・白・水色・緑系。光の粒：緑・ライトグリーン・白・濃い水色。
STREAK_MIX = [('User.StreakDeep', 'User.DeepColor'), ('User.StreakWhite', WHITE), ('User.StreakSky', 'User.SkyColor'),
              ('User.StreakGreen', GREENS)]
MOTE_MIX = [('User.MoteGreen', 'User.GreenColor'), ('User.MoteLightGreen', 'User.LightGreenColor'), ('User.MoteWhite', WHITE),
            ('User.MoteDeep', 'User.DeepColor')]


def palette_value(name):
    r, g, b_ = PALETTE[name]
    return {'r': r, 'g': g, 'b': b_, 'a': 1.}


def palette_vars(desc):
    """3つのSystemに共通の色と混ぜる割合のUser Parameter。"""
    return [
        uvar('User.DeepColor', COLOR, palette_value('DeepColor'), desc + ': deep sky blue (C++ sets Profile.DeepColor)'),
        uvar('User.SkyColor', COLOR, palette_value('SkyColor'), desc + ': sky blue (C++ sets Profile.SkyColor)'),
        uvar('User.GreenColor', COLOR, palette_value('GreenColor'), desc + ': green (C++ sets Profile.GreenColor)'),
        uvar('User.LightGreenColor', COLOR, palette_value('LightGreenColor'), desc + ': light green (C++ sets Profile.LightGreenColor)'),
        uvar('User.StreakDeep', FLOAT, {'value': .35}, desc + ': light streaks / data pieces: share of deep sky blue'),
        uvar('User.StreakWhite', FLOAT, {'value': .2}, desc + ': light streaks / data pieces: share of white'),
        uvar('User.StreakSky', FLOAT, {'value': .2}, desc + ': light streaks / data pieces: share of sky blue'),
        uvar('User.StreakGreen', FLOAT, {'value': .25}, desc + ': light streaks / data pieces: share of green / light green'),
        uvar('User.MoteGreen', FLOAT, {'value': .25}, desc + ': light motes: share of green'),
        uvar('User.MoteLightGreen', FLOAT, {'value': .33}, desc + ': light motes: share of light green'),
        uvar('User.MoteWhite', FLOAT, {'value': .12}, desc + ': light motes: share of white'),
        uvar('User.MoteDeep', FLOAT, {'value': .3}, desc + ': light motes: share of deep sky blue'),
    ]


# 以前の版で使っていた、もう参照しないUser Parameter。
OBSOLETE_USER = ['User.AccentColor']


def remove_obsolete_user():
    have = json.dumps(call('GetUserVariables', {'system': sysref()}, quiet=True))
    old = [{'name': n, 'type': {'classStructOrEnum': {'refPath': COLOR}}} for n in OBSOLETE_USER if ('"%s"' % n) in have]
    if old:
        call('RemoveUserVariables', {'system': sysref(), 'variablesToRemove': old}, quiet=True)


def configure_system():
    ensure_user([
        uvar('User.Color', COLOR, palette_value('Color'), D + ': outer cyan (C++ sets Profile.Color)'),
        uvar('User.CoreColor', COLOR, palette_value('CoreColor'), D + ': core / flash color (C++ sets Profile.CoreColor)'),
        uvar('User.Radius', FLOAT, {'value': 42.}, D + ': player radius in cm (C++)'),
        uvar('User.Height', FLOAT, {'value': 200.}, D + ': player height in cm (C++)'),
        uvar('User.FormTime', FLOAT, {'value': .3}, D + ': seconds from transfer start to the outline forming (C++)'),
        uvar('User.FlashTime', FLOAT, {'value': .55}, D + ': seconds from transfer start to the flash / materialize scan (C++)'),
        uvar('User.ScanDuration', FLOAT, {'value': .15}, D + ': seconds the materialize scan takes from head to foot (C++)'),
        uvar('User.ScanTime', FLOAT, {'value': .55}, D + ': seconds from transfer start to the scan ring starting down (C++; = FlashTime on arrival)'),
        uvar('User.TailDuration', FLOAT, {'value': .65}, D + ': seconds from the flash until the residual energy is gone (C++)'),
        uvar('User.ConvergeRate', FLOAT, {'value': 170.}, D + ': converging light streaks per second'),
        uvar('User.ConvergeRadius', FLOAT, {'value': 3.4}, D + ': start radius of converging streaks in player radii'),
        uvar('User.StreakSize', FLOAT, {'value': 34.}, D + ': converging streak length (cm)'),
        uvar('User.GatherRate', FLOAT, {'value': 150.}, D + ': light particles per second spiralling in from the ground ring'),
        uvar('User.GatherSize', FLOAT, {'value': 7.}, D + ': spiralling light particle size (cm)'),
        uvar('User.RingSize', FLOAT, {'value': 7.0}, D + ': ground ring diameter in player radii'),
        uvar('User.PillarOpacity', FLOAT, {'value': .6}, D + ': light pillar peak opacity'),
        uvar('User.FlashSize', FLOAT, {'value': 1.7}, D + ': flash diameter in player heights'),
        uvar('User.FlashOpacity', FLOAT, {'value': 1.}, D + ': flash peak opacity'),
        uvar('User.FlashScale', FLOAT, {'value': 1.}, D + ': flash and expanding ring size multiplier (C++; departure uses Profile.Departure.FlashScale)'),
        uvar('User.FlashRingSize', FLOAT, {'value': 10.0}, D + ': expanding ring final diameter in player radii'),
        uvar('User.ScanRingSize', FLOAT, {'value': 3.2}, D + ': materialize scan ring diameter in player radii'),
        uvar('User.SparkCount', INT, {'value': 40}, D + ': sparks thrown out at the flash'),
        uvar('User.MoteCount', INT, {'value': 46}, D + ': residual light particles at the flash'),
        uvar('User.MoteSize', FLOAT, {'value': 7.}, D + ': residual light particle size (cm)'),
        uvar('User.BaseDiscOpacity', FLOAT, {'value': .5}, D + ': soft light disc at the feet, peak opacity'),
        uvar('User.ScanRingOuterSize', FLOAT, {'value': 1.16}, D + ': deep blue ring around the green scan ring, in scan ring diameters'),
        uvar('User.RingBrightness', FLOAT, {'value': .45}, D + ': brightness of the ground / scan / spreading rings (keeps their colour from clipping to white)'),
    ] + palette_vars(D))
    remove_obsolete_user()

    for em, _ in EMITTERS:
        setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Behavior', LOOP_ONCE)
        setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Duration', h('%s + 0.3' % END))

    # ================= 0 ～ FormTime：エネルギー収束 =================
    # --- GroundRing：開始と同時に足元へ大きな白い芯＋シアンの光のリングが灯り、収束の間わずかに絞られ、残留区間の終わりまでに消える。
    # 段差のある床（ロビーのカーペットなど）に埋もれないよう、床から6cm浮かせる。
    single('GroundRing', END, 'User.Radius * User.RingSize', 'User.DeepColor * float4(User.RingBrightness.xxx, 1.0)', 'float3(0.0, 0.0, 6.0)',
           'saturate(Emitter.Age / 0.06) * %s' % TAIL_FADE,
           '(Emitter.Age < User.FlashTime ? lerp(1.0, 0.82, %s) : lerp(0.82, 1.05, saturate((Emitter.Age - User.FlashTime) / 0.2)))' % RAMP)
    horizontal('GroundRing', M_TRANSFER_RING)

    # --- BaseDisc：足元のやわらかい光の円。収束とともに強まり、フラッシュで最大、残留区間で消える。
    single('BaseDisc', END, 'User.Radius * 5.0', 'User.SkyColor', 'float3(0.0, 0.0, 5.0)',
           'User.BaseDiscOpacity * (0.35 + 0.55 * %s) * %s' % (RAMP, TAIL_FADE), 'lerp(0.8, 1.0, %s)' % RAMP)
    horizontal('BaseDisc', MI_GLOW)

    # --- Converge：周囲から渦を巻いて体の軸へ吸い込まれる光の筋。収束区間で最も多く、輪郭形成の間も細く流れ込み、フラッシュの直前に止まる。
    for mn in ['GravityForce', 'Drag']:
        call('SetModuleEnabled', {'moduleRef': ref('Converge', 'ParticleUpdateScript', mn), 'bEnabled': False}, quiet=True)
    setin('Converge', 'EmitterUpdateScript', 'SpawnRate', 'SpawnRate',
          h('(Emitter.Age < User.FormTime) ? User.ConvergeRate : ((Emitter.Age < User.ScanTime * 0.95) ? User.ConvergeRate * 0.35 : 0.0)'))
    setin('Converge', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Min', f(.2))
    setin('Converge', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Max', f(.3))
    setin('Converge', 'ParticleSpawnScript', 'InitializeParticle', 'Color', h('User.Color'))
    setin('Converge', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Min', h('User.StreakSize * 0.6'))
    setin('Converge', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Max', h('User.StreakSize'))
    setin('Converge', 'ParticleSpawnScript', 'InitializeParticle', 'Sprite Rotation Mode', ROT_UNSET)
    rnd = 'Particles.MaterialRandom'
    spiral('Converge', '(User.Radius * User.ConvergeRadius * (0.75 + 0.5 * frac(%s * 5.71)))' % rnd, 'User.Radius * 0.12',
           '(User.Height * (0.05 + 0.9 * frac(%s * 3.17)))' % rnd, 'User.Height * 0.5', 1.6)
    update_color('Converge', 'saturate(Particles.NormalizedAge / 0.15) * (1.0 - saturate((Particles.NormalizedAge - 0.85) / 0.15))',
                 palette('41.3', STREAK_MIX))
    renderer('Converge', MI_STREAK, 'VelocityAligned', 'FaceCamera', 1)

    # --- Gather：足元のリングの縁から渦を巻きながら昇り、体の中心へ集まる光の粒（収束区間だけ）。
    for mn in ['GravityForce', 'Drag']:
        call('SetModuleEnabled', {'moduleRef': ref('Gather', 'ParticleUpdateScript', mn), 'bEnabled': False}, quiet=True)
    setin('Gather', 'EmitterUpdateScript', 'SpawnRate', 'SpawnRate', h('(Emitter.Age < User.FormTime * 0.9) ? User.GatherRate : 0.0'))
    setin('Gather', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Min', f(.22))
    setin('Gather', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Max', f(.32))
    setin('Gather', 'ParticleSpawnScript', 'InitializeParticle', 'Color', h('User.Color'))
    setin('Gather', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Min', h('User.GatherSize * 0.5'))
    setin('Gather', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Max', h('User.GatherSize'))
    setin('Gather', 'ParticleSpawnScript', 'InitializeParticle', 'Sprite Rotation Mode', ROT_UNSET)
    spiral('Gather', '(User.Radius * User.RingSize * 0.5 * 0.72 * (0.9 + 0.2 * frac(%s * 7.13)))' % rnd, 'User.Radius * 0.2',
           '6.0', '(User.Height * (0.3 + 0.4 * frac(%s * 2.31)))' % rnd, 3.0)
    update_color('Gather', 'saturate(Particles.NormalizedAge / 0.1) * (1.0 - saturate((Particles.NormalizedAge - 0.8) / 0.2))',
                 palette('29.1', MOTE_MIX))
    renderer('Gather', MI_GLOW, order=1)

    # --- Pillar：収束とともに強まる縦の光柱（Z軸に沿ってカメラを向く）。輪郭形成の間は保ち、スキャンの開始（到着ではフラッシュ）で消える。
    single('Pillar', END, 'User.Height * 1.8', 'User.DeepColor', 'float3(0.0, 0.0, User.Height * 0.75)',
           'User.PillarOpacity * saturate(Emitter.Age / max(0.05, User.FormTime)) * '
           '(1.0 - saturate((Emitter.Age - User.ScanTime) / 0.12))',
           'lerp(0.6, 1.0, %s)' % RAMP)
    set_parameters('Pillar', 'ParticleSpawnScript', [('Particles.SpriteAlignment', VEC3, {'x': 0, 'y': 0, 'z': 1}, 'float3(0.0, 0.0, 1.0)')])
    renderer('Pillar', MI_PILLAR, 'CustomAlignment', 'FaceCamera')

    # ================= FlashTime ～ +ScanDuration：転送フラッシュ・実体化 =================
    # --- Flash：実体化の瞬間の白～シアンの強い閃光。
    burst_at_flash('Flash', 1)
    single('Flash', '0.28', 'User.Height * User.FlashSize * User.FlashScale', 'float4(1.0, 1.0, 1.0, 1.0)',
           'float3(0.0, 0.0, User.Height * 0.5)',
           'User.FlashOpacity * (1.0 - Particles.NormalizedAge) * (1.0 - Particles.NormalizedAge)',
           'lerp(0.6, 1.3, sqrt(Particles.NormalizedAge))')
    renderer('Flash', MI_GLOW)

    # --- FlashRing：フラッシュとともに足元から外へ大きく拡がるリング。
    burst_at_flash('FlashRing', 1)
    single('FlashRing', '0.5', 'User.Radius * User.FlashRingSize * User.FlashScale', 'User.LightGreenColor * float4(User.RingBrightness.xxx, 1.0)', 'float3(0.0, 0.0, 8.0)',
           '(1.0 - Particles.NormalizedAge)', 'lerp(0.2, 1.0, 1.0 - (1.0 - Particles.NormalizedAge) * (1.0 - Particles.NormalizedAge))')
    horizontal('FlashRing', M_TRANSFER_RING)

    # --- ScanRing：スキャン線に合わせて、頭から足元へ下りる水平のリング（Meshのスキャン線と同じ時刻・向き）。
    burst_at_flash('ScanRing', 1, 'User.ScanTime')
    single('ScanRing', 'max(0.05, User.ScanDuration)', 'User.Radius * User.ScanRingSize', 'User.LightGreenColor * float4(User.RingBrightness.xxx, 1.0)',
           'float3(0.0, 0.0, User.Height)', '1.0', '1.0')
    set_parameters('ScanRing', 'ParticleUpdateScript', [
        ('Particles.Position', POSITION, {'x': 0, 'y': 0, 'z': 0},
         'Engine.Owner.Position + float3(0.0, 0.0, User.Height * (1.0 - Particles.NormalizedAge) + 4.0)')])
    horizontal('ScanRing', M_TRANSFER_RING, 1)
    # --- ScanRingOuter：ライトグリーンのスキャンリングの外側を縁取る濃い水色のリング（2色にして草地でも沈まないようにする）。
    burst_at_flash('ScanRingOuter', 1, 'User.ScanTime')
    single('ScanRingOuter', 'max(0.05, User.ScanDuration)', 'User.Radius * User.ScanRingSize * User.ScanRingOuterSize',
           'User.DeepColor * float4(User.RingBrightness.xxx, 1.0)', 'float3(0.0, 0.0, User.Height)', '1.0', '1.0')
    set_parameters('ScanRingOuter', 'ParticleUpdateScript', [
        ('Particles.Position', POSITION, {'x': 0, 'y': 0, 'z': 0},
         'Engine.Owner.Position + float3(0.0, 0.0, User.Height * (1.0 - Particles.NormalizedAge) + 4.0)')])
    horizontal('ScanRingOuter', M_TRANSFER_RING)

    # --- Sparks：フラッシュで体から外へ飛び散る光の筋。
    setin('Sparks', 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Count', link('User.SparkCount', INT))
    setin('Sparks', 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Time', h(FT))
    setin('Sparks', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Min', f(.25))
    setin('Sparks', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Max', f(.45))
    setin('Sparks', 'ParticleSpawnScript', 'InitializeParticle', 'Color', h('User.LightGreenColor'))
    setin('Sparks', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Min', f(14.))
    setin('Sparks', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Max', f(26.))
    setin('Sparks', 'ParticleSpawnScript', 'InitializeParticle', 'Sprite Rotation Mode', ROT_UNSET)
    setin('Sparks', 'ParticleSpawnScript', 'ShapeLocation', 'Sphere Radius', h('User.Radius * 0.6'))
    setin('Sparks', 'ParticleSpawnScript', 'ShapeLocation', 'Shape Origin', h('Particles.Position + float3(0.0, 0.0, User.Height * 0.5)'))
    setin('Sparks', 'ParticleSpawnScript', 'AddVelocity', ['Velocity Speed', 'Minimum'], f(380.))
    setin('Sparks', 'ParticleSpawnScript', 'AddVelocity', ['Velocity Speed', 'Maximum'], f(760.))
    setin('Sparks', 'ParticleUpdateScript', 'GravityForce', 'Gravity', vec3(0, 0, -250))
    setin('Sparks', 'ParticleUpdateScript', 'Drag', 'Drag', f(4.))
    setin('Sparks', 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha', h('1.0 - Particles.NormalizedAge'))
    renderer('Sparks', MI_STREAK, 'VelocityAligned', 'FaceCamera')

    # ================= 実体化の後 ～ 残留エネルギー =================
    # --- Motes：体の周りに残り、揺らぎながらゆっくり昇って消える光の粒。
    setin('Motes', 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Count', link('User.MoteCount', INT))
    setin('Motes', 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Time', h(FT))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Min', h('User.TailDuration * 0.7'))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Max', h('User.TailDuration'))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Color', h('User.GreenColor'))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Min', h('User.MoteSize * 0.5'))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Max', h('User.MoteSize'))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Sprite Rotation Mode', ROT_UNSET)
    setin('Motes', 'ParticleSpawnScript', 'ShapeLocation', 'Sphere Radius', h('User.Radius * 1.3'))
    setin('Motes', 'ParticleSpawnScript', 'ShapeLocation', 'Shape Origin', h('Particles.Position + float3(0.0, 0.0, User.Height * 0.45)'))
    setin('Motes', 'ParticleSpawnScript', 'AddVelocity', ['Velocity Speed', 'Minimum'], f(40.))
    setin('Motes', 'ParticleSpawnScript', 'AddVelocity', ['Velocity Speed', 'Maximum'], f(140.))
    setin('Motes', 'ParticleUpdateScript', 'GravityForce', 'Gravity', vec3(0, 0, 110))
    setin('Motes', 'ParticleUpdateScript', 'Drag', 'Drag', f(2.5))
    # 消えるまで明滅させ、残ったエネルギーが揺らいでいるように見せる。
    setin('Motes', 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha',
          h('(1.0 - Particles.NormalizedAge * Particles.NormalizedAge) * (0.7 + 0.3 * sin(Particles.NormalizedAge * 40.0 + Particles.MaterialRandom * 6.2832))'))
    renderer('Motes', MI_GLOW, order=1)


# ---------------------------------------------------------------- 消える側：圧縮とデータ転送
# 生成位置は潰れる中心。時刻は潰れ始め=0（C++ が User.SquashDuration と User.BurstTime を渡す）。
BURST = 'User.BurstTime'
DC = 'Player transfer compress'
VEC2 = '/Script/CoreUObject.Vector2f'
# データ片の色（光の筋と同じ割合）。
DATA_COLOR = palette('13.7', STREAK_MIX)


def configure_compress():
    CURRENT['system'] = NS_COMPRESS
    ensure_user([
        uvar('User.Color', COLOR, palette_value('Color'), DC + ': outer cyan (C++ sets Profile.Color)'),
        uvar('User.CoreColor', COLOR, palette_value('CoreColor'), DC + ': core color (C++ sets Profile.CoreColor)'),
        uvar('User.Radius', FLOAT, {'value': 42.}, DC + ': player radius in cm (C++)'),
        uvar('User.Height', FLOAT, {'value': 200.}, DC + ': player height in cm (C++)'),
        uvar('User.SquashDuration', FLOAT, {'value': .18}, DC + ': seconds the outline takes to squash flat (C++ Departure.Squash.Duration)'),
        uvar('User.BurstTime', FLOAT, {'value': .28}, DC + ': seconds from squash start until the data block bursts upward (C++)'),
        uvar('User.TailDuration', FLOAT, {'value': .5}, DC + ': seconds the residual lasts after the burst (C++)'),
        uvar('User.ShedRate', FLOAT, {'value': 320.}, DC + ': data pieces per second peeling off while squashing'),
        uvar('User.PacketSize', FLOAT, {'value': 7.}, DC + ': size of data pieces peeling off while squashing (cm)'),
        uvar('User.StreakRate', FLOAT, {'value': 1600.}, DC + ': residual: vertical light streaks per second rising right after the burst'),
        uvar('User.StreakDuration', FLOAT, {'value': .15}, DC + ': residual: seconds light streaks keep rising'),
        uvar('User.StreakSize', FLOAT, {'value': 42.}, DC + ': residual: light streak size (cm)'),
        uvar('User.CoreSize', FLOAT, {'value': .5}, DC + ': residual: bright point diameter in player radii'),
        uvar('User.OrbDelay', FLOAT, {'value': .2}, DC + ': residual: seconds after the burst until the point swells into a glowing orb'),
        uvar('User.OrbDuration', FLOAT, {'value': .2}, DC + ': residual: seconds the glowing orb lasts'),
        uvar('User.OrbSize', FLOAT, {'value': 4.5}, DC + ': residual: glowing orb diameter in player radii'),
        uvar('User.BeamDelay', FLOAT, {'value': .3}, DC + ': residual: seconds after the burst until the light column shoots up'),
        uvar('User.BeamLength', FLOAT, {'value': 2600.}, DC + ': residual: light column length (cm)'),
        uvar('User.BeamWidth', FLOAT, {'value': 110.}, DC + ': residual: light column width (cm)'),
        uvar('User.BeamGlowWidth', FLOAT, {'value': 2.6}, DC + ': residual: soft glow around the light column, in column widths'),
        uvar('User.BeamDuration', FLOAT, {'value': .4}, DC + ': residual: seconds the light column lasts'),
        uvar('User.MoteRate', FLOAT, {'value': 220.}, DC + ': residual: light motes per second drifting up around the orb and column'),
        uvar('User.MoteSize', FLOAT, {'value': 22.}, DC + ': residual: light mote size (cm)'),
        uvar('User.OrbCoreSize', FLOAT, {'value': .35}, DC + ': residual: white-hot core of the glowing orb, in orb diameters'),
        uvar('User.GlowGreen', FLOAT, {'value': .55}, DC + ': residual: how far the orb / column glow leans from cyan to light green (0-1)'),
        uvar('User.StreakBrightness', FLOAT, {'value': 1.}, DC + ': residual: light streak brightness'),
        uvar('User.PointBrightness', FLOAT, {'value': 1.6}, DC + ': residual: bright point brightness'),
        uvar('User.OrbCoreBrightness', FLOAT, {'value': 1.6}, DC + ': residual: glowing orb white core brightness'),
        uvar('User.OrbGlowBrightness', FLOAT, {'value': 1.4}, DC + ': residual: glowing orb outer glow brightness'),
        uvar('User.BeamBrightness', FLOAT, {'value': 1.4}, DC + ': residual: light column white core brightness'),
        uvar('User.BeamGlowBrightness', FLOAT, {'value': 1.4}, DC + ': residual: light column outer glow brightness'),
        uvar('User.MoteBrightness', FLOAT, {'value': 1.}, DC + ': residual: light mote brightness'),
    ] + palette_vars(DC))
    remove_obsolete_user()
    for em, _ in COMPRESS_EMITTERS:
        setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Behavior', LOOP_ONCE)
        setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Duration', h('%s + User.TailDuration + 0.5' % BURST))

    rnd = 'Particles.MaterialRandom'
    # --- Shed：潰れている間、潰れていく輪郭からはがれて上へ飛ぶデータ片。生成する高さの幅は潰れに合わせて狭まる。
    fountain_data('Shed', '(Emitter.Age < %s) ? User.ShedRate : 0.0' % BURST, '0.25', '0.45',
                  'float3((frac(%s * 3.7) - 0.5) * 2.4 * User.Radius, (frac(%s * 7.9) - 0.5) * 2.4 * User.Radius, '
                  '(frac(%s * 5.3) - 0.5) * User.Height * 0.9 * (1.0 - saturate(Emitter.Age / max(0.02, User.SquashDuration))))' % (rnd, rnd, rnd),
                  'float3((frac(%s * 11.3) - 0.5) * 160.0, (frac(%s * 17.1) - 0.5) * 160.0, 600.0 + 1000.0 * frac(%s * 23.7))' % (rnd, rnd, rnd))

    # ---- 弾けた後の残留（参考動画の流れ） ----
    # --- Streaks：弾けた瞬間、体のあった所から縦の細い光の筋が一斉に昇る。
    for mn in ['GravityForce', 'Drag']:
        call('SetModuleEnabled', {'moduleRef': ref('Streaks', 'ParticleUpdateScript', mn), 'bEnabled': False}, quiet=True)
    setin('Streaks', 'EmitterUpdateScript', 'SpawnRate', 'SpawnRate',
          h('(Emitter.Age >= %s && Emitter.Age < %s + User.StreakDuration) ? User.StreakRate : 0.0' % (BURST, BURST)))
    setin('Streaks', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Min', f(.2))
    setin('Streaks', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Max', f(.38))
    setin('Streaks', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Min', h('User.StreakSize * 0.5'))
    setin('Streaks', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Max', h('User.StreakSize'))
    setin('Streaks', 'ParticleSpawnScript', 'InitializeParticle', 'Sprite Rotation Mode', ROT_UNSET)
    set_parameters('Streaks', 'ParticleSpawnScript', [
        ('Particles.Position', POSITION, {'x': 0, 'y': 0, 'z': 0},
         'Engine.Owner.Position + float3((frac(%s * 3.7) - 0.5) * 1.6 * User.Radius, (frac(%s * 7.9) - 0.5) * 1.6 * User.Radius, '
         '(frac(%s * 5.3) - 0.35) * User.Height * 0.8)' % (rnd, rnd, rnd)),
        ('Particles.Velocity', VEC3, {'x': 0, 'y': 0, 'z': 0}, 'float3(0.0, 0.0, 700.0 + 1100.0 * frac(%s * 23.7))' % rnd)])
    set_parameters('Streaks', 'ParticleUpdateScript', [
        ('Particles.Color', COLOR, {'r': 1, 'g': 1, 'b': 1, 'a': 1},
         'float4((%s).rgb * User.StreakBrightness, '
         '1.0 - Particles.NormalizedAge * Particles.NormalizedAge)' % palette('31.7', STREAK_MIX))])
    renderer('Streaks', MI_STREAK, 'VelocityAligned', 'FaceCamera', 1)

    # --- Core：光の筋が昇った後に、中心に残る小さく明るい光の点（光の玉が膨らむまで）。
    burst_at_flash('Core', 1, '%s + User.StreakDuration * 0.5' % BURST)
    single('Core', 'max(0.05, User.OrbDelay - User.StreakDuration * 0.5 + 0.04)', 'User.Radius * User.CoreSize', 'float4(User.PointBrightness.xxx, 1.0)',
           'float3(0.0, 0.0, 0.0)', '1.0 - saturate((Particles.NormalizedAge - 0.75) / 0.25)', 'lerp(0.6, 1.0, saturate(Particles.NormalizedAge / 0.3))')
    renderer('Core', MI_GLOW)

    # --- Orb / OrbCore：光の点が光の玉に膨らみ、薄れて消える。芯は白く、外の光はシアン～ライトグリーン（ミント）。
    glow = 'float4(lerp(User.Color.rgb, User.LightGreenColor.rgb, User.GlowGreen) * %s, 1.0)'
    burst_at_flash('Orb', 1, '%s + User.OrbDelay' % BURST)
    single('Orb', 'User.OrbDuration', 'User.Radius * User.OrbSize', glow % 'User.OrbGlowBrightness', 'float3(0.0, 0.0, 0.0)',
           'saturate(Particles.NormalizedAge / 0.15) * (1.0 - Particles.NormalizedAge * Particles.NormalizedAge)',
           'lerp(0.3, 1.0, sqrt(Particles.NormalizedAge))')
    renderer('Orb', MI_GLOW)
    burst_at_flash('OrbCore', 1, '%s + User.OrbDelay' % BURST)
    single('OrbCore', 'User.OrbDuration', 'User.Radius * User.OrbSize * User.OrbCoreSize', 'float4(User.OrbCoreBrightness.xxx, 1.0)',
           'float3(0.0, 0.0, 0.0)', 'saturate(Particles.NormalizedAge / 0.1) * (1.0 - Particles.NormalizedAge)',
           'lerp(0.4, 1.0, sqrt(Particles.NormalizedAge))')
    renderer('OrbCore', MI_GLOW, order=2)

    # --- Beam：光の玉から上空へ一気に伸びる、細く鋭い光の柱（芯は白）。細くなりながら消える（Z軸に沿ってカメラを向く）。
    burst_at_flash('Beam', 1, '%s + User.BeamDelay' % BURST)
    single('Beam', 'User.BeamDuration', 'User.BeamWidth', 'float4(User.BeamBrightness.xxx, 1.0)', 'float3(0.0, 0.0, 0.0)',
           '1.0 - saturate((Particles.NormalizedAge - 0.45) / 0.55)', '1.0')
    grow = 'saturate(Particles.NormalizedAge / 0.2)'
    set_parameters('Beam', 'ParticleUpdateScript', [
        ('Particles.SpriteSize', VEC2, {'x': 16, 'y': 100},
         'float2(User.BeamWidth * (1.0 - 0.75 * Particles.NormalizedAge), max(1.0, User.BeamLength * %s))' % grow),
        ('Particles.Position', POSITION, {'x': 0, 'y': 0, 'z': 0},
         'Engine.Owner.Position + float3(0.0, 0.0, User.BeamLength * %s * 0.5)' % grow)])
    set_parameters('Beam', 'ParticleSpawnScript', [('Particles.SpriteAlignment', VEC3, {'x': 0, 'y': 0, 'z': 1}, 'float3(0.0, 0.0, 1.0)')])
    renderer('Beam', MI_STREAK, 'CustomAlignment', 'FaceCamera', 2)

    # --- BeamGlow：光の柱を包む柔らかいシアン～ライトグリーンの光（柱と同じ時刻・長さ）。
    burst_at_flash('BeamGlow', 1, '%s + User.BeamDelay' % BURST)
    single('BeamGlow', 'User.BeamDuration', 'User.BeamWidth', glow % 'User.BeamGlowBrightness', 'float3(0.0, 0.0, 0.0)',
           '1.0 - saturate((Particles.NormalizedAge - 0.35) / 0.65)', '1.0')
    set_parameters('BeamGlow', 'ParticleUpdateScript', [
        ('Particles.SpriteSize', VEC2, {'x': 16, 'y': 100},
         'float2(User.BeamWidth * User.BeamGlowWidth * (1.0 - 0.6 * Particles.NormalizedAge), max(1.0, User.BeamLength * %s))' % grow),
        ('Particles.Position', POSITION, {'x': 0, 'y': 0, 'z': 0},
         'Engine.Owner.Position + float3(0.0, 0.0, User.BeamLength * %s * 0.5)' % grow)])
    set_parameters('BeamGlow', 'ParticleSpawnScript', [('Particles.SpriteAlignment', VEC3, {'x': 0, 'y': 0, 'z': 1}, 'float3(0.0, 0.0, 1.0)')])
    renderer('BeamGlow', MI_PILLAR, 'CustomAlignment', 'FaceCamera')

    # --- Motes：光の玉が膨らんでから柱が消えるまで、周りから緑系・白・濃い水色の発光するデータキューブがゆっくり昇る（残留期間内で消える）。
    for mn in ['GravityForce', 'Drag']:
        call('SetModuleEnabled', {'moduleRef': ref('Motes', 'ParticleUpdateScript', mn), 'bEnabled': False}, quiet=True)
    setin('Motes', 'EmitterUpdateScript', 'SpawnRate', 'SpawnRate',
          h('(Emitter.Age >= %s + User.OrbDelay && Emitter.Age < %s + User.OrbDelay + 0.25) ? User.MoteRate : 0.0' % (BURST, BURST)))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Min', f(.25))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Max', f(.4))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Min', h('User.MoteSize * 0.5'))
    setin('Motes', 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Max', h('User.MoteSize'))
    ma = '(%s * 6.2832)' % rnd
    set_parameters('Motes', 'ParticleSpawnScript', [
        ('Particles.Position', POSITION, {'x': 0, 'y': 0, 'z': 0},
         'Engine.Owner.Position + float3(cos(%s), sin(%s), 0.0) * User.Radius * (0.6 + 1.4 * frac(%s * 7.9)) '
         '+ float3(0.0, 0.0, (frac(%s * 5.3) - 0.4) * User.Height * 0.6)' % (ma, ma, rnd, rnd)),
        ('Particles.Velocity', VEC3, {'x': 0, 'y': 0, 'z': 0},
         'float3(cos(%s), sin(%s), 0.0) * 60.0 + float3(0.0, 0.0, 120.0 + 260.0 * frac(%s * 23.7))' % (ma, ma, rnd))])
    set_parameters('Motes', 'ParticleUpdateScript', [
        ('Particles.Color', COLOR, {'r': .3, 'g': 1, 'b': .4, 'a': 1},
         'float4((%s).rgb * User.MoteBrightness, '
         'saturate(Particles.NormalizedAge / 0.15) * (1.0 - Particles.NormalizedAge))' % palette('13.1', MOTE_MIX))])
    renderer('Motes', M_VOXEL, order=1)


# ---------------------------------------------------------------- 現れる側：データの到着と展開
# 生成位置は広がる中心。時刻は転送区間の開始=0。User.ArriveTime にデータの塊が届いて広がり始め、User.ExpandDuration で元の大きさに戻る。
ARRIVE = 'User.ArriveTime'
DE = 'Player transfer expand'


def configure_expand():
    CURRENT['system'] = NS_EXPAND
    ensure_user([
        uvar('User.Color', COLOR, palette_value('Color'), DE + ': outer cyan (C++ sets Profile.Color)'),
        uvar('User.CoreColor', COLOR, palette_value('CoreColor'), DE + ': core color (C++ sets Profile.CoreColor)'),
        uvar('User.Radius', FLOAT, {'value': 42.}, DE + ': player radius in cm (C++)'),
        uvar('User.Height', FLOAT, {'value': 200.}, DE + ': player height in cm (C++)'),
        uvar('User.ArriveTime', FLOAT, {'value': .3}, DE + ': seconds until the data block arrives and starts to expand (C++)'),
        uvar('User.ExpandDuration', FLOAT, {'value': .25}, DE + ': seconds the data block takes to expand back to full size (C++ Arrival)'),
        uvar('User.TailDuration', FLOAT, {'value': .5}, DE + ': seconds the residual lasts (C++)'),
        uvar('User.CoreSize', FLOAT, {'value': 1.6}, DE + ': arrival glow diameter in player radii'),
        uvar('User.BeamLength', FLOAT, {'value': 2600.}, DE + ': downward beam length (cm)'),
        uvar('User.BeamWidth', FLOAT, {'value': 80.}, DE + ': downward beam width (cm)'),
        uvar('User.BeamLead', FLOAT, {'value': .2}, DE + ': seconds before arrival the beam starts coming down'),
        uvar('User.PacketRate', FLOAT, {'value': 650.}, DE + ': data pieces per second coming down before arrival'),
        uvar('User.PacketSize', FLOAT, {'value': 7.}, DE + ': data piece size (cm)'),
        uvar('User.SettleRate', FLOAT, {'value': 260.}, DE + ': data pieces per second gathering into the expanding body'),
        uvar('User.BeamBrightness', FLOAT, {'value': 1.8}, DE + ': downward beam white core brightness'),
    ] + palette_vars(DE))
    remove_obsolete_user()
    for em, _ in EXPAND_EMITTERS:
        setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Behavior', LOOP_ONCE)
        setin(em, 'EmitterUpdateScript', 'EmitterState', 'Loop Duration', h('%s + User.ExpandDuration + User.TailDuration + 0.5' % ARRIVE))

    rnd = 'Particles.MaterialRandom'
    lead = 'min(User.BeamLead, %s)' % ARRIVE
    # --- BeamIn：上空から一気に降りてきて、届いた所で細くなって消える光の筋（Z軸に沿ってカメラを向く）。
    burst_at_flash('BeamIn', 1, 'max(0.0, %s - %s)' % (ARRIVE, lead))
    single('BeamIn', 'max(0.05, %s) + 0.15' % lead, 'User.BeamWidth',
           'float4(User.BeamBrightness.xxx, 1.0)', 'float3(0.0, 0.0, 0.0)',
           '1.0 - saturate((Particles.NormalizedAge - 0.6) / 0.4)', '1.0')
    down = 'saturate(Particles.Age / max(0.03, %s))' % lead
    set_parameters('BeamIn', 'ParticleUpdateScript', [
        ('Particles.SpriteSize', VEC2, {'x': 16, 'y': 100},
         'float2(User.BeamWidth * (1.0 - 0.7 * saturate((Particles.NormalizedAge - 0.6) / 0.4)), max(1.0, User.BeamLength * %s))' % down),
        ('Particles.Position', POSITION, {'x': 0, 'y': 0, 'z': 0},
         'Engine.Owner.Position + float3(0.0, 0.0, User.BeamLength * (1.0 - %s * 0.5))' % down)])
    set_parameters('BeamIn', 'ParticleSpawnScript', [('Particles.SpriteAlignment', VEC3, {'x': 0, 'y': 0, 'z': 1}, 'float3(0.0, 0.0, 1.0)')])
    renderer('BeamIn', MI_STREAK, 'CustomAlignment', 'FaceCamera')

    # --- PacketsIn：ビームに沿って上空から降りてきて、寿命の終わりにちょうど中心へ届くデータ片。
    drop = 'float3((frac(%s * 3.7) - 0.5) * 40.0, (frac(%s * 7.9) - 0.5) * 40.0, 300.0 + 900.0 * frac(%s * 23.7))' % (rnd, rnd, rnd)
    fountain_data('PacketsIn', '(Emitter.Age >= %s - %s && Emitter.Age < %s - 0.03) ? User.PacketRate : 0.0' % (ARRIVE, lead, ARRIVE),
                  '0.12', '0.2', drop, '-(%s) / max(0.05, Particles.Lifetime)' % drop)

    # --- Core：データの塊が届いた瞬間の光。
    burst_at_flash('Core', 1, ARRIVE)
    single('Core', '0.16', 'User.Radius * User.CoreSize', 'lerp(User.Color, User.CoreColor, 0.5)', 'float3(0.0, 0.0, 0.0)',
           '(1.0 - Particles.NormalizedAge) * (1.0 - Particles.NormalizedAge)', 'lerp(0.5, 1.2, sqrt(Particles.NormalizedAge))')
    renderer('Core', MI_GLOW)

    # --- Settle：広がっていく体の周りから、体の表面へ吸い付くデータ片（消える側のShedの逆）。
    # 周囲（半径の2.6倍）から体の表面（0.9倍）まで、寿命の間にまっすぐ寄る。
    a = '(%s * 6.2832)' % rnd
    z = '((frac(%s * 5.3) - 0.5) * User.Height * 0.9)' % rnd
    fountain_data('Settle', '(Emitter.Age >= %s && Emitter.Age < %s + User.ExpandDuration) ? User.SettleRate : 0.0' % (ARRIVE, ARRIVE),
                  '0.14', '0.22', 'float3(cos(%s) * User.Radius * 2.6, sin(%s) * User.Radius * 2.6, %s)' % (a, a, z),
                  'float3(-cos(%s) * User.Radius * 1.7, -sin(%s) * User.Radius * 1.7, 0.0) / max(0.05, Particles.Lifetime)' % (a, a))


def fountain_data(em, rate, life_min, life_max, offset, velocity):
    """四角いデータ片を飛ばす（雛形 Fountain。重力・抵抗なし、寿命の終わりへ向けて消える）。"""
    for mn in ['GravityForce', 'Drag']:
        call('SetModuleEnabled', {'moduleRef': ref(em, 'ParticleUpdateScript', mn), 'bEnabled': False}, quiet=True)
    setin(em, 'EmitterUpdateScript', 'SpawnRate', 'SpawnRate', h(rate))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Min', h(life_min))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime Max', h(life_max))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Min', h('User.PacketSize * 0.55'))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size Max', h('User.PacketSize'))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Sprite Rotation Mode', ROT_UNSET)
    set_parameters(em, 'ParticleSpawnScript', [
        ('Particles.Position', POSITION, {'x': 0, 'y': 0, 'z': 0}, 'Engine.Owner.Position + ' + offset),
        ('Particles.Velocity', VEC3, {'x': 0, 'y': 0, 'z': 0}, velocity)])
    set_parameters(em, 'ParticleUpdateScript', [
        ('Particles.Color', COLOR, {'r': 1, 'g': 1, 'b': 1, 'a': 1},
         'float4((%s).rgb, 1.0 - Particles.NormalizedAge * Particles.NormalizedAge)' % DATA_COLOR)])
    renderer(em, M_DATA)


# データ片・データの塊：四角の縁と3×3のグリッド線が濃い、半透明の四角いSprite（色・透明度は粒の色）。
DATA_CODE = TRANSFER_EXPOSURE + r'''
float2 d = abs(UV - 0.5) * 2.0;
float edge = saturate((max(d.x, d.y) - 0.72) / 0.28);
float2 g = abs(frac(UV * 3.0) - 0.5);
float gridLine = saturate((max(g.x, g.y) - 0.42) / 0.08);
float v = saturate(0.55 + 0.45 * edge + 0.3 * gridLine);
float facet = saturate(0.75 - d.x * 0.65 + (0.5 - UV.y) * 0.6);
float hot = gridLine * facet * facet * saturate(A);
float3 col = C.rgb * (0.54 + facet + edge * 0.7) + float3(1.6, 2.2, 2.0) * hot;
return float4(col * Intensity * transferScale, v * saturate(A));
'''


# 圧縮後の残留粒子専用。正面を広く取り、薄い上面と側面を残光に溶け込ませる。
VOXEL_CODE = TRANSFER_EXPOSURE + r'''
float2 p = (UV - 0.5) * 2.0;
float energy = saturate(A);
float size = clamp(CubeSize, 0.1, 1.0) * lerp(0.56, 1.0, smoothstep(0.0, 0.68, energy));
float2 q = p / size;
// 正方形を右上へ浅く押し出した輪郭。遠ざかるほど面の境界を弱める。
float boxDist = max(abs(q.x), abs(q.y)) - 0.88;
float dist = max(boxDist, (abs(q.x + q.y) - 1.5) * 0.7071);
float edge = lerp(0.20, 0.09, energy);
float mask = 1.0 - smoothstep(-edge, edge, dist);
float top = smoothstep(0.52, 0.72, -q.y);
float side = smoothstep(0.52, 0.72, q.x);
float power = max(C.r, max(C.g, C.b));
float3 tint = lerp(C.rgb, float3(0.10, 0.82, 0.98) * power, 0.32);
float3 face = tint * (1.12 - 0.36 * side + 0.14 * clamp(-q.y - q.x, -1.5, 1.5));
face += power * float3(0.65, 0.94, 1.0) * CapGain * energy * (0.28 + top);
float halo = saturate(1.0 - length(p));
float3 col = lerp(tint * 1.3, face, mask);
float opacity = saturate(mask * 0.94 + halo * HaloGain) * energy;
return float4(col * Intensity * transferScale, opacity);
'''


def build_voxel_material():
    build_sprite_material(M_VOXEL, VOXEL_CODE, [('Intensity', 1.1), ('CubeSize', 0.59),
                                               ('CapGain', 0.85), ('HaloGain', 0.48)])


def voxels():
    """クリアとBoar捕獲で共用する圧縮側だけを対象にし、到着側の同名Emitterは維持する。"""
    CURRENT['system'] = NS_COMPRESS
    build_voxel_material()
    renderer('Motes', M_VOXEL, order=1)
    data = call('GetRendererData', {'rendererRef': ref('Motes', renderer=0)}, quiet=True)
    props = json.loads(data['returnValue']['propertyValues'])
    rep['material'] = props['Material']['refPath']
    if rep['material'].split('.')[0] != M_VOXEL:
        raise SetupError('MotesのMaterial設定に失敗')
    if not E.save_asset(VFX_DIR + '/' + NS_COMPRESS, only_if_is_dirty=False):
        raise SetupError('圧縮側のNiagara System保存に失敗')
    rep['compile_state'] = call('GetSystemCompileState', {'system': sysref()}, quiet=True)


def build_data_material():
    """M_PlayerTransferData を作る（既存なら中身だけ作り直す）。"""
    build_sprite_material(M_DATA, DATA_CODE, [('Intensity', 1.0)])


def spiral(em, r0, r1, z0, z1, turns):
    """粒の位置を、半径 r0→r1・高さ z0→z1 へ渦を巻いて近づく軌道で与える（turns：寿命の間に回るラジアン）。
    Velocity は軌道の接線方向（VelocityAligned の筋の向き用）。後半ほど速く吸い込まれるよう進みは二乗。"""
    rnd = 'Particles.MaterialRandom'
    t = '(Particles.NormalizedAge * Particles.NormalizedAge)'
    a = '(%s * 6.2832 + %s * %s)' % (rnd, turns, t)
    r = '(lerp(%s, %s, %s))' % (r0, r1, t)
    z = '(lerp(%s, %s, %s))' % (z0, z1, t)
    dr = '(%s - %s)' % (r1, r0)
    dz = '(%s - %s)' % (z1, z0)
    set_parameters(em, 'ParticleUpdateScript', [
        ('Particles.Position', POSITION, {'x': 0, 'y': 0, 'z': 0},
         'Engine.Owner.Position + float3(cos(%s) * %s, sin(%s) * %s, %s)' % (a, r, a, r, z)),
        ('Particles.Velocity', VEC3, {'x': 0, 'y': 0, 'z': 0},
         'float3(cos(%s) * %s - sin(%s) * %s * %s, sin(%s) * %s + cos(%s) * %s * %s, %s)' % (a, dr, a, r, turns, a, dr, a, r, turns, dz)),
    ])


def single(em, life, size, col, offset, alpha, scale):
    """1粒だけのSpriteの共通設定（雛形 SimpleSpriteBurst）。"""
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Lifetime', h(life))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Color', h(col))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Uniform Sprite Size', h(size))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Sprite Rotation Mode', ROT_UNSET)
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'UsePositionOffset', b(True))
    setin(em, 'ParticleSpawnScript', 'InitializeParticle', 'Position Offset', h(offset))
    setin(em, 'ParticleUpdateScript', 'ScaleColor', 'Scale Alpha', h(alpha))
    m = ensure_module(em, 'ParticleUpdateScript', '/Niagara/Modules/Update/Size/ScaleSpriteSize.ScaleSpriteSize', 'ScaleSpriteSize')
    setin(em, 'ParticleUpdateScript', m, 'Scale Sprite Size Mode', SIZE_UNIFORM)
    setin(em, 'ParticleUpdateScript', m, 'Uniform Scale Factor', h(scale))


def horizontal(em, material, order=0):
    """地面と平行なSprite（上から見ても形が分かる）。"""
    set_parameters(em, 'ParticleSpawnScript', [('Particles.SpriteFacing', VEC3, {'x': 0, 'y': 0, 'z': 1}, 'float3(0.0, 0.0, 1.0)')])
    renderer(em, material, 'Unaligned', 'CustomFacingVector', order)


def burst_at_flash(em, count, time=FT):
    setin(em, 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Count', {'struct': {'refPath': INT}, 'value': {'value': count}})
    setin(em, 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Time', h(time))


def update_color(em, alpha, color):
    m = ensure_module(em, 'ParticleUpdateScript', '/Niagara/Modules/Update/Color/ScaleColor.ScaleColor', 'ScaleColor')
    setin(em, 'ParticleUpdateScript', m, 'Scale Alpha', h(alpha))
    sc = ensure_module(em, 'ParticleUpdateScript', '/Niagara/Modules/Update/Color/Color.Color', 'Color')
    setin(em, 'ParticleUpdateScript', sc, 'Color', h(color))


# 共有の光Material（捕獲のテレポート・命中の星と共通）。白い芯を弱めて、粒子の色（シアン・水色・緑）がそのまま見えるようにする。
GLOW_TONE = {CAPTURE_VFX + 'Glow': {'CoreWhite': .08, 'Intensity': 1.3}, CAPTURE_VFX + 'Streak': {'CoreWhite': .06, 'Intensity': 1.5},
             CAPTURE_VFX + 'Pillar': {'CoreWhite': .08, 'Intensity': 1.1}, CAPTURE_VFX + 'Ribbon': {'CoreWhite': .08, 'Intensity': 1.6}}


# 転送専用の光（円・縦の筋・光柱）。形は ShapeX / ShapeY / Falloff、濃さは Density（中心の不透明な部分の広さ）。
GLOW_CODE = TRANSFER_EXPOSURE + r'''
// Bloomが無効でも光の縁に色を残す。Niagaraの透明度で芯を外周より早く減衰させる。
float2 p = abs(UV - 0.5) * 2.0;
float2 q = p * float2(ShapeX, ShapeY);
float r = length(q);
float g = saturate(1.0 - r);
float body = saturate(pow(g, Falloff) * Density);
float energy = saturate(A);
float peak = energy * energy;
float spine = saturate(1.0 - q.x * 2.6) * saturate(1.0 - q.y * q.y);
float nucleus = 1.0 - smoothstep(0.18, 0.39, r);
float core = lerp(spine, nucleus, saturate(StarShape));
float ray = saturate(1.0 - min(p.x, p.y) * (7.0 + 19.0 * max(p.x,p.y)));
ray *= saturate((1.0 - length(p)) * 1.6) * saturate(StarShape);
float flare = (core * core * CoreGain + ray * ray * GlintGain) * peak;
float power = max(C.r, max(C.g, C.b));
float3 tint = lerp(C.rgb, float3(0.0, 0.86, 0.78) * power, saturate(min(C.r, C.b)) * 0.96);
float3 shoulder = tint * (0.5 + g * 1.3) * HaloGain;
float opacity = saturate(body + ray * 1.4 + core * 0.4);
float glint = saturate(ray + core) * saturate(StarShape);
float3 col = shoulder + power * float3(0.86, 1.0, 1.0) * flare;
return float4(col * Intensity * transferScale, opacity * lerp(energy, saturate(energy * 1.65), glint));
'''
GLOW_DEFAULTS = [('ShapeX', 1.0), ('ShapeY', 1.0), ('Falloff', 1.6), ('Density', 1.0), ('Intensity', 1.0),
                 ('CoreGain', 3.8), ('GlintGain', 7.0), ('HaloGain', 1.0), ('StarShape', 0.0)]
GLOW_INSTANCES = {MI_GLOW: {'StarShape': 1.0, 'ShapeX': 1.0, 'Falloff': 1.25, 'Density': 1.5,
                            'CoreGain': 6.0, 'GlintGain': 12.0},
                  MI_STREAK: {'CoreGain': 5.0, 'ShapeX': 7.0, 'Falloff': 0.9, 'Density': 1.8},
                  MI_PILLAR: {'CoreGain': 2.0, 'HaloGain': 0.85, 'ShapeX': 2.5, 'Falloff': 0.9, 'Density': 1.0}}


def build_sprite_material(path, code, scalars):
    """粒子の色を上から塗る半透明・UnlitのSprite用Materialを作る（既存なら中身のノードだけ作り直す）。"""
    if E.does_asset_exist(path):
        mat = unreal.load_asset(path)
        ML.delete_all_material_expressions(mat)
    else:
        mat = TOOLS.create_asset(path.split('/')[-1], VFX_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('used_with_niagara_sprites', True)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    node = ML.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    node.set_editor_property('code', code)
    node.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n in ['UV', 'C', 'A'] + [n for n, _ in scalars]:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    node.set_editor_property('inputs', ins)
    ML.connect_material_expressions(ML.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, -200), '', node, 'UV')
    pc = ML.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -900, -60)
    ML.connect_material_expressions(pc, '', node, 'C')
    ML.connect_material_expressions(pc, 'A', node, 'A')
    for i, (n, v) in enumerate(scalars):
        e = ML.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 80 + i * 90)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', v)
        ML.connect_material_expressions(e, '', node, n)
    rgb = ML.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, -60)
    alpha = ML.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, 80)
    for k in 'rgba':
        rgb.set_editor_property(k, k != 'a')
        alpha.set_editor_property(k, k == 'a')
    ML.connect_material_expressions(node, '', rgb, '')
    ML.connect_material_expressions(node, '', alpha, '')
    ML.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ML.connect_material_property(alpha, '', unreal.MaterialProperty.MP_OPACITY)
    ML.recompile_material(mat)
    save_transfer_material(path)
    LOG.append('MATERIAL %s blend=%s' % (path, mat.get_editor_property('blend_mode')))


def build_glow_materials():
    build_sprite_material(M_GLOW, GLOW_CODE, GLOW_DEFAULTS)
    for path, values in GLOW_INSTANCES.items():
        if not E.does_asset_exist(path):
            TOOLS.create_asset(path.split('/')[-1], VFX_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi = unreal.load_asset(path)
        ML.set_material_instance_parent(mi, unreal.load_asset(M_GLOW))
        for k, v in values.items():
            ML.set_material_instance_scalar_parameter_value(mi, k, v)
        save_transfer_material(path)
        LOG.append('MI %s %s' % (path, values))


def tone_glow_materials():
    for path, values in GLOW_TONE.items():
        mi = unreal.load_asset(path)
        for k, v in values.items():
            ML.set_material_instance_scalar_parameter_value(mi, k, v)
        E.save_asset(path, only_if_is_dirty=False)
        LOG.append('MI tone %s %s' % (path, values))


# 勝利ポーズの星（M_StageClearStar）。発光を強くしすぎると星の色（黄・ライトグリーン・シアン）が白く飛ぶため、抑えた値で作り直す。
STAR_MATERIAL = '/Game/REBoarGetch/Art/VFX/StageClear/M_StageClearStar'
STAR_TEXTURE = '/Game/REBoarGetch/Art/VFX/StageClear/T_StageClearStar'
STAR_EMISSIVE = 1.6


def tone_star_material():
    """星のMaterialを同じ構成（星テクスチャ × 粒子の色 × EmissiveStrength、不透明度＝テクスチャA × 粒子A）で作り直す。"""
    mat = unreal.load_asset(STAR_MATERIAL)
    tex = unreal.load_asset(STAR_TEXTURE)
    if mat is None or tex is None:
        raise SetupError('star material or texture not found')
    ML.delete_all_material_expressions(mat)
    sample = ML.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, 0)
    sample.set_editor_property('texture', tex)
    pc = ML.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 300)
    strength = ML.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, 500)
    strength.set_editor_property('parameter_name', 'EmissiveStrength')
    strength.set_editor_property('default_value', STAR_EMISSIVE)
    col = ML.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 50)
    ML.connect_material_expressions(sample, 'RGB', col, 'A')
    ML.connect_material_expressions(pc, 'RGB', col, 'B')
    emi = ML.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 50)
    ML.connect_material_expressions(col, '', emi, 'A')
    ML.connect_material_expressions(strength, '', emi, 'B')
    ML.connect_material_property(emi, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    op = ML.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 300)
    ML.connect_material_expressions(sample, 'A', op, 'A')
    ML.connect_material_expressions(pc, 'A', op, 'B')
    ML.connect_material_property(op, '', unreal.MaterialProperty.MP_OPACITY)
    ML.recompile_material(mat)
    E.save_asset(STAR_MATERIAL, only_if_is_dirty=False)
    LOG.append('MATERIAL star EmissiveStrength %.2f' % STAR_EMISSIVE)


def transfer_materials():
    """転送用の見た目だけを更新し、Niagaraと共通Profileの設定を維持する。"""
    build_form_materials()
    build_glow_materials()
    build_transfer_ring_material()
    build_data_material()
    build_voxel_material()


def vfx():
    tone_star_material()
    tone_glow_materials()
    transfer_materials()
    build_ring_mi()
    build_system()
    configure_system()
    E.save_asset(VFX_DIR + '/' + NS, only_if_is_dirty=False)
    rep['compile_state'] = call('GetSystemCompileState', {'system': sysref()}, quiet=True)
    build_system(NS_COMPRESS, COMPRESS_EMITTERS)
    configure_compress()
    E.save_asset(VFX_DIR + '/' + NS_COMPRESS, only_if_is_dirty=False)
    rep['compile_state_compress'] = call('GetSystemCompileState', {'system': sysref()}, quiet=True)
    build_system(NS_EXPAND, EXPAND_EMITTERS)
    configure_expand()
    E.save_asset(VFX_DIR + '/' + NS_EXPAND, only_if_is_dirty=False)
    rep['compile_state_expand'] = call('GetSystemCompileState', {'system': sysref()}, quiet=True)
    CURRENT['system'] = NS
    errors = [l for l in LOG if 'ERR=' in l and 'ERR=None' not in l and "ERR=''" not in l and 'ERR= ' not in l]
    rep['tool_errors'] = errors


# ---------------------------------------------------------------- assets
def save(asset):
    if not E.save_loaded_asset(asset, only_if_is_dirty=False):
        raise SetupError('save failed: ' + asset.get_path_name())


def load(path):
    a = unreal.load_asset(path)
    if a is None:
        raise SetupError('missing asset: ' + path)
    return a


def build_profile():
    path = DA_DIR + '/' + DA_NAME
    if not E.does_asset_exist(path):
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', unreal.BoarPlayerTransferProfile)
        TOOLS.create_asset(DA_NAME, DA_DIR, unreal.BoarPlayerTransferProfile, factory)
    da = load(path)
    da.set_editor_property('transfer_vfx', load(VFX_DIR + '/' + NS))
    da.set_editor_property('vfx_scale', 1.2)
    da.set_editor_property('vfx_lift', 2.0)
    da.set_editor_property('vfx_tail_duration', TAIL_SECONDS)
    for prop, key in [('color', 'Color'), ('core_color', 'CoreColor'), ('deep_color', 'DeepColor'), ('sky_color', 'SkyColor'),
                      ('green_color', 'GreenColor'), ('light_green_color', 'LightGreenColor')]:
        da.set_editor_property(prop, unreal.LinearColor(*PALETTE[key], 1.0))
    da.set_editor_property('hologram_material', load(M_FORM))
    da.set_editor_property('glow_material', load(M_SCAN))
    timing = unreal.StageIntroductionTransferTiming()
    # 転送区間（0.7秒）の中で、0～0.30秒がエネルギー収束、0.30～0.55秒が輪郭形成、0.55～0.70秒がフラッシュと実体化のスキャン。
    timing.set_editor_property('form_start', FORM_SECONDS / TRANSFER_SECONDS)
    timing.set_editor_property('solidify_start', FLASH_SECONDS / TRANSFER_SECONDS)
    da.set_editor_property('timing', timing)
    # 消える側の時間・Easeは Editor で調整する値なので、VFXの参照だけを設定する（既存の調整値は上書きしない）。
    departure = da.get_editor_property('departure')
    departure.set_editor_property('compress_vfx', load(VFX_DIR + '/' + NS_COMPRESS))
    da.set_editor_property('departure', departure)
    arrival = da.get_editor_property('arrival')
    arrival.set_editor_property('expand_vfx', load(VFX_DIR + '/' + NS_EXPAND))
    da.set_editor_property('arrival', arrival)
    da.set_editor_property('start_sound', load(START_SOUND))
    if E.does_asset_exist(MATERIALIZE_SOUND):
        da.set_editor_property('materialize_sound', load(MATERIALIZE_SOUND))
    else:
        rep['warning_materialize_sound'] = 'Git管理外の %s が無いため未設定です（SourceArt/Audio/README.md の手順でImport）' % MATERIALIZE_SOUND
    save(da)
    rep['profile'] = {k: str(da.get_editor_property(k)) for k in
                      ('transfer_vfx', 'hologram_material', 'glow_material', 'start_sound', 'materialize_sound', 'timing', 'departure', 'arrival')}
    return da


def build_lobby_director(profile):
    path = BP_DIR + '/' + LOBBY_BP
    if not E.does_asset_exist(path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property('parent_class', unreal.LobbyArrivalPresentationDirector)
        TOOLS.create_asset(LOBBY_BP, BP_DIR, unreal.Blueprint, factory)
    bp = load(path)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('transfer_profile', profile)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    rep['lobby_director'] = str(cdo.get_editor_property('transfer_profile'))
    return bp.generated_class()


def wire_stage_director(profile):
    bp = load(STAGE_BP)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('transfer_profile', profile)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    rep['stage_director'] = str(cdo.get_editor_property('transfer_profile'))


def wire_stage_clear(profile):
    """ステージクリアの転送（消える側）も同じ見た目にする（TransferProfileがあれば旧データ化のアセットは使わない）。"""
    bp = load(STAGE_CLEAR_BP)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('transfer_profile', profile)
    # 勝利ポーズの星：白い星をライトグリーンにし、黄・ライトグリーン・シアンの3色にする（白っぽさを減らす）。
    stars = list(cdo.get_editor_property('star_colors'))
    for i, c in enumerate(stars):
        if c.r > .9 and c.g > .9 and c.b > .9:
            stars[i] = unreal.LinearColor(0.35, 1.0, 0.4, 1.0)
    cdo.set_editor_property('star_colors', stars)
    rep['star_colors'] = [str(c) for c in stars]
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    rep['stage_clear_director'] = str(cdo.get_editor_property('transfer_profile'))


def wire_controller(director_class):
    bp = load(CONTROLLER)
    comp = unreal.get_default_object(bp.generated_class()).get_component_by_class(unreal.LobbyArrivalPresentationComponent)
    if comp is None:
        raise SetupError('LobbyArrivalPresentation component not found (rebuild C++ first)')
    comp.set_editor_property('director_class', director_class)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    rep['controller'] = str(comp.get_editor_property('director_class'))


def wire_capture(profile):
    """Boarの捕獲のデータ化を、プレイヤーの転送と同じ「潰れて圧縮され、データになって送られる」見た目にする。"""
    rep['capture'] = {}
    for path in CAPTURE_CONTROLLERS:
        bp = load(path)
        comp = unreal.get_default_object(bp.generated_class()).get_component_by_class(unreal.CapturePresentationComponent)
        if comp is None:
            raise SetupError('CapturePresentation component not found in ' + path)
        comp.set_editor_property('squash_transfer_profile', profile)
        # 命中の星も淡い白ではなく、はっきりしたシアンにする。
        comp.set_editor_property('impact_color', unreal.LinearColor(0.05, 0.75, 1.0, 1.0))
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        save(bp)
        rep['capture'][path] = str(comp.get_editor_property('squash_transfer_profile'))


def assets():
    profile = build_profile()
    director_class = build_lobby_director(profile)
    wire_stage_director(profile)
    wire_stage_clear(profile)
    wire_controller(director_class)
    wire_capture(profile)


def inspect():
    CURRENT['system'] = next((a.split('=', 1)[1] for a in _ARGS if a.startswith('-ptsystem=')), NS)
    lines = []
    for em in emitter_names():
        r = call('GetEmitterInputValues', {'emitterRef': ref(em)}, quiet=True)
        lines.append('### ' + em)
        for m in (r or {}).get('returnValue', []):
            lines.append('  MODULE %s (%s)' % (m.get('moduleName'), m.get('enabled', '')))
            for i in m.get('inputs', []):
                lines.append('     %s = %s' % (i.get('name'), json.dumps(i.get('value'))[:240]))
    lines.append(json.dumps(call('GetUserVariables', {'system': sysref()}, quiet=True))[:4000])
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_setup_player_transfer_inspect.txt'), 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(lines))


try:
    {'voxels': voxels, 'materials': transfer_materials, 'vfx': vfx, 'assets': assets, 'inspect': inspect}[STEP]()
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
finally:
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_setup_player_transfer_%s.json' % STEP), 'w', encoding='utf-8') as fh:
        json.dump(rep, fh, ensure_ascii=False, indent=1, default=str)
    unreal.log_warning('COMPLETE ue_setup_player_transfer %s ok=%s' % (STEP, rep.get('ok')))
