"""Player footstep surfaces: Physical Material assets, ground Material assignment, Player Audio entries.

Run headless with the editor closed (see README.md in this folder):
  PFS_STEP=apply   create/refresh PM_* and assign them to the ground Materials, add SurfaceFootsteps entries to BP_PlayerCharacter
  PFS_STEP=verify  read the assignments, Physical Material values and Player Audio entries back

Which surface the game actually resolves on the Lobby / Stage 1 / Stage 2 ground is checked in -game with the
automation test REBoarGetch.Survey.FootstepSurfaces (see README.md): a headless editor never ticks the world,
so a Physical Material first loaded with a map is not registered for scene queries there and sampling is unreliable.

Re-running apply is safe: existing assets are reused, unchanged packages are not saved,
and SurfaceFootsteps entries that already have sounds keep them.
Results: Saved/Verification/PlayerFootstepSurfaces_<step>.json
"""
import json
import os

import unreal

STEP = os.environ.get("PFS_STEP", "apply")
OUT = os.path.join(unreal.Paths.project_saved_dir(), "Verification", "PlayerFootstepSurfaces_%s.json" % STEP)

PM_FOLDER = "/Game/REBoarGetch/Physics/Footstep"
PLAYER_BP = "/Game/REBoarGetch/BP/Player/BP_PlayerCharacter"

# Surface Type numbers must match [/Script/Engine.PhysicsSettings] in Config/DefaultEngine.ini.
SURFACES = {
    "Grass": 1,
    "Dirt": 2,
    "Rock": 3,
    "Wood": 4,
    "LabFloor": 5,
}

# Ground Materials found in L_Lobby_Redesign / L_Stage01 / L_Stage02. Walls, leaves and roofs keep the default footstep.
MATERIALS = {
    "Grass": [
        "/Game/REBoarGetch/Levels/Stage01/Ground/Materials/MI_Grass_Stage01",
        "/Game/REBoarGetch/Levels/Stage01/Redesign/Materials/MI_S01R_GrassLight",
    ],
    "Dirt": [
        "/Game/REBoarGetch/Levels/Stage01/Ground/Materials/MI_Ground_Stage01_Damp",
        "/Game/REBoarGetch/Levels/Stage01/Ground/Materials/MI_Ground_Stage01_Dry",
    ],
    "Rock": [
        "/Game/REBoarGetch/Levels/Stage01/Quality/Materials/MI_S01_Nature_Cliff",
        "/Game/REBoarGetch/Levels/Stage01/Quality/Materials/MI_S01_Quality_Stone",
        "/Game/ThirdParty/LPRiverForest/Materials/Cliffs/MI_RockCliffs",
        "/Game/ThirdParty/LPRiverForest/Materials/Rocks/MI_Rock",
    ],
    "Wood": [
        "/Game/REBoarGetch/Levels/Stage01/Redesign/Materials/MI_S01R_Wood",
        "/Game/REBoarGetch/Levels/Stage01/Redesign/Materials/MI_S01R_WoodDark",
        "/Game/REBoarGetch/Levels/Stage01/Redesign/Materials/MI_S01R_WoodLight",
        "/Game/ThirdParty/LPRiverForest/Materials/Trees/MI_TreeTrunk",
        "/Game/ThirdParty/LPRiverForest/Materials/Trees/MI_PineTreeTrunk",
        "/Game/ThirdParty/LPRiverForest/Materials/Trees/MI_TreeWood",
    ],
    "LabFloor": [
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor/MI_HubFloor_Tile",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_Hub_Blue",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_Hub_PaleBlue",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_Hub_White",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_BluePanel",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_Cyan",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_LightPanel",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_Navy",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_NeonBlue",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_PanelWhite",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_White",
        "/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_Yellow",
        "/Game/REBoarGetch/Levels/Stage01/Quality/Materials/MI_S01_Quality_Ivory",
        "/Game/REBoarGetch/Levels/Stage01/Quality/Materials/MI_S01_Quality_Blue",
        "/Game/REBoarGetch/Levels/Stage01/Quality/Materials/MI_S01_Quality_Cyan",
        "/Game/REBoarGetch/Levels/Stage01/Quality/Materials/MI_S01_Quality_Yellow",
        "/Game/REBoarGetch/Levels/Stage01/Quality/Materials/MI_S01_Quality_Machine",
    ],
}

eal = unreal.EditorAssetLibrary
result = {"step": STEP, "errors": []}


def surface_enum(number):
    return getattr(unreal.PhysicalSurface, "SURFACE_TYPE%d" % number)


def pm_path(name):
    return "%s/PM_Footstep_%s" % (PM_FOLDER, name)


