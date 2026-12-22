"""BLACK VEIL - Physics laboratory generation for Unreal Engine 5.4."""

import math
import os
import unreal


ROOT = "/Game/BlackVeil"
MAP_DIR = ROOT + "/Maps/Development"
MAP_PATH = MAP_DIR + "/L_PhysicsLab"

PLAYER_PATH = ROOT + "/Characters/Player/BP_BVPlayerCharacter"
MODE_PATH = ROOT + "/Developer/BP_BVLabGameMode"

CUBE_PATH = "/Engine/BasicShapes/Cube.Cube"

EAL = unreal.EditorAssetLibrary

LEVELS = unreal.get_editor_subsystem(
    unreal.LevelEditorSubsystem
)

ACTORS = unreal.get_editor_subsystem(
    unreal.EditorActorSubsystem
)

EDITOR = unreal.get_editor_subsystem(
    unreal.UnrealEditorSubsystem
)


def log(message):
    unreal.log("[BV_LAB] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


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


def path_of(obj):
    return obj.get_path_name() if obj is not None else "<None>"


def vector(x, y, z):
    return unreal.Vector(float(x), float(y), float(z))


def rotation(pitch=0.0, yaw=0.0, roll=0.0):
    return unreal.Rotator(
        roll=float(roll),
        pitch=float(pitch),
        yaw=float(yaw)
    )


def map_disk_path():
    content = unreal.Paths.convert_relative_path_to_full(
        unreal.Paths.project_content_dir()
    )

    return os.path.join(
        content,
        "BlackVeil",
        "Maps",
        "Development",
        "L_PhysicsLab.umap"
    )


def native_class(name):
    cls = unreal.load_class(
        None,
        "/Script/BlackVeil." + name
    )

    require(cls is not None,
            "Missing native class: " + name)

    return cls


def get_world():
    world = EDITOR.get_editor_world()

    require(world is not None,
            "Editor world is unavailable")

    return world


def get_world_settings(world):
    if hasattr(world, "get_world_settings"):
        settings = world.get_world_settings()

        if settings is not None:
            return settings

    settings = unreal.GameplayStatics.get_all_actors_of_class(
        world,
        unreal.WorldSettings
    )

    require(len(settings) == 1,
            "WorldSettings count: {}".format(len(settings)))

    return settings[0]


def architecture_specs():
    specs = [
        ("BV_Floor", (0, 0, -10), (24, 24, 0.2), 0),
        ("BV_Ceiling", (0, 0, 610), (24, 24, 0.2), 0),

        ("BV_Wall_North", (0, 1200, 300), (24, 0.2, 6), 0),
        ("BV_Wall_South", (0, -1200, 300), (24, 0.2, 6), 0),
        ("BV_Wall_East", (1200, 0, 300), (0.2, 24, 6), 0),
        ("BV_Wall_West", (-1200, 0, 300), (0.2, 24, 6), 0),

        ("BV_Platform_Stairs", (-650, 750, 80), (4, 4, 1.6), 0),
        ("BV_Platform_Ramp", (900, -750, 80), (4, 3, 1.6), 0),
    ]

    for index in range(8):
        height = float((index + 1) * 20)

        specs.append((
            "BV_Stair_{:02d}".format(index + 1),
            (-650, 175 + index * 50, height / 2.0),
            (2.5, 0.5, height / 100.0),
            0
        ))

    rise = 160.0
    run = 500.0
    thickness = 12.0

    angle = math.atan2(rise, run)
    length = math.sqrt(rise * rise + run * run)

    specs.append((
        "BV_Ramp",
        (
            450.0 + math.sin(angle) * thickness / 2.0,
            -750.0,
            80.0 - math.cos(angle) * thickness / 2.0
        ),
        (length / 100.0, 3.0, thickness / 100.0),
        math.degrees(angle)
    ))

    require(len(specs) == 17,
            "Invalid architecture specification count")

    return specs


def prop_specs():
    return [
        (
            "BV_Prop_{:02d}".format(i + 1),
            (
                -200 + (i % 4) * 220,
                500 + (i // 4) * 250,
                30
            )
        )
        for i in range(8)
    ]


def light_specs():
    return [
        ("BV_Light_01", (-600, -600, 500)),
        ("BV_Light_02", (600, -600, 500)),
        ("BV_Light_03", (-600, 600, 500)),
        ("BV_Light_04", (600, 600, 500)),
    ]


def spawn(cls, label, location, pitch=0.0):
    actor = ACTORS.spawn_actor_from_class(
        cls,
        vector(*location),
        rotation(pitch=pitch),
        False
    )

    require(actor is not None,
            "Spawn failed: " + label)

    actor.set_actor_label(label)

    require(actor.get_actor_label() == label,
            "Could not assign actor label: " + label)

    return actor


def build_architecture(cube):
    log("STEP=BUILD_ARCHITECTURE")

    for label, location, scale, pitch in architecture_specs():
        actor = spawn(
            unreal.StaticMeshActor,
            label,
            location,
            pitch
        )

        component = actor.get_component_by_class(
            unreal.StaticMeshComponent
        )

        require(component is not None,
                "Missing mesh component: " + label)

        component.set_mobility(
            unreal.ComponentMobility.MOVABLE
        )

        component.set_static_mesh(cube)

        component.set_collision_profile_name("BlockAll")

        actor.set_actor_scale3d(vector(*scale))

        component.set_mobility(
            unreal.ComponentMobility.STATIC
        )

        require(
            path_of(read(component, "static_mesh")) == path_of(cube),
            "Incorrect mesh: " + label
        )

    log("ARCHITECTURE_CREATED=17")


def build_props(prop_class):
    log("STEP=BUILD_PHYSICS_PROPS")

    for label, location in prop_specs():
        actor = spawn(prop_class, label, location)

        component = actor.get_component_by_class(
            unreal.StaticMeshComponent
        )

        require(component is not None,
                "Missing dynamic component: " + label)

        component.set_mobility(
            unreal.ComponentMobility.MOVABLE
        )

        component.set_simulate_physics(False)

        actor.set_actor_scale3d(
            vector(0.5, 0.5, 0.5)
        )

        component.set_collision_profile_name("PhysicsActor")
        component.set_simulate_physics(True)

    log("PHYSICS_PROPS_CREATED=8")


def build_lights():
    log("STEP=BUILD_LIGHTS")

    for label, location in light_specs():
        actor = spawn(
            unreal.PointLight,
            label,
            location
        )

        component = actor.get_component_by_class(
            unreal.PointLightComponent
        )

        require(component is not None,
                "Missing light component: " + label)

        component.set_mobility(
            unreal.ComponentMobility.MOVABLE
        )

        write(component, "intensity", 8000.0)
        write(component, "attenuation_radius", 2000.0)

    log("LIGHTS_CREATED=4")


def build_player_start():
    log("STEP=BUILD_PLAYER_START")

    spawn(
        unreal.PlayerStart,
        "BV_PlayerStart",
        (-900, 0, 110)
    )

    log("PLAYER_START_CREATED=1")


def build_spawner(spawner_class):
    log("STEP=BUILD_TEST_SPAWNER")

    spawn(
        spawner_class,
        "BV_TestCharacterSpawner",
        (0, 0, 0)
    )

    log("SPAWNER_CREATED=1")


def near_vector(actual, expected, tolerance=0.1):
    return (
        abs(actual.x - expected[0]) <= tolerance and
        abs(actual.y - expected[1]) <= tolerance and
        abs(actual.z - expected[2]) <= tolerance
    )


def get_lab_actors():
    result = {}

    for actor in ACTORS.get_all_level_actors():
        label = actor.get_actor_label()

        if not label.startswith("BV_"):
            continue

        require(label not in result,
                "Duplicate lab actor label: " + label)

        result[label] = actor

    return result


def validate_lab(cube, mode_class, player_class,
                 prop_class, spawner_class):
    log("STEP=VALIDATE_LAB")

    world = get_world()
    settings = get_world_settings(world)

    actual_mode = read(settings, "default_game_mode")

    require(
        path_of(actual_mode) == path_of(mode_class),
        "World GameMode mismatch: " + path_of(actual_mode)
    )

    log("GAMEMODE_OK")

    mode_cdo = unreal.get_default_object(mode_class)

    actual_player = read(mode_cdo, "default_pawn_class")

    require(
        path_of(actual_player) == path_of(player_class),
        "Default player mismatch"
    )

    log("PLAYER_CLASS_OK")

    actors = get_lab_actors()

    log("LAB_ACTORS_FOUND={}".format(len(actors)))

    def require_actor(label):
        require(label in actors,
                "Missing lab actor: " + label)

        return actors[label]

    stairs = 0

    for label, location, scale, pitch in architecture_specs():
        actor = require_actor(label)

        require(isinstance(actor, unreal.StaticMeshActor),
                "Incorrect architecture actor: " + label)

        component = actor.get_component_by_class(
            unreal.StaticMeshComponent
        )

        require(component is not None,
                "Missing architecture component: " + label)

        require(
            path_of(read(component, "static_mesh")) == path_of(cube),
            "Architecture mesh mismatch: " + label
        )

        require(
            read(component, "mobility") == unreal.ComponentMobility.STATIC,
            "Architecture must be static: " + label
        )

        require(
            near_vector(actor.get_actor_location(), location),
            "Architecture position mismatch: " + label
        )

        require(
            near_vector(actor.get_actor_scale3d(), scale, 0.005),
            "Architecture scale mismatch: " + label
        )

        require(
            abs(actor.get_actor_rotation().pitch - pitch) < 0.1,
            "Architecture pitch mismatch: " + label
        )

        require(
            str(component.get_collision_profile_name()) == "BlockAll",
            "Architecture collision mismatch: " + label
        )

        if label.startswith("BV_Stair_"):
            stairs += 1

    require(stairs == 8, "Stair count mismatch")

    log("ARCHITECTURE_OK=17")
    log("STAIRS_OK=8")

    for label, location in prop_specs():
        actor = require_actor(label)

        require(
            path_of(actor.get_class()) == path_of(prop_class),
            "Incorrect physics actor: " + label
        )

        component = actor.get_component_by_class(
            unreal.StaticMeshComponent
        )

        require(component is not None,
                "Physics component missing: " + label)

        require(
            read(component, "mobility") == unreal.ComponentMobility.MOVABLE,
            "Physics component not movable: " + label
        )

        require(
            path_of(read(component, "static_mesh")) == path_of(cube),
            "Physics mesh mismatch: " + label
        )

        require(
            near_vector(actor.get_actor_location(), location),
            "Physics position mismatch: " + label
        )

        require(
            near_vector(actor.get_actor_scale3d(), (0.5, 0.5, 0.5), 0.005),
            "Physics scale mismatch: " + label
        )

        require(
            str(component.get_collision_profile_name()) == "PhysicsActor",
            "Physics collision profile mismatch: " + label
        )

    log("PHYSICS_PROPS_OK=8")

    for label, location in light_specs():
        actor = require_actor(label)

        require(isinstance(actor, unreal.PointLight),
                "Incorrect light actor: " + label)

        component = actor.get_component_by_class(
            unreal.PointLightComponent
        )

        require(component is not None,
                "Light component missing: " + label)

        require(
            read(component, "mobility") == unreal.ComponentMobility.MOVABLE,
            "Light mobility mismatch: " + label
        )

        require(
            abs(float(read(component, "intensity")) - 8000.0) < 0.1,
            "Light intensity mismatch: " + label
        )

        require(
            abs(float(read(component, "attenuation_radius")) - 2000.0) < 0.1,
            "Light radius mismatch: " + label
        )

        require(
            near_vector(actor.get_actor_location(), location),
            "Light location mismatch: " + label
        )

    log("LIGHTS_OK=4")

    start = require_actor("BV_PlayerStart")

    require(isinstance(start, unreal.PlayerStart),
            "Unexpected PlayerStart class")

    require(
        near_vector(start.get_actor_location(), (-900, 0, 110)),
        "PlayerStart location mismatch"
    )

    start_rotation = start.get_actor_rotation()

    require(
        abs(start_rotation.pitch) < 0.1 and
        abs(start_rotation.yaw) < 0.1 and
        abs(start_rotation.roll) < 0.1,
        "PlayerStart orientation mismatch"
    )

    all_starts = [
        actor for actor in ACTORS.get_all_level_actors()
        if isinstance(actor, unreal.PlayerStart)
    ]

    require(len(all_starts) == 1,
            "Unexpected PlayerStart count: {}".format(len(all_starts)))

    log("PLAYER_START_OK=1")

    spawner = require_actor("BV_TestCharacterSpawner")

    require(
        path_of(spawner.get_class()) == path_of(spawner_class),
        "Test spawner class mismatch"
    )

    offsets = list(read(spawner, "spawn_point_offsets"))

    require(len(offsets) == 4,
            "Unexpected spawn point count: {}".format(len(offsets)))

    expected_offsets = [
        (300, 0, 120),
        (300, 180, 120),
        (300, -180, 120),
        (480, 0, 120),
    ]

    for actual, expected in zip(offsets, expected_offsets):
        require(
            near_vector(actual, expected),
            "Test spawn offset mismatch"
        )

    character_class = read(spawner, "test_character_class")

    require(
        path_of(character_class) == "/Script/BlackVeil.BVTestCharacter",
        "Unexpected test character class: " + path_of(character_class)
    )

    log("SPAWNER_OK=1")
    log("SPAWN_OFFSETS_OK=4")

    require(len(actors) == 31,
            "Unexpected lab actor count: {}".format(len(actors)))

    log("VALIDATED_ACTORS=31")


def run(mode):
    require(mode in ("CREATE", "VERIFY"),
            "Invalid generation operation")

    version = unreal.SystemLibrary.get_engine_version()

    require(version.startswith("5.4.4-"),
            "Unexpected Unreal Engine version: " + version)

    log("ENGINE=" + version)
    log("MODE=" + mode)
    log("MAP=" + MAP_PATH)

    require(LEVELS is not None,
            "LevelEditorSubsystem unavailable")

    require(ACTORS is not None,
            "EditorActorSubsystem unavailable")

    require(EDITOR is not None,
            "UnrealEditorSubsystem unavailable")

    cube = unreal.load_asset(CUBE_PATH)

    require(cube is not None,
            "Engine cube mesh unavailable")

    log("CUBE_MESH_OK")

    player_class = EAL.load_blueprint_class(PLAYER_PATH)
    mode_class = EAL.load_blueprint_class(MODE_PATH)

    require(player_class is not None,
            "Player Blueprint class unavailable")

    require(mode_class is not None,
            "GameMode Blueprint class unavailable")

    log("PLAYER_BLUEPRINT=" + path_of(player_class))
    log("GAMEMODE_BLUEPRINT=" + path_of(mode_class))

    prop_class = native_class("BVResettableProp")
    spawner_class = native_class("BVTestCharacterSpawner")

    log("NATIVE_LAB_CLASSES_OK=2")

    mode_cdo = unreal.get_default_object(mode_class)

    require(
        path_of(read(mode_cdo, "default_pawn_class")) == path_of(player_class),
        "GameMode does not reference the player Blueprint"
    )

    require(
        len(architecture_specs()) == 17,
        "Architecture preflight failed"
    )

    require(len(prop_specs()) == 8,
            "Physics preflight failed")

    require(len(light_specs()) == 4,
            "Lighting preflight failed")

    filename = map_disk_path()

    if mode == "CREATE":
        require(
            not os.path.exists(filename),
            "Refusing existing map: " + filename
        )

        if not EAL.does_directory_exist(MAP_DIR):
            require(
                EAL.make_directory(MAP_DIR),
                "Could not create map directory"
            )
    else:
        require(
            os.path.isfile(filename),
            "Map missing on disk: " + filename
        )

    log("PREFLIGHT_OK")

    if mode == "CREATE":
        log("STEP=NEW_LEVEL")

        require(
            LEVELS.new_level(MAP_PATH, False),
            "LevelEditorSubsystem.new_level failed"
        )
    else:
        log("STEP=LOAD_LEVEL")

        require(
            LEVELS.load_level(MAP_PATH),
            "LevelEditorSubsystem.load_level failed"
        )

    world = get_world()

    log("WORLD=" + path_of(world))

    require(
        path_of(world).split(".")[0] == MAP_PATH,
        "Unexpected editor world: " + path_of(world)
    )

    log("LEVEL_OPEN_OK")

    if mode == "CREATE":
        log("STEP=ASSIGN_GAMEMODE")

        settings = get_world_settings(world)

        settings.modify()

        write(settings, "default_game_mode", mode_class)

        require(
            path_of(read(settings, "default_game_mode")) == path_of(mode_class),
            "Could not assign laboratory GameMode"
        )

        log("GAMEMODE_ASSIGNED")

        build_architecture(cube)
        build_props(prop_class)
        build_lights()
        build_player_start()
        build_spawner(spawner_class)

    validate_lab(
        cube,
        mode_class,
        player_class,
        prop_class,
        spawner_class
    )

    if mode == "CREATE":
        log("STEP=SAVE_LEVEL")

        require(
            LEVELS.save_current_level(),
            "LevelEditorSubsystem.save_current_level failed"
        )

        log("LEVEL_SAVE_OK")

    require(
        os.path.isfile(filename),
        "Saved map file is missing"
    )

    require(
        os.path.getsize(filename) > 0,
        "Saved map is empty"
    )

    log("MAP_BYTES={}".format(os.path.getsize(filename)))
    log("MAP_DISK_OK")
    log("FINISHED=" + mode)