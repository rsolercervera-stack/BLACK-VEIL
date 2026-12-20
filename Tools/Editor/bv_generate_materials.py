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
import os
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

    texcoord = expr(mat, unreal.MaterialExpressionTextureCoordinate, -950, 340)
    uv_mult = expr(mat, unreal.MaterialExpressionMultiply, -790, 300)
    connect(texcoord, "", uv_mult, "A", "texcoord->uv_mult A")
    connect(uv_scale, "", uv_mult, "B", "uv_scale->uv_mult B")

    diffuse_tex = texture_param(mat, "DiffuseMap", None, -480, -220)
    normal_tex = texture_param(mat, "NormalMap", None, -480, 160, normal=True)
    connect(uv_mult, "", diffuse_tex, "UVs", "uv->diffuse UVs")
    connect(uv_mult, "", normal_tex, "UVs", "uv->normal UVs")

    flat_normal = constant3(mat, (0.0, 0.0, 1.0), -480, 330)
    lerp_normal = expr(mat, unreal.MaterialExpressionLinearInterpolate, -270, 160)
    connect(flat_normal, "", lerp_normal, "A", "flat normal -> lerp A")
    connect(normal_tex, "RGB", lerp_normal, "B", "normal tex -> lerp B")
    connect(normal_strength, "", lerp_normal, "Alpha", "normal strength -> lerp Alpha")

    lerp_diffuse = expr(mat, unreal.MaterialExpressionLinearInterpolate, -270, -220)
    connect(base, "", lerp_diffuse, "A", "base color -> diffuse lerp A")
    connect(diffuse_tex, "RGB", lerp_diffuse, "B", "diffuse tex -> diffuse lerp B")
    connect(use_diffuse, "", lerp_diffuse, "Alpha", "use diffuse -> lerp Alpha")

    def finish():
        require(MEL.connect_material_property(lerp_diffuse, "", unreal.MaterialProperty.MP_BASE_COLOR), "base color connect")
        require(MEL.connect_material_property(lerp_normal, "", unreal.MaterialProperty.MP_NORMAL), "normal connect")
        require(MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS), "roughness connect")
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
    require(EAL.save_loaded_asset(inst, False), "save instance " + name)
    log("INSTANCE=" + name)
    return inst


def find_texture(textures, *names):
    for name in names:
        if name and name in textures:
            return textures[name]
    return None


