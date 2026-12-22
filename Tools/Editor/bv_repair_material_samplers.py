"""BLACK VEIL - repair master-material normal samplers in place (HOTFIX 022).

M_BV_MasterSurface failed to compile with:
  "Sampler type is Normal, should be Color for DefaultTexture"
because its NormalMap texture-sample parameter had sampler type Normal
but NO default texture. This script fixes the already-generated master
.uassets WITHOUT touching instances:

  1. Ensures a neutral normal texture exists
     (/Game/BlackVeil/Textures/T_BV_FlatNormal, RGB 128,128,255,
     TC_NORMALMAP, sRGB off), importing a tiny generated PNG if needed.
  2. For each master material that exists, every texture-sample
     parameter named "NormalMap" (or already using a Normal sampler)
     gets that texture as its default and sampler type Normal.
  3. Recompiles and saves the master. MI_BV_* instances are untouched:
     they keep overriding parameters (including real normal maps).

Run in the editor Python console (exec this file) or via
UnrealEditor-Cmd -run=pythonscript. Safe to re-run: idempotent.
"""
import os
import struct
import zlib

import unreal

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary

MAT_DIR = "/Game/BlackVeil/Materials"
MASTER_DIR = MAT_DIR + "/Masters"
TEX_DIR = "/Game/BlackVeil/Textures"
FLAT_NORMAL_NAME = "T_BV_FlatNormal"
FLAT_NORMAL_PATH = TEX_DIR + "/" + FLAT_NORMAL_NAME

FAILURES = []


def log(message):
    unreal.log("[BV_REPAIR_SAMPLERS] " + str(message))


def project_path(*parts):
    base = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    return os.path.join(base, *parts)


def write_flat_normal_png(path):
    """4x4 RGB (128,128,255) PNG via stdlib only (no PIL in editor python)."""
    width = height = 4
    raw = b"".join(b"\x00" + bytes((128, 128, 255)) * width for _ in range(height))

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data
                + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as handle:
        handle.write(png)


def ensure_flat_normal_texture():
    existing = EAL.load_asset(FLAT_NORMAL_PATH)
    if existing is not None:
        return existing
    src = project_path("Tools", "Assets", "Generated", "Textures", "bv_flat_normal.png")
    os.makedirs(os.path.dirname(src), exist_ok=True)
    write_flat_normal_png(src)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", TEX_DIR)
    task.set_editor_property("destination_name", FLAT_NORMAL_NAME)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    task.set_editor_property("automated", True)
    TOOLS.import_asset_tasks([task])

    tex = EAL.load_asset(FLAT_NORMAL_PATH)
    if tex is None:
        raise RuntimeError("flat normal texture import produced no asset")
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings",
                            unreal.TextureCompressionSettings.TC_NORMALMAP)
    EAL.save_loaded_asset(tex, False)
    log("FLAT_NORMAL_CREATED=" + FLAT_NORMAL_PATH)
    return tex


def normal_sampler_value():
    value = getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_NORMAL", None)
    if value is None:
        value = getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_NORMALS", None)
    return value


def get_expressions(material):
    """Material expressions across API variants (5.4 primary, fallback)."""
    try:
        return list(MEL.get_material_expressions(material))
    except Exception:
        try:
            collection = material.get_editor_property("expression_collection")
            return list(collection.get_editor_property("expressions"))
        except Exception as exc:
            log("WARN could not enumerate expressions: {}".format(exc))
            return []


def repair_master(path, flat_normal):
    if not EAL.does_asset_exist(path):
        log("SKIP missing master: " + path)
        return 0
    material = EAL.load_asset(path)
    if material is None:
        FAILURES.append("load failed: " + path)
        return 0

    normal_value = normal_sampler_value()
    fixes = 0
    for expr in get_expressions(material):
        if not isinstance(expr, unreal.MaterialExpressionTextureSampleParameter2D):
            continue
        try:
            param_name = str(expr.get_editor_property("parameter_name"))
        except Exception:
            param_name = ""
        try:
            sampler = expr.get_editor_property("sampler_type")
        except Exception:
            sampler = None
        is_normal = (param_name == "NormalMap"
                     or (normal_value is not None and sampler == normal_value))
        if not is_normal:
            continue
        expr.set_editor_property("texture", flat_normal)
        if normal_value is not None:
            expr.set_editor_property("sampler_type", normal_value)
        fixes += 1
        log("FIXED {} param={}".format(path, param_name or "?"))

    if fixes:
        MEL.recompile_material(material)
        if not EAL.save_loaded_asset(material, False):
            FAILURES.append("save failed: " + path)
    log("MASTER {} fixes={}".format(path, fixes))
    return fixes


def main():
    flat_normal = ensure_flat_normal_texture()
    targets = [MASTER_DIR + "/M_BV_MasterSurface",
               MASTER_DIR + "/M_BV_MasterGlass",
               MASTER_DIR + "/M_BV_MasterEmissive"]
    total = 0
    for path in targets:
        total += repair_master(path, flat_normal)
    if FAILURES:
        log("RESULT=FAILURES {} total_fixes={}".format(FAILURES, total))
    else:
        log("RESULT=OK total_fixes={} (instances untouched)".format(total))


try:
    main()
except Exception as exc:  # keep the editor console alive, report clearly
    log("RESULT=ERROR {}: {}".format(type(exc).__name__, exc))
