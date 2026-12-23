"""Reload and render on Entry only. No package saves, no Play, no map edits on disk."""
import unreal as u, time,traceback,json
from pathlib import Path
root=Path(__file__).resolve().parent
out=root/'FramesV2'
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
def point(v):return V(v[0]*100,-v[1]*100,v[2]*100)
def setp(obj,**attrs):
    for key,value in attrs.items():obj.set_editor_property(key,value)
    return obj
def static(mesh):
    actor=spawn(u.StaticMeshActor)
    c=actor.static_mesh_component
    c.set_mobility(u.ComponentMobility.MOVABLE)
    c.set_static_mesh(mesh)
    c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    c.set_cast_shadow(False)
    return actor
report={'version':'v2','world':world.get_path_name(),'assets':{},'frames':[]}
def run():
    data=json.loads((root/'geometry.json').read_text())
    for key,info in data.items():
        sm=u.load_asset(dest+info['name'])
        mi=sm.get_material(0)
        m=mi.get_editor_property('parent')
        assert m.get_name()=='M_EnergyBlade_Trail'
        assert mi.get_name()=='MI_EnergyBlade_Trail_'+key
        pars={k:L.get_material_instance_scalar_parameter_value(mi,k) for k in ['Frame','FirstFrame','LastFrame','Persistence','Brightness']}
        details=dict(mi=mi.get_path_name(),material=m.get_path_name(),params=pars,bounds=str(sm.get_bounds()),blend=str(m.get_editor_property('blend_mode')),two_sided=m.get_editor_property('two_sided'))
        subsystem=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
        for name,fn in [('verts',lambda:sm.get_num_vertices(0)),('uv',lambda:subsystem.get_num_uv_channels(sm,0)),('collision',lambda:subsystem.get_simple_collision_count(sm)),('sections',lambda:sm.get_num_sections(0)),('shader_stats',lambda:str(L.get_statistics(m)))]:
            try:details[name]=fn()
            except Exception as err:details[name]=str(err)
        report['assets'][key]=details
        assert pars['FirstFrame']==info['start'] and pars['LastFrame']==info['end']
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
    u.log('TRAIL_RETRO '+str(report['RetroPost'])+str(report['Capture']))
    player=spawn(u.SkeletalMeshActor)
    body=player.get_component_by_class(u.SkeletalMeshComponent)
    body.set_skeletal_mesh_asset(u.load_asset('/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE'))
    body.set_update_animation_in_editor(True)
    blade=static(u.load_asset('/Game/REBoarGetch/Art/Meshes/EnergyBlade/SM_EnergyBlade_Blade'))
    for location,power in [(V(-120,-230,280),170),(V(120,195,195),95)]:
        light=spawn(u.PointLight,location).point_light_component
        light.set_intensity(power)
        light.set_attenuation_radius(670)
        light.set_cast_shadows(False)
    views={'Rear':V(-118,-292,286),'Side':V(-353,86,175),'Isolated':V(-95,-293,297),'Retro':V(-118,-292,286)}
    report['views']={k:str(v) for k,v in views.items()}
    for key,info in data.items():
        rows=json.loads((root.parent/'Attacks'/('A_Player_Sword_'+key+'.json')).read_text())
        anim=u.load_asset('/Game/REBoarGetch/Animation/Player/EnergyBlade/A_Player_Sword_'+key)
        actor=static(u.load_asset(dest+info['name']))
        mid=actor.static_mesh_component.create_dynamic_material_instance(0)
        target=V(-13,60,93 if key=='Ground' else 130)
        body.set_animation_mode(u.AnimationMode.ANIMATION_SINGLE_NODE)
        body.set_animation(anim)
        body.set_update_animation_in_editor(True)
        yield 8
        if hasattr(u,'RetroRenderEditorLibrary'):u.RetroRenderEditorLibrary.finish_shader_compilation()
        for view,pos in views.items():
            cap.set_actor_location_and_rotation(pos,u.MathLibrary.find_look_at_rotation(pos,target),False,False)
            body.set_visibility(view!='Isolated')
            blade.static_mesh_component.set_visibility(view!='Isolated')
            cc.add_or_update_blendable(post,1. if view=='Retro' else 0.)
            cc.capture_scene()
            yield 4
            if hasattr(u,'RetroRenderEditorLibrary'):u.RetroRenderEditorLibrary.finish_shader_compilation()
            for f in range(info['start']-1,info['end']+8):
                mid.set_scalar_parameter_value('Frame',float(f))
                if view!='Isolated':
                    body.set_position(f/50,False)
                    body.override_animation_data(anim,False,False,f/50,0.)
                    g,p=point(rows[f]['grip']),point(rows[f]['tip'])
                    blade.set_actor_location_and_rotation(g+(p-g)*(.2452/.9252),u.MathLibrary.make_rot_from_z(p-g),False,False)
                yield 3
                cc.capture_scene()
                yield 2
                cc.capture_scene()
                yield 1
                filename=f'{key}_{view}_{f:02d}.png'
                u.RenderingLibrary.export_render_target(world,rt,str(out),filename)
                report['frames'].append(dict(file=filename,frame=f,pos=body.get_position(),hand=str(body.get_socket_location('hand_r'))))
        A.destroy_actor(actor)
    for key in data:
        samples=[item for item in report['frames'] if item['file'].startswith(key+'_Rear')]
        assert len({item['hand'].split('x:')[-1] for item in samples})>8, 'Stale hand transforms: '+key
    u.log('TRAIL_DONE reload and capture')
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
        (root/'reload.json').write_text(json.dumps(report,indent=2))
        u.unregister_slate_post_tick_callback(state['handle'])
        u.EditorPythonScripting.set_keep_python_script_alive(False)

    finally:state['busy']=False
u.EditorPythonScripting.set_keep_python_script_alive(True)
state['handle']=u.register_slate_post_tick_callback(tick)
