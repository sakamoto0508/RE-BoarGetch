"""New assets only. Run once via UnrealEditor-Cmd /Engine/Maps/Entry -ExecutePythonScript."""
from pathlib import Path
import unreal as u,json
root=Path(__file__).resolve().parent
dest='/Game/REBoarGetch/Art/VFX/EnergyBlade'
E=u.EditorAssetLibrary
T=u.AssetToolsHelpers.get_asset_tools()
L=u.MaterialEditingLibrary
def setp(obj,**attrs):
    for key,value in attrs.items():obj.set_editor_property(key,value)
    return obj
data=json.loads((root/'geometry.json').read_text())
master='M_EnergyBlade_Trail'
names=[master]+[n for key,info in data.items() for n in [info['name'],'MI_EnergyBlade_Trail_'+key]]
for n in names:
    if E.does_asset_exist(dest+'/'+n):raise RuntimeError('Conflict '+n)
m=setp(T.create_asset(master,dest,u.Material,u.MaterialFactoryNew()),shading_model=u.MaterialShadingModel.MSM_UNLIT,blend_mode=u.BlendMode.BLEND_ADDITIVE,two_sided=True)
def expr(cls,x,y,**kw):return setp(L.create_material_expression(m,cls,x,y),**kw)
defaults={'Frame':14.,'FirstFrame':10.,'LastFrame':16.,'Persistence':4.5,'Brightness':1.2}
fx=expr(u.MaterialExpressionCustom,-450,0,code=(root/'sweep.hlsl').read_text(),description='Blade sweep in 50 fps frame space',output_type=u.CustomMaterialOutputType.CMOT_FLOAT3,inputs=[setp(u.CustomInput(),input_name=k) for k in ['SweepUV',*defaults]])
assert L.connect_material_expressions(expr(u.MaterialExpressionTextureCoordinate,-870,-170),'',fx,'SweepUV')
for i,(k,v) in enumerate(defaults.items()):
    p=expr(u.MaterialExpressionScalarParameter,-870,150*i,parameter_name=k,default_value=v)
    assert L.connect_material_expressions(p,'',fx,k)
assert L.connect_material_property(fx,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
L.recompile_material(m)
objects=[m]
for key,info in data.items():
    mi=T.create_asset('MI_EnergyBlade_Trail_'+key,dest,u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
    L.set_material_instance_parent(mi,m)
    for k,v in dict(defaults,FirstFrame=info['start'],LastFrame=info['end'],Persistence=4.5 if key=='Ground' else 6.,Brightness=1.2 if key=='Ground' else 1.38).items():
        L.set_material_instance_scalar_parameter_value(mi,k,float(v))
    L.update_material_instance(mi)
    ui=setp(u.FbxImportUI(),import_mesh=True,import_textures=False,import_materials=False,import_as_skeletal=False)
    setp(ui.get_editor_property('static_mesh_import_data'),combine_meshes=True,auto_generate_collision=False,generate_lightmap_u_vs=False,normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    n=info['name']
    task=setp(u.AssetImportTask(),filename=str(root/(n+'.fbx')),destination_path=dest,destination_name=n,replace_existing=False,automated=True,save=False,options=ui)
    T.import_asset_tasks([task])
    sm=u.load_asset(dest+'/'+n)
    sm.set_material(0,mi)
    objects.extend([mi,sm])
for obj in objects:assert E.save_loaded_asset(obj,False)
u.log('TRAIL_DONE '+str(names))
