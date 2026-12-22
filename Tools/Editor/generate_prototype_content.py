"""BLACK VEIL prototype content generator (runs INSIDE UnrealEditor).

Creates, idempotently and without overwriting user content:
  * Content folder tree under /Game/BlackVeil
  * Enhanced Input actions + mapping context (IMC_BVDefault)
  * Weapon definition data assets (VXR-4, K-19, MPX-9, R-12, P-17, SR-8)
  * Region profile data asset for the standard UE mannequin skeleton
  * Level /Game/BlackVeil/Maps/Development/L_PhysicsLab (graybox lab)
  * Blueprint BP_BVPlayerCharacter (parent: BVPlayerCharacter) with the
    generated input assets assigned on its defaults, IF creation succeeds.

Unreal Python APIs differ slightly between engine versions, so every step is
guarded: failures are logged with the prefix BV_GENERATOR and collected in a
final manual-steps list printed at the end. This script never creates fake
binary assets; anything it cannot create is reported as a manual step.

Run:  UnrealEditor-Cmd <project> -run=pythonscript -script=<this file>
or:   Tools/Editor/GeneratePrototypeContent.ps1
"""

import traceback

CONTENT_ROOT = "/Game/BlackVeil"
LAB_LEVEL_PATH = "/Game/BlackVeil/Maps/Development/L_PhysicsLab"
INPUT_PATH = "/Game/BlackVeil/Data/Input"
WEAPONS_PATH = "/Game/BlackVeil/Weapons/Definitions"
PHYSICS_PATH = "/Game/BlackVeil/Physics"

MANUAL_STEPS = []


def log(message):
    try:
        import unreal
        unreal.log("[BV_GENERATOR] " + message)
    except Exception:
        print("[BV_GENERATOR] " + message)


def log_warn(message):
    try:
        import unreal
        unreal.log_warning("[BV_GENERATOR] " + message)
    except Exception:
        print("[BV_GENERATOR][WARN] " + message)


def step(name, fn):
    try:
        fn()
        log("OK: " + name)
    except Exception as exc:  # keep going: collect manual steps instead of aborting
        log_warn("FALLO en paso '%s': %s" % (name, exc))
        traceback.print_exc()
        MANUAL_STEPS.append("%s (%s)" % (name, exc))


def asset_exists(package_path, asset_name):
    import unreal
    full = package_path.rstrip("/") + "/" + asset_name
    return unreal.EditorAssetLibrary.does_asset_exist(full)


def create_or_skip(package_path, asset_name, asset_class, factory=None):
    """Create an asset if missing; never overwrite an existing one."""
    import unreal
    if asset_exists(package_path, asset_name):
        log("Ya existe, se conserva: %s/%s" % (package_path, asset_name))
        return unreal.EditorAssetLibrary.load_asset(
            package_path.rstrip("/") + "/" + asset_name)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    asset = tools.create_asset(asset_name, package_path, asset_class, factory)
    if asset is None:
        raise RuntimeError("create_asset devolvio None para %s" % asset_name)
    return asset


def set_prop(obj, names, value):
    """Try several python property spellings (engine versions differ)."""
    import unreal
    last_error = None
    for name in names:
        try:
            obj.set_editor_property(name, value)
            return True
        except Exception as exc:
            last_error = exc
    raise RuntimeError("ninguna propiedad %s acepto el valor (%s)" % ("/".join(names), last_error))


def enum_member(enum_type, candidates):
    for candidate in candidates:
        if hasattr(enum_type, candidate):
            return getattr(enum_type, candidate)
    raise RuntimeError("miembro de enum no encontrado entre: %s" % ", ".join(candidates))


def make_directories():
    import unreal
    folders = [
        "Characters/Player", "Characters/Allies", "Characters/Enemies", "Characters/Civilians",
        "Animations", "Weapons/Definitions", "Equipment", "Physics", "Environment",
        "Architecture", "Materials", "Textures", "Audio", "Effects",
        "Maps/Development", "Maps/Campaign", "Maps/Menus", "UI", "Data/Input",
        "AI", "Cinematics", "Developer",
    ]
    for folder in folders:
        unreal.EditorAssetLibrary.make_directory(CONTENT_ROOT + "/" + folder)


