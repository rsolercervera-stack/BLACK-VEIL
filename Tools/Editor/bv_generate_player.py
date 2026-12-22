"""BLACK VEIL - UE 5.4 player and laboratory GameMode generation."""

import os
import unreal


ROOT = "/Game/BlackVeil"
INPUT_DIR = ROOT + "/Data/Input"

PLAYER_DIR = ROOT + "/Characters/Player"
PLAYER_NAME = "BP_BVPlayerCharacter"
PLAYER_PATH = PLAYER_DIR + "/" + PLAYER_NAME

MODE_DIR = ROOT + "/Developer"
MODE_NAME = "BP_BVLabGameMode"
MODE_PATH = MODE_DIR + "/" + MODE_NAME

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
BEL = unreal.BlueprintEditorLibrary


INPUT_PROPERTIES = {
    "mapping_context": "IMC_BVDefault",
    "move_action": "IA_Move",
    "look_action": "IA_Look",
    "jump_action": "IA_Jump",
    "sprint_action": "IA_Sprint",
    "crouch_action": "IA_Crouch",
    "prone_action": "IA_Prone",
    "lean_action": "IA_Lean",
    "interact_action": "IA_Interact",
    "fire_action": "IA_Fire",
    "aim_action": "IA_Aim",
    "reload_action": "IA_Reload",
    "fire_mode_action": "IA_FireMode",
    "inspect_action": "IA_Inspect",
    "flashlight_action": "IA_Flashlight",
    "weapon_slot1_action": "IA_WeaponSlot1",
    "weapon_slot2_action": "IA_WeaponSlot2",
    "weapon_slot3_action": "IA_WeaponSlot3",
    "dev_menu_action": "IA_DevMenu",
    "mission_action": "IA_Missions",
    "squad_action": "IA_Squad",
    "free_look_action": "IA_FreeLook",
}


