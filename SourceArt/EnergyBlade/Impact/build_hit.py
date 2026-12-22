"""UE 5.8. Build once into an empty destination. Helper functions adapted from PlayerHitImpactVFX."""
import unreal,json,sys
from pathlib import Path
root=Path(__file__).resolve().parent
DIR='/Game/REBoarGetch/Art/VFX/EnergyBlade'
SYS='NS_EnergyBlade_Hit'
EMITTERS=['ContactStar','ArcShards']
mats=['M_EnergyBlade_HitStar','M_EnergyBlade_HitArc']
LOG=[]
TS='NiagaraToolsets.NiagaraToolset_System'
FLOAT = '/Script/Niagara.NiagaraFloat'
INT = '/Script/Niagara.NiagaraInt32'
COLOR = '/Script/CoreUObject.LinearColor'
VEC2 = '/Script/CoreUObject.Vector2f'
VEC3 = '/Script/CoreUObject.Vector3f'
VEC4 = '/Script/CoreUObject.Vector4f'
POS = '/Script/Niagara.NiagaraPosition'


# ------------------------------------------------------------------ tool helpers
def sysref(name):
    return {'refPath': DIR + '/' + name + '.' + name}


def call(tool, args, quiet=False):
    r = unreal.ToolsetRegistry.execute_tool(TS, tool, json.dumps(args))
    err = r.get_editor_property('error')
    if err: raise RuntimeError((tool,args,str(err)))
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
            for i in m.get('inputs', []):
                LOG.append('     %s = %s' % (i.get('name'), json.dumps(i.get('value'))[:260]))
    elif not quiet or err:
        LOG.append('### %s %s\nERR=%s\n%s' % (tool, json.dumps(args)[:400], err, (val or '')[:1500]))
    return data


def ref(emitter='', script='', module='', inputs=None, renderer=-1):
    return {'system': sysref(SYS), 'emitterName': emitter, 'scriptName': script, 'moduleName': module,
            'rendererIndex': renderer, 'inputNameStack': inputs or []}


def h(expr):
    return {'struct': {'refPath': '/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression'}, 'value': {'hlslExpression': expr}}


def f(v):
    return {'struct': {'refPath': FLOAT}, 'value': {'value': v}}


def i(v):
    return {'struct': {'refPath': INT}, 'value': {'value': v}}


def col(r, g, bl, a):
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
    """One Set Parameters module per attribute, appended in call order (later ones may read earlier ones). Idempotent."""
    data = call('GetEmitterInputValues', {'emitterRef': ref(emitter)}, quiet=True)
    mod = None
    for m in (data or {}).get('returnValue', []):
        if m.get('moduleName', '').startswith('SetVariables') and any(inp.get('name') == attr for inp in m.get('inputs', [])):
            # The same attribute can be written in both spawn and update; match the script by trying to set it there.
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
        LOG.append('SETPARAM FAILED %s %s %s' % (emitter, attr, json.dumps(r)[:400]))
        return
    setin(emitter, script, mod, attr, h(expr))


def renderer(emitter, material, alignment='Automatic', facing='Automatic', sort_order=0):
    r = unreal.ToolsetRegistry.execute_tool(TS, 'GetRendererData', json.dumps({'rendererRef': ref(emitter, renderer=0)}))
    v = json.loads(r.get_value_as_json_string())
    if isinstance(v, str):
        v = json.loads(v)
    props = json.loads(v['returnValue']['propertyValues'])
    props['Material'] = {'refPath': material}
    props['Alignment'] = alignment
    props['FacingMode'] = facing
    props['bCastShadows'] = False
    props['SortOrderHint'] = sort_order
    call('SetRendererData', {'renderer': ref(emitter, renderer=0), 'rendererData': {'propertyValues': json.dumps(props)}})


# ------------------------------------------------------------------ materials
ML = unreal.MaterialEditingLibrary


def new_material(name):
    path = DIR + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        # delete_all_material_expressions crashes the commandlet (!IsRooted assert). To rebuild a material,
        # delete its .uasset on disk before the run; existing ones are left as they are.
        LOG.append('MATERIAL %s exists, kept' % name)
        return None
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())
    # Without the Niagara sprite usage flag the renderer silently falls back to the grey default material.
    mat.set_editor_property('used_with_niagara_sprites', True)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    return mat


def X(mat, cls, x, y):
    return ML.create_material_expression(mat, cls, x, y)


