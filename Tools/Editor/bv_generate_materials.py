"""BLACK VEIL - UE 5.4 material library generation (Phase 015).

Creates master materials (surface with named parameters, glass, emissive)
and the MI_BV_* instance library under /Game/BlackVeil/Materials/.
Textures imported first (in order of preference):
  1. CC0 downloads copied by the orchestrator into Tools/Assets/Downloads/
  2. Offline procedural PNGs from Tools/Assets/Generated/Textures/
All graph connections are guarded: a failed optional connection logs a
warning and leaves a usable flat material instead of aborting the run.
Modes: UPSERT (default, recreates only BV-generated paths), VERIFY.
"""
import datetime
import hashlib
import json
import os
import struct
import zlib
import unreal

ROOT = "/Game/BlackVeil"
MAT_DIR = ROOT + "/Materials"
MASTER_DIR = MAT_DIR + "/Masters"
INST_DIR = MAT_DIR + "/Instances"
TEX_DIR = ROOT + "/Textures"

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary

FAILURES = []
INSTANCE_REPORT = []


def log(message):
    unreal.log("[BV_MATERIALS] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def project_path(*parts):
    base = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    return os.path.join(base, *parts)


def delete_if_exists(path):
    if EAL.does_asset_exist(path):
        require(EAL.delete_asset(path), "Could not delete existing generated asset: " + path)
        log("REPLACED=" + path)


def create_asset(folder, name, cls, factory):
    if not EAL.does_directory_exist(folder):
        require(EAL.make_directory(folder), "Could not create directory: " + folder)
    obj = TOOLS.create_asset(name, folder, cls, factory)
    require(obj is not None, "create_asset failed: " + folder + "/" + name)
    return obj


def safe_call(label, fn):
    try:
        return fn()
    except Exception as exc:
        log("WARN {}: {}".format(label, exc))
        FAILURES.append("{}: {}".format(label, exc))
        return None


def import_texture_file(src_path, dest_name, is_normal):
    if not os.path.isfile(src_path):
        return None
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src_path)
    task.set_editor_property("destination_path", TEX_DIR)
    task.set_editor_property("destination_name", dest_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    task.set_editor_property("automated", True)
    TOOLS.import_asset_tasks([task])
    path = TEX_DIR + "/" + dest_name
    tex = EAL.load_asset(path)
    if tex is None:
        log("WARN texture import produced no asset: " + src_path)
        return None
    def configure():
        tex.set_editor_property("srgb", not is_normal)
        tex.set_editor_property(
            "compression_settings",
            unreal.TextureCompressionSettings.TC_NORMALMAP if is_normal
            else unreal.TextureCompressionSettings.TC_DEFAULT,
        )
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    safe_call("configure texture " + dest_name, configure)
    log("TEXTURE_IMPORTED=" + path)
    return tex


FLAT_NORMAL_NAME = "T_BV_FlatNormal"


def _write_flat_normal_png(path):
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
    """Neutral normal texture (128,128,255 / TC_NORMALMAP).

    HOTFIX 022: a Normal sampler with NO default texture fails material
    compilation ("Sampler type is Normal, should be Color for
    DefaultTexture"). Every NormalMap parameter gets this as its
    default texture; instances still override it with real maps."""
    existing = EAL.load_asset(TEX_DIR + "/" + FLAT_NORMAL_NAME)
    if existing is not None:
        return existing
    src = project_path("Tools", "Assets", "Generated", "Textures", "bv_flat_normal.png")
    os.makedirs(os.path.dirname(src), exist_ok=True)
    _write_flat_normal_png(src)
    return import_texture_file(src, FLAT_NORMAL_NAME, True)


def import_all_textures():
    textures = {}
    # 1) CC0 downloads (copied by orchestrator): Downloads/<entry>/<id>_<map>_<res>.jpg
    downloads = project_path("Tools", "Assets", "Downloads")
    if os.path.isdir(downloads):
        for entry_name in sorted(os.listdir(downloads)):
            entry_dir = os.path.join(downloads, entry_name)
            if not os.path.isdir(entry_dir):
                continue
            for filename in sorted(os.listdir(entry_dir)):
                if not filename.lower().endswith((".jpg", ".png")):
                    continue
                lower = filename.lower()
                is_normal = "nor_" in lower or "_n." in lower
                stem = os.path.splitext(filename)[0].replace("-", "_").replace(".", "_")
                dest_name = "T_BV_" + stem
                tex = import_texture_file(
                    os.path.join(entry_dir, filename), dest_name, is_normal)
                if tex is not None:
                    textures[dest_name] = tex
    # 2) Procedural offline textures.
    proc_dir = project_path("Tools", "Assets", "Generated", "Textures")
    if os.path.isdir(proc_dir):
        for filename in sorted(os.listdir(proc_dir)):
            if not filename.endswith(".png"):
                continue
            dest_name = os.path.splitext(filename)[0]
            if dest_name in textures:
                continue
            is_normal = filename.endswith("_N.png")
            tex = import_texture_file(os.path.join(proc_dir, filename), dest_name, is_normal)
            if tex is not None:
                textures[dest_name] = tex
    log("TEXTURES_AVAILABLE={}".format(len(textures)))
    return textures


PH_SETS = [
    "ConcreteFloor", "ConcreteWall006", "Asphalt01", "Gravel", "BlueMetalPlate",
    "PaintedMetalShutter", "OakWoodPlanks", "DarkWood", "PaintedPlasterWall",
    "RubberTiles", "QuatrefoilFabric", "Marble01",
]
PROCEDURAL_TEXTURES = [
    "T_BV_ConcreteFloor", "T_BV_ConcreteFloor_N", "T_BV_ConcreteWall",
    "T_BV_ConcreteWall_N", "T_BV_MetalPlate", "T_BV_MetalPlate_N",
    "T_BV_WoodPlanks", "T_BV_WoodPlanks_N", "T_BV_Gravel", "T_BV_Gravel_N",
    "T_BV_Hazard", "T_BV_TargetFace",
]


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 256), b""):
            digest.update(chunk)
    return digest.hexdigest()


