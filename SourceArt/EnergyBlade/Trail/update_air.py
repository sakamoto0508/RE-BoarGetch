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
import hashlib
n=data['Air']['name']
assert data['Air']['triangles']==288
original=root.parents[2]/'Content/REBoarGetch/Art/VFX/EnergyBlade'/(n+'.uasset')
assert hashlib.sha256(original.read_bytes()).hexdigest().upper()=='0F5CF1D78CC287DFB6E542EB93136119B94AA968647C45FF0652D127DCDC2BE7'
mi=u.load_asset(dest+'/MI_EnergyBlade_Trail_Air')
assert mi
ui=setp(u.FbxImportUI(),import_mesh=True,import_textures=False,import_materials=False,import_as_skeletal=False)
setp(ui.get_editor_property('static_mesh_import_data'),combine_meshes=True,auto_generate_collision=False,generate_lightmap_u_vs=False,normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)

task=setp(u.AssetImportTask(),filename=str(root/(n+'.fbx')),destination_path=dest,destination_name=n,replace_existing=True,automated=True,save=False,options=ui)
T.import_asset_tasks([task])
sm=u.load_asset(dest+'/'+n)
sm.set_material(0,mi)
assert E.save_loaded_asset(sm,False)
u.log('TRAIL_DONE reimport '+sm.get_path_name()+' verts '+str(sm.get_num_vertices(0)))
