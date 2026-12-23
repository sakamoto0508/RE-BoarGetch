"""Mipmaps for the Stage01 ground / grass textures (headless; run with the editor closed). Re-runnable.
The six textures (1254 x 1254, tiled every 200 cm across the stages and the title backdrop) had no mipmaps: far
away each screen pixel covered many texels and the ground broke up into crawling dots whenever the camera moved.
They are stretched to a power of two (2048) at build time, so mipmaps can be generated, and get the mipmaps of
their texture group. The source images and the materials are unchanged; MF_RetroTexel still snaps the UVs for the
pixel look and passes the unsnapped derivatives on, so the right mip is picked.
Writes SourceArt/Stage01Redesign/Logs/ue_fix_ground_mips.json with the values before and after."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIR = '/Game/REBoarGetch/Levels/Stage01/Ground/'
TEXTURES = ['GroundBaseColor', 'GroundNormalMap', 'GroundRoughnessMap', 'GrassBaseColor', 'GrassNormalMap', 'GrassRoughnessMap']
eal = unreal.EditorAssetLibrary
rep = {}


def state(t):
    s = lambda v: str(v).split('.')[-1].split(':')[0]
    return {'mips': s(t.get_editor_property('mip_gen_settings')), 'p2': s(t.get_editor_property('power_of_two_mode')),
            'size': [t.blueprint_get_size_x(), t.blueprint_get_size_y()]}


try:
    rep['textures'] = {}
    for n in TEXTURES:
        path = DIR + n
        t = unreal.load_asset(path)
        assert isinstance(t, unreal.Texture2D), path
        before = state(t)
        t.set_editor_property('power_of_two_mode', unreal.TexturePowerOfTwoSetting.STRETCH_TO_POWER_OF_TWO)
        t.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
        assert eal.save_asset(path, only_if_is_dirty=False), 'save failed: ' + path
        rep['textures'][n] = {'before': before, 'after': state(unreal.load_asset(path))}
    rep['ok'] = all(v['after']['mips'] != 'TMGS_NO_MIPMAPS' for v in rep['textures'].values())
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_fix_ground_mips.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[Stage01] ground mips COMPLETE')
