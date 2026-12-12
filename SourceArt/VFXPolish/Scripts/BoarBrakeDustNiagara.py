"""Normal Boar brake / pivot dust (NS_BoarBrakeDust, "brace dust" design A), rebuilt with the NiagaraToolsets JSON tools.

Usage (editor closed; the step must be inside -script):
  UnrealEditor-Cmd <uproject> -run=pythonscript -script="<this file> <step>" -unattended -nosplash -NullRHI
  (or Tools/Verification/run_ue_py.sh "<this file>" with the step as the last word of -script)
  steps: build   -> rebuild the emitter of the existing system in place and (re)apply every setting (idempotent)
         inspect -> dump the user parameters, emitter inputs, renderer and compile state
Log: Saved/BoarBrakeDust_<step>.txt

The asset keeps its path, so the AnimNotify_BoarBrakeDust events on A_Boar_PivotBrace keep pointing at it.
This script supersedes Source/REBoarGetch/Verification/BoarBrakeDustNiagara.py (old brown backward spray); do not run
that one's configure step again or it brings the old look back.

Shared assets (same look as the run dust NS_FootstepDust and the player jump dust NS_PlayerJumpDust), not modified here:
  SM_BoarDustPuff + M_BoarBrakeDust (opaque low-poly lit lump tinted by Particle Color). Opaque, so puffs fade by shrinking.

NS_BoarBrakeDust (world space, one burst per front-foot notify; C++ spawns it unattached at the ground under the hoof):
  BrakePuff  User.SpawnCount lumps fanned evenly over +-User.SpreadAngle around User.BrakeDirection (the movement direction
             just before the brake, projected on the ground by C++), along the ground plane of User.SurfaceNormal.
             Drag stops them after about Speed / Drag cm. They pop in, then shrink to nothing over User.Lifetime.
  C++ sets User.BrakeDirection / User.SurfaceNormal / User.Strength per event; everything else is tuned here or in the
  Niagara editor (User parameters)."""
import unreal, json, sys
LOG = []
TS = 'NiagaraToolsets.NiagaraToolset_System'
STEP = 'inspect'
for a in sys.argv[1:]:
    for w in a.split():
        if w in ('build', 'inspect'):
            STEP = w

DIR_BOAR = '/Game/REBoarGetch/Art/VFX/Boar'
SYS = (DIR_BOAR, 'NS_BoarBrakeDust')
EMITTER = 'BrakePuff'

DUST_MESH = DIR_BOAR + '/SM_BoarDustPuff.SM_BoarDustPuff'
DUST_MAT = DIR_BOAR + '/M_BoarBrakeDust.M_BoarBrakeDust'

FLOAT = '/Script/Niagara.NiagaraFloat'
INT = '/Script/Niagara.NiagaraInt32'
COLOR = '/Script/CoreUObject.LinearColor'
VEC3 = '/Script/CoreUObject.Vector3f'
POS = '/Script/Niagara.NiagaraPosition'


# ------------------------------------------------------------------ tool helpers (same conventions as PlayerJumpDustNiagara.py)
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
                    LOG.append('     %s = %s' % (inp.get('name'), v[:260]))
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


