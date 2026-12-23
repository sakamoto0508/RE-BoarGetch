"""Editor-viewport screenshots from fixed cameras (no PIE). Saves no assets.
UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<this> -unattended -nosplash -RenderOffscreen -Windowed
  -ResX=1600 -ResY=900 -NoSound -HubCapLevel=/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign -HubCapTag=before [-HubCapSet=archive|gadget|pilaster|upper|ceiling|routes|plaza|portal|wall|floor|props|gateside|practice|readable|icons|top|athletic|ground1|ground2|radar|labguide]
Writes SourceArt/HubGate/Screenshots/artpass/<tag>/<cam>.png and quits."""
import os, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = unreal.SystemLibrary.get_command_line().split()
arg = lambda k, d: next((t.split('=', 1)[1] for t in args if t.startswith('-' + k + '=')), d)
LEVEL, TAG = arg('HubCapLevel', '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'), arg('HubCapTag', 'before')
OUT = os.path.join(ROOT, 'Screenshots', 'artpass', TAG).replace('\\', '/')
CAMS = {  # name: (location, pitch, yaw)
    'c1_start': ((-1450, 0, 330), -8, 0),
    'c2_left': ((250, 450, 380), -10, -90),
    'c3_right': ((250, -450, 380), -10, 90),
    'c4_gate_oblique': ((-250, -1150, 420), -4, 40),
    'c5_back': ((800, 0, 400), -10, 180),
    'c6_overview': ((-1650, -1350, 1250), -30, 38),
}
PORTAL_CAMS = {  # -HubCapSet=portal: close views of the three gate portals
    'p1_stage_front': ((350, 0, 330), 5, 0),
    'p2_stage_oblique': ((550, -620, 300), 6, 40),
    'p3_gadget': ((0, -380, 300), 6, -90),
    'p4_archive_oblique': ((380, 480, 300), 6, 115),
}
WALL_CAMS = {  # -HubCapSet=wall: wall kit close-ups (w1 matches the north-west corner review shot)
    'w1_nw_corner': ((100, -650, 340), -10, -22),
    'w1b_nw_corner': ((300, -800, 300), -8, -15),
    'w2_west_monitor': ((700, -700, 420), -6, -90),
    'w3_north_panels': ((900, 700, 360), -4, 0),
}
FLOOR_CAMS = {  # -HubCapSet=floor: floor tiles and the projector pads
    'f1_nw_corner': ((100, -650, 340), -10, -22),
    'f2_overview': ((-1650, -1350, 1250), -30, 38),
    'f3_pad_sw': ((-850, -450, 280), -20, -135),
    'f4_walkway': ((-1500, 300, 260), -14, -10),
}
PROP_CAMS = {  # -HubCapSet=props: wall-side props and the boundary posts
    'q1_nw_corner': ((100, -650, 340), -10, -22),
    'q2_west_console': ((600, -650, 260), -12, -54),
    'q3_sw_locker': ((-850, -950, 230), -10, -125),
    'q4_east_props': ((450, 900, 240), -10, 38),
}
GATESIDE_CAMS = {  # -HubCapSet=gateside: the stage gate and the stations beside it
    'g1_gate_front': ((150, 0, 380), 2, 0),
    'g2_gate_left': ((600, -1050, 300), -4, 30),
    'g3_gate_right': ((600, 1050, 300), -4, -30),
    'g4_gate_high': ((650, -750, 950), -22, 35),
}
READ_CAMS = {  # -HubCapSet=readable: the mission terminal, the wall monitor, the plaza emblem and a hologram pad
    'r1_station': ((1170, -625, 330), 0, 0),
    'r2_monitor': ((1157, -900, 610), 0, -90),
    'r3_emblem': ((-650, 0, 420), -50, 0),
    'r4_pad': ((560, -600, 300), -16, -56),
    'r5_pad_close': ((700, -760, 230), -15, -61),
    'r6_pad_ne': ((500, 450, 500), -30, 58),
}
ICON_CAMS = {  # -HubCapSet=icons: the boar on the practice goal (lobby) and on the Archive screen (archive level)
    'i1_practice_goal': ((530, 830, 900), -40, 45),
    'i2_archive_screen': ((-585, -650, 325), 0, -90),
}
GROUND1_CAMS = {  # -HubCapSet=ground1 with L_Stage01: the ground from the player start, near and far
    'g1_start_view': ((120, 1150, 300), -12, -90),
    'g2_far_low': ((120, 1150, 220), -4, -60),
}
GROUND2_CAMS = {  # -HubCapSet=ground2 with L_Stage02: the ground from the player start, near and far
    'g1_start_view': ((-3250, -385, 360), -12, 10),
    'g2_far_low': ((-3250, -385, 280), -4, 30),
}
RADAR_CAMS = {  # -HubCapSet=radar with L_GadgetTest_Radar: the hall floor trim and the covers, near and far
    'q1_corner_high': ((-1150, -900, 520), -22, 38),
    'q2_low_long': ((-1150, 0, 200), -6, 0),
}
TOP_CAMS = {  # -HubCapSet=top: straight down from under the ceiling (image up = +X, right = +Y)
    't1_east_half': ((900, 0, 1400), -89.9, 0),
    't2_west_half': ((-900, 0, 1400), -89.9, 0),
}
ATHLETIC_CAMS = {  # -HubCapSet=athletic: the athletic jump course to the right of the player start
    'j1_request_view': ((-650, -250, 950), -42, 100),
    'j2_from_start': ((-1500, -200, 320), -8, 55),
    'j3_from_plaza': ((-250, 250, 1000), -36, 150),
    't2_west_half': ((-900, 0, 1400), -89.9, 0),
}
PRACTICE_CAMS = {  # -HubCapSet=practice: the jump practice course between the Archive portal and the stage gate
    'k1_course_plaza': ((150, 250, 300), -8, 38),
    'k2_course_side': ((450, 600, 260), -6, 30),
    'k3_course_high': ((250, 300, 950), -32, 42),
}
PLAZA_CAMS = {  # -HubCapSet=plaza: the central plaza around the hologram
    'z1_plaza_entry': ((-1150, 0, 300), -12, 0),
    'z2_plaza_oblique': ((-750, -850, 480), -26, 45),
    'z3_plaza_high': ((-650, 0, 1300), -62, 0),
    'z4_plaza_centre': ((-380, -280, 190), -8, 36),
}
ROUTE_CAMS = {  # -HubCapSet=routes: floor guidance from the entrance and the plaza to the three gates
    'r1_entrance': ((-1650, 0, 260), -10, 0),
    'r2_stage_route': ((350, -450, 260), -12, 35),
    'r3_gadget_route': ((-450, -300, 300), -16, -40),
    'r4_overview': ((-1650, -1350, 1250), -30, 38),
}
CEIL_CAMS = {  # -HubCapSet=ceiling: the ceiling, its light units and the upper walls
    'e1_up_entry': ((-1500, 0, 250), 32, 0),
    'e2_up_oblique': ((-1000, -1000, 300), 28, 40),
    'e3_up_steep': ((-200, -500, 200), 62, 70),
    'e4_room_wide': ((-1650, -1350, 700), 4, 38),
}
UPPER_CAMS = {  # -HubCapSet=upper: the upper wall band (clerestory) between the yellow band and the cornice
    'u1_west_upper': ((300, 700, 650), 14, -90),
    'u2_east_oblique': ((-900, -600, 600), 14, 50),
    'u3_north_upper': ((-200, 0, 650), 12, 0),
    'u4_room_wide': ((-1650, -1350, 700), 4, 38),
}
PILASTER_CAMS = {  # -HubCapSet=pilaster: the north / south walls where the old pilasters stood (y +-1180)
    'v1_north': ((-200, 0, 650), 12, 0),
    'v2_south': ((300, 0, 650), 12, 180),
    'v3_north_low': ((900, 700, 320), 2, 20),
}
ARCHIVE_CAMS = {  # -HubCapSet=archive with -HubCapLevel=<archive level>: survey views of the Archive area
    'a1_entry': ((-700, 0, 300), -8, 0),
    'a2_overview': ((-760, -880, 640), -22, 38),
    'a3_displays': ((-250, -350, 260), -4, 25),
    'a4_back': ((850, 0, 500), -15, 180),
    'a5_up': ((-400, 0, 200), 45, 0),
}
GADGET_CAMS = {  # -HubCapSet=gadget with -HubCapLevel=<gadget lab level>: survey views of the Gadget Lab area
    'l1_entry': ((-1350, 0, 420), -10, 0),
    'l2_overview': ((-1450, -1050, 1000), -28, 35),
    'l3_testbay': ((400, -500, 300), -5, 20),
    'l4_pods': ((-200, -300, 400), -8, 100),
    'l5_back': ((1300, 0, 500), -12, 180),
    'l6_portal': ((-200, 0, 520), -6, 180),
    'l7_corner': ((200, 300, 350), 14, -40),
}
LABGUIDE_CAMS = {  # -HubCapSet=labguide: the guidance to the Gadget Lab, switched on in the editor world only (nothing is saved)
    'n1_arrival': ((-1450, 0, 330), -8, 0),
    'n2_turned': ((-1300, 60, 300), -8, -35),
    'n3_overview': ((-1650, -1350, 1250), -30, 38),
    'n4_near_gate': ((-420, -560, 260), 4, -45),
    'n5_at_gate': ((-120, -640, 300), -6, -75),
    'n6_facing_away': ((-700, -200, 330), -8, 60),
    'n7_behind': ((-300, -300, 330), -8, 95),
}
CAMS = {'labguide': LABGUIDE_CAMS, 'archive': ARCHIVE_CAMS, 'gadget': GADGET_CAMS, 'pilaster': PILASTER_CAMS, 'upper': UPPER_CAMS, 'ceiling': CEIL_CAMS, 'routes': ROUTE_CAMS, 'plaza': PLAZA_CAMS, 'portal': PORTAL_CAMS, 'wall': WALL_CAMS, 'floor': FLOOR_CAMS, 'props': PROP_CAMS, 'gateside': GATESIDE_CAMS,
        'practice': PRACTICE_CAMS, 'readable': READ_CAMS, 'icons': ICON_CAMS, 'top': TOP_CAMS, 'athletic': ATHLETIC_CAMS, 'ground1': GROUND1_CAMS, 'ground2': GROUND2_CAMS, 'radar': RADAR_CAMS}.get(arg('HubCapSet', 'room'), CAMS)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
LIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1200}


def shaders():
    if LIB is None:
        yield 60
        return
    stable = 0
    while stable < 3:
        if LIB.get_remaining_shader_jobs() > 0:
            LIB.finish_shader_compilation()
            stable = 0
        else:
            stable += 1
        yield 5


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    yield 60
    yield from shaders()
    world = ues.get_editor_world()
    if arg('HubCapSet', 'room') == 'labguide':
        for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
            if isinstance(actor, unreal.HubPortal):
                for comp in actor.get_components_by_tag(unreal.SceneComponent, 'PortalGuideHighlight'):
                    comp.set_visibility(True, True)
    for name, (loc, pitch, yaw) in CAMS.items():
        ues.set_level_viewport_camera_info(unreal.Vector(*loc), unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
        yield 30
        yield from shaders()
        unreal.SystemLibrary.execute_console_command(world, 'HighResShot 1600x900 filename=%s/%s.png' % (OUT, name))
        yield 40


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    with open(os.path.join(OUT, 'capture_log.txt'), 'w') as f:
        f.write('level=%s\nerror=%s\n' % (LEVEL, err))
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    unreal.SystemLibrary.quit_editor()


def tick(dt):
    if state['busy']:
        return
    state['busy'] = True
    try:
        if time.monotonic() > state['deadline']:
            raise TimeoutError('timeout')
        if state['wait'] > 0:
            state['wait'] -= 1
            return
        state['wait'] = next(state['gen']) or 0
    except StopIteration:
        finish()
    except Exception:
        finish(traceback.format_exc())
    finally:
        state['busy'] = False


unreal.EditorPythonScripting.set_keep_python_script_alive(True)
state['gen'] = run()
state['h'] = unreal.register_slate_post_tick_callback(tick)
