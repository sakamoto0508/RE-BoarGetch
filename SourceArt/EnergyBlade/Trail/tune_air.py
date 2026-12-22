"""One-time air MI timing adjustment, guarded to the untouched initial revision."""
import hashlib
from pathlib import Path
import unreal as u
path=Path(__file__).resolve().parents[3]/'Content/REBoarGetch/Art/VFX/EnergyBlade/MI_EnergyBlade_Trail_Air.uasset'
assert hashlib.sha256(path.read_bytes()).hexdigest().upper()=='243DD06A15EED2FBE9C4D78B6DC51BD1A51B4086053984BC8A033A2DBA5300B3'
mi=u.load_asset('/Game/REBoarGetch/Art/VFX/EnergyBlade/MI_EnergyBlade_Trail_Air')
lib=u.MaterialEditingLibrary
assert lib.get_material_instance_scalar_parameter_value(mi,'Persistence')==5.5
lib.set_material_instance_scalar_parameter_value(mi,'Persistence',6.)
lib.set_material_instance_scalar_parameter_value(mi,'Brightness',1.38)
lib.update_material_instance(mi)
assert u.EditorAssetLibrary.save_loaded_asset(mi, False)
u.log('TRAIL_DONE Air persistence and brightness')