def saved_report_path(name):
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    return os.path.join(saved, name)


def load_existing_textures():
    """Load already-imported PH/procedural textures without re-importing."""
    textures = {}
    candidates = list(PROCEDURAL_TEXTURES)
    for set_name in PH_SETS:
        for suffix in ("D", "N", "R"):
            candidates.append("T_BV_PH_{}_{}".format(set_name, suffix))
    for name in candidates:
        path = TEX_DIR + "/" + name
        if EAL.does_asset_exist(path):
            tex = EAL.load_asset(path)
            if tex is not None:
                textures[name] = tex
    # Catch any other T_BV_PH_* package present in the texture folder.
    try:
        for package_path in EAL.list_assets(TEX_DIR, recursive=True, include_folder=False):
            short = str(package_path).rsplit("/", 1)[-1]
            if short.startswith("T_BV_PH_") and short not in textures:
                tex = EAL.load_asset(str(package_path))
                if tex is not None:
                    textures[short] = tex
    except Exception as exc:
        log("WARN texture registry scan: {}".format(exc))
    log("TEXTURES_EXISTING={} ph={}".format(
        len(textures), sum(1 for k in textures if k.startswith("T_BV_PH_"))))
    return textures


def get_or_import_textures():
    textures = load_existing_textures()
    ph_count = sum(1 for k in textures if k.startswith("T_BV_PH_"))
    if ph_count >= 36 or textures:
        return textures
    log("WARN no imported textures found; falling back to legacy in-script import")
    imported = import_all_textures()
    textures.update(imported)
    return textures


def expr(material, cls, x, y):
    return MEL.create_material_expression(material, cls, x, y)


def set_param_name(node, name):
    node.set_editor_property("parameter_name", name)


def connect(src, src_out, dst, dst_in, label):
    def _do():
        require(MEL.connect_material_expressions(src, src_out, dst, dst_in),
                "connect_material_expressions returned False")
    safe_call(label, _do)


