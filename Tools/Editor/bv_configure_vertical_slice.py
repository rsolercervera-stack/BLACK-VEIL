"""BLACK VEIL - UE 5.4 vertical slice configuration (Phase 012/018).

CONFIGURE mode (orchestrator backs up first):
  * Assigns the real DA_VXR4 / DA_P17 assets to BP_BVPlayerCharacter's
    BVWeaponComponent loadout (slot 0 primary, slot 1 secondary).
  * Assigns DA_BVRegionProfile_Mannequin to the player's damage component
    when the asset exists.
  * Tries to give the L_TrainingRange test characters an engine mannequin
    SkeletalMesh + PhysicsAsset (probed paths; capsule proxy remains and
    is logged when nothing is found - never faked).
VERIFY mode: reloads the assets and asserts the assignments persisted.
The BP player mesh is intentionally NOT assigned here (first-person
visibility is handled by the C++ camera/hide pattern; see Phase 018 notes).
"""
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

SK_CANDIDATES = [
    "/Engine/Characters/Mannequins/Meshes/SK_Mannequin",
    "/Engine/Characters/Mannequins/Meshes/SK_Manny_Simple",
    "/Engine/Characters/Mannequins/Meshes/SK_Quinn_Simple",
    "/Engine/Characters/Mannequins/Meshes/SK_Manny",
    "/Engine/Characters/Mannequins/Meshes/SK_Quinn",
]
PA_CANDIDATES = [
    "/Engine/Characters/Mannequins/Meshes/PA_Mannequin",
    "/Engine/Characters/Mannequins/Meshes/PA_Manny_Simple",
    "/Engine/Characters/Mannequins/Meshes/PA_Quinn_Simple",
    "/Engine/Characters/Mannequins/Meshes/PA_Manny",
    "/Engine/Characters/Mannequins/Meshes/PA_Quinn",
]


def log(message):
    unreal.log("[BV_CONFIGURE] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def path_of(obj):
    return obj.get_path_name() if obj is not None else "<None>"


def find_first_asset(paths):
    for path in paths:
        obj = EAL.load_asset(path)
        if obj is not None:
            return obj, path
    return None, None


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


def configure_skeletal(actor, label):
    comp = actor.get_component_by_class(unreal.SkeletalMeshComponent)
    if comp is None:
        log("WARN {}: no skeletal mesh component".format(label))
        return False
    mesh, mesh_path = find_first_asset(SK_CANDIDATES)
    if mesh is None:
        log("WARN {}: no engine mannequin found (capsule proxy remains)".format(label))
        return False
    try:
        comp.set_skeletal_mesh(mesh)
    except Exception as exc:
        log("WARN {} set_skeletal_mesh: {}".format(label, exc))
        return False
    log("SKELETAL_MESH={} -> {}".format(label, mesh_path))
    physics, pa_path = find_first_asset(PA_CANDIDATES)
    if physics is not None:
        try:
            comp.set_editor_property("physics_asset_override", physics)
            log("PHYSICS_ASSET={} -> {}".format(label, pa_path))
        except Exception as exc:
            log("WARN {} physics_asset_override: {}".format(label, exc))
    return True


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

        # Skeletal meshes for range dummies (best effort, logged honestly).
        if EAL.does_asset_exist(RANGE_PATH):
            require(LEVELS.load_level(RANGE_PATH), "Could not load training range")
            world = EDITOR.get_editor_world()
            test_cls = unreal.load_class(None, "/Script/BlackVeil.BVTestCharacter")
            dummies = unreal.GameplayStatics.get_all_actors_of_class(world, test_cls)
            configured = 0
            for actor in dummies:
                if configure_skeletal(actor, actor.get_actor_label()):
                    configured += 1
            log("RANGE_DUMMIES_CONFIGURED={}".format(configured))
            if configured:
                require(LEVELS.save_current_level(), "Could not save range after skeletal configure")
                log("RANGE_SAVED_AFTER_SKELETAL")
        else:
            log("WARN training range not generated yet (skipped skeletal step)")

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