# Defaults (made bigger so the brake reads clearly at gameplay camera distance): two front-foot notifies x 11 lumps = 22 per
# brace. Reach ~ ForwardSpeed / Drag = 70 cm per foot, so with the ~30 cm between the hooves the fan is roughly 150-180 cm
# across. Lumps up to ~13 cm radius, lifetime 0.52-0.65 s.
USER_VARS = [
    uv('SpawnCount', 'dust lumps per front-foot notify (two notifies per brace)', INT, i(11)),
    uv('SizeScale', 'largest lump scale (1 = SM_BoarDustPuff at ~10 cm radius); smallest is 55 %', FLOAT, f(1.3)),
    uv('Lifetime', 'longest lump lifetime (s); shortest is 80 %', FLOAT, f(0.65)),
    uv('ForwardSpeed', 'initial speed along the ground in the fan (cm/s); drag stops it after ~ForwardSpeed/6 cm', FLOAT, f(420.0)),
    uv('SpreadAngle', 'half angle of the fan around the brake direction (deg); 90 = full half circle', FLOAT, f(80.0)),
    uv('VerticalSpeed', 'initial speed along the ground normal (cm/s); keeps the puffs low', FLOAT, f(100.0)),
    uv('SpawnRadius', 'start distance from the hoof toward each lump direction (cm)', FLOAT, f(12.0)),
    uv('Spread', 'speed variation (0 = all the same, 1 = from 0 to full speed)', FLOAT, f(0.4)),
    uv('PopIn', 'fraction of the life spent growing from 0 to full size', FLOAT, f(0.12)),
    uv('ShrinkExponent', 'shrink curve exponent (higher = stays big longer, then shrinks faster)', FLOAT, f(1.6)),
    uv('DustColor', 'dust tint, white to light cream (opaque material: alpha unused)', COLOR, col(0.96, 0.93, 0.84)),
    uv('Strength', 'overall strength (scales lump size and reach); set from AnimNotify_BoarBrakeDust.Scale', FLOAT, f(1.0)),
    uv('BrakeDirection', 'fan centre: movement direction just before the brake (world, on the ground; set by C++)', VEC3, v3(1, 0, 0)),
    uv('SurfaceNormal', 'ground normal at the spawn point (world, set by C++)', VEC3, v3(0, 0, 1)),
]
OLD_USER_VARS = ['SpawnCount', 'SizeScale', 'Lifetime', 'DustColor']

# Per-particle pseudo random in [0, 1). Engine.Time decorrelates bursts that reuse a pooled component.
HASH = 'frac(sin((float)Particles.UniqueID * 12.9898 + %s * 78.233 + Engine.Time * 3.71) * 43758.5453)'
T = 'Particles.NormalizedAge'
N = 'normalize(User.SurfaceNormal + float3(0.0, 0.0, 0.0001))'
# Brake direction re-projected on the ground plane in HLSL as well, so a hand-edited User value cannot lift the fan.
F = 'normalize(User.BrakeDirection - dot(User.BrakeDirection, %s) * %s + float3(0.0001, 0.0, 0.0))' % (N, N)
R = 'normalize(cross(%s, %s) + float3(0.0, 0.0001, 0.0))' % (N, F)