def vector_param(material, name, value, x, y):
    node = expr(material, unreal.MaterialExpressionVectorParameter, x, y)
    set_param_name(node, name)
    node.set_editor_property("default_value", unreal.LinearColor(value[0], value[1], value[2], 1.0))
    return node


def scalar_param(material, name, value, x, y):
    node = expr(material, unreal.MaterialExpressionScalarParameter, x, y)
    set_param_name(node, name)
    node.set_editor_property("default_value", float(value))
    return node


def constant3(material, rgb, x, y):
    node = expr(material, unreal.MaterialExpressionConstant3Vector, x, y)
    node.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    return node


def texture_param(material, name, texture, x, y, normal=False):
    node = expr(material, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    set_param_name(node, name)
    if normal and texture is None:
        texture = ensure_flat_normal_texture()  # HOTFIX 022: valid TC_NORMALMAP default
    if texture is not None:
        node.set_editor_property("texture", texture)
    if normal:
        def set_sampler():
            sampler_type = getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_NORMAL", None) \
                or getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_NORMALS", None)
            if sampler_type is not None:
                node.set_editor_property("sampler_type", sampler_type)
        safe_call("normal sampler type " + name, set_sampler)
    return node


def build_master_surface():
    path = MASTER_DIR + "/M_BV_MasterSurface"
    delete_if_exists(path)
    factory = unreal.MaterialFactoryNew()
    mat = create_asset(MASTER_DIR, "M_BV_MasterSurface", unreal.Material, factory)

    base = vector_param(mat, "BaseColor", (0.5, 0.5, 0.5), -700, -220)
    rough = scalar_param(mat, "Roughness", 0.85, -700, -40)
    metal = scalar_param(mat, "Metallic", 0.0, -700, 40)
    uv_scale = scalar_param(mat, "UVScale", 1.0, -950, 260)
    normal_strength = scalar_param(mat, "NormalStrength", 0.0, -700, 160)
    use_diffuse = scalar_param(mat, "UseDiffuseTexture", 0.0, -700, 240)
    use_rough = scalar_param(mat, "UseRoughnessTexture", 0.0, -700, 330)

    texcoord = expr(mat, unreal.MaterialExpressionTextureCoordinate, -950, 340)
    uv_mult = expr(mat, unreal.MaterialExpressionMultiply, -790, 300)
    connect(texcoord, "", uv_mult, "A", "texcoord->uv_mult A")
    connect(uv_scale, "", uv_mult, "B", "uv_scale->uv_mult B")

    diffuse_tex = texture_param(mat, "DiffuseMap", None, -480, -220)
    normal_tex = texture_param(mat, "NormalMap", None, -480, 160, normal=True)
    rough_tex = texture_param(mat, "RoughnessMap", None, -480, 40)
    connect(uv_mult, "", diffuse_tex, "UVs", "uv->diffuse UVs")
    connect(uv_mult, "", normal_tex, "UVs", "uv->normal UVs")
    connect(uv_mult, "", rough_tex, "UVs", "uv->roughness UVs")

    flat_normal = constant3(mat, (0.0, 0.0, 1.0), -480, 330)
    lerp_normal = expr(mat, unreal.MaterialExpressionLinearInterpolate, -270, 160)
    connect(flat_normal, "", lerp_normal, "A", "flat normal -> lerp A")
    connect(normal_tex, "RGB", lerp_normal, "B", "normal tex -> lerp B")
    connect(normal_strength, "", lerp_normal, "Alpha", "normal strength -> lerp Alpha")

    # Tint the diffuse map by BaseColor so instances can darken CC0 maps
    # (e.g. blue metal plate) instead of replacing the colour outright.
    tinted = expr(mat, unreal.MaterialExpressionMultiply, -380, -220)
    connect(base, "", tinted, "A", "base -> tint A")
    connect(diffuse_tex, "RGB", tinted, "B", "diffuse -> tint B")
    lerp_diffuse = expr(mat, unreal.MaterialExpressionLinearInterpolate, -270, -220)
    connect(base, "", lerp_diffuse, "A", "base color -> diffuse lerp A")
    connect(tinted, "", lerp_diffuse, "B", "tinted diffuse -> diffuse lerp B")
    connect(use_diffuse, "", lerp_diffuse, "Alpha", "use diffuse -> lerp Alpha")

    # Roughness: real map (R channel) when UseRoughnessTexture=1, otherwise
    # the scalar Roughness parameter. Both paths stay valid with subsets.
    lerp_rough = expr(mat, unreal.MaterialExpressionLinearInterpolate, -270, -40)
    connect(rough, "", lerp_rough, "A", "rough scalar -> lerp A")
    connect(rough_tex, "R", lerp_rough, "B", "rough tex R -> lerp B")
    connect(use_rough, "", lerp_rough, "Alpha", "use rough -> lerp Alpha")

    def finish():
        require(MEL.connect_material_property(lerp_diffuse, "", unreal.MaterialProperty.MP_BASE_COLOR), "base color connect")
        require(MEL.connect_material_property(lerp_normal, "", unreal.MaterialProperty.MP_NORMAL), "normal connect")
        require(MEL.connect_material_property(lerp_rough, "", unreal.MaterialProperty.MP_ROUGHNESS), "roughness connect")
        require(MEL.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC), "metallic connect")
        MEL.recompile_material(mat)
    safe_call("finish MasterSurface", finish)
    require(EAL.save_loaded_asset(mat, False), "save MasterSurface")
    log("MASTER=M_BV_MasterSurface")
    return mat


