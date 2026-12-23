"""Reload and render on Entry only. No package saves, no Play, no map edits on disk."""
import unreal as u, time,traceback,json
from pathlib import Path
root=Path(__file__).resolve().parent
out=root/'FramesManual'
out.mkdir(exist_ok=True)
dest='/Game/REBoarGetch/Art/VFX/EnergyBlade/'
E=u.EditorAssetLibrary
L=u.MaterialEditingLibrary
A=u.get_editor_subsystem(u.EditorActorSubsystem)
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
assert world.get_path_name().startswith('/Engine/Maps/Entry')
V=u.Vector
def spawn(cls,p=V(0,0,0)):
    return A.spawn_actor_from_class(cls,p,transient=True)
def setp(obj,**attrs):
    for key,value in attrs.items():obj.set_editor_property(key,value)
    return obj
import sys
sys.dont_write_bytecode=True
sys.path.insert(0,str(root))
import build_hit as B
report=dict(world=world.get_path_name(),frames=[],materials={},version='1')
def run():
    hit=u.load_asset(dest+B.SYS)
    success=u.load_asset('/Game/REBoarGetch/Art/VFX/Capture/NS_CaptureSuccess')
    assert hit and success
    for obj in [hit,success]:
        report[obj.get_name()]=B.call('GetSystemSummary',{'system':{'refPath':obj.get_path_name()}})
    for em in B.EMITTERS:
        report[em]=B.call('GetEmitterInputValues',{'emitterRef':B.ref(em)})
        report[em+'Renderer']=B.call('GetRendererData',{'rendererRef':B.ref(em,renderer=0)})
    report['users']=B.call('GetUserVariables',{'system':B.sysref(B.SYS)})
    report['deps']=[str(p) for p in u.AssetRegistryHelpers.get_asset_registry().get_dependencies(dest+B.SYS,u.AssetRegistryDependencyOptions(include_hard_package_references=True,include_soft_package_references=True))]
    materials=[u.load_asset(dest+n) for n in B.mats]
    rt=u.RenderingLibrary.create_render_target2d(world,512,384,u.TextureRenderTargetFormat.RTF_RGBA8)
    cap=spawn(u.SceneCapture2D)
    cc=setp(cap.capture_component2d,texture_target=rt,capture_source=u.SceneCaptureSource.SCS_FINAL_COLOR_LDR,fov_angle=46.,capture_every_frame=False,capture_on_movement=False,always_persist_rendering_state=True,post_process_blend_weight=1.0)
    post=u.MaterialLibrary.create_dynamic_material_instance(world,u.load_asset('/RetroRender/M_RetroPost'))
    levels={'IntegerScale':0.,'DitheringStrength':0.,'PixelFilter':0.,'SoftSampling':0.,'VignetteStrength':0.,'ScanlineStrength':0.,'PhosphorMask':0.,'PixelResolutionX':0.,'Pixelation':1.,'PixelResolutionY':240.,'ColorLevels':32.,'ColorQuantization':1.}
    for param,val in levels.items():post.set_scalar_parameter_value(param,val)
    report['RetroPost']={p:post.get_scalar_parameter_value(p) for p in levels}
    for p in ['IntegerScale','PixelResolutionY','ColorLevels','ColorQuantization','Pixelation']:
        assert abs(report['RetroPost'][p]-levels[p])<.001,p
    flags=[]
    try:
        flags=[setp(u.EngineShowFlagsSetting(),show_flag_name=flag,enabled=value) for flag,value in [('PostProcessing',True),('PostProcessMaterial',True),('TemporalAA',False),('EyeAdaptation',False),('MotionBlur',False)]]
        cc.set_editor_property('show_flag_settings',flags)
    except Exception as e:report['flag_warning']=str(e)
    report['Capture']={p:str(cc.get_editor_property(p)) for p in ('always_persist_rendering_state','capture_source','post_process_blend_weight','show_flag_settings')}
    u.log('HIT_RETRO '+str(report['RetroPost'])+str(report['Capture']))
    pos=V(-290,-136,118)
    cap.set_actor_location_and_rotation(pos,u.MathLibrary.find_look_at_rotation(pos,V()),False,False)
    cc.capture_scene()
    yield 15
    u.RetroRenderEditorLibrary.finish_shader_compilation()
    for m in materials:
        report['materials'][m.get_name()]=dict(stats=str(L.get_statistics(m)),usage=m.get_editor_property('used_with_niagara_sprites'),blend=str(m.get_editor_property('blend_mode')),shading=str(m.get_editor_property('shading_model')),nodes=L.get_num_material_expressions(m))
    def shot(label,ms,c=None):
        yield 3
        cc.capture_scene()
        yield 2
        cc.capture_scene()
        yield 1
        name=f'{label}_{ms:03d}.png'
        u.RenderingLibrary.export_render_target(world,rt,str(out),name)
        entry=dict(file=name,ms=ms)
        if c:
            entry.update(active=c.is_active(),tick=c.is_component_tick_enabled(),bounds=str(u.SystemLibrary.get_component_bounds(c)))
            if hasattr(c,'is_complete'):entry.update(complete=c.is_complete())
        report['frames'].append(entry)
        u.log('HIT_FRAME '+str(entry))
    for label,asset in [('Hit',hit),('Retro',hit),('Success',success),('SuccessRetro',success)]:
        cc.add_or_update_blendable(post,float('Retro' in label))
        yield from shot(label,0)
        actor=spawn(u.NiagaraActor)
        c=actor.get_component_by_class(u.NiagaraComponent)
        c.set_auto_activate(False)
        report['methods']=[x for x in dir(c) if 'tick' in x or 'render' in x or 'age' in x or 'deactiv' in x]
        c.set_asset(asset)
        c.activate(True)
        c.set_component_tick_enabled(False)
        yield 10
        times=list(range(10,241,10))+[300,500] if asset==hit else [10,20,40,60,80,100,120,140,160,180,200,240,300,400,500,600,800,1000]
        last=0
        for ms in times:
            c.advance_simulation((ms-last)//5,.005)
            last=ms
            yield from shot(label,ms,c)
        if asset==hit:
            c.set_desired_age(0.)
            c.activate(True)
            c.set_component_tick_enabled(False)
            yield 3
            c.advance_simulation(8,.005)
            yield from shot(label+'Repeat',40,c)
            if hasattr(c,'deactivate_immediate'):c.deactivate_immediate()
            else:c.deactivate()
            c.advance_simulation(48,.005)
            yield from shot(label+'Stop',280,c)
            c.set_desired_age(0.)
            c.activate(True)
            c.set_component_tick_enabled(False)
            yield 3
            c.advance_simulation(6,.005)
            yield from shot(label+'PreDestroy',30,c)
        A.destroy_actor(actor)
        yield from shot(label+'Destroyed',0)
    u.log('HIT_DONE')
state=dict(gen=run(),delay=0,busy=False,limit=time.monotonic()+420)
def tick(dt):
    if state['busy']:return
    state['busy']=True
    try:
        if time.monotonic()>state['limit']:raise TimeoutError()
        if state['delay']>0:state['delay']-=1
        else:state['delay']=next(state['gen'])
    except Exception as err:
        if not isinstance(err,StopIteration):
            report['error']=traceback.format_exc()
            u.log_error(report['error'])
        (root/'manual.json').write_text(json.dumps(report,indent=2))
        u.unregister_slate_post_tick_callback(state['handle'])
        u.EditorPythonScripting.set_keep_python_script_alive(False)

    finally:state['busy']=False
u.EditorPythonScripting.set_keep_python_script_alive(True)
state['handle']=u.register_slate_post_tick_callback(tick)