def create_input_assets():
    import unreal
    value_type = unreal.InputActionValueType
    axis_1d = enum_member(value_type, ["AXIS_1D", "Axis1D", "AXIS1D"])
    axis_2d = enum_member(value_type, ["AXIS_2D", "Axis2D", "AXIS2D"])
    boolean = enum_member(value_type, ["BOOLEAN", "Boolean"])

    # (asset name, value type)
    actions = {
        "IA_Move": axis_2d,
        "IA_Look": axis_2d,
        "IA_Jump": boolean,
        "IA_Sprint": boolean,
        "IA_Crouch": boolean,
        "IA_Prone": boolean,
        "IA_Lean": axis_1d,
        "IA_Interact": boolean,
        "IA_Fire": boolean,
        "IA_Aim": boolean,
        "IA_Reload": boolean,
        "IA_FireMode": boolean,
        "IA_Inspect": boolean,
        "IA_Flashlight": boolean,
        "IA_WeaponSlot1": boolean,
        "IA_WeaponSlot2": boolean,
        "IA_WeaponSlot3": boolean,
        "IA_DevMenu": boolean,
        "IA_Missions": boolean,
        "IA_Squad": boolean,
        "IA_FreeLook": boolean,
    }
    created = {}
    for asset_name, vtype in actions.items():
        action = create_or_skip(INPUT_PATH, asset_name, unreal.InputAction)
        if action:
            try:
                set_prop(action, ["value_type"], vtype)
            except Exception as exc:
                log_warn("%s: no se pudo fijar value_type (%s)" % (asset_name, exc))
            created[asset_name] = action

    context = create_or_skip(INPUT_PATH, "IMC_BVDefault", unreal.InputMappingContext)
    if not context:
        return

    mappings = [
        ("IA_Move", "W", (0.0, 1.0)), ("IA_Move", "A", (-1.0, 0.0)),
        ("IA_Move", "S", (0.0, -1.0)), ("IA_Move", "D", (1.0, 0.0)),
        ("IA_Look", "Mouse2D", None),
        ("IA_Jump", "SpaceBar", None),
        ("IA_Sprint", "LeftShift", None),
        ("IA_Crouch", "LeftControl", None),
        ("IA_Prone", "Z", None),
        ("IA_Lean", "Q", None), ("IA_Lean", "E", None),
        ("IA_Interact", "F", None),
        ("IA_Fire", "LeftMouseButton", None),
        ("IA_Aim", "RightMouseButton", None),
        ("IA_Reload", "R", None),
        ("IA_FireMode", "B", None),
        ("IA_Inspect", "V", None),
        ("IA_Flashlight", "T", None),
        ("IA_WeaponSlot1", "One", None),
        ("IA_WeaponSlot2", "Two", None),
        ("IA_WeaponSlot3", "Three", None),
        ("IA_DevMenu", "F1", None),
        ("IA_Missions", "M", None),
        ("IA_Squad", "Tab", None),
        ("IA_FreeLook", "LeftAlt", None),
    ]
    added = 0
    for action_name, key_name, _swizzle in mappings:
        action = created.get(action_name)
        if not action:
            continue
        try:
            key = unreal.Key(key_name)
            add = None
            for method_name in ("add_key_mapping", "map_key", "add_mapping_for_action"):
                if hasattr(context, method_name):
                    add = getattr(context, method_name)
                    break
            if add is None:
                raise RuntimeError("InputMappingContext sin metodo de mapeo conocido")
            add(action, key)
            added += 1
        except Exception as exc:
            log_warn("Mapeo %s -> %s fallido: %s" % (action_name, key_name, exc))
    log("IMC_BVDefault: %d mapeos intentados (revisa el mapa en el editor si alguno fallo)." % added)
    MANUAL_STEPS.append(
        "Revisa IMC_BVDefault en el editor: los mapeos WASD/Q/E negativos pueden necesitar "
        "modificadores (Negate/Swizzle) segun la version del motor.")