def build_master_glass():
    path = MASTER_DIR + "/M_BV_MasterGlass"
    delete_if_exists(path)
    factory = unreal.MaterialFactoryNew()
    mat = create_asset(MASTER_DIR, "M_BV_MasterGlass", unreal.Material, factory)
    safe_call("glass blend mode", lambda: mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT))
    safe_call("glass two sided", lambda: mat.set_editor_property("two_sided", True))
    base = vector_param(mat, "BaseColor", (0.55, 0.65, 0.68), -500, -120)
    opacity = scalar_param(mat, "Opacity", 0.18, -500, 0)
    rough = scalar_param(mat, "Roughness", 0.06, -500, 80)

    def finish():
        require(MEL.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR), "glass base")
        require(MEL.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY), "glass opacity")
        require(MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS), "glass rough")
        MEL.recompile_material(mat)
    safe_call("finish MasterGlass", finish)
    require(EAL.save_loaded_asset(mat, False), "save MasterGlass")
    log("MASTER=M_BV_MasterGlass")
    return mat


def build_master_emissive():
    path = MASTER_DIR + "/M_BV_MasterEmissive"
    delete_if_exists(path)
    factory = unreal.MaterialFactoryNew()
    mat = create_asset(MASTER_DIR, "M_BV_MasterEmissive", unreal.Material, factory)
    emissive = vector_param(mat, "EmissiveColor", (1.0, 1.0, 1.0), -500, -80)
    black = constant3(mat, (0.0, 0.0, 0.0), -500, 60)

    def finish():
        require(MEL.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR), "emissive connect")
        require(MEL.connect_material_property(black, "", unreal.MaterialProperty.MP_BASE_COLOR), "emissive base")
        MEL.recompile_material(mat)
    safe_call("finish MasterEmissive", finish)
    require(EAL.save_loaded_asset(mat, False), "save MasterEmissive")
    log("MASTER=M_BV_MasterEmissive")
    return mat