def log(message):
    unreal.log("[BV_PLAYER] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def disk_path(package):
    require(package.startswith("/Game/"),
            "Invalid content path: " + package)

    relative = package[len("/Game/"):] + ".uasset"

    content = unreal.Paths.convert_relative_path_to_full(
        unreal.Paths.project_content_dir()
    )

    return os.path.join(content, *relative.split("/"))


def load_native(name):
    path = "/Script/BlackVeil." + name
    cls = unreal.load_class(None, path)

    require(cls is not None, "Missing native class: " + path)

    return cls


def object_path(obj):
    return obj.get_path_name() if obj is not None else "<None>"


def read(obj, prop):
    try:
        return obj.get_editor_property(prop)
    except Exception as exc:
        raise RuntimeError(
            "Read {}.{}: {}".format(
                obj.get_name(), prop, exc
            )
        ) from exc


def write(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
    except Exception as exc:
        raise RuntimeError(
            "Write {}.{}: {}".format(
                obj.get_name(), prop, exc
            )
        ) from exc


def check_reference(obj, prop, expected):
    actual = read(obj, prop)

    require(
        actual is not None,
        "Empty reference: {}.{}".format(obj.get_name(), prop)
    )

    require(
        object_path(actual) == object_path(expected),
        "Reference mismatch {}.{}: expected {}, got {}".format(
            obj.get_name(), prop,
            object_path(expected), object_path(actual)
        )
    )


def prepare_folder(folder):
    if not EAL.does_directory_exist(folder):
        require(
            EAL.make_directory(folder),
            "Could not create directory: " + folder
        )


def load_inputs():
    refs = {}

    for prop, name in INPUT_PROPERTIES.items():
        path = INPUT_DIR + "/" + name

        require(os.path.isfile(disk_path(path)),
                "Missing input file: " + path)

        obj = EAL.load_asset(path)

        require(obj is not None, "Could not load input: " + path)

        expected_type = (
            unreal.InputMappingContext
            if prop == "mapping_context"
            else unreal.InputAction
        )

        require(isinstance(obj, expected_type),
                "Wrong input asset type: " + path)

        refs[prop] = obj

    require(len(refs) == 22, "Expected 22 input references")

    log("INPUT_REFERENCES_LOADED=22")

    return refs


def create_blueprint(folder, name, parent):
    path = folder + "/" + name

    require(not os.path.exists(disk_path(path)),
            "Refusing to replace disk file: " + path)

    require(not EAL.does_asset_exist(path),
            "Refusing to replace asset: " + path)

    factory = unreal.BlueprintFactory()

    write(factory, "parent_class", parent)

    bp = TOOLS.create_asset(
        name,
        folder,
        unreal.Blueprint,
        factory
    )

    require(bp is not None, "Blueprint creation failed: " + path)
    require(isinstance(bp, unreal.Blueprint),
            "Invalid Blueprint object: " + path)

    log("CREATED=" + path)

    BEL.compile_blueprint(bp)

    log("COMPILE_REQUESTED=" + name)

    return bp


def load_blueprint(path):
    require(os.path.isfile(disk_path(path)),
            "Missing Blueprint file: " + path)

    bp = EAL.load_asset(path)

    require(bp is not None, "Could not load Blueprint: " + path)
    require(isinstance(bp, unreal.Blueprint),
            "Wrong Blueprint asset class: " + path)

    return bp


def generated_class(bp, package, parent):
    cls = BEL.generated_class(bp)

    require(cls is not None,
            "Missing generated class: " + package)

    name = package.rsplit("/", 1)[-1]

    expected_path = package + "." + name + "_C"

    require(
        object_path(cls) == expected_path,
        "Unexpected generated class: " + object_path(cls)
    )

    require(object_path(cls) != object_path(parent),
            "Generated class equals native parent: " + package)

    cdo = unreal.get_default_object(cls)

    require(cdo is not None,
            "Missing Blueprint default object: " + package)

    require(
        object_path(cdo.get_class()) == object_path(cls),
        "Wrong class default object: " + package
    )

    parent_cdo = unreal.get_default_object(parent)
    parent_type = type(parent_cdo)

    require(isinstance(cdo, parent_type),
            "Blueprint does not inherit expected native class: " + package)

    require(object_path(cdo) != object_path(parent_cdo),
            "Refusing to modify native class defaults")

    log("GENERATED_CLASS=" + object_path(cls))

    return cls, cdo


def save_blueprint(bp):
    result = EAL.save_loaded_asset(bp, False)

    require(result,
            "Could not save Blueprint: " + bp.get_path_name())

    log("SAVED=" + bp.get_name())


def validate_player(cdo, refs):
    for prop, expected in refs.items():
        check_reference(cdo, prop, expected)

    log("PLAYER_REFERENCES_OK=22")


def validate_mode(cdo, player_class, controller_class):
    check_reference(cdo, "default_pawn_class", player_class)

    log("DEFAULT_PAWN_OK")

    check_reference(cdo, "player_controller_class", controller_class)

    log("PLAYER_CONTROLLER_OK")


def run(mode):
    require(mode in ("CREATE", "VERIFY"), "Invalid operation mode")

    version = unreal.SystemLibrary.get_engine_version()

    require(version.startswith("5.4.4-"),
            "Unexpected Unreal Engine version: " + version)

    log("ENGINE=" + version)
    log("MODE=" + mode)

    player_parent = load_native("BVPlayerCharacter")
    mode_parent = load_native("BVGameMode")
    controller_class = load_native("BVPlayerController")

    paths = (PLAYER_PATH, MODE_PATH)

    for path in paths:
        if mode == "CREATE":
            require(
                not os.path.exists(disk_path(path)),
                "Blueprint already exists on disk: " + path
            )

            require(
                not EAL.does_asset_exist(path),
                "Blueprint already registered: " + path
            )

        else:
            require(
                os.path.isfile(disk_path(path)),
                "Blueprint file not found: " + path
            )

    if mode == "CREATE":
        prepare_folder(PLAYER_DIR)
        prepare_folder(MODE_DIR)

    log("PREFLIGHT_OK")

    refs = load_inputs()

    native_player = unreal.get_default_object(player_parent)
    native_mode = unreal.get_default_object(mode_parent)

    native_inputs = {
        prop: object_path(read(native_player, prop))
        for prop in refs
    }

    native_pawn = object_path(
        read(native_mode, "default_pawn_class")
    )

    log("NATIVE_DEFAULTS_RECORDED")

    log("STEP=PLAYER_BLUEPRINT")

    if mode == "CREATE":
        player_bp = create_blueprint(
            PLAYER_DIR, PLAYER_NAME, player_parent
        )
    else:
        player_bp = load_blueprint(PLAYER_PATH)

    player_class, player_cdo = generated_class(
        player_bp, PLAYER_PATH, player_parent
    )

    if mode == "CREATE":
        log("STEP=ASSIGN_INPUT_REFERENCES")

        player_bp.modify()
        player_cdo.modify()

        for prop, value in refs.items():
            write(player_cdo, prop, value)

        log("INPUT_REFERENCES_ASSIGNED=22")

    validate_player(player_cdo, refs)

    log("PLAYER_BLUEPRINT_OK")

    log("STEP=GAMEMODE_BLUEPRINT")

    if mode == "CREATE":
        mode_bp = create_blueprint(
            MODE_DIR, MODE_NAME, mode_parent
        )
    else:
        mode_bp = load_blueprint(MODE_PATH)

    mode_class, mode_cdo = generated_class(
        mode_bp, MODE_PATH, mode_parent
    )

    if mode == "CREATE":
        mode_bp.modify()
        mode_cdo.modify()

        write(mode_cdo, "default_pawn_class", player_class)

        log("DEFAULT_PAWN_ASSIGNED")

    validate_mode(mode_cdo, player_class, controller_class)

    log("GAMEMODE_BLUEPRINT_OK")

    for prop, initial_path in native_inputs.items():
        require(
            object_path(read(native_player, prop)) == initial_path,
            "Native player defaults changed: " + prop
        )

    require(
        object_path(read(native_mode, "default_pawn_class")) == native_pawn,
        "Native GameMode defaults changed"
    )

    log("NATIVE_DEFAULTS_UNCHANGED")

    if mode == "CREATE":
        log("STEP=SAVE_BLUEPRINTS")

        save_blueprint(player_bp)
        save_blueprint(mode_bp)

        log("BLUEPRINT_SAVE_CALLS_OK=2")

    for path in paths:
        filename = disk_path(path)

        require(os.path.isfile(filename),
                "Blueprint file missing: " + filename)

        require(os.path.getsize(filename) > 0,
                "Empty Blueprint file: " + filename)

    log("BLUEPRINT_DISK_FILES_OK=2")

    loaded_player_class = EAL.load_blueprint_class(PLAYER_PATH)
    loaded_mode_class = EAL.load_blueprint_class(MODE_PATH)

    require(
        object_path(loaded_player_class) == object_path(player_class),
        "Player class reload mismatch"
    )

    require(
        object_path(loaded_mode_class) == object_path(mode_class),
        "GameMode class reload mismatch"
    )

    log("BLUEPRINT_CLASSES_OK=2")
    log("VALIDATED_BLUEPRINTS=2")
    log("FINISHED=" + mode)