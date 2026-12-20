"""BLACK VEIL - UE 5.4 real texture import (Phase 015, session 002).

Imports the licence-verified PolyHaven files already present in a local
cache (BV_ASSET_CACHE, else %LOCALAPPDATA%\\BlackVeilAssetCache, else the
orchestrator-staged Tools/Assets/Downloads) as differentiated assets:

    T_BV_PH_<Set>_D   (diffuse,  sRGB on)
    T_BV_PH_<Set>_N   (normal DX, sRGB off, normal-map compression)
    T_BV_PH_<Set>_R   (roughness, sRGB off)

The offline procedural PNGs are imported afterwards under their classic
T_BV_* names as fallback. -SkipDownloads on the orchestrator must never
skip this step: it means "do not download", not "ignore the cache".

Modes: IMPORT (default), VERIFY. Writes Saved/BVTextureReport.json with
per-file SHA256 + this script's own hash (used by -Resume fingerprints).
"""
import datetime
import hashlib
import json
import os
import re
import unreal

ROOT = "/Game/BlackVeil"
TEX_DIR = ROOT + "/Textures"
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()

KNOWN_SETS = {
    "concrete_floor": "ConcreteFloor",
    "concrete_wall_006": "ConcreteWall006",
    "concrete_wall": "ConcreteWall",
    "asphalt_01": "Asphalt01",
    "asphalt": "Asphalt",
    "gravel": "Gravel",
    "blue_metal_plate": "BlueMetalPlate",
    "painted_metal_shutter": "PaintedMetalShutter",
    "oak_wood_planks": "OakWoodPlanks",
    "wood_planks": "WoodPlanks",
    "dark_wood": "DarkWood",
    "painted_plaster_wall": "PaintedPlasterWall",
    "plaster_wall": "PlasterWall",
    "rubber_tiles": "RubberTiles",
    "rubber_dark": "RubberDark",
    "quatrefoil_jacquard_fabric": "QuatrefoilFabric",
    "fabric_dark": "FabricDark",
    "marble_01": "Marble01",
    "marble_dark": "MarbleDark",
    "metal_plate": "MetalPlate",
    "corrugated_metal": "CorrugatedMetal",
}

SUFFIX = {"diffuse": "D", "normal": "N", "roughness": "R"}


def log(message):
    unreal.log("[BV_TEX] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def project_path(*parts):
    base = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    return os.path.join(base, *parts)


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 256), b""):
            digest.update(chunk)
    return digest.hexdigest()


def self_script_path():
    try:
        candidate = os.path.abspath(__file__)
        if os.path.isfile(candidate):
            return candidate
    except Exception:
        pass
    return project_path("Tools", "Editor", "bv_import_textures.py")


def safe_call(label, fn):
    try:
        return fn()
    except Exception as exc:
        log("WARN {}: {}".format(label, exc))
        return None


def classify_map(filename):
    lower = filename.lower()
    if "nor_dx" in lower or "nor_gl" in lower or "_nor" in lower or "_n." in lower:
        return "normal"
    if "rough" in lower:
        return "roughness"
    if "diff" in lower or "albedo" in lower or "basecolor" in lower or "_col" in lower:
        return "diffuse"
    return None


def display_set(dir_name):
    key = dir_name.strip().lower()
    if key in KNOWN_SETS:
        return KNOWN_SETS[key]
    cleaned = re.sub(r"[^0-9a-zA-Z]+", " ", key).title().replace(" ", "")
    return cleaned or "Unknown"


def resolution_token(filename):
    match = re.search(r"(1k|2k|4k|8k)", filename.lower())
    return match.group(1) if match else "unknown"


def candidate_roots():
    roots = []
    env_cache = os.environ.get("BV_ASSET_CACHE")
    if env_cache:
        roots.append(("env_cache", env_cache))
    local = os.environ.get("LOCALAPPDATA")
    if local:
        roots.append(("localappdata", os.path.join(local, "BlackVeilAssetCache")))
    roots.append(("staged_downloads", project_path("Tools", "Assets", "Downloads")))
    roots.append(("repo_cache", project_path("Tools", "Assets", "cache", "downloads")))
    # De-duplicate while preserving priority order.
    seen = set()
    unique = []
    for name, path in roots:
        normalized = os.path.normpath(path).lower()
        if normalized not in seen:
            seen.add(normalized)
            unique.append((name, path))
    return unique


def scan_real_sources():
    """Return {(set_name, map): path} preferring earlier roots."""
    found = {}
    for root_name, root_path in candidate_roots():
        if not os.path.isdir(root_path):
            log("CACHE_ROOT {} {} exists=False".format(root_name, root_path))
            continue
        log("CACHE_ROOT {} {}".format(root_name, root_path))
        subdirs = []
        for entry in sorted(os.listdir(root_path)):
            full = os.path.join(root_path, entry)
            if os.path.isdir(full):
                subdirs.append((entry, full))
        # Files directly under the root (set derived from filename prefix).
        root_files = [f for f in sorted(os.listdir(root_path))
                      if os.path.isfile(os.path.join(root_path, f))]
        for filename in root_files:
            map_name = classify_map(filename)
            if map_name and filename.lower().endswith((".jpg", ".jpeg", ".png")):
                set_name = display_set(os.path.splitext(filename)[0].rsplit("_", 3)[0])
                found.setdefault((set_name, map_name), os.path.join(root_path, filename))
        for dir_name, dir_path in subdirs:
            set_name = display_set(dir_name)
            for filename in sorted(os.listdir(dir_path)):
                full = os.path.join(dir_path, filename)
                if not os.path.isfile(full) or not filename.lower().endswith((".jpg", ".jpeg", ".png")):
                    continue
                map_name = classify_map(filename)
                if map_name:
                    found.setdefault((set_name, map_name), full)
    return found


