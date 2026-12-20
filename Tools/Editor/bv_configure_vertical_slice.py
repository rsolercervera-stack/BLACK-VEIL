"""BLACK VEIL - UE 5.4 vertical slice configuration (Phase 012/018).

CONFIGURE mode (orchestrator backs up first):
  * Assigns the real DA_VXR4 / DA_P17 assets to BP_BVPlayerCharacter's
    BVWeaponComponent loadout (slot 0 primary, slot 1 secondary).
  * Assigns DA_BVRegionProfile_Mannequin to the player's damage component
    when the asset exists.
  * Range test characters are configured separately by
    bv_configure_characters.py (stage 14 of the orchestrator).
VERIFY mode: reloads the assets and asserts the assignments persisted.
The BP player mesh is intentionally NOT assigned here (first-person
visibility is handled by the C++ camera/hide pattern; see Phase 018 notes).
"""
import datetime
import hashlib
import json
import os
import unreal

ROOT = "/Game/BlackVeil"
PLAYER_PATH = ROOT + "/Characters/Player/BP_BVPlayerCharacter"
DA_VXR4 = ROOT + "/Weapons/Definitions/DA_VXR4"
DA_P17 = ROOT + "/Weapons/Definitions/DA_P17"
DA_PROFILE = ROOT + "/Physics/DA_BVRegionProfile_Mannequin"
RANGE_PATH = ROOT + "/Maps/Development/L_TrainingRange"

EAL = unreal.EditorAssetLibrary
BEL = unreal.BlueprintEditorLibrary
LEVELS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EDITOR = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)



def log(message):
    unreal.log("[BV_CONFIGURE] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def path_of(obj):
    return obj.get_path_name() if obj is not None else "<None>"


def get_component_of_type(cdo, py_class):
    try:
        comps = cdo.get_components_by_class(py_class)
    except Exception:
        comps = []
    if comps:
        return comps[0]
    # Fallback: scan all actor components.
    try:
        for comp in cdo.get_components_by_class(unreal.ActorComponent):
            if isinstance(comp, py_class):
                return comp
    except Exception as exc:
        log("WARN component scan: {}".format(exc))
    return None


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 256), b""):
            digest.update(chunk)
    return digest.hexdigest()


def write_configure_report(mode, paths):
    try:
        candidate = os.path.abspath(__file__)
        script_hash = sha256_file(candidate) if os.path.isfile(candidate) else ""
    except Exception:
        script_hash = ""
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    path = os.path.join(saved, "BVConfigureReport.json")
    payload = {"mode": mode, "status": "ok", "loadout": paths,
               "script": "Tools/Editor/bv_configure_vertical_slice.py",
               "script_sha256": script_hash,
               "written_at": datetime.datetime.now().isoformat()}
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2, ensure_ascii=False)
    log("CONFIGURE_REPORT=" + path)


def player_cdo():
    bp = EAL.load_asset(PLAYER_PATH)
    require(bp is not None and isinstance(bp, unreal.Blueprint),
            "Player Blueprint unavailable: " + PLAYER_PATH)
    cls = BEL.generated_class(bp)
    require(cls is not None, "Player generated class unavailable")
    return bp, unreal.get_default_object(cls)


def read_weapon_definitions(cdo):
    weapons = get_component_of_type(cdo, unreal.BVWeaponComponent)
    require(weapons is not None, "BVWeaponComponent not found on player CDO")
    try:
        defs = weapons.get_editor_property("weapon_definitions")
    except Exception as exc:
        raise RuntimeError("read weapon_definitions: {}".format(exc))
    return weapons, list(defs or [])


def run(mode):
    require(mode in ("CONFIGURE", "VERIFY"), "Invalid configure mode: " + mode)
    version = unreal.SystemLibrary.get_engine_version()
    require(version.startswith("5.4.4-"), "Unexpected Unreal Engine version: " + version)
    log("ENGINE=" + version)
    log("MODE=" + mode)

    da_rifle = EAL.load_asset(DA_VXR4)
    da_pistol = EAL.load_asset(DA_P17)
    require(da_rifle is not None, "DA_VXR4 missing")
    require(da_pistol is not None, "DA_P17 missing")

    bp, cdo = player_cdo()
    weapons, current_defs = read_weapon_definitions(cdo)
    log("LOADOUT_BEFORE={}".format([path_of(d) for d in current_defs]))

    if mode == "CONFIGURE":
        bp.modify()
        cdo.modify()
        weapons.modify()
        weapons.set_editor_property("weapon_definitions", [da_rifle, da_pistol])
        try:
            weapons.set_editor_property("starting_slot_index", 0)
        except Exception as exc:
            log("WARN starting_slot_index: {}".format(exc))

        profile = EAL.load_asset(DA_PROFILE)
        if profile is not None:
            damage = get_component_of_type(cdo, unreal.BVLocalizedDamageComponent)
            if damage is not None:
                try:
                    damage.modify()
                    damage.set_editor_property("region_profile", profile)
                    log("REGION_PROFILE_ASSIGNED=" + DA_PROFILE)
                except Exception as exc:
                    log("WARN region_profile assign: {}".format(exc))
        else:
            log("WARN region profile asset missing (skipped): " + DA_PROFILE)

        BEL.compile_blueprint(bp)
        require(EAL.save_loaded_asset(bp, False), "Could not save player Blueprint")
        log("PLAYER_BLUEPRINT_SAVED")

        # Range dummies are configured by bv_configure_characters.py (stage 14).

    # Assert final state (fresh read in both modes).
    _, cdo2 = player_cdo()
    _, defs = read_weapon_definitions(cdo2)
    paths = [path_of(d) for d in defs]
    require(len(defs) >= 2, "weapon_definitions has {} entries, expected >= 2".format(len(defs)))
    require(paths[0].startswith(DA_VXR4), "slot 0 is not DA_VXR4: {}".format(paths))
    require(paths[1].startswith(DA_P17), "slot 1 is not DA_P17: {}".format(paths))
    log("LOADOUT_OK=VXR-4(slot0),P-17(slot1)")

    # Crouch capability report (value comes from the C++ constructor).
    movement = get_component_of_type(cdo2, unreal.BVMovementComponent)
    if movement is not None:
        try:
            log("PLAYER_B_CAN_CROUCH={}".format(movement.get_editor_property("b_can_crouch")))
        except Exception as exc:
            log("WARN b_can_crouch read: {}".format(exc))
    write_configure_report(mode, paths)
    log("FINISHED=" + mode)


# --- Automation entry point (UnrealEditor-Cmd -run=pythonscript) ---
# The orchestrator passes the mode as a bare command-line token; fall back
# to this script's default when launched from the editor Python console.
def _requested_mode(default):
    try:
        cmd = unreal.SystemLibrary.get_command_line()
    except Exception:
        cmd = ""
    for token in ("UPSERT", "CONFIGURE", "VERIFY", "CREATE", "IMPORT"):
        if token in cmd:
            return token
    return default


run(_requested_mode("CONFIGURE"))