def create_instance(name, master, vectors=None, scalars=None, textures=None):
    path = INST_DIR + "/" + name
    delete_if_exists(path)
    factory = unreal.MaterialInstanceConstantFactoryNew()
    # BLACK VEIL 012C: assign parent after creation.
    inst = create_asset(INST_DIR, name, unreal.MaterialInstanceConstant, factory)
    require(inst is not None, 'Missing instance: ' + name)
    MEL.set_material_instance_parent(inst, master)
    assigned_parent = inst.get_editor_property('parent')
    require(assigned_parent is not None, 'Missing parent: ' + name)
    require(assigned_parent.get_path_name() == master.get_path_name(),
            'Wrong material parent: ' + name)

    def apply():
        for param, value in (vectors or {}).items():
            MEL.set_material_instance_vector_parameter_value(
                inst, param, unreal.LinearColor(value[0], value[1], value[2], 1.0))
        for param, value in (scalars or {}).items():
            MEL.set_material_instance_scalar_parameter_value(inst, param, float(value))
        for param, tex in (textures or {}).items():
            if tex is not None:
                MEL.set_material_instance_texture_parameter_value(inst, param, tex)
    safe_call("instance params " + name, apply)
    tex_paths = {}
    for param, tex in (textures or {}).items():
        tex_paths[param] = tex.get_path_name() if tex is not None else None
    INSTANCE_REPORT.append({
        "instance": name, "unreal_path": path,
        "parent": master.get_path_name(),
        "vectors": {k: list(v) for k, v in (vectors or {}).items()},
        "scalars": {k: float(v) for k, v in (scalars or {}).items()},
        "textures": tex_paths,
        "source_kind": ("polyhaven_cc0" if any(v and "T_BV_PH_" in v for v in tex_paths.values())
                        else ("procedural_project" if any(tex_paths.values()) else "scalar_only")),
    })
    require(EAL.save_loaded_asset(inst, False), "save instance " + name)
    log("INSTANCE=" + name)
    return inst


def find_texture(textures, *names):
    for name in names:
        if name and name in textures:
            return textures[name]
    return None


