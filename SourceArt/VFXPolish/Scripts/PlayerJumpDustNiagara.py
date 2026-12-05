"""Player jump / double jump / landing dust (NS_PlayerJumpDust), built with the NiagaraToolsets JSON tools.

Usage (editor closed; the step must be inside -script):
  UnrealEditor-Cmd <uproject> -run=pythonscript -script="<this file> <step>" -unattended -nosplash -NullRHI
  (or Tools/Verification/run_ue_py.sh "<this file>" with the step as the last word of -script)
  steps: build   -> create the system if missing and (re)apply every emitter setting (idempotent)
         inspect -> dump the user parameters, emitter inputs and compile state
Log: Saved/PlayerJumpDust_<step>.txt

Shared assets (same look as the run dust, NS_FootstepDust):
  SM_BoarDustPuff + M_BoarBrakeDust (opaque low-poly lit lump, tinted by Particle Color).
  The material is opaque, so the puffs fade out by shrinking; Particle Color alpha is not used.

NS_PlayerJumpDust (world space, one burst; C++ UPlayerJumpDustComponent spawns it at the ground / foot, never attached,
and sets every User parameter per event):
  DustPuff  User.SpawnCount lumps spaced evenly around User.SurfaceNormal, pushed out along the surface by User.OutwardSpeed
            and along the normal by User.VerticalSpeed (negative = downward puff for the double jump).
            Drag stops them; they pop in quickly, then shrink to nothing over User.Lifetime.
The three variations (ground jump / double jump / landing) are only different User parameter sets on the component."""
import unreal, json, sys
LOG = []
TS = 'NiagaraToolsets.NiagaraToolset_System'
# The step arrives either as its own argument or inside the -script string, so scan every word.
STEP = 'inspect'
for a in sys.argv[1:]:
    for w in a.split():
        if w in ('build', 'inspect'):
            STEP = w

DIR_PLAYER = '/Game/REBoarGetch/Art/VFX/Player'
DIR_BOAR = '/Game/REBoarGetch/Art/VFX/Boar'
SYS = (DIR_PLAYER, 'NS_PlayerJumpDust')
EMITTER = 'DustPuff'

DUST_MESH = DIR_BOAR + '/SM_BoarDustPuff.SM_BoarDustPuff'
DUST_MAT = DIR_BOAR + '/M_BoarBrakeDust.M_BoarBrakeDust'

FLOAT = '/Script/Niagara.NiagaraFloat'
INT = '/Script/Niagara.NiagaraInt32'
COLOR = '/Script/CoreUObject.LinearColor'
VEC3 = '/Script/CoreUObject.Vector3f'
POS = '/Script/Niagara.NiagaraPosition'


# ------------------------------------------------------------------ tool helpers (same conventions as BoarVfxPolishNiagara.py)
def sysref():
    d, n = SYS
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
        LOG.append('### %s %s' % (tool, args['emitterRef']['emitterName']))
        for m in data['returnValue']:
            LOG.append('  MODULE %s' % m.get('moduleName'))
            for inp in m.get('inputs', []):
                v = json.dumps(inp.get('value'))
                if 'Unsupported' not in v:
                    LOG.append('     %s = %s' % (inp.get('name'), v[:220]))
    elif not quiet or err:
        LOG.append('### %s %s\nERR=%s\n%s' % (tool, json.dumps(args)[:400], err, (val or '')[:2500]))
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


def v3(x, y, z):
    return {'struct': {'refPath': VEC3}, 'value': {'x': x, 'y': y, 'z': z}}


def link(name, tname):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_Linked'},
            'value': {'linkedVariable': {'name': name, 'type': {'classStructOrEnum': {'refPath': tname}}}}}


def enum(path, value):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum'},
            'value': {'enum': {'refPath': path}, 'enumName': value}}


ONCE = enum('/Niagara/Enums/ENiagara_EmitterStateOptions.ENiagara_EmitterStateOptions', 'ENiagara_EmitterStateOptions::NewEnumerator1')
DIRECT_COLOR = enum('/Niagara/Enums/ENiagara_ColorInitializationMode.ENiagara_ColorInitializationMode',
                    'ENiagara_ColorInitializationMode::NewEnumerator1')


def setin(script, module, name, data):
    call('SetStackInputData', {'stackInputRef': ref(EMITTER, script, module, [name]), 'inputData': data})


