"""BLACK VEIL - UE 5.4 range character configuration (Phase 018, session 002).

For each BVTestCharacter dummy in L_TrainingRange:
  * if a mounted engine mannequin SkeletalMesh exists (checked with
    does_asset_exist, never by loading missing paths), assign mesh +
    PhysicsAsset + AnimBP when present, and REMOVE the geometric proxy
    parts so nothing is duplicated;
  * otherwise keep the visible geometric proxy training figures built by
    bv_generate_training_range.py (clearly non-skeletal) and report
    status "proxy_only" honestly instead of faking a skeletal character.

Modes: CONFIGURE (default), VERIFY. Writes Saved/BVCharacterConfigReport.json.
"""
import datetime
import hashlib
import json
import os
import unreal

ROOT = "/Game/BlackVeil"
RANGE_PATH = ROOT + "/Maps/Development/L_TrainingRange"
EAL = unreal.EditorAssetLibrary
LEVELS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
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
ABP_CANDIDATES = [
    "/Engine/Characters/Mannequins/Animations/ABP_Mannequin",
    "/Engine/Characters/Mannequins/Anims/ABP_Mannequin",
    "/Engine/Characters/Mannequins/Animations/ABP_Manny",
]


def log(message):
    unreal.log("[BV_CHARACTERS] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def asset_exists_soft(path):
    candidates = [path]
    tail = path.rsplit("/", 1)[-1]
    if "." in tail:
        candidates.append(path.rsplit(".", 1)[0])
    for candidate in candidates:
        try:
            if EAL.does_asset_exist(candidate):
                return True
        except Exception as exc:
            log("WARN does_asset_exist {}: {}".format(candidate, exc))
            return False
    return False


def find_first_existing(paths):
    for path in paths:
        if asset_exists_soft(path):
            obj = EAL.load_asset(path)
            if obj is not None:
                return obj, path
    return None, None


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 256), b""):
            digest.update(chunk)
    return digest.hexdigest()


def script_sha256():
    try:
        candidate = os.path.abspath(__file__)
        if os.path.isfile(candidate):
            return sha256_file(candidate)
    except Exception:
        pass
    return ""


def write_report(payload):
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    path = os.path.join(saved, "BVCharacterConfigReport.json")
    payload = dict(payload)
    payload["script_sha256"] = script_sha256()
    payload["written_at"] = datetime.datetime.now().isoformat()
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2, ensure_ascii=False)
    log("CHARACTER_REPORT=" + path + " status=" + str(payload.get("status")))
    return path


def load_range():
    require(asset_exists_soft(RANGE_PATH), "Training range missing: " + RANGE_PATH)
    require(LEVELS.load_level(RANGE_PATH), "Could not load training range")
    world = EDITOR.get_editor_world()
    require(world is not None, "Editor world unavailable")
    return world


def collect(world):
    test_cls = unreal.load_class(None, "/Script/BlackVeil.BVTestCharacter")
    require(test_cls is not None, "BVTestCharacter class unavailable")
    dummies = unreal.GameplayStatics.get_all_actors_of_class(world, test_cls)
    proxies = []
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if "_Proxy_" in actor.get_actor_label():
            proxies.append(actor)
    return dummies, proxies


def comp_skeletal_mesh(comp):
    try:
        return comp.get_editor_property("skeletal_mesh")
    except Exception:
        try:
            return comp.skeletal_mesh
        except Exception:
            return None


def run(mode):
    require(mode in ("CONFIGURE", "VERIFY"), "Invalid characters mode: " + mode)
    version = unreal.SystemLibrary.get_engine_version()
    log("ENGINE=" + version)
    log("MODE=" + mode)
    mesh, mesh_path = find_first_existing(SK_CANDIDATES)
    physics, pa_path = find_first_existing(PA_CANDIDATES)
    abp, abp_path = find_first_existing(ABP_CANDIDATES)
    log("CANDIDATES skeletal={} physics={} animbp={}".format(mesh_path, pa_path, abp_path))

    world = load_range()
    dummies, proxies = collect(world)
    log("DUMMIES={} PROXY_PARTS={}".format(len(dummies), len(proxies)))
    require(len(dummies) >= 1, "No BVTestCharacter dummies in range")

    details = []
    if mode == "CONFIGURE":
        if mesh is not None:
            for actor in dummies:
                label = actor.get_actor_label()
                comp = actor.get_component_by_class(unreal.SkeletalMeshComponent)
                require(comp is not None, "No skeletal component on " + label)
                comp.set_skeletal_mesh(mesh)
                if physics is not None:
                    try:
                        comp.set_editor_property("physics_asset_override", physics)
                    except Exception as exc:
                        log("WARN physics_asset_override {}: {}".format(label, exc))
                if abp is not None and isinstance(abp, unreal.AnimBlueprint):
                    try:
                        comp.set_editor_property(
                            "animation_mode", unreal.AnimationMode.ANIMATION_BLUEPRINT)
                        gen = unreal.BlueprintEditorLibrary.generated_class(abp)
                        if gen is not None:
                            comp.set_editor_property("anim_class", gen)
                    except Exception as exc:
                        log("WARN anim bp {}: {}".format(label, exc))
                details.append({"label": label, "skeletal_mesh": mesh_path,
                                "physics_asset": pa_path, "anim_bp": abp_path})
            removed = 0
            for proxy in proxies:
                try:
                    if ACTORS.destroy_actor(proxy):
                        removed += 1
                except Exception as exc:
                    log("WARN proxy removal {}: {}".format(proxy.get_actor_label(), exc))
            log("PROXY_PARTS_REMOVED={}".format(removed))
            require(LEVELS.save_current_level(), "Could not save range after skeletal configure")
            write_report({"engine": version, "mode": mode, "status": "skeletal",
                          "skeletal_mesh": mesh_path, "physics_asset": pa_path,
                          "anim_bp": abp_path, "dummies": details,
                          "proxy_parts_removed": removed})
        else:
            require(proxies, "No skeletal mannequin mounted AND no proxy figures in range "
                             "(rerun GenerateTrainingRange)")
            for actor in dummies:
                details.append({"label": actor.get_actor_label(), "skeletal_mesh": None,
                                "proxy_parts": len(proxies)})
            write_report({"engine": version, "mode": mode, "status": "proxy_only",
                          "skeletal_mesh": None, "dummies": details})
            log("CHARACTERS_PROXY_ONLY (visible geometric figures; not skeletal)")
    else:
        for actor in dummies:
            label = actor.get_actor_label()
            comp = actor.get_component_by_class(unreal.SkeletalMeshComponent)
            assigned = comp_skeletal_mesh(comp) if comp is not None else None
            has_proxy = any(p.get_actor_label().startswith(label + "_Proxy_") for p in proxies)
            require(assigned is not None or has_proxy,
                    "{} has neither skeletal mesh nor proxy figure".format(label))
            details.append({"label": label,
                            "skeletal_mesh": assigned.get_path_name() if assigned else None,
                            "has_proxy": has_proxy})
        status = "skeletal" if mesh is not None else "proxy_only"
        write_report({"engine": version, "mode": mode, "status": status, "dummies": details})
        log("CHARACTERS_VERIFY_OK status={}".format(status))
    log("FINISHED=" + mode)


def _requested_mode(default):
    try:
        cmd = unreal.SystemLibrary.get_command_line()
    except Exception:
        cmd = ""
    for token in ("CONFIGURE", "VERIFY"):
        if token in cmd:
            return token
    return default


run(_requested_mode("CONFIGURE"))