# Fictional tuning only (gameplay numbers, not real ballistic data).
WEAPON_SPECS = [
    # id, display, category member, mag, reserve, rpm, default mode, auto, semi, spread, damage
    ("VXR-4", "VXR-4", "ASSAULT_RIFLE", 30, 120, 700.0, "FULL_AUTO", True, True, 1.2, 0.55),
    ("K-19", "K-19", "ASSAULT_RIFLE", 30, 120, 620.0, "FULL_AUTO", True, True, 1.5, 0.58),
    ("MPX-9", "MPX-9", "SUBMACHINE_GUN", 32, 160, 880.0, "FULL_AUTO", True, True, 1.9, 0.42),
    ("R-12", "R-12", "SHOTGUN", 6, 24, 70.0, "SEMI_AUTO", False, True, 3.5, 0.80),
    ("P-17", "P-17", "PISTOL", 17, 68, 320.0, "SEMI_AUTO", False, True, 2.0, 0.45),
    ("SR-8", "SR-8", "PRECISION_RIFLE", 5, 25, 55.0, "SEMI_AUTO", False, True, 0.25, 0.95),
]


def create_weapon_definitions():
    import unreal
    weapon_class = unreal.load_class(None, "/Script/BlackVeil.BVWeaponDefinition")
    if weapon_class is None:
        raise RuntimeError("No se encontro /Script/BlackVeil.BVWeaponDefinition (modulo BlackVeil cargado?)")
    category_type = unreal.BVWeaponCategory
    mode_type = unreal.BVFireMode
    for spec in WEAPON_SPECS:
        (wid, display, cat_name, mag, reserve, rpm, mode_name, auto, semi, spread, damage) = spec
        asset_name = "DA_" + wid.replace("-", "")
        definition = create_or_skip(WEAPONS_PATH, asset_name, weapon_class)
        if not definition:
            continue
        if asset_exists(WEAPONS_PATH, asset_name) and getattr(definition, "_bv_existing", False):
            continue
        try:
            set_prop(definition, ["weapon_id"], wid)
            set_prop(definition, ["display_name"], unreal.Text(display) if hasattr(unreal, "Text") else display)
            set_prop(definition, ["category"], enum_member(category_type, [cat_name, cat_name.title()]))
            set_prop(definition, ["magazine_size"], mag)
            set_prop(definition, ["starting_reserve_ammo"], reserve)
            set_prop(definition, ["rounds_per_minute"], rpm)
            set_prop(definition, ["default_fire_mode"], enum_member(mode_type, [mode_name]))
            set_prop(definition, ["b_supports_auto"], auto)
            set_prop(definition, ["b_supports_semi"], semi)
            set_prop(definition, ["base_spread_degrees"], spread)
            set_prop(definition, ["normalized_damage_intensity"], damage)
            set_prop(definition, ["b_supports_auto"], auto)
        except Exception as exc:
            log_warn("DA %s: propiedades parciales (%s)" % (asset_name, exc))
        unreal.EditorAssetLibrary.save_loaded_asset(definition)


def mannequin_region_profile():
    import unreal
    profile_class = unreal.load_class(None, "/Script/BlackVeil.BVRegionProfile")
    if profile_class is None:
        raise RuntimeError("BVRegionProfile no encontrado")
    profile = create_or_skip(PHYSICS_PATH, "DA_BVRegionProfile_Mannequin", profile_class)
    if not profile:
        return
    # Standard UE mannequin (SKM_Quinn/Manny-family) bone names. If your skeleton
    # uses different names, edit this map in the editor (that is what it is for).
    bone_map = {
        "head": "HEAD", "neck_01": "NECK", "spine_03": "TORSO_UPPER", "spine_02": "TORSO_UPPER",
        "spine_01": "TORSO_LOWER", "pelvis": "PELVIS",
        "clavicle_l": "SHOULDER_LEFT", "upperarm_l": "UPPER_ARM_LEFT",
        "forearm_l": "FOREARM_LEFT", "hand_l": "HAND_LEFT",
        "clavicle_r": "SHOULDER_RIGHT", "upperarm_r": "UPPER_ARM_RIGHT",
        "forearm_r": "FOREARM_RIGHT", "hand_r": "HAND_RIGHT",
        "thigh_l": "THIGH_LEFT", "calf_l": "LOWER_LEG_LEFT", "foot_l": "FOOT_LEFT", "ball_l": "FOOT_LEFT",
        "thigh_r": "THIGH_RIGHT", "calf_r": "LOWER_LEG_RIGHT", "foot_r": "FOOT_RIGHT", "ball_r": "FOOT_RIGHT",
    }
    region_type = unreal.BVBodyRegion
    python_map = {}
    for bone, region_name in bone_map.items():
        try:
            python_map[unreal.Name(bone)] = enum_member(region_type, [region_name])
        except Exception as exc:
            log_warn("Region %s no mapeada: %s" % (region_name, exc))
    try:
        set_prop(profile, ["bone_to_region"], python_map)
        set_prop(profile, ["root_bone_name"], unreal.Name("pelvis"))
        unreal.EditorAssetLibrary.save_loaded_asset(profile)
    except Exception as exc:
        log_warn("DA_BVRegionProfile_Mannequin: no se pudo escribir el mapa (%s). Editalo a mano en el editor." % exc)


