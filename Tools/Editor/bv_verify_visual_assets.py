"""BLACK VEIL - UE 5.4 visual asset verification (Phase 013-017).

Read-only checks executed in a FRESH editor instance by the orchestrator:
materials/masters/instances loadable, textures present, sounds assigned
to DA weapons, player loadout references real DA assets, training range
map exists with its key actors, native presentation classes loadable.
Writes Saved/BVVisualReport.json and logs BV_VISUAL_PASS/BV_VISUAL_FAIL.
Raises at the end when any check failed so the log exit is unambiguous.
"""
import json
import os
import unreal

ROOT = "/Game/BlackVeil"
EAL = unreal.EditorAssetLibrary
BEL = unreal.BlueprintEditorLibrary

CHECKS = []


def log(message):
    unreal.log("[BV_VERIFY_VISUAL] " + str(message))


def check(condition, message):
    CHECKS.append((bool(condition), message))
    log(("PASS " if condition else "FAIL ") + message)


def path_of(obj):
    return obj.get_path_name() if obj is not None else "<None>"


def load_saved_json(name):
    try:
        saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
        path = os.path.join(saved, name)
        if os.path.isfile(path):
            with open(path, encoding="utf-8") as handle:
                return json.load(handle), path
    except Exception as exc:
        log("WARN saved report {}: {}".format(name, exc))
    return None, None


def instance_texture(inst, param):
    try:
        tex = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(inst, param)
        return tex.get_path_name() if tex is not None else None
    except Exception as exc:
        log("WARN texture param {}.{}: {}".format(inst.get_name(), param, exc))
        return None


def texture_folder_counts():
    ph = 0
    procedural = 0
    try:
        for package_path in EAL.list_assets(ROOT + "/Textures", recursive=True, include_folder=False):
            short = str(package_path).rsplit("/", 1)[-1]
            if short.startswith("T_BV_PH_"):
                ph += 1
            elif short.startswith("T_BV_"):
                procedural += 1
    except Exception as exc:
        log("WARN texture folder scan: {}".format(exc))
    return ph, procedural