def scalar(mat, name, value, x, y):
    e = X(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('default_value', value)
    return e


def custom(mat, code, names, x, y):
    e = X(mat, unreal.MaterialExpressionCustom, x, y)
    e.set_editor_property('code', code)
    e.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    e.set_editor_property('inputs', ins)
    return e


def finish(mat, name, rgba):
    """rgba: Custom node returning float4(emissive, opacity)."""
    rgb = X(mat, unreal.MaterialExpressionComponentMask, 300, -60)
    for k, v in (('r', True), ('g', True), ('b', True), ('a', False)):
        rgb.set_editor_property(k, v)
    a = X(mat, unreal.MaterialExpressionComponentMask, 300, 80)
    for k, v in (('r', False), ('g', False), ('b', False), ('a', True)):
        a.set_editor_property(k, v)
    ML.connect_material_expressions(rgba, '', rgb, '')
    ML.connect_material_expressions(rgba, '', a, '')
    ML.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ML.connect_material_property(a, '', unreal.MaterialProperty.MP_OPACITY)
    ML.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(DIR + '/' + name, only_if_is_dirty=False)
    LOG.append('MATERIAL %s niagara_sprites=%s' % (name, mat.get_editor_property('used_with_niagara_sprites')))


def wire_common(mat, node):
    uv = X(mat, unreal.MaterialExpressionTextureCoordinate, -900, -200)
    pc = X(mat, unreal.MaterialExpressionParticleColor, -900, -60)
    ML.connect_material_expressions(uv, '', node, 'UV')
    ML.connect_material_expressions(pc, '', node, 'C')
    ML.connect_material_expressions(pc, 'A', node, 'A')


def build_system():
    path = DIR + '/' + SYS
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        call('CreateNiagaraSystem', {'assetName': SYS, 'assetPath': DIR,
                                     'templateSystem': {'refPath': '/Niagara/DefaultAssets/Templates/Systems/MinimalLightweight.MinimalLightweight'}})
    summ = call('GetSystemSummary', {'system': sysref(SYS)}, quiet=True)
    have = [e.get('emitterName') or e.get('name') for e in (summ or {}).get('returnValue', {}).get('emitters', [])] if summ else []
    for em in EMITTERS:
        if em not in have:
            call('AddEmitter', {'system': sysref(SYS), 'emitterName': em,
                                'templateEmitter': {'refPath': '/Niagara/DefaultAssets/Templates/Emitters/SimpleSpriteBurst.SimpleSpriteBurst'}})
    for n in have:
        if n not in EMITTERS:
            call('RemoveEmitter', {'emitterToRemove': ref(n)})

    call('AddUserVariables', {'system': sysref(SYS), 'variablesToAdd': [
        {'name':'User.Scale','description':'Impact size multiplier','type':{'classStructOrEnum':{'refPath':FLOAT}},'defaultValue':f(1.)},
        {'name':'User.Color','description':'Energy blade electric rim','type':{'classStructOrEnum':{'refPath':COLOR}},'defaultValue':col(.012,.36,1.,1.)}
    ]})
    for em,count,life,size,mat in zip(EMITTERS,[1,6],[.126,.202],[114.,17.],mats):
        spawn,update='ParticleSpawnScript','ParticleUpdateScript'
        setin(em,'EmitterUpdateScript','EmitterState','Loop Behavior',ONCE)
        setin(em,'EmitterUpdateScript','EmitterState','Loop Duration',f(.21))
        setin(em,'EmitterUpdateScript','SpawnBurst_Instantaneous','Spawn Count',i(count))
        setin(em,spawn,'InitializeParticle','Lifetime',f(life))
        setin(em,spawn,'InitializeParticle','Color Mode',DIRECT_COLOR)
        setin(em,spawn,'InitializeParticle','Color',link('User.Color',COLOR))
        setin(em,spawn,'InitializeParticle','Uniform Sprite Size',h(f'{size} * User.Scale'))
        setin(em,update,'ScaleColor','Scale Alpha',h('saturate(1.35 - 1.35 * Particles.NormalizedAge * Particles.NormalizedAge)'))
        if count==1:
            dims='float2(114.,114.) * User.Scale * (0.76 + 0.42 * saturate(Particles.NormalizedAge * 4.) - 0.32 * Particles.NormalizedAge)'
        else:
            set_param(em,spawn,'Particles.IndexF',FLOAT,{'value':0},'float(Particles.UniqueID)')
            set_param(em,spawn,'Particles.SpriteAlignment',VEC3,{'x':0,'y':0,'z':1},
                      'normalize(float3(cos(Particles.IndexF*2.4), sin(Particles.IndexF*2.4), 1.17 - Particles.IndexF*.46))')
            set_param(em,update,'Particles.Position',POS,{'x':0,'y':0,'z':0},
                      'Engine.Owner.Position + Particles.SpriteAlignment * User.Scale * (8. + (47. + 10. * sin(Particles.IndexF*1.9)) * (1. - pow(saturate(1. - Particles.NormalizedAge), 2.5)))')
            dims='float2(12.,24. + 6. * cos(Particles.IndexF*1.9)) * User.Scale * (1. - 0.82 * Particles.NormalizedAge)'
        set_param(em,update,'Particles.SpriteSize',VEC2,{'x':size,'y':size},dims)
        renderer(em,DIR+'/'+mat+'.'+mat,alignment='Unaligned' if count==1 else 'CustomAlignment',facing='FaceCamera',sort_order=int(count==1))
    assert unreal.EditorAssetLibrary.save_asset(path,only_if_is_dirty=False)

def build():
    assert Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.get_project_file_path())).stem=='REBoarGetch'
    for name in mats+[SYS]:
        assert not unreal.EditorAssetLibrary.does_asset_exist(DIR+'/'+name),name
    for name in mats:
        mat=new_material(name)
        node=custom(mat,(root/(name+'.hlsl')).read_text(),['UV','C','A','Age','Boost'],-350,0)
        wire_common(mat,node)
        assert ML.connect_material_expressions(X(mat,unreal.MaterialExpressionParticleRelativeTime,-900,110),'',node,'Age')
        assert ML.connect_material_expressions(scalar(mat,'EmissiveBoost',1.85,-900,240),'',node,'Boost')
        finish(mat,name,node)
    build_system()
if __name__=='__main__':
    try:
        build()
        unreal.log('HIT_BUILD_DONE')
    finally:
        (root/'author.txt').write_text('\n'.join(LOG))