def instance_specs(textures):
    def ph(set_name, suffix):
        return find_texture(textures, "T_BV_PH_{}_{}".format(set_name, suffix))

    def proc(name):
        return find_texture(textures, name)

    def surface_maps(set_name, proc_d=None, proc_n=None):
        # Real CC0 first, procedural fallback per-map (subsets keep working).
        d = ph(set_name, "D") or (proc(proc_d) if proc_d else None)
        n = ph(set_name, "N") or (proc(proc_n) if proc_n else None)
        r = ph(set_name, "R")
        return d, n, r

    # HOTFIX 023C: UV tiling is set per surface size so the 2K maps repeat
    # every ~1-4 m (small props 1-5; the 64 m shell 8-24). A blanket 2-4
    # would stretch one texture across 16-30 m of concrete and blur badly.
    def scalars(diff, norm, rough_tex, roughness, metallic, uv, normal_strength=None):
        return {
            "Roughness": roughness, "Metallic": metallic, "UVScale": uv,
            "NormalStrength": (0.9 if norm else 0.0) if normal_strength is None else normal_strength,
            "UseDiffuseTexture": 1.0 if diff else 0.0,
            "UseRoughnessTexture": 1.0 if rough_tex else 0.0,
        }

    def tex_params(d, n, r):
        params = {}
        if d is not None:
            params["DiffuseMap"] = d
        if n is not None:
            params["NormalMap"] = n
        if r is not None:
            params["RoughnessMap"] = r
        return params

    floor_d, floor_n, floor_r = surface_maps("ConcreteFloor", "T_BV_ConcreteFloor", "T_BV_ConcreteFloor_N")
    wall_d, wall_n, wall_r = surface_maps("ConcreteWall006", "T_BV_ConcreteWall", "T_BV_ConcreteWall_N")
    asphalt_d, asphalt_n, asphalt_r = surface_maps("Asphalt01")
    gravel_d, gravel_n, gravel_r = surface_maps("Gravel", "T_BV_Gravel", "T_BV_Gravel_N")
    steel_d, steel_n, steel_r = surface_maps("BlueMetalPlate", "T_BV_MetalPlate", "T_BV_MetalPlate_N")
    painted_d, painted_n, painted_r = surface_maps("PaintedMetalShutter")
    wood_d, wood_n, wood_r = surface_maps("OakWoodPlanks", "T_BV_WoodPlanks", "T_BV_WoodPlanks_N")
    plaster_d, plaster_n, plaster_r = surface_maps("PaintedPlasterWall")
    rubber_d, rubber_n, rubber_r = surface_maps("RubberTiles")
    fabric_d, fabric_n, fabric_r = surface_maps("QuatrefoilFabric")
    target_d = proc("T_BV_TargetFace")

    return [
        ("MI_BV_ConcreteFloor", "surface",
         {"BaseColor": (0.92, 0.91, 0.88)},
         scalars(floor_d, floor_n, floor_r, 0.94, 0.0, 18.0),
         tex_params(floor_d, floor_n, floor_r)),
        ("MI_BV_ConcreteWall", "surface",
         {"BaseColor": (0.95, 0.94, 0.91)},
         scalars(wall_d, wall_n, wall_r, 0.96, 0.0, 8.0),
         tex_params(wall_d, wall_n, wall_r)),
        ("MI_BV_Asphalt", "surface",
         {"BaseColor": (0.55, 0.55, 0.55)},
         scalars(asphalt_d, asphalt_n, asphalt_r, 0.98, 0.0, 24.0),
         tex_params(asphalt_d, asphalt_n, asphalt_r)),
        ("MI_BV_Gravel", "surface",
         {"BaseColor": (0.85, 0.82, 0.78)},
         scalars(gravel_d, gravel_n, gravel_r, 1.0, 0.0, 16.0),
         tex_params(gravel_d, gravel_n, gravel_r)),
        ("MI_BV_DarkSteel", "surface",
         {"BaseColor": (0.32, 0.34, 0.38)},
         scalars(steel_d, steel_n, steel_r, 0.55, 0.85, 2.0),
         tex_params(steel_d, steel_n, steel_r)),
        ("MI_BV_BrushedSteel", "surface",
         {"BaseColor": (0.55, 0.57, 0.59)},
         {"Roughness": 0.38, "Metallic": 1.0, "UVScale": 3.0,
          "NormalStrength": 0.0, "UseDiffuseTexture": 0.0, "UseRoughnessTexture": 0.0}, {}),
        ("MI_BV_PaintedSteel", "surface",
         {"BaseColor": (0.75, 0.82, 0.74)},
         scalars(painted_d, painted_n, painted_r, 0.62, 0.45, 5.0),
         tex_params(painted_d, painted_n, painted_r)),
        ("MI_BV_WeaponPolymer", "surface",
         {"BaseColor": (0.09, 0.09, 0.095)},
         {"Roughness": 0.62, "Metallic": 0.05, "UVScale": 1.0,
          "NormalStrength": 0.0, "UseDiffuseTexture": 0.0, "UseRoughnessTexture": 0.0}, {}),
        ("MI_BV_WeaponMetal", "surface",
         {"BaseColor": (0.13, 0.13, 0.14)},
         {"Roughness": 0.42, "Metallic": 0.9, "UVScale": 1.0,
          "NormalStrength": 0.0, "UseDiffuseTexture": 0.0, "UseRoughnessTexture": 0.0}, {}),
        ("MI_BV_Rubber", "surface",
         {"BaseColor": (0.35, 0.35, 0.35)},
         scalars(rubber_d, rubber_n, rubber_r, 0.96, 0.0, 5.0),
         tex_params(rubber_d, rubber_n, rubber_r)),
        ("MI_BV_CrateWood", "surface",
         {"BaseColor": (0.95, 0.88, 0.78)},
         scalars(wood_d, wood_n, wood_r, 0.85, 0.0, 1.0),
         tex_params(wood_d, wood_n, wood_r)),
        ("MI_BV_Fabric", "surface",
         {"BaseColor": (0.62, 0.60, 0.52)},
         scalars(fabric_d, fabric_n, fabric_r, 0.95, 0.0, 2.0),
         tex_params(fabric_d, fabric_n, fabric_r)),
        ("MI_BV_SafetyYellow", "surface",
         {"BaseColor": (0.82, 0.60, 0.07)},
         {"Roughness": 0.70, "Metallic": 0.0, "UVScale": 1.0,
          "NormalStrength": 0.0, "UseDiffuseTexture": 0.0, "UseRoughnessTexture": 0.0}, {}),
        ("MI_BV_TrainingTarget", "surface",
         {"BaseColor": (0.90, 0.88, 0.84)},
         {"Roughness": 0.80, "Metallic": 0.0, "UVScale": 1.0,
          "NormalStrength": 0.0, "UseDiffuseTexture": 1.0 if target_d else 0.0,
          "UseRoughnessTexture": 0.0},
         tex_params(target_d, None, None)),
        ("MI_BV_IndustrialLight", "emissive",
         {"EmissiveColor": (2.2, 2.1, 1.9)}, {}, {}),
        ("MI_BV_MuzzleFlash", "emissive",
         {"EmissiveColor": (3.5, 1.6, 0.35)}, {}, {}),
        ("MI_BV_Glass", "glass",
         {"BaseColor": (0.55, 0.65, 0.68)},
         {"Opacity": 0.18, "Roughness": 0.06}, {}),
    ]