def build():
    d, n = SYS
    if not unreal.EditorAssetLibrary.does_asset_exist(d + '/' + n):
        raise RuntimeError('NS_BoarBrakeDust is missing; this script only rebuilds the existing asset in place')
    summ = call('GetSystemSummary', {'system': sysref()}, quiet=True)
    have = [e.get('emitterName') or e.get('name') for e in (summ or {}).get('returnValue', {}).get('emitters', [])] if summ else []
    # The old emitter (DustPuff: backward cone, brown) is replaced by a fresh template copy, not patched,
    # so no stale module settings (cone velocity, position offset) survive.
    for x in have:
        if x != EMITTER:
            call('RemoveEmitter', {'emitterToRemove': ref(x)})
    if EMITTER not in have:
        call('AddEmitter', {'system': sysref(), 'emitterName': EMITTER,
                            'templateEmitter': {'refPath': '/Niagara/DefaultAssets/Templates/Emitters/UpwardMeshBurst.UpwardMeshBurst'}})

    names = set(OLD_USER_VARS + [v['name'][5:] for v in USER_VARS])
    existing = call('GetUserVariables', {'system': sysref()}, quiet=True)
    to_remove = []
    for v in ((existing or {}).get('returnValue') or {}).get('userVariables', []):
        nm = v.get('name', '')
        if nm.startswith('User.') and nm[5:] in names:
            to_remove.append({'name': nm, 'type': v.get('type')})
    if to_remove:
        call('RemoveUserVariables', {'system': sysref(), 'variablesToRemove': to_remove}, quiet=True)
    call('AddUserVariables', {'system': sysref(), 'variablesToAdd': USER_VARS})

    setin('EmitterUpdateScript', 'EmitterState', 'Loop Behavior', ONCE)
    setin('EmitterUpdateScript', 'EmitterState', 'Loop Duration', f(1.0))
    setin('EmitterUpdateScript', 'SpawnBurst_Instantaneous', 'Spawn Count', link('User.SpawnCount', INT))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Color Mode', DIRECT_COLOR)
    setin('ParticleSpawnScript', 'InitializeParticle', 'Lifetime Min', h('User.Lifetime * 0.8'))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Lifetime Max', link('User.Lifetime', FLOAT))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Color', link('User.DustColor', COLOR))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Mesh Uniform Scale Min', h('User.SizeScale * 0.55'))
    setin('ParticleSpawnScript', 'InitializeParticle', 'Mesh Uniform Scale Max', link('User.SizeScale', FLOAT))

    set_param('ParticleSpawnScript', 'Particles.Rnd', VEC3, {'x': 0, 'y': 0, 'z': 0},
              'float3(%s, %s, %s)' % (HASH % '1.0', HASH % '2.0', HASH % '3.0'))
    # Even, jittered slots across the fan read as a deliberate "skid" spray and keep both sides filled with few lumps.
    # fmod keeps the slot in range if a pooled component keeps counting UniqueID across bursts.
    set_param('ParticleSpawnScript', 'Particles.FanDir', VEC3, {'x': 1, 'y': 0, 'z': 0},
              '%s * cos(radians(User.SpreadAngle) * (2.0 * ((fmod((float)Particles.UniqueID, max((float)User.SpawnCount, 1.0)) + 0.5 + (Particles.Rnd.x - 0.5) * 0.6) / max((float)User.SpawnCount, 1.0)) - 1.0))'
              ' + %s * sin(radians(User.SpreadAngle) * (2.0 * ((fmod((float)Particles.UniqueID, max((float)User.SpawnCount, 1.0)) + 0.5 + (Particles.Rnd.x - 0.5) * 0.6) / max((float)User.SpawnCount, 1.0)) - 1.0))'
              % (F, R))
    set_param('ParticleSpawnScript', 'Particles.Position', POS, {'x': 0, 'y': 0, 'z': 0},
              'Engine.Owner.Position + Particles.FanDir * User.SpawnRadius * lerp(0.3, 1.0, Particles.Rnd.y) + %s * 3.0' % N)
    set_param('ParticleSpawnScript', 'Particles.Velocity', VEC3, {'x': 0, 'y': 0, 'z': 0},
              '(Particles.FanDir * User.ForwardSpeed * lerp(1.0 - saturate(User.Spread), 1.0, Particles.Rnd.z)'
              ' + %s * User.VerticalSpeed * lerp(0.5, 1.0, Particles.Rnd.y)) * max(User.Strength, 0.0)' % N)
    set_param('ParticleSpawnScript', 'Particles.BaseScale', VEC3, {'x': 1, 'y': 1, 'z': 1}, 'Particles.Scale * max(User.Strength, 0.0)')

    setin('ParticleUpdateScript', 'GravityForce', 'Gravity', v3(0, 0, -120))
    setin('ParticleUpdateScript', 'Drag', 'Drag', f(6.0))
    set_param('ParticleUpdateScript', 'Particles.Scale', VEC3, {'x': 1, 'y': 1, 'z': 1},
              'Particles.BaseScale * saturate(%s / max(User.PopIn, 0.001)) * (1.0 - pow(%s, max(User.ShrinkExponent, 0.01)))' % (T, T))
    mesh_renderer(DUST_MESH, DUST_MAT)

    unreal.EditorAssetLibrary.save_asset(d + '/' + n, only_if_is_dirty=False)
    st = call('GetSystemCompileState', {'system': sysref()}, quiet=True)
    LOG.append('COMPILE ' + json.dumps(st)[:3000])


def inspect():
    call('GetSystemSummary', {'system': sysref()})
    uvars = call('GetUserVariables', {'system': sysref()}, quiet=True)
    for v in ((uvars or {}).get('returnValue') or {}).get('userVariables', []):
        LOG.append('USERVAR %s = %s' % (v.get('name'), json.dumps((v.get('defaultValue') or {}).get('value'))))
    call('GetEmitterInputValues', {'emitterRef': ref(EMITTER)})
    try:
        props = renderer_props()
        LOG.append('RENDERER meshes=%s materials=%s shadows=%s' % ([m.get('mesh') for m in props.get('Meshes', [])], [m.get('explicitMat') for m in props.get('OverrideMaterials', [])], props.get('bCastShadows')))
    except Exception as e:  # before the first build the BrakePuff emitter does not exist yet
        LOG.append('RENDERER unavailable: %s' % e)


try:
    if STEP == 'build':
        build()
    inspect()
finally:
    open(unreal.Paths.project_saved_dir() + 'BoarBrakeDust_%s.txt' % STEP, 'w', encoding='utf-8').write('\n'.join(LOG))
unreal.log_warning('[BBD] COMPLETE')