def scan_procedural_sources():
    proc_dir = project_path("Tools", "Assets", "Generated", "Textures")
    found = {}
    if os.path.isdir(proc_dir):
        for filename in sorted(os.listdir(proc_dir)):
            if filename.lower().endswith(".png"):
                found[os.path.splitext(filename)[0]] = os.path.join(proc_dir, filename)
    return found


def configure_texture(tex, map_name, dest_name):
    def _configure():
        is_normal = map_name == "normal"
        is_rough = map_name == "roughness"
        tex.set_editor_property("srgb", map_name == "diffuse")
        settings = unreal.TextureCompressionSettings
        if is_normal:
            compression = getattr(settings, "TC_NORMALMAP", settings.TC_DEFAULT)
        elif is_rough:
            compression = (getattr(settings, "TC_MASKS", None)
                           or getattr(settings, "TC_GRAYSCALE", None)
                           or settings.TC_DEFAULT)
        else:
            compression = settings.TC_DEFAULT
        tex.set_editor_property("compression_settings", compression)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    safe_call("configure " + dest_name, _configure)


def import_one(src_path, dest_name, map_name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src_path)
    task.set_editor_property("destination_path", TEX_DIR)
    task.set_editor_property("destination_name", dest_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    task.set_editor_property("automated", True)
    TOOLS.import_asset_tasks([task])
    dest_path = TEX_DIR + "/" + dest_name
    tex = EAL.load_asset(dest_path) if EAL.does_asset_exist(dest_path) else None
    if tex is None:
        log("WARN import produced no asset for " + src_path)
        return None
    configure_texture(tex, map_name, dest_name)
    require(EAL.save_loaded_asset(tex, False), "save texture " + dest_path)
    log("TEXTURE_IMPORTED={} map={} res={} src={}".format(
        dest_path, map_name, resolution_token(os.path.basename(src_path)), src_path))
    return tex


def report_path():
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    return os.path.join(saved, "BVTextureReport.json")


def write_report(entries, procedural_entries):
    script_file = self_script_path()
    payload = {
        "engine": unreal.SystemLibrary.get_engine_version(),
        "generated_at": datetime.datetime.now().isoformat(),
        "script": "Tools/Editor/bv_import_textures.py",
        "script_sha256": sha256_file(script_file) if os.path.isfile(script_file) else "",
        "real_count": len(entries),
        "procedural_count": len(procedural_entries),
        "entries": entries,
        "procedural_entries": procedural_entries,
    }
    path = report_path()
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2, ensure_ascii=False)
    log("TEXTURE_REPORT=" + path)
    return payload


def run(mode):
    require(mode in ("IMPORT", "VERIFY"), "Invalid texture mode: " + mode)
    version = unreal.SystemLibrary.get_engine_version()
    log("ENGINE=" + version)
    log("MODE=" + mode)
    if not EAL.does_directory_exist(TEX_DIR):
        require(EAL.make_directory(TEX_DIR), "Could not create texture directory")

    real_sources = scan_real_sources()
    procedural_sources = scan_procedural_sources()
    log("REAL_SOURCES_FOUND={} PROCEDURAL_SOURCES={}".format(len(real_sources), len(procedural_sources)))

    if mode == "VERIFY":
        missing = []
        for (set_name, map_name), _src in sorted(real_sources.items()):
            dest = TEX_DIR + "/T_BV_PH_{}_{}".format(set_name, SUFFIX[map_name])
            if not EAL.does_asset_exist(dest):
                missing.append(dest)
        require(not missing, "Missing imported PolyHaven textures: {}".format(missing[:6]))
        log("TEXTURES_VERIFY_OK real={} procedural_sources={}".format(len(real_sources), len(procedural_sources)))
        log("FINISHED=VERIFY")
        return

    entries = []
    inputs = {}
    for (set_name, map_name), src in sorted(real_sources.items()):
        if set_name == "Procedural":
            continue
        dest_name = "T_BV_PH_{}_{}".format(set_name, SUFFIX[map_name])
        tex = import_one(src, dest_name, map_name)
        if tex is None:
            continue
        digest = sha256_file(src)
        inputs[dest_name] = digest
        entries.append({
            "set": set_name, "map": map_name, "source_file": src,
            "sha256": digest, "size": os.path.getsize(src),
            "resolution": resolution_token(os.path.basename(src)),
            "unreal_path": TEX_DIR + "/" + dest_name, "source_kind": "polyhaven_cc0",
        })

    procedural_entries = []
    for dest_name, src in sorted(procedural_sources.items()):
        is_normal = dest_name.endswith("_N")
        map_name = "normal" if is_normal else "diffuse"
        tex = import_one(src, dest_name, map_name)
        if tex is None:
            continue
        procedural_entries.append({
            "set": "Procedural", "map": map_name, "source_file": src,
            "sha256": sha256_file(src), "size": os.path.getsize(src),
            "resolution": "512", "unreal_path": TEX_DIR + "/" + dest_name,
            "source_kind": "procedural_project",
        })

    write_report(entries, procedural_entries)
    log("TEXTURES_REAL_IMPORTED={}".format(len(entries)))
    log("TEXTURES_PROCEDURAL_IMPORTED={}".format(len(procedural_entries)))
    log("FINISHED=IMPORT")


def _requested_mode(default):
    try:
        cmd = unreal.SystemLibrary.get_command_line()
    except Exception:
        cmd = ""
    for token in ("VERIFY", "IMPORT"):
        if token in cmd:
            return token
    return default


run(_requested_mode("IMPORT"))