def run(mode):
    require(mode in ("UPSERT", "VERIFY"), "Invalid materials mode: " + mode)
    version = unreal.SystemLibrary.get_engine_version()
    log("ENGINE=" + version)
    log("MODE=" + mode)

    specs = instance_specs({})
    expected = [MASTER_DIR + "/M_BV_MasterSurface",
                MASTER_DIR + "/M_BV_MasterGlass",
                MASTER_DIR + "/M_BV_MasterEmissive"] + [INST_DIR + "/" + s[0] for s in specs]

    if mode == "VERIFY":
        missing = [p for p in expected if not EAL.does_asset_exist(p)]
        require(not missing, "Missing material assets: {}".format(missing))
        # When real CC0 textures were imported, core instances must use them.
        tex_report = saved_report_path("BVTextureReport.json")
        if os.path.isfile(tex_report):
            with open(tex_report, encoding="utf-8") as handle:
                tex_payload = json.load(handle)
            if int(tex_payload.get("real_count", 0)) >= 36:
                for inst_name in ("MI_BV_ConcreteFloor", "MI_BV_ConcreteWall",
                                  "MI_BV_CrateWood", "MI_BV_Rubber"):
                    inst = EAL.load_asset(INST_DIR + "/" + inst_name)
                    tex = None
                    try:
                        tex = MEL.get_material_instance_texture_parameter_value(inst, "DiffuseMap")
                    except Exception as exc:
                        log("WARN texture param read {}: {}".format(inst_name, exc))
                    require(tex is not None and "T_BV_PH_" in tex.get_path_name(),
                            "{} does not use a real PolyHaven diffuse: {}".format(
                                inst_name, tex.get_path_name() if tex else None))
                    log("REAL_TEXTURE_VERIFIED={} -> {}".format(inst_name, tex.get_path_name()))
        log("MATERIALS_OK={}".format(len(expected)))
        return

    textures = get_or_import_textures()
    master_surface = build_master_surface()
    master_glass = build_master_glass()
    master_emissive = build_master_emissive()
    masters = {"surface": master_surface, "glass": master_glass, "emissive": master_emissive}

    created = 3
    for name, master_key, vectors, scalars, tex_params in instance_specs(textures):
        create_instance(name, masters[master_key], vectors, scalars, tex_params)
        created += 1

    log("MATERIALS_CREATED={}".format(created))
    script_file = os.path.abspath(__file__) if "__file__" in globals() else ""
    report = {
        "engine": version, "generated_at": datetime.datetime.now().isoformat(),
        "script": "Tools/Editor/bv_generate_materials.py",
        "script_sha256": sha256_file(script_file) if script_file and os.path.isfile(script_file) else "",
        "textures_available": sorted(textures.keys()),
        "real_texture_count": sum(1 for k in textures if k.startswith("T_BV_PH_")),
        "instances": INSTANCE_REPORT,
    }
    report_file = saved_report_path("BVMaterialReport.json")
    os.makedirs(os.path.dirname(report_file), exist_ok=True)
    with open(report_file, "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=2, ensure_ascii=False)
    log("MATERIAL_REPORT={} real_textures={}".format(report_file, report["real_texture_count"]))
    if FAILURES:
        log("MATERIAL_WARNINGS={}".format(len(FAILURES)))
        for failure in FAILURES[:10]:
            log("WARN " + failure)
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


run(_requested_mode("UPSERT"))