def set_param(script, attr, tref, default, expr):
    """One Set Parameters module per attribute, appended in call order (later ones may read earlier ones). Idempotent."""
    data = call('GetEmitterInputValues', {'emitterRef': ref(EMITTER)}, quiet=True)
    for m in (data or {}).get('returnValue', []):
        if m.get('moduleName', '').startswith('SetVariables') and any(inp.get('name') == attr for inp in m.get('inputs', [])):
            r = unreal.ToolsetRegistry.execute_tool(TS, 'SetStackInputData', json.dumps(
                {'stackInputRef': ref(EMITTER, script, m['moduleName'], [attr]), 'inputData': h(expr)}))
            if not r.get_editor_property('error'):
                return
    r = call('AddSetParametersModule', {'moduleLocationRef': ref(EMITTER, script), 'parameters': [
        {'variable': {'name': attr, 'type': {'classStructOrEnum': {'refPath': tref}}}, 'defaultValue': {'struct': {'refPath': tref}, 'value': default}}]},
        quiet=True)
    try:
        mod = r['returnValue']['moduleName']
    except Exception:
        LOG.append('SETPARAM FAILED %s %s' % (attr, json.dumps(r)[:400]))
        return
    setin(script, mod, attr, h(expr))


def renderer_props():
    r = unreal.ToolsetRegistry.execute_tool(TS, 'GetRendererData', json.dumps({'rendererRef': ref(EMITTER, renderer=0)}))
    v = json.loads(r.get_value_as_json_string())
    if isinstance(v, str):
        v = json.loads(v)
    return json.loads(v['returnValue']['propertyValues'])


def mesh_renderer(mesh, material):
    props = renderer_props()
    m0 = props['Meshes'][0]
    m0['mesh'] = {'refPath': mesh}
    props['Meshes'] = [m0]
    props['bOverrideMaterials'] = True
    om = props['OverrideMaterials'][0]
    om['explicitMat'] = {'refPath': material}
    props['OverrideMaterials'] = [om]
    props['bCastShadows'] = False
    call('SetRendererData', {'renderer': ref(EMITTER, renderer=0), 'rendererData': {'propertyValues': json.dumps(props)}})


def uv(name, desc, t, default):
    return {'name': 'User.' + name, 'description': desc, 'type': {'classStructOrEnum': {'refPath': t}}, 'defaultValue': default}


# Per-particle pseudo random in [0, 1). Engine.Time decorrelates bursts that reuse a pooled component.
HASH = 'frac(sin((float)Particles.UniqueID * 12.9898 + %s * 78.233 + Engine.Time * 3.71) * 43758.5453)'
T = 'Particles.NormalizedAge'
N = 'normalize(User.SurfaceNormal + float3(0.0, 0.0, 0.0001))'