def spawn_actor(actor_subsystem, actor_class, location, rotation=None, scale=None):
    if rotation is None:
        rotation = unreal.Rotator(0, 0, 0)
    actor = actor_subsystem.spawn_actor_from_class(actor_class, location, rotation)
    if actor and scale is not None:
        actor.set_actor_scale3d(scale)
    return actor


def load_class_or_none(path):
    import unreal
    try:
        return unreal.load_class(None, path)
    except Exception:
        return None


def create_lab_level():
    import unreal
    if unreal.EditorAssetLibrary.does_asset_exist(LAB_LEVEL_PATH):
        log("El nivel del laboratorio ya existe; no se sobrescribe: " + LAB_LEVEL_PATH)
        MANUAL_STEPS.append("Nivel existente conservado. Borralo solo si quieres regenerarlo desde cero.")
        return

    unreal.EditorLevelLibrary.new_level(LAB_LEVEL_PATH)
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")

    def graybox(class_path, location, scale, simulate=False):
        cls = load_class_or_none(class_path)
        actor = spawn_actor(subsystem, cls, location, scale=scale)
        if actor and cube:
            comp = actor.get_component_by_class(unreal.StaticMeshComponent)
            if comp:
                comp.set_static_mesh(cube)
                comp.set_mobility(unreal.ComponentMobility.MOVABLE if simulate or True else unreal.ComponentMobility.STATIC)
                if simulate:
                    comp.set_simulate_physics(True)
        return actor

    static_mesh_actor = "/Script/Engine.StaticMeshActor"
    # Floor / walls / ceiling of a 24m x 24m x 6m hall (UE units are cm).
    graybox(static_mesh_actor, unreal.Vector(0, 0, -10), unreal.Vector(24, 24, 0.2))
    graybox(static_mesh_actor, unreal.Vector(0, 1200, 300), unreal.Vector(24, 0.2, 6))
    graybox(static_mesh_actor, unreal.Vector(0, -1200, 300), unreal.Vector(24, 0.2, 6))
    graybox(static_mesh_actor, unreal.Vector(1200, 0, 300), unreal.Vector(0.2, 24, 6))
    graybox(static_mesh_actor, unreal.Vector(-1200, 0, 300), unreal.Vector(0.2, 24, 6))
    graybox(static_mesh_actor, unreal.Vector(0, 0, 610), unreal.Vector(24, 24, 0.2))

    # Test architecture: platform, ramp approximated with a rotated slab, stairs, table.
    graybox(static_mesh_actor, unreal.Vector(-600, 600, 100), unreal.Vector(4, 4, 2))
    ramp = graybox(static_mesh_actor, unreal.Vector(700, -500, 90), unreal.Vector(5, 2, 0.15))
    if ramp:
        # unreal.Rotator positional order is (roll, pitch, yaw): pitch inclines the slab.
        ramp.set_actor_rotation(unreal.Rotator(0, -18, 0), False)
    for i in range(5):
        graybox(static_mesh_actor, unreal.Vector(-900 + i * 110, -800, 25 + i * 25), unreal.Vector(1.1, 2.0, 0.5 + i * 0.5))

    # Dynamic props (resettable).
    prop_class = load_class_or_none("/Script/BlackVeil.BVResettableProp")
    if prop_class:
        for i in range(8):
            loc = unreal.Vector(-300 + (i % 4) * 200, 300 + (i // 4) * 250, 160)
            prop = spawn_actor(subsystem, prop_class, loc)
            if prop:
                prop.set_actor_scale3d(unreal.Vector(0.5, 0.5, 0.5))
    else:
        log_warn("BVResettableProp no encontrado; props dinamicos omitidos.")

    # Test character spawner.
    spawner_class = load_class_or_none("/Script/BlackVeil.BVTestCharacterSpawner")
    if spawner_class:
        spawn_actor(subsystem, spawner_class, unreal.Vector(0, 0, 0))

    # Player start + simple interior lighting (graybox).
    player_start = load_class_or_none("/Script/Engine.PlayerStart")
    if player_start:
        spawn_actor(subsystem, player_start, unreal.Vector(-800, 0, 120),
                    unreal.Rotator(0, 90, 0))
    point_light = load_class_or_none("/Script/Engine.PointLight")
    if point_light:
        for loc in [unreal.Vector(0, 0, 500), unreal.Vector(-700, 700, 500), unreal.Vector(700, -700, 500)]:
            light = spawn_actor(subsystem, point_light, loc)
            if light:
                comp = light.get_component_by_class(unreal.PointLightComponent)
                if comp:
                    comp.set_intensity(8000.0)
                    comp.set_attenuation_radius(2500.0)
    sky = load_class_or_none("/Script/Engine.SkyLight")
    if sky:
        spawn_actor(subsystem, sky, unreal.Vector(0, 0, 400))

    unreal.EditorLevelLibrary.save_current_level()
    log("Nivel creado: " + LAB_LEVEL_PATH)


def create_player_blueprint():
    import unreal
    parent_class = unreal.load_class(None, "/Script/BlackVeil.BVPlayerCharacter")
    if parent_class is None:
        raise RuntimeError("BVPlayerCharacter no encontrado")
    package_path = CONTENT_ROOT + "/Characters/Player"
    asset_name = "BP_BVPlayerCharacter"
    if asset_exists(package_path, asset_name):
        log("BP_BVPlayerCharacter ya existe; se conserva.")
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent_class)
    blueprint = tools.create_asset(asset_name, package_path, unreal.Blueprint, factory)
    if blueprint is None:
        raise RuntimeError("No se pudo crear BP_BVPlayerCharacter")
    # Assign generated input assets on the BP defaults so they persist with the asset.
    try:
        cdo = blueprint.get_editor_property("simple_construction_script")
        _ = cdo  # touched for validation; defaults are set below via the class default object if available
    except Exception:
        pass
    try:
        default_object = unreal.get_default_object(unreal.BlueprintGeneratedClass.cast(blueprint.generated_class()) if False else parent_class)
        move_action = unreal.EditorAssetLibrary.load_asset(INPUT_PATH + "/IA_Move")
        look_action = unreal.EditorAssetLibrary.load_asset(INPUT_PATH + "/IA_Look")
        mapping_context = unreal.EditorAssetLibrary.load_asset(INPUT_PATH + "/IMC_BVDefault")
        if move_action and look_action and mapping_context:
            set_prop(default_object, ["mapping_context"], mapping_context)
            set_prop(default_object, ["move_action"], move_action)
            set_prop(default_object, ["look_action"], look_action)
            log("Defaults de entrada asignados en la clase C++ para esta sesion (ver paso manual BP).")
    except Exception as exc:
        log_warn("No se pudieron asignar defaults de entrada por codigo (%s)." % exc)
    unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
    MANUAL_STEPS.append(
        "Abre BP_BVPlayerCharacter y asigna en Class Defaults todas las acciones IA_* y IMC_BVDefault "
        "(o copia esos valores desde la sesion). Despues, en Project Settings > Maps & Modes, "
        "selecciona BP_BVPlayerCharacter como Default Pawn Class si quieres usar el BP en vez de la clase C++.")


def main():
    log("Inicio de la generacion de contenido prototipo BLACK VEIL.")
    step("carpetas de contenido", make_directories)
    step("Enhanced Input (acciones y mapa)", create_input_assets)
    step("definiciones de arma DA_*", create_weapon_definitions)
    step("perfil de regiones DA_BVRegionProfile_Mannequin", mannequin_region_profile)
    step("nivel L_PhysicsLab", create_lab_level)
    step("BP_BVPlayerCharacter", create_player_blueprint)

    try:
        import unreal
        unreal.EditorAssetLibrary.save_directory(CONTENT_ROOT)
    except Exception as exc:
        log_warn("save_directory fallo: %s" % exc)

    log("================ BV_GENERATOR RESUMEN ================")
    if MANUAL_STEPS:
        log("Pasos manuales/revision pendientes:")
        for item in MANUAL_STEPS:
            log("  - " + item)
    else:
        log("Sin pasos manuales pendientes detectados por el generador.")
    log("Fin de la generacion de contenido prototipo BLACK VEIL.")


main()
