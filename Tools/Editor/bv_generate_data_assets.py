"""BLACK VEIL - UE 5.4 data asset generation and validation."""

import os
import unreal


ROOT = "/Game/BlackVeil"
INPUT = ROOT + "/Data/Input"
WEAPONS = ROOT + "/Weapons/Definitions"
PHYSICS = ROOT + "/Physics"

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def log(message):
    unreal.log("[BV_DATA] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def read(obj, name):
    return obj.get_editor_property(name)


def write(obj, name, value):
    try:
        obj.set_editor_property(name, value)
    except Exception as exc:
        raise RuntimeError(
            "Property {}.{}: {}".format(
                obj.get_class().get_name(), name, exc
            )
        ) from exc


def asset_path(folder, name):
    return folder + "/" + name


def disk_path(path):
    relative = path[len("/Game/"):] + ".uasset"
    content = unreal.Paths.convert_relative_path_to_full(
        unreal.Paths.project_content_dir()
    )
    return os.path.join(content, *relative.split("/"))


def acquire(folder, name, cls, factory, mode):
    path = asset_path(folder, name)

    if mode == "VERIFY":
        require(os.path.isfile(disk_path(path)),
                "Missing disk file: " + path)
        obj = EAL.load_asset(path)
    else:
        require(not os.path.exists(disk_path(path)),
                "Refusing to replace file: " + path)
        require(not EAL.does_asset_exist(path),
                "Refusing to replace asset: " + path)

        obj = TOOLS.create_asset(name, folder, cls, factory)

    require(obj is not None, "Could not acquire: " + path)
    require(isinstance(obj, cls), "Wrong asset class: " + path)

    return obj


def save(obj):
    result = EAL.save_loaded_asset(obj, False)

    require(result, "Save failed: " + obj.get_path_name())


def named_key(name):
    key = unreal.Key()
    key.set_editor_property("key_name", name)

    require(str(key.get_editor_property("key_name")) == name,
            "Key construction failed: " + name)

    return key


ACTIONS = [
    ("IA_Move", "AXIS2D"),
    ("IA_Look", "AXIS2D"),
    ("IA_Lean", "AXIS1D"),
    ("IA_Jump", "BOOLEAN"),
    ("IA_Sprint", "BOOLEAN"),
    ("IA_Crouch", "BOOLEAN"),
    ("IA_Prone", "BOOLEAN"),
    ("IA_Interact", "BOOLEAN"),
    ("IA_Fire", "BOOLEAN"),
    ("IA_Aim", "BOOLEAN"),
    ("IA_Reload", "BOOLEAN"),
    ("IA_FireMode", "BOOLEAN"),
    ("IA_Inspect", "BOOLEAN"),
    ("IA_Flashlight", "BOOLEAN"),
    ("IA_WeaponSlot1", "BOOLEAN"),
    ("IA_WeaponSlot2", "BOOLEAN"),
    ("IA_WeaponSlot3", "BOOLEAN"),
    ("IA_DevMenu", "BOOLEAN"),
    ("IA_Missions", "BOOLEAN"),
    ("IA_Squad", "BOOLEAN"),
    ("IA_FreeLook", "BOOLEAN"),
]


BINDINGS = [
    ("IA_Move", "W", ("SWIZZLE",)),
    ("IA_Move", "A", ("NEGATE",)),
    ("IA_Move", "S", ("SWIZZLE", "NEGATE")),
    ("IA_Move", "D", ()),
    ("IA_Look", "Mouse2D", ()),
    ("IA_Lean", "Q", ("NEGATE",)),
    ("IA_Lean", "E", ()),
    ("IA_Jump", "SpaceBar", ()),
    ("IA_Sprint", "LeftShift", ()),
    ("IA_Crouch", "LeftControl", ()),
    ("IA_Prone", "Z", ()),
    ("IA_Interact", "F", ()),
    ("IA_Fire", "LeftMouseButton", ()),
    ("IA_Aim", "RightMouseButton", ()),
    ("IA_Reload", "R", ()),
    ("IA_FireMode", "B", ()),
    ("IA_Inspect", "V", ()),
    ("IA_Flashlight", "T", ()),
    ("IA_WeaponSlot1", "One", ()),
    ("IA_WeaponSlot2", "Two", ()),
    ("IA_WeaponSlot3", "Three", ()),
    ("IA_DevMenu", "F1", ()),
    ("IA_Missions", "M", ()),
    ("IA_Squad", "Tab", ()),
    ("IA_FreeLook", "LeftAlt", ()),
]


def make_modifier(owner, kind):
    if kind == "SWIZZLE":
        obj = unreal.InputModifierSwizzleAxis(outer=owner)
        write(obj, "order", unreal.InputAxisSwizzle.YXZ)
        return obj

    if kind == "NEGATE":
        obj = unreal.InputModifierNegate(outer=owner)
        check_modifier(obj, kind)
        return obj

    raise RuntimeError("Unknown modifier: " + kind)


def check_modifier(obj, kind):
    if kind == "SWIZZLE":
        require(isinstance(obj, unreal.InputModifierSwizzleAxis),
                "Incorrect swizzle modifier")
        require(read(obj, "order") == unreal.InputAxisSwizzle.YXZ,
                "Incorrect swizzle axis order")

    elif kind == "NEGATE":
        require(isinstance(obj, unreal.InputModifierNegate),
                "Incorrect negate modifier")
        require(all(read(obj, axis) for axis in ("x", "y", "z")),
                "Incorrect negate axis flags")

    else:
        raise RuntimeError("Unknown modifier: " + kind)


def validate_context(context, actions):
    mappings = list(read(context, "mappings"))

    require(len(mappings) == len(BINDINGS),
            "Mapping count mismatch: {}".format(len(mappings)))

    expected = {
        (action, key): mods
        for action, key, mods in BINDINGS
    }

    seen = set()

    for item in mappings:
        action = read(item, "action")
        key = read(item, "key")

        require(action is not None, "Mapping without an action")

        action_name = action.get_name()
        key_name = str(key.get_editor_property("key_name"))

        pair = (action_name, key_name)

        require(pair in expected,
                "Unexpected mapping: {}".format(pair))
        require(pair not in seen,
                "Repeated mapping: {}".format(pair))

        require(
            action.get_path_name() == actions[action_name].get_path_name(),
            "Wrong action reference: " + action_name
        )

        mods = list(read(item, "modifiers"))
        wanted = expected[pair]

        require(len(mods) == len(wanted),
                "Modifier count mismatch: {}".format(pair))

        for obj, kind in zip(mods, wanted):
            check_modifier(obj, kind)

        seen.add(pair)

    require(seen == set(expected), "Missing mappings")


def build_input(mode):
    log("STEP=INPUT_ACTIONS")

    actions = {}

    for name, value_type in ACTIONS:
        factory = (
            unreal.InputAction_Factory()
            if mode == "CREATE" else None
        )

        obj = acquire(
            INPUT, name, unreal.InputAction, factory, mode
        )

        wanted = getattr(unreal.InputActionValueType, value_type)

        if mode == "CREATE":
            write(obj, "value_type", wanted)

        require(read(obj, "value_type") == wanted,
                "Incorrect action type: " + name)

        actions[name] = obj

    log("INPUT_ACTIONS_OK={}".format(len(actions)))

    log("STEP=INPUT_CONTEXT")

    factory = (
        unreal.InputMappingContext_Factory()
        if mode == "CREATE" else None
    )

    context = acquire(
        INPUT,
        "IMC_BVDefault",
        unreal.InputMappingContext,
        factory,
        mode
    )

    if mode == "CREATE":
        mappings = []

        for action_name, key_name, modifier_names in BINDINGS:
            item = unreal.EnhancedActionKeyMapping()

            item.set_editor_property("action", actions[action_name])
            item.set_editor_property("key", named_key(key_name))

            modifiers = [
                make_modifier(context, kind)
                for kind in modifier_names
            ]

            item.set_editor_property("modifiers", modifiers)
            mappings.append(item)

        write(context, "mappings", mappings)

    validate_context(context, actions)

    log("INPUT_CONTEXT_OK=1")
    log("INPUT_MAPPINGS_OK={}".format(len(BINDINGS)))
    log("INPUT_MODIFIERS_OK=5")

    return list(actions.values()) + [context]


WEAPON_SPECS = [
    ("VXR-4", "ASSAULT_RIFLE", 30, 120, 700,
     "FULL_AUTO", True, True, 1.2, 0.55),

    ("K-19", "ASSAULT_RIFLE", 30, 120, 620,
     "FULL_AUTO", True, True, 1.5, 0.58),

    ("MPX-9", "SUBMACHINE_GUN", 32, 160, 880,
     "FULL_AUTO", True, True, 1.9, 0.42),

    ("R-12", "SHOTGUN", 6, 24, 70,
     "SEMI_AUTO", False, True, 3.5, 0.80),

    ("P-17", "PISTOL", 17, 68, 320,
     "SEMI_AUTO", False, True, 2.0, 0.45),

    ("SR-8", "PRECISION_RIFLE", 5, 25, 55,
     "SEMI_AUTO", False, True, 0.25, 0.95),
]


def data_factory(cls):
    factory = unreal.DataAssetFactory()
    write(factory, "data_asset_class", cls)
    return factory


def check_value(obj, name, expected):
    actual = read(obj, name)

    if isinstance(expected, str):
        valid = str(actual) == expected
    elif isinstance(expected, float):
        valid = abs(float(actual) - expected) < 0.0001
    else:
        valid = actual == expected

    require(
        valid,
        "{}.{} expected {} got {}".format(
            obj.get_name(), name, expected, actual
        )
    )


def build_weapons(mode):
    log("STEP=WEAPON_DEFINITIONS")

    assets = []

    for spec in WEAPON_SPECS:
        (
            wid, category, magazine, reserve, rpm,
            fire_mode, auto, semi, spread, intensity
        ) = spec

        name = "DA_" + wid.replace("-", "")

        factory = (
            data_factory(unreal.BVWeaponDefinition)
            if mode == "CREATE" else None
        )

        obj = acquire(
            WEAPONS,
            name,
            unreal.BVWeaponDefinition,
            factory,
            mode
        )

        fields = {
            "weapon_id": wid,
            "display_name": wid,
            "category": getattr(unreal.BVWeaponCategory, category),
            "magazine_size": magazine,
            "starting_reserve_ammo": reserve,
            "rounds_per_minute": rpm,
            "default_fire_mode": getattr(unreal.BVFireMode, fire_mode),
            "supports_auto": auto,
            "supports_semi": semi,
            "base_spread_degrees": spread,
            "normalized_damage_intensity": intensity,
            # HOTFIX 022: hipfire viewmodel (lower-right, ahead of camera)
            "viewmodel_location": unreal.Vector(38.0, 16.0, -17.0),
        }

        for field, value in fields.items():
            if mode == "CREATE":
                write(obj, field, value)

            check_value(obj, field, value)

        assets.append(obj)

    log("WEAPON_DEFINITIONS_OK={}".format(len(assets)))

    return assets


def build_regions(mode):
    log("STEP=REGION_PROFILE")

    factory = (
        data_factory(unreal.BVRegionProfile)
        if mode == "CREATE" else None
    )

    obj = acquire(
        PHYSICS,
        "DA_BVRegionProfile_Mannequin",
        unreal.BVRegionProfile,
        factory,
        mode
    )

    entries = [
        ("head", "HEAD"),
        ("neck_01", "NECK"),
        ("neck_02", "NECK"),
        ("spine_01", "TORSO_LOWER"),
        ("spine_02", "TORSO_UPPER"),
        ("spine_03", "TORSO_UPPER"),
        ("spine_04", "TORSO_UPPER"),
        ("spine_05", "TORSO_UPPER"),
        ("pelvis", "PELVIS"),
    ]

    for suffix, side in (("l", "LEFT"), ("r", "RIGHT")):
        entries.extend([
            ("clavicle_" + suffix, "SHOULDER_" + side),
            ("upperarm_" + suffix, "UPPER_ARM_" + side),
            ("lowerarm_" + suffix, "FOREARM_" + side),
            ("forearm_" + suffix, "FOREARM_" + side),
            ("hand_" + suffix, "HAND_" + side),
            ("thigh_" + suffix, "THIGH_" + side),
            ("calf_" + suffix, "LOWER_LEG_" + side),
            ("foot_" + suffix, "FOOT_" + side),
            ("ball_" + suffix, "FOOT_" + side),
        ])

    bone_map = {}
    primary_map = {}

    for bone, region_name in entries:
        region = getattr(unreal.BVBodyRegion, region_name)
        bone_map[unreal.Name(bone)] = region

        if region not in primary_map:
            primary_map[region] = unreal.Name(bone)

    primary_map[unreal.BVBodyRegion.TORSO_UPPER] = unreal.Name(
        "spine_03"
    )

    if mode == "CREATE":
        write(obj, "bone_to_region", bone_map)
        write(obj, "primary_bone_for_region", primary_map)
        write(obj, "root_bone_name", "pelvis")

    actual_bones = {
        str(k): v for k, v in read(obj, "bone_to_region").items()
    }

    actual_primary = {
        k: str(v)
        for k, v in read(obj, "primary_bone_for_region").items()
    }

    expected_bones = {
        str(k): v for k, v in bone_map.items()
    }

    expected_primary = {
        k: str(v) for k, v in primary_map.items()
    }

    require(actual_bones == expected_bones,
            "Bone-to-region map mismatch")

    require(actual_primary == expected_primary,
            "Primary region bone map mismatch")

    require(str(read(obj, "root_bone_name")) == "pelvis",
            "Incorrect root bone")

    log("REGION_PROFILE_OK=1")
    log("BONE_ALIASES_OK={}".format(len(actual_bones)))
    log("PRIMARY_REGIONS_OK={}".format(len(actual_primary)))

    return [obj]


def expected_paths():
    result = [
        asset_path(INPUT, name)
        for name, _ in ACTIONS
    ]

    result.append(asset_path(INPUT, "IMC_BVDefault"))

    result.extend(
        asset_path(WEAPONS, "DA_" + spec[0].replace("-", ""))
        for spec in WEAPON_SPECS
    )

    result.append(
        asset_path(PHYSICS, "DA_BVRegionProfile_Mannequin")
    )

    return result


def run(mode):
    require(mode in ("CREATE", "VERIFY"), "Invalid generation mode")

    version = unreal.SystemLibrary.get_engine_version()

    require(version.startswith("5.4.4-"),
            "Unexpected Unreal version: " + version)

    log("ENGINE=" + version)
    log("MODE=" + mode)

    require(len(ACTIONS) == 21, "Invalid action count")
    require(len(BINDINGS) == 25, "Invalid binding count")

    paths = expected_paths()

    require(len(paths) == 29, "Invalid expected asset count")
    require(len(set(paths)) == 29, "Repeated asset path")

    if mode == "CREATE":
        for path in paths:
            require(
                not os.path.exists(disk_path(path)),
                "Existing disk asset: " + path
            )

            require(
                not EAL.does_asset_exist(path),
                "Existing registered asset: " + path
            )

        for folder in (INPUT, WEAPONS, PHYSICS):
            if not EAL.does_directory_exist(folder):
                require(
                    EAL.make_directory(folder),
                    "Could not create folder: " + folder
                )

    else:
        for path in paths:
            require(
                os.path.isfile(disk_path(path)),
                "Missing saved file: " + path
            )

    log("PREFLIGHT_OK")

    assets = []
    assets.extend(build_input(mode))
    assets.extend(build_weapons(mode))
    assets.extend(build_regions(mode))

    require(len(assets) == 29, "Invalid generated asset count")

    log("IN_MEMORY_VALIDATION_OK=29")

    if mode == "CREATE":
        log("STEP=SAVE_ASSETS")

        for obj in assets:
            save(obj)

        log("SAVE_CALLS_OK=29")

    for path in paths:
        filename = disk_path(path)

        require(os.path.isfile(filename),
                "Asset not saved on disk: " + path)

        require(os.path.getsize(filename) > 0,
                "Empty asset file: " + path)

    log("DISK_FILES_OK=29")
    log("VALIDATED_ASSETS=29")
    log("FINISHED=" + mode)