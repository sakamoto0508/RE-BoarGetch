"""Interior lighting pass for L_Lobby_Redesign (headless; run with the editor closed). Re-runnable: every value
is set absolutely, so running it twice gives the same result. L_Lobby is never opened.
Goal: the ceiling and wall lights carry the room (bright, with soft depth), the sun only adds a little shape,
and the hologram, the stage gate and the two side pads read as the brightest focal points. No bloom push.
Usage: -HubLightDump only records the current values (no save).
Writes Logs/ue_apply_lighting.json with before/after values."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
DUMP_ONLY = '-HubLightDump' in unreal.SystemLibrary.get_command_line()
WARM = (1.0, 0.95, 0.88)
COOL = (0.88, 0.94, 1.0)
SUN_LUX, SKY = 3.5, 0.5
ATRIUM_LM = 6000.0
SPOTS = {  # label: (location, target, candela, outer cone, colour)
    'HubLight_Spot_Hologram': ((0, 0, 1500), (0, 0, 200), 2500.0, 22.0, WARM),
    'HubLight_Spot_Gate': ((300, 0, 1450), (1210, 0, 380), 2500.0, 26.0, WARM),
    'HubLight_Spot_PadLeft': ((0, -900, 1450), (0, -1210, 0), 1500.0, 24.0, COOL),
    'HubLight_Spot_PadRight': ((0, 900, 1450), (0, 1210, 0), 1500.0, 24.0, COOL),
}
WASH = {  # wall-wash rect lights high on the side / back walls, aimed down onto the panels
    'HubLight_Wash_E1': ((-900, 1050, 1350), (-900, 1490, 450)),
    'HubLight_Wash_E2': ((900, 1050, 1350), (900, 1490, 450)),
    'HubLight_Wash_W1': ((-900, -1050, 1350), (-900, -1490, 450)),
    'HubLight_Wash_W2': ((900, -1050, 1350), (900, -1490, 450)),
    'HubLight_Wash_S': ((-1350, 0, 1350), (-1790, 0, 450)),
}
WASH_LM = 3000.0
rep = {'before': {}, 'after': {}}


def col(c):
    return [round(c.r, 3), round(c.g, 3), round(c.b, 3)]


try:
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}
    for lab, a in have.items():
        if isinstance(a, (unreal.Light, unreal.SkyLight)):
            lc = a.get_component_by_class(unreal.LightComponentBase)
            r = a.get_actor_rotation()
            rep['before'][lab] = {'class': a.get_class().get_name(), 'intensity': lc.get_editor_property('intensity'),
                                  'rot': [round(r.pitch), round(r.yaw)], 'shadows': lc.get_editor_property('cast_shadows')}
        if isinstance(a, unreal.PostProcessVolume):
            s = a.get_editor_property('settings')
            rep['before']['pp'] = {k: str(s.get_editor_property(k)) for k in
                                   ['auto_exposure_bias', 'override_auto_exposure_bias', 'bloom_intensity', 'override_bloom_intensity']}
    if not DUMP_ONLY:
        for lab, a in have.items():
            if isinstance(a, unreal.DirectionalLight):
                lc = a.get_component_by_class(unreal.DirectionalLightComponent)
                lc.set_editor_property('intensity', SUN_LUX)
                lc.set_editor_property('light_source_angle', 3.0)  # softer contact with the room's own light
                rep['after'][lab] = {'intensity': SUN_LUX}
            elif isinstance(a, unreal.SkyLight):
                a.get_component_by_class(unreal.SkyLightComponent).set_editor_property('intensity', SKY)
                rep['after'][lab] = {'intensity': SKY}
            elif isinstance(a, unreal.RectLight) and lab.startswith('Architecture_AtriumFill'):
                lc = a.get_component_by_class(unreal.RectLightComponent)
                lc.set_editor_property('intensity_units', unreal.LightUnits.LUMENS)
                lc.set_editor_property('intensity', ATRIUM_LM)
                lc.set_light_color(unreal.LinearColor(*WARM, 1.0))
                lc.set_editor_property('cast_shadows', True)
                rep['after'][lab] = {'intensity': ATRIUM_LM}
            elif isinstance(a, unreal.PostProcessVolume):
                s = a.get_editor_property('settings')
                s.set_editor_property('override_bloom_intensity', True)
                s.set_editor_property('bloom_intensity', 0.35)
                a.set_editor_property('settings', s)
                rep['after']['pp'] = {'bloom_intensity': 0.35}
        LMath = unreal.MathLibrary

        def aim(a, loc, target):
            a.set_actor_location(unreal.Vector(*loc), False, False)
            a.set_actor_rotation(LMath.find_look_at_rotation(unreal.Vector(*loc), unreal.Vector(*target)), False)

        for lab, (loc, target, cd, cone, c) in SPOTS.items():
            a = have.get(lab) or ea.spawn_actor_from_class(unreal.SpotLight, unreal.Vector(*loc), unreal.Rotator())
            a.set_actor_label(lab)
            a.set_folder_path('Lobby_Visual/HubLights')
            aim(a, loc, target)
            lc = a.get_component_by_class(unreal.SpotLightComponent)
            lc.set_editor_property('intensity_units', unreal.LightUnits.CANDELAS)
            lc.set_editor_property('intensity', cd)
            lc.set_editor_property('outer_cone_angle', cone)
            lc.set_editor_property('inner_cone_angle', cone * 0.6)
            lc.set_editor_property('attenuation_radius', 2600.0)
            lc.set_light_color(unreal.LinearColor(*c, 1.0))
            rep['after'][lab] = {'intensity_cd': cd, 'cone': cone}
        for lab, (loc, target) in WASH.items():
            a = have.get(lab) or ea.spawn_actor_from_class(unreal.RectLight, unreal.Vector(*loc), unreal.Rotator())
            a.set_actor_label(lab)
            a.set_folder_path('Lobby_Visual/HubLights')
            aim(a, loc, target)
            lc = a.get_component_by_class(unreal.RectLightComponent)
            lc.set_editor_property('intensity_units', unreal.LightUnits.LUMENS)
            lc.set_editor_property('intensity', WASH_LM)
            lc.set_editor_property('source_width', 600.0)
            lc.set_editor_property('source_height', 120.0)
            lc.set_editor_property('attenuation_radius', 1800.0)
            lc.set_editor_property('cast_shadows', False)  # fill only; shadowed wide rect lights left grain on the walls
            lc.set_light_color(unreal.LinearColor(*COOL, 1.0))
            rep['after'][lab] = {'intensity_lm': WASH_LM}
        assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_lighting.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGate] lighting COMPLETE')
