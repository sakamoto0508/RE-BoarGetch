"""Short non-lethal stagger. blender -b --python build_sword_flinch.py
Append -- --stage for isolated local preview/export beside the script."""
import sys
from pathlib import Path
sys.path.insert(0,'C:/UnrealGames/REBoarGetch/SourceArt/Boar/Scripts')
import boar_common as common
import boar_motion as motion
from boar_motion import Boar, build_oneshot, keys, Steps, LEGS, reset, setup_preview, contact_sheet, bpy
name='A_Boar_SwordFlinch'
directory=Path(__file__).resolve().parent if '--stage' in sys.argv else Path(common.ROOT)
for folder in ('Blend','FBX','Preview'):
 (directory/folder).mkdir(exist_ok=True)
common.ROOT=motion.ROOT=directory.as_posix()+'/'
N=26
def recoil(t):
    # impact, delayed head kick, low off-centre pause, recovery
    def curve(*values):
        return keys(t, list(zip([i/60 for i in (0,2,5,9,13,17,22,26)], values)))
    return dict(chest=curve(0,-2,-1,4,5,4,1,0),
                chest_yaw=curve(0,2,4,1,-2,-1,0,0),
                chest_roll=curve(0,-1,-2,1,2,1,0,0),
                head=curve(0,-11,-20,4,15,14,4,0),
                head_yaw=curve(0,9,21,12,-5,-6,1,0),
                head_roll=curve(0,-4,-11,-6,5,4,-1,0),
                tail=curve(0,3,19,-2,-15,-16,-6,0),
                tail_wag=curve(0,-3,-12,-8,6,4,-2,0))
reset()
b=Boar()
rep=build_oneshot(b,name,N,recoil,{leg:Steps() for leg in LEGS})
rep.save()
b.export(name,N)
bpy.context.scene.frame_set(0)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(directory/'Blend'/(name+'.blend')))
setup_preview(b)
# Keep shared _tile.png untouched.
import tempfile
with tempfile.TemporaryDirectory(dir=directory) as tmp:
    motion.ROOT=Path(tmp).as_posix()+'/'
    (Path(tmp)/'Preview').mkdir()
    contact_sheet(b,name,[0,2,5,9,13,17,22,26],views=('side','q34','front'),size=(292,222),cols=8)
    dest=directory/'Preview'/(name+'_sheet.png')
    dest.write_bytes((Path(tmp)/'Preview'/dest.name).read_bytes())