def run(mode):
    require_mode = mode or "VERIFY"
    version = unreal.SystemLibrary.get_engine_version()
    log("ENGINE=" + version)

    masters = ["M_BV_MasterSurface", "M_BV_MasterGlass", "M_BV_MasterEmissive"]
    for name in masters:
        path = ROOT + "/Materials/Masters/" + name
        obj = EAL.load_asset(path)
        check(obj is not None and isinstance(obj, unreal.Material), "master material: " + path)

    instances = [
        "MI_BV_ConcreteFloor", "MI_BV_ConcreteWall", "MI_BV_Asphalt", "MI_BV_Gravel",
        "MI_BV_DarkSteel", "MI_BV_BrushedSteel", "MI_BV_PaintedSteel",
        "MI_BV_WeaponPolymer", "MI_BV_WeaponMetal", "MI_BV_Rubber",
        "MI_BV_CrateWood", "MI_BV_Fabric", "MI_BV_SafetyYellow", "MI_BV_TrainingTarget",
        "MI_BV_IndustrialLight", "MI_BV_MuzzleFlash", "MI_BV_Glass",
    ]
    for name in instances:
        path = ROOT + "/Materials/Instances/" + name
        obj = EAL.load_asset(path)
        check(obj is not None and isinstance(obj, unreal.MaterialInstanceConstant),
              "material instance: " + path)

    sounds = ["S_BV_RifleFire", "S_BV_PistolFire", "S_BV_WeaponReload",
              "S_BV_DryFire", "S_BV_ImpactGeneral", "S_BV_Footstep"]
    for name in sounds:
        path = ROOT + "/Audio/" + name
        obj = EAL.load_asset(path)
        check(obj is not None and isinstance(obj, unreal.SoundBase), "sound: " + path)

    for weapon in ("DA_VXR4", "DA_P17"):
        definition = EAL.load_asset(ROOT + "/Weapons/Definitions/" + weapon)
        check(definition is not None, "weapon definition: " + weapon)
        if definition is not None:
            for prop in ("fire_sound", "reload_sound", "dry_fire_sound", "impact_sound"):
                try:
                    value = definition.get_editor_property(prop)
                except Exception:
                    value = None
                check(value is not None, "{}.{} assigned".format(weapon, prop))

    player_bp = EAL.load_asset(ROOT + "/Characters/Player/BP_BVPlayerCharacter")
    check(player_bp is not None, "player blueprint loads")
    if player_bp is not None:
        cls = BEL.generated_class(player_bp)
        cdo = unreal.get_default_object(cls) if cls else None
        weapons = None
        if cdo is not None:
            try:
                candidates = cdo.get_components_by_class(unreal.BVWeaponComponent)
                weapons = candidates[0] if candidates else None
            except Exception as exc:
                log("WARN weapon component scan: {}".format(exc))
        check(weapons is not None, "player CDO has BVWeaponComponent")
        if weapons is not None:
            try:
                defs = list(weapons.get_editor_property("weapon_definitions") or [])
            except Exception:
                defs = []
            paths = [path_of(d) for d in defs]
            check(len(defs) >= 2 and paths[0].startswith(ROOT + "/Weapons/Definitions/DA_VXR4"),
                  "player loadout slot0 = DA_VXR4 ({})".format(paths[:1]))
            check(len(defs) >= 2 and paths[1].startswith(ROOT + "/Weapons/Definitions/DA_P17"),
                  "player loadout slot1 = DA_P17")

    range_path = ROOT + "/Maps/Development/L_TrainingRange"
    check(EAL.does_asset_exist(range_path), "training range map exists")
    check(EAL.does_asset_exist(ROOT + "/Maps/Development/L_PhysicsLab"),
          "physics lab map still exists (regression)")

    for native in ("BVTrainingTarget", "BVWeaponBase", "BVImpactFlashActor"):
        cls = unreal.load_class(None, "/Script/BlackVeil." + native)
        check(cls is not None, "native class loads: " + native)


    # Real-texture coherence: when the texture pipeline ran, the imported
    # PolyHaven count must match the packages and core instances must use them.
    ph_count, proc_count = texture_folder_counts()
    log("TEXTURE_PACKAGES ph={} procedural={}".format(ph_count, proc_count))
    tex_report, tex_report_path = load_saved_json("BVTextureReport.json")
    if tex_report is not None:
        real_expected = int(tex_report.get("real_count", 0))
        check(ph_count >= real_expected,
              "PolyHaven texture packages present ({}/{}) report={}".format(
                  ph_count, real_expected, tex_report_path))
        if real_expected >= 36:
            for inst_name in ("MI_BV_ConcreteFloor", "MI_BV_ConcreteWall",
                              "MI_BV_CrateWood", "MI_BV_Rubber"):
                inst = EAL.load_asset(ROOT + "/Materials/Instances/" + inst_name)
                used = instance_texture(inst, "DiffuseMap") if inst is not None else None
                check(bool(used) and "T_BV_PH_" in used,
                      "{} uses real PolyHaven diffuse ({})".format(inst_name, used))
    else:
        check(ph_count >= 36 or proc_count >= 12,
              "texture packages present (ph={}, procedural={}); run ImportTextures for the full PH check".format(
                  ph_count, proc_count))

    range_report, _range_path = load_saved_json("BVTrainingRangeReport.json")
    if range_report is not None:
        check(range_report.get("status") == "ok",
              "training range report ok ({})".format(range_report.get("status")))
    char_report, _char_path = load_saved_json("BVCharacterConfigReport.json")
    if char_report is not None:
        check(char_report.get("status") in ("skeletal", "proxy_only"),
              "character config report status={}".format(char_report.get("status")))

    passed = sum(1 for ok, _ in CHECKS if ok)
    failed = [msg for ok, msg in CHECKS if not ok]
    log("BV_VISUAL_PASS={}".format(passed))
    log("BV_VISUAL_FAIL={}".format(len(failed)))

    saved_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    report = {
        "engine": version,
        "checks_passed": passed,
        "checks_failed": len(failed),
        "failures": failed,
        "details": [{"check": msg, "ok": ok} for ok, msg in CHECKS],
    }
    os.makedirs(saved_dir, exist_ok=True)
    with open(os.path.join(saved_dir, "BVVisualReport.json"), "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=2, ensure_ascii=False)
    log("REPORT=Saved/BVVisualReport.json")

    if failed:
        raise RuntimeError("BV visual verification failed: {}".format(failed[:5]))
    log("FINISHED=VERIFY")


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


run(_requested_mode("VERIFY"))
