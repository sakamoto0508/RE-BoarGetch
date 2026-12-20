"""UE 5.8 -ExecutePythonScript, /Engine/Maps/Entry, -RenderOffscreen. Creates new blade assets only."""
import unreal as u,json,os
from pathlib import Path
root=Path('C:/UnrealGames/REBoarGetch/SourceArt/EnergyBlade')
dest='/Game/REBoarGetch/Art/Meshes/EnergyBlade'
mesh='SM_EnergyBlade_Blade'
names=[mesh,'M_EnergyBlade','MI_EnergyBlade']
asset=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
lib=u.MaterialEditingLibrary
def prop(obj,**values):
 for key,value in values.items():obj.set_editor_property(key,value)
 return obj
def build():
 assert all(not asset.does_asset_exist(dest+'/'+n) for n in names)
 ui=prop(u.FbxImportUI(),import_mesh=True,import_materials=False,import_textures=False,import_as_skeletal=False)
 prop(ui.get_editor_property('static_mesh_import_data'),combine_meshes=True,auto_generate_collision=False,generate_lightmap_u_vs=False,normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,vertex_color_import_option=u.VertexColorImportOption.REPLACE)
 task=prop(u.AssetImportTask(),filename=str(root/'FBX'/(mesh+'.fbx')),destination_path=dest,destination_name=mesh,replace_existing=False,automated=True,save=False,options=ui)
 tools.import_asset_tasks([task])
 sm=u.load_asset(dest+'/'+mesh)
 assert sm
 m=prop(tools.create_asset(names[1],dest,u.Material,u.MaterialFactoryNew()),shading_model=u.MaterialShadingModel.MSM_UNLIT)
 def expr(cls,x,y,**kw):return prop(lib.create_material_expression(m,cls,x,y),**kw)
 vc=expr(u.MaterialExpressionVertexColor,-970,-150)
 tint=expr(u.MaterialExpressionVectorParameter,-970,50,parameter_name='Tint',default_value=u.LinearColor(1,1,1,1))
 intensity=expr(u.MaterialExpressionScalarParameter,-970,350,parameter_name='Intensity',default_value=1.0)
 cap=expr(u.MaterialExpressionClamp,-650,350,min_default=0.0,max_default=2.0)
 assert lib.connect_material_expressions(intensity,'',cap,'')
 def mul(x,a,b):
  e=expr(u.MaterialExpressionMultiply,x,0)
  assert lib.connect_material_expressions(a,'',e,'A')
  assert lib.connect_material_expressions(b,'',e,'B')
  return e
 assert lib.connect_material_property(mul(-300,mul(-650,vc,tint),cap),'',u.MaterialProperty.MP_EMISSIVE_COLOR)
 lib.recompile_material(m)
 mi=tools.create_asset(names[2],dest,u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
 lib.set_material_instance_parent(mi,m)
 lib.set_material_instance_vector_parameter_value(mi,'Tint',u.LinearColor(.86,.98,1,1))
 lib.set_material_instance_scalar_parameter_value(mi,'Intensity',1.25)
 lib.update_material_instance(mi)
 sm.set_material(0,mi)
 for a in (m,mi,sm):assert asset.save_loaded_asset(a,False)
 return sm
def preview(sm):
 actors=u.get_editor_subsystem(u.EditorActorSubsystem)
 world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
 obj=actors.spawn_actor_from_class(u.StaticMeshActor,u.Vector(0,0,0),transient=True)
 obj.static_mesh_component.set_static_mesh(sm)
 bounds=sm.get_bounds()
 target=bounds.origin
 pos=target+(u.Vector(110,0,0) if bounds.box_extent.x<bounds.box_extent.y else u.Vector(0,110,0))
 cap=actors.spawn_actor_from_class(u.SceneCapture2D,pos,u.MathLibrary.find_look_at_rotation(pos,target),transient=True)
 rt=u.RenderingLibrary.create_render_target2d(world,512,768,u.TextureRenderTargetFormat.RTF_RGBA8)
 cc=prop(cap.capture_component2d,texture_target=rt,capture_source=u.SceneCaptureSource.SCS_FINAL_COLOR_LDR,fov_angle=28.0,capture_every_frame=False)
 for i in range(5):cc.capture_scene()
 u.RenderingLibrary.export_render_target(world,rt,str(root/'Screenshots'),'UE_Blade.png')
 actors.destroy_actor(cap)
 actors.destroy_actor(obj)
 report=dict(bounds=str(bounds),material=sm.get_material(0).get_path_name(),intensity=lib.get_material_instance_scalar_parameter_value(sm.get_material(0),'Intensity'))
 (root/'Logs'/'ue_blade.json').write_text(json.dumps(report,indent=2))
 u.log('BLADE_DONE '+str(report))
preview(build())
