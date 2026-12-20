"""BLACK VEIL - UE 5.4 character asset discovery (Phase 018, session 002).

Read-only. Determines which mannequin-family assets are actually usable:
  1. mounted assets checked with does_asset_exist (never load_asset first,
     so missing optional assets produce no LogUObjectGlobals errors);
  2. on-disk Templates/FeaturePacks under the engine directory (these are
     NOT mounted as /Engine/... until imported, and are reported as such).
Writes Saved/BVCharacterDiscovery.json. No engine file is modified and no
Epic asset is copied into the project by this script.
"""
import json
import os
import unreal

EAL = unreal.EditorAssetLibrary

CANDIDATES = {
    "skeletal_mesh": [
        "/Engine/Characters/Mannequins/Meshes/SK_Mannequin",
        "/Engine/Characters/Mannequins/Meshes/SK_Manny_Simple",
        "/Engine/Characters/Mannequins/Meshes/SK_Quinn_Simple",
        "/Engine/Characters/Mannequins/Meshes/SK_Manny",
        "/Engine/Characters/Mannequins/Meshes/SK_Quinn",
    ],
    "physics_asset": [
        "/Engine/Characters/Mannequins/Meshes/PA_Mannequin",
        "/Engine/Characters/Mannequins/Meshes/PA_Manny_Simple",
        "/Engine/Characters/Mannequins/Meshes/PA_Quinn_Simple",
        "/Engine/Characters/Mannequins/Meshes/PA_Manny",
        "/Engine/Characters/Mannequins/Meshes/PA_Quinn",
    ],
    "anim_blueprint": [
        "/Engine/Characters/Mannequins/Animations/ABP_Mannequin",
        "/Engine/Characters/Mannequins/Anims/ABP_Mannequin",
        "/Engine/Characters/Mannequins/Animations/ABP_Manny",
    ],
}

KEYWORDS = ("manny", "quinn", "mannequin")


def log(message):
    unreal.log("[BV_DISCOVER] " + str(message))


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


def scan_engine_templates(engine_dir):
    found = []
    for sub in ("Templates", "FeaturePacks"):
        base = os.path.join(engine_dir, sub)
        if not os.path.isdir(base):
            log("TEMPLATE_DIR_MISSING " + base)
            continue
        for dirpath, _dirnames, filenames in os.walk(base):
            for filename in filenames:
                lower = filename.lower()
                if not lower.endswith(".uasset"):
                    continue
                if any(word in lower for word in KEYWORDS) and (
                        lower.startswith(("sk_", "pa_", "abp_"))
                        or "mannequin" in lower or "manny" in lower or "quinn" in lower):
                    rel = os.path.relpath(os.path.join(dirpath, filename), engine_dir)
                    found.append(rel.replace(os.sep, "/"))
                    if len(found) >= 300:
                        return found
    return found


def run(mode):
    version = unreal.SystemLibrary.get_engine_version()
    log("ENGINE=" + version)
    log("MODE=" + mode)

    mounted = {}
    for category, paths in CANDIDATES.items():
        mounted[category] = [p for p in paths if asset_exists_soft(p)]
        log("{} mounted={}".format(category, mounted[category]))

    try:
        engine_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.engine_dir())
    except Exception as exc:
        engine_dir = ""
        log("WARN engine_dir: {}".format(exc))
    template_files = scan_engine_templates(engine_dir) if engine_dir else []
    log("TEMPLATE_FILES={} sample={}".format(len(template_files), template_files[:5]))

    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    os.makedirs(saved, exist_ok=True)
    report = {
        "engine": version, "engine_dir": engine_dir,
        "mounted_assets": mounted,
        "usable_skeletal": bool(mounted["skeletal_mesh"]),
        "template_files": template_files,
        "note": "Template/FeaturePack files are on-disk sources only; they are not "
                "mounted as /Engine assets until imported through official UE tools.",
    }
    path = os.path.join(saved, "BVCharacterDiscovery.json")
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=2, ensure_ascii=False)
    log("DISCOVERY_REPORT=" + path)
    log("FINISHED=DISCOVER")


def _requested_mode(default):
    try:
        cmd = unreal.SystemLibrary.get_command_line()
    except Exception:
        cmd = ""
    if "DISCOVER" in cmd:
        return "DISCOVER"
    return default


run(_requested_mode("DISCOVER"))