def instance_specs(textures):
    cc0_floor_d = find_texture(textures, "T_BV_concrete_floor_diff_2k", "T_BV_concrete_floor_diffuse_2k")
    cc0_floor_n = find_texture(textures, "T_BV_concrete_floor_nor_dx_2k", "T_BV_concrete_floor_normal_2k")
    proc_floor_d = find_texture(textures, "T_BV_ConcreteFloor")
    proc_floor_n = find_texture(textures, "T_BV_ConcreteFloor_N")
    proc_wall_d = find_texture(textures, "T_BV_ConcreteWall")
    proc_wall_n = find_texture(textures, "T_BV_ConcreteWall_N")
    proc_wood = find_texture(textures, "T_BV_WoodPlanks")
    proc_target = find_texture(textures, "T_BV_TargetFace")
    proc_gravel = find_texture(textures, "T_BV_Gravel")

    floor_diff = cc0_floor_d or proc_floor_d
    floor_norm = cc0_floor_n or proc_floor_n

    return [
        ("MI_BV_ConcreteFloor", "surface",
         {"BaseColor": (0.52, 0.515, 0.49)},
         {"Roughness": 0.92, "Metallic": 0.0, "UVScale": 18.0,
          "NormalStrength": 0.9 if floor_norm else 0.0,
          "UseDiffuseTexture": 1.0 if floor_diff else 0.0},
         {"DiffuseMap": floor_diff, "NormalMap": floor_norm}),
        ("MI_BV_ConcreteWall", "surface",
         {"BaseColor": (0.58, 0.575, 0.55)},
         {"Roughness": 0.95, "Metallic": 0.0, "UVScale": 8.0,
          "NormalStrength": 0.8 if proc_wall_n else 0.0,
          "UseDiffuseTexture": 1.0 if proc_wall_d else 0.0},
         {"DiffuseMap": proc_wall_d, "NormalMap": proc_wall_n}),
        ("MI_BV_Asphalt", "surface",
         {"BaseColor": (0.16, 0.16, 0.16)},
         {"Roughness": 0.98, "Metallic": 0.0, "UVScale": 24.0, "NormalStrength": 0.0, "UseDiffuseTexture": 0.0}, {}),
        ("MI_BV_Gravel", "surface",
         {"BaseColor": (0.45, 0.43, 0.40)},
         {"Roughness": 1.0, "Metallic": 0.0, "UVScale": 16.0,
          "NormalStrength": 0.7 if proc_gravel else 0.0,
          "UseDiffuseTexture": 1.0 if proc_gravel else 0.0},
         {"DiffuseMap": proc_gravel}),
        ("MI_BV_DarkSteel", "surface",
         {"BaseColor": (0.16, 0.17, 0.18)},
         {"Roughness": 0.45, "Metallic": 0.9, "UVScale": 2.0, "NormalStrength": 0.0, "UseDiffuseTexture": 0.0}, {}),
        ("MI_BV_BrushedSteel", "surface",
         {"BaseColor": (0.55, 0.57, 0.59)},
         {"Roughness": 0.38, "Metallic": 1.0, "UVScale": 3.0, "NormalStrength": 0.0, "UseDiffuseTexture": 0.0}, {}),
        ("MI_BV_PaintedSteel", "surface",
         {"BaseColor": (0.22, 0.26, 0.24)},
         {"Roughness": 0.62, "Metallic": 0.6, "UVScale": 6.0, "NormalStrength": 0.0, "UseDiffuseTexture": 0.0}, {}),
        ("MI_BV_WeaponPolymer", "surface",
         {"BaseColor": (0.09, 0.09, 0.095)},
         {"Roughness": 0.62, "Metallic": 0.05, "UVScale": 1.0, "NormalStrength": 0.0, "UseDiffuseTexture": 0.0}, {}),
        ("MI_BV_WeaponMetal", "surface",
         {"BaseColor": (0.13, 0.13, 0.14)},
         {"Roughness": 0.42, "Metallic": 0.9, "UVScale": 1.0, "NormalStrength": 0.0, "UseDiffuseTexture": 0.0}, {}),
        ("MI_BV_Rubber", "surface",
         {"BaseColor": (0.05, 0.05, 0.05)},
         {"Roughness": 0.95, "Metallic": 0.0, "UVScale": 4.0, "NormalStrength": 0.0, "UseDiffuseTexture": 0.0}, {}),
        ("MI_BV_CrateWood", "surface",
         {"BaseColor": (0.45, 0.33, 0.20)},
         {"Roughness": 0.85, "Metallic": 0.0, "UVScale": 1.0,
          "NormalStrength": 0.0, "UseDiffuseTexture": 1.0 if proc_wood else 0.0},
         {"DiffuseMap": proc_wood}),
        ("MI_BV_SafetyYellow", "surface",
         {"BaseColor": (0.82, 0.60, 0.07)},
         {"Roughness": 0.70, "Metallic": 0.0, "UVScale": 1.0, "NormalStrength": 0.0, "UseDiffuseTexture": 0.0}, {}),
        ("MI_BV_TrainingTarget", "surface",
         {"BaseColor": (0.90, 0.88, 0.84)},
         {"Roughness": 0.80, "Metallic": 0.0, "UVScale": 1.0,
          "NormalStrength": 0.0, "UseDiffuseTexture": 1.0 if proc_target else 0.0},
         {"DiffuseMap": proc_target}),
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
        log("MATERIALS_OK={}".format(len(expected)))
        return

    textures = import_all_textures()
    master_surface = build_master_surface()
    master_glass = build_master_glass()
    master_emissive = build_master_emissive()
    masters = {"surface": master_surface, "glass": master_glass, "emissive": master_emissive}

    created = 3
    for name, master_key, vectors, scalars, tex_params in instance_specs(textures):
        create_instance(name, masters[master_key], vectors, scalars, tex_params)
        created += 1

    log("MATERIALS_CREATED={}".format(created))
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
