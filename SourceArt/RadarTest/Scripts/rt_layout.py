"""Layout of the Boar Radar test level (L_GadgetTest_Radar). Pure data, shared by the UE build script and the Blender
art script so the visual meshes and the collision blockout always agree. Units: cm, UE world axes (X forward from the
start area towards the back of the lab, Y right when facing +X, Z up, floor top at z = 0).

Room: 25 m (X) x 20 m (Y) indoor research test hall, ceiling 8 m.
  start zone   x -1250 .. -650  return portal on the back wall standing on a raised deck (1.5 m); the player starts on
               the deck in front of the portal and walks down the stairs, so the portal is never entered by accident
               during the test; test cage on the left of the stairs
  explore zone x  -650 ..  650  cover A (analyzer bank) on the centre line, covers B / C (tank, server racks) left / right
  back zone    x   650 .. 1250  where the boar starts, hidden behind cover C
Every lane round a cover is at least 3.2 m wide so dash and double jump stay comfortable; no maze, no forced route."""

X0, X1, Y0, Y1 = -1250.0, 1250.0, -1000.0, 1000.0
CEIL = 800.0
WALL_T = 40.0
FLOOR_T = 40.0

# Raised portal deck against the back wall and the stairs down from it (towards +X).
DECK = (X0, -900.0, 340.0, 150.0)    # x0, x1, half width (y), top z (the lab's entry deck height)
STAIRS = (-900.0, 300.0, 5)         # first step x, half width (y), number of steps (50 cm deep, 25 cm rise each)
START = (-960.0, 0.0, 0.0)          # x, y, yaw: on the deck, in front of the portal, facing +X down the stairs
START_Z = DECK[3]
PORTAL = (-1170.0, 0.0, 290.0, 0.0)  # BP_Portal_TestReturnToLab root (same height as the lab's return gate)
CAGE = (-610.0, -680.0, 0.0, 0.0)  # x, y, z, yaw: left of the stairs, in view, clear of the deck and the wall
BOAR = (980.0, 430.0, 180.0)        # x, y, yaw: behind cover C, not visible from the start
BOAR_ID = 'GadgetTest_Radar_Boar01'

# Covers: name -> (x0, x1, y0, y1, height). Blockout boxes keep the collision; the art meshes are visual only.
COVERS = {
    'A_Analyzer': (-180.0, 20.0, -350.0, 350.0, 460.0),
    'B_Tank': (350.0, 640.0, -680.0, -220.0, 440.0),
    'C_Racks': (350.0, 640.0, 220.0, 680.0, 440.0),
}

# Ceiling rect lights (x, y) at CEIL - 30, pointing down.
LIGHTS = [(x, y) for x in (-900.0, -300.0, 300.0, 900.0) for y in (-550.0, 550.0)]

# Wall-side props reused from the lobby kit: (mesh, x, y, yaw). Placed against the walls, out of every lane.
PROP_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/'
PROPS = [
    ('SM_HubProp_Locker', -1210.0, 560.0, 0.0),
    ('SM_HubProp_Locker', -1210.0, 830.0, 0.0),
    ('SM_HubProp_WallConsole', -950.0, 960.0, -90.0),
    ('SM_HubProp_PowerUnit', 0.0, 960.0, -90.0),
    ('SM_HubProp_CRTTerminal', 120.0, -955.0, 90.0),
    ('SM_HubProp_PowerUnit', 1210.0, -700.0, 180.0),
    ('SM_HubProp_WallConsole', 1210.0, 0.0, 180.0),
    ('SM_HubProp_Locker', 1210.0, 720.0, 180.0),
]

# Nav / gameplay probes (x, y, z of the walkable surface): points that must be on the navmesh after the build
# (deck, foot of the stairs, lanes round every cover, boar start).
NAV_PROBES = [(START[0], START[1], START_Z), (-600.0, 0.0, 0.0), (-200.0, -700.0, 0.0), (-200.0, 700.0, 0.0),
              (500.0, -840.0, 0.0), (500.0, 840.0, 0.0), (500.0, 0.0, 0.0), (950.0, -500.0, 0.0), (BOAR[0], BOAR[1], 0.0)]