def ensure_physical_materials():
    created = {}
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name, number in SURFACES.items():
        path = pm_path(name)
        pm = eal.load_asset(path) if eal.does_asset_exist(path) else None
        if not pm:
            pm = tools.create_asset("PM_Footstep_%s" % name, PM_FOLDER, unreal.PhysicalMaterial, unreal.PhysicalMaterialFactoryNew())
        if pm.get_editor_property("surface_type") != surface_enum(number):
            pm.set_editor_property("surface_type", surface_enum(number))
            eal.save_loaded_asset(pm, only_if_is_dirty=False)
        elif not eal.does_asset_exist(path):
            eal.save_loaded_asset(pm, only_if_is_dirty=False)
        created[name] = pm
    return created


def assign_materials(pms):
    report = []
    for name, paths in MATERIALS.items():
        for path in paths:
            mi = eal.load_asset(path)
            if not mi:
                result["errors"].append("material not found: " + path)
                continue
            # A Material Instance only uses its own PhysMaterial when bOverridePhysMaterial is set; otherwise it returns the parent's.
            changed = mi.get_editor_property("phys_material") != pms[name] or not mi.get_editor_property("override_phys_material")
            if changed:
                mi.set_editor_property("phys_material", pms[name])
                mi.set_editor_property("override_phys_material", True)
                eal.save_loaded_asset(mi, only_if_is_dirty=False)
            report.append({"material": path, "surface": name, "changed": changed})
    return report


def update_player_audio():
    cls = unreal.load_class(None, PLAYER_BP + ".BP_PlayerCharacter_C")
    cdo = unreal.get_default_object(cls)
    audio = cdo.get_editor_property("PlayerAudio")
    entries = list(audio.get_editor_property("SurfaceFootsteps"))
    existing = {int(e.get_editor_property("Surface").value) for e in entries}
    added = []
    for name, number in SURFACES.items():
        if number in existing:
            continue
        entry = unreal.BoarFootstepSurfaceSound()
        entry.set_editor_property("Surface", surface_enum(number))
        entries.append(entry)
        added.append(name)
    if added:
        audio.set_editor_property("SurfaceFootsteps", entries)
        cdo.set_editor_property("PlayerAudio", audio)
        eal.save_asset(PLAYER_BP, only_if_is_dirty=False)
    return added


def read_player_audio():
    cls = unreal.load_class(None, PLAYER_BP + ".BP_PlayerCharacter_C")
    audio = unreal.get_default_object(cls).get_editor_property("PlayerAudio")
    out = {
        "Footstep": str(audio.get_editor_property("Footstep").get_path_name()) if audio.get_editor_property("Footstep") else None,
        "SurfaceFootsteps": [],
    }
    for e in audio.get_editor_property("SurfaceFootsteps"):
        out["SurfaceFootsteps"].append({
            "Surface": str(e.get_editor_property("Surface")),
            "Sounds": [s.get_path_name() if s else None for s in e.get_editor_property("Sounds")],
            "VolumeMultiplier": e.get_editor_property("VolumeMultiplier"),
            "PitchMultiplier": e.get_editor_property("PitchMultiplier"),
        })
    return out


def verify_assets():
    defaults = unreal.PhysicalMaterial()
    pms = {}
    for name, number in SURFACES.items():
        pm = eal.load_asset(pm_path(name))
        if not pm:
            result["errors"].append("missing " + pm_path(name))
            continue
        pms[pm.get_path_name()] = name
        # Movement and physics behaviour must stay as before: only the Surface Type differs from a default material.
        for prop in ("friction", "static_friction", "restitution", "density"):
            if abs(pm.get_editor_property(prop) - defaults.get_editor_property(prop)) > 1e-4:
                result["errors"].append("%s %s differs from default" % (name, prop))
    result["materials"] = []
    for name, paths in MATERIALS.items():
        for path in paths:
            mi = eal.load_asset(path)
            # Read the effective value (what collision uses), not just the property, so a missing override flag is caught.
            pm = mi.get_physical_material() if mi else None
            ok = pm is not None and pms.get(pm.get_path_name()) == name
            result["materials"].append({"material": path, "expected": name, "ok": ok})
            if not ok:
                result["errors"].append("not assigned: " + path)
    result["player_audio"] = read_player_audio()


if STEP == "apply":
    pms = ensure_physical_materials()
    result["materials"] = assign_materials(pms)
    result["player_audio_added"] = update_player_audio()
    result["player_audio"] = read_player_audio()
elif STEP == "verify":
    verify_assets()
else:
    result["errors"].append("unknown PFS_STEP " + STEP)

os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "w", encoding="utf-8") as f:
    json.dump(result, f, ensure_ascii=False, indent=1, default=str)
unreal.log_warning("PlayerFootstepSurfaces %s COMPLETE errors=%d" % (STEP, len(result["errors"])))