def build():
    d, n = SYS
    if not unreal.EditorAssetLibrary.does_asset_exist(d + '/' + n):
        call('CreateNiagaraSystem', {'assetName': n, 'assetPath': d,
                                     'templateSystem': {'refPath': '/Niagara/DefaultAssets/Templates/Systems/MinimalLightweight.MinimalLightweight'}})
    summ = call('GetSystemSummary', {'system': sysref()}, quiet=True)
    have = [e.get('emitterName') or e.get('name') for e in (summ or {}).get('returnValue', {}).get('emitters', [])] if summ else []
    if EMITTER not in have:
        call('AddEmitter', {'system': sysref(), 'emitterName': EMITTER,
                            'templateEmitter': {'refPath': '/Niagara/DefaultAssets/Templates/Emitters/UpwardMeshBurst.UpwardMeshBurst'}})
    for x in have:
        if x != EMITTER:
            call('RemoveEmitter', {'emitterToRemove': ref(x)})

    # Defaults match the ground jump; C++ overwrites every value per event.
    call('AddUserVariables', {'system': sysref(), 'variablesToAdd': [
        uv('SpawnCount', 'dust lumps in the burst (UPlayerJumpDustComponent)', INT, i(5)),
        uv('SizeScale', 'largest lump scale (1 = SM_BoarDustPuff at ~10 cm radius); smallest is 60 %', FLOAT, f(0.55)),
        uv('Lifetime', 'longest lump lifetime (s); shortest is 70 %', FLOAT, f(0.30)),
        uv('OutwardSpeed', 'initial speed out along the surface (cm/s); drag stops it after ~1/6 of this distance', FLOAT, f(110.0)),
        uv('VerticalSpeed', 'initial speed along the surface normal (cm/s); negative blows the puffs downward', FLOAT, f(45.0)),
        uv('SpawnRadius', 'start ring radius around the foot (cm)', FLOAT, f(6.0)),
        uv('Spread', 'speed variation (0 = all the same, 1 = from 0 to full speed)', FLOAT, f(0.35)),
        uv('DustColor', 'dust tint (opaque material: alpha unused)', COLOR, col(0.96, 0.93, 0.84)),
        uv('SurfaceNormal', 'ground normal at the spawn point (world, set by C++); up for the double jump', VEC3, v3(0, 0, 1)),
    ]})

    setin('EmitterUpdateScript', 'EmitterState', 'Loop Behavior', ONCE)
    setin('EmitterUpdateScript', 'EmitterState', 'Loop Duration', f(1.0))
    setin('EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Count', link('User.SpawnCount', INT))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Color Mode', DIRECT_COLOR)
    setin('ParticleSpawnScript', 'InitializeParticle', 'Lifetime Min', h('User.Lifetime * 0.7'))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Lifetime Max', link('User.Lifetime', FLOAT))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Color', link('User.DustColor', COLOR))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Mesh Uniform Scale Min', h('User.SizeScale * 0.6'))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Mesh Uniform Scale Max', link('User.SizeScale', FLOAT))

    set_param('ParticleSpawnScript', 'Particles.Rnd', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'float3(%s, %s, %s)' % (HASH % '1.0', HASH % '2.0', HASH % '3.0'))
    # Even spacing around the foot (a jittered ring) reads as a clean round puff; a shared per-burst offset avoids
    # every jump showing the same pattern. Tangent basis from the surface normal keeps slope landings on the slope.
    set_param('ParticleSpawnScript', 'Particles.Radial', VEC3, {'x': 1, 'y': 0, 'z': 0},
              'cos(6.2831853 * (((float)Particles.UniqueID + Particles.Rnd.x * 0.6) / max((float)User.SpawnCount, 1.0) + frac(Engine.Time * 7.13)))'
              ' * normalize(cross(float3(0.0, 1.0, 0.0), %s) + float3(0.0001, 0.0, 0.0))'
              ' + sin(6.2831853 * (((float)Particles.UniqueID + Particles.Rnd.x * 0.6) / max((float)User.SpawnCount, 1.0) + frac(Engine.Time * 7.13)))'
              ' * normalize(cross(%s, normalize(cross(float3(0.0, 1.0, 0.0), %s) + float3(0.0001, 0.0, 0.0))))' % (N, N, N))
    set_param('ParticleSpawnScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + Particles.Radial * User.SpawnRadius * lerp(0.5, 1.0, Particles.Rnd.y) + %s * 3.0' % N)
    set_param('ParticleSpawnScript', 'Particles.Velocity', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'Particles.Radial * User.OutwardSpeed * lerp(1.0 - saturate(User.Spread), 1.0, Particles.Rnd.z)'
              ' + %s * User.VerticalSpeed * lerp(0.6, 1.0, Particles.Rnd.y)' % N)
    set_param('ParticleSpawnScript', 'Particles.BaseScale', VEC3, {'x': 1, 'y': 1, 'z': 1}, 'Particles.Scale')

    setin('ParticleUpdateScript', 'GravityForce', 'Gravity', v3(0, 0, -120))
    setin('ParticleUpdateScript', 'Drag', 'Drag', f(6.0))
    # Pop in over the first 12 % of life, then shrink to nothing (the opaque material cannot fade by alpha).
    set_param('ParticleUpdateScript', 'Particles.Scale', VEC3, {'x': 1, 'y': 1, 'z': 1},
              'Particles.BaseScale * saturate(%s / 0.12) * (1.0 - pow(%s, 1.6))' % (T, T))
    mesh_renderer(DUST_MESH, DUST_MAT)

    unreal.EditorAssetLibrary.save_asset(d + '/' + n, only_if_is_dirty=False)
    st = call('GetSystemCompileState', {'system': sysref()}, quiet=True)
    LOG.append('COMPILE ' + json.dumps(st)[:3000])


def inspect():
    call('GetUserVariables', {'system': sysref()})
    call('GetEmitterInputValues', {'emitterRef': ref(EMITTER)})
    props = renderer_props()
    LOG.append('RENDERER meshes=%s materials=%s shadows=%s' % ([m.get('mesh') for m in props.get('Meshes', [])], [m.get('explicitMat') for m in props.get('OverrideMaterials', [])], props.get('bCastShadows')))


if STEP == 'build':
    build()
inspect()
open(unreal.Paths.project_saved_dir() + 'PlayerJumpDust_%s.txt' % STEP, 'w', encoding='utf-8').write('\n'.join(LOG))
unreal.log_warning('[PJD] COMPLETE')
