"""BLACK VEIL - UE 5.4 training range generation (Phase 017).

Builds /Game/BlackVeil/Maps/Development/L_TrainingRange: an industrial
indoor training hall (60 m lane) with firing bench, 4 swinging training
targets at 10/20/30/40 m, paper targets on the back wall, cover barriers,
stairs + ramp, functional door, physics props corner, test characters and
distanced lane stripes. Materials are assigned from the MI_BV_* library
when present (created by bv_generate_materials.py). L_PhysicsLab is left
untouched. Modes: CREATE (UPSERT for this map only), VERIFY.
"""
import os
import unreal

ROOT = "/Game/BlackVeil"
MAP_DIR = ROOT + "/Maps/Development"
MAP_NAME = "L_TrainingRange"
MAP_PATH = MAP_DIR + "/" + MAP_NAME
PLAYER_PATH = ROOT + "/Characters/Player/BP_BVPlayerCharacter"
MODE_PATH = ROOT + "/Developer/BP_BVLabGameMode"
CUBE_PATH = "/Engine/BasicShapes/Cube.Cube"
CYLINDER_PATH = "/Engine/BasicShapes/Cylinder.Cylinder"
SPHERE_PATH = "/Engine/BasicShapes/Sphere.Sphere"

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

# label prefix -> MI path under /Game/BlackVeil/Materials/Instances/
MATERIAL_BY_PREFIX = [
    ("BV_Range_Floor", "MI_BV_ConcreteFloor"),
    ("BV_Range_Wall", "MI_BV_ConcreteWall"),
    ("BV_Range_Ceiling", "MI_BV_ConcreteWall"),
    ("BV_Range_Column", "MI_BV_DarkSteel"),
    ("BV_Range_Beam", "MI_BV_DarkSteel"),
    ("BV_Range_Bench", "MI_BV_DarkSteel"),
    ("BV_Range_Barrier", "MI_BV_ConcreteWall"),
    ("BV_Range_Stairs", "MI_BV_ConcreteFloor"),
    ("BV_Range_Crate", "MI_BV_CrateWood"),
    ("BV_Range_Stripe", "MI_BV_SafetyYellow"),
    ("BV_Range_LightFix", "MI_BV_IndustrialLight"),
    ("BV_Range_PaperTarget", "MI_BV_TrainingTarget"),
    ("BV_Range_Conduit", "MI_BV_BrushedSteel"),
]


def log(message):
    unreal.log("[BV_RANGE] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def read(obj, prop):
    return obj.get_editor_property(prop)


def write(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
    except Exception as exc:
        raise RuntimeError("Write {}.{}: {}".format(obj.get_name(), prop, exc)) from exc


def safe_write(obj, prop, value, where):
    try:
        obj.set_editor_property(prop, value)
    except Exception as exc:
        log("WARN {} {}.{}: {}".format(where, obj.get_name(), prop, exc))


def path_of(obj):
    return obj.get_path_name() if obj is not None else "<None>"


def vector(x, y, z):
    return unreal.Vector(float(x), float(y), float(z))


def rotation(pitch=0.0, yaw=0.0, roll=0.0):
    return unreal.Rotator(roll=float(roll), pitch=float(pitch), yaw=float(yaw))


def map_disk_path():
    content = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
    return os.path.join(content, "BlackVeil", "Maps", "Development", MAP_NAME + ".umap")


def native_class(name):
    cls = unreal.load_class(None, "/Script/BlackVeil." + name)
    require(cls is not None, "Missing native class: " + name)
    return cls


def get_world():
    world = EDITOR.get_editor_world()
    require(world is not None, "Editor world is unavailable")
    return world


def get_world_settings(world):
    settings = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.WorldSettings)
    require(len(settings) == 1, "WorldSettings count: {}".format(len(settings)))
    return settings[0]


def spawn(cls, label, location, rot=None, scale=None):
    actor = ACTORS.spawn_actor_from_class(cls, vector(*location), rot or rotation(), False)
    require(actor is not None, "Spawn failed: " + label)
    actor.set_actor_label(label)
    require(actor.get_actor_label() == label, "Could not assign label: " + label)
    if scale:
        actor.set_actor_scale3d(vector(*scale))
    return actor


def box(label, location, scale, cube, rot=None, material=None, mobility="static"):
    actor = spawn(unreal.StaticMeshActor, label, location, rot, scale)
    component = actor.get_component_by_class(unreal.StaticMeshComponent)
    require(component is not None, "Missing mesh component: " + label)
    component.set_static_mesh(cube)
    component.set_collision_profile_name("BlockAll")
    component.set_mobility(
        unreal.ComponentMobility.MOVABLE if mobility == "movable"
        else unreal.ComponentMobility.STATIC)
    if material:
        component.set_material(0, material)
    return actor


def load_materials():
    materials = {}
    base = ROOT + "/Materials/Instances/"
    names = {name for _, name in MATERIAL_BY_PREFIX}
    for name in names:
        mat = EAL.load_asset(base + name)
        if mat is not None:
            materials[name] = mat
        else:
            log("WARN material instance missing (flat fallback): " + name)
    return materials


def material_for(label, materials):
    for prefix, name in MATERIAL_BY_PREFIX:
        if label.startswith(prefix):
            return materials.get(name)
    return None


def find_first_asset(paths):
    for path in paths:
        obj = EAL.load_asset(path)
        if obj is not None:
            return obj, path
    return None, None


def configure_skeletal(actor, label):
    comp = actor.get_component_by_class(unreal.SkeletalMeshComponent)
    if comp is None:
        log("WARN {}: no skeletal mesh component".format(label))
        return False
    mesh, mesh_path = find_first_asset(SK_CANDIDATES)
    if mesh is None:
        log("WARN {}: no engine mannequin mesh found (capsule proxy remains)".format(label))
        return False
    try:
        comp.set_skeletal_mesh(mesh)
    except Exception as exc:
        log("WARN {} set_skeletal_mesh: {}".format(label, exc))
        return False
    log("SKELETAL_MESH={} -> {}".format(label, mesh_path))
    physics, pa_path = find_first_asset(PA_CANDIDATES)
    if physics is not None:
        try:
            comp.set_editor_property("physics_asset_override", physics)
            log("PHYSICS_ASSET={} -> {}".format(label, pa_path))
        except Exception as exc:
            log("WARN {} physics_asset_override: {}".format(label, exc))
    else:
        log("WARN {}: mesh found but no physics asset candidate loaded".format(label))
    abp, abp_path = find_first_asset(ABP_CANDIDATES)
    if abp is not None and isinstance(abp, unreal.AnimBlueprint):
        try:
            comp.set_editor_property("animation_mode", unreal.AnimationMode.ANIMATION_BLUEPRINT)
            gen = unreal.BlueprintEditorLibrary.generated_class(abp)
            if gen is not None:
                comp.set_editor_property("anim_class", gen)
                log("ANIMBP={} -> {}".format(label, abp_path))
        except Exception as exc:
            log("WARN {} anim bp assign: {}".format(label, exc))
    return True


def build_shell(cube, cylinder, materials):
    log("STEP=SHELL")
    box("BV_Range_Floor", (0, 0, -15), (64.0, 26.0, 0.3), cube,
        material=material_for("BV_Range_Floor", materials))
    box("BV_Range_Wall_Back", (3210, 0, 400), (0.2, 26.0, 8.0), cube,
        material=material_for("BV_Range_Wall", materials))
    box("BV_Range_Wall_Left", (0, -1310, 400), (64.0, 0.2, 8.0), cube,
        material=material_for("BV_Range_Wall", materials))
    box("BV_Range_Wall_Right", (0, 1310, 400), (64.0, 0.2, 8.0), cube,
        material=material_for("BV_Range_Wall", materials))
    box("BV_Range_Wall_FrontL", (-3210, -750, 400), (0.2, 11.0, 8.0), cube,
        material=material_for("BV_Range_Wall", materials))
    box("BV_Range_Wall_FrontR", (-3210, 750, 400), (0.2, 11.0, 8.0), cube,
        material=material_for("BV_Range_Wall", materials))
    box("BV_Range_Ceiling", (0, 0, 810), (64.0, 26.0, 0.2), cube,
        material=material_for("BV_Range_Ceiling", materials))
    log("SHELL_CREATED=7")


def build_structure(cube, cylinder, materials):
    log("STEP=STRUCTURE")
    steel = materials.get("MI_BV_DarkSteel")
    for i, x in enumerate((-2000, -1000, 0, 1000, 2000)):
        for side, y in (("L", -1100), ("R", 1100)):
            box("BV_Range_Column_{}{}".format(i, side), (x, y, 400), (0.4, 0.4, 8.0), cube,
                material=steel)
    for i in range(8):
        x = -2800 + i * 800
        box("BV_Range_Beam_{:02d}".format(i), (x, 0, 730), (0.3, 26.0, 0.5), cube,
            material=steel)
    for i, y in enumerate((-1240, 1240)):
        actor = spawn(unreal.StaticMeshActor, "BV_Range_Conduit_{}".format(i),
                      (0, y, 320 + i * 40), rotation(pitch=90.0), (0.06, 0.06, 60.0))
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        comp.set_static_mesh(cylinder)
        comp.set_collision_profile_name("BlockAll")
        mat = materials.get("MI_BV_BrushedSteel")
        if mat:
            comp.set_material(0, mat)
    log("STRUCTURE_CREATED=10+8+2")


def build_lights(sphere_mat):
    log("STEP=LIGHTS")
    for i, x in enumerate((-2000, -1000, 0, 1000, 2000)):
        fix = spawn(unreal.StaticMeshActor, "BV_Range_LightFix_{:02d}".format(i), (x, 0, 705))
        comp = fix.get_component_by_class(unreal.StaticMeshComponent)
        require(comp is not None, "Missing fixture component")
        cube = unreal.load_asset(CUBE_PATH)
        comp.set_static_mesh(cube)
        comp.set_collision_profile_name("NoCollision")
        fix.set_actor_scale3d(vector(1.2, 0.18, 0.06))
        if sphere_mat:
            comp.set_material(0, sphere_mat)
        light = spawn(unreal.PointLight, "BV_Range_Point_{:02d}".format(i), (x, 0, 640))
        lc = light.get_component_by_class(unreal.PointLightComponent)
        require(lc is not None, "Missing point light component")
        lc.set_mobility(unreal.ComponentMobility.MOVABLE)
        write(lc, "intensity", 9000.0)
        write(lc, "attenuation_radius", 2600.0)
        safe_write(lc, "cast_shadows", False, "range point light")
    spot = spawn(unreal.SpotLight, "BV_Range_LaneSpot", (-2100, 0, 690), rotation(pitch=-90.0))
    sc = spot.get_component_by_class(unreal.SpotLightComponent)
    if sc is not None:
        sc.set_mobility(unreal.ComponentMobility.MOVABLE)
        write(sc, "intensity", 12000.0)
        write(sc, "attenuation_radius", 2400.0)
        safe_write(sc, "inner_cone_angle", 38.0, "lane spot")
        safe_write(sc, "outer_cone_angle", 58.0, "lane spot")
    sky = spawn(unreal.SkyLight, "BV_Range_SkyFill", (0, 0, 500))
    skc = sky.get_component_by_class(unreal.SkyLightComponent)
    if skc is not None:
        skc.set_mobility(unreal.ComponentMobility.MOVABLE)
        safe_write(skc, "intensity", 0.55, "sky fill")
    log("LIGHTS_CREATED=6+1")


def build_lane(cube, materials):
    log("STEP=LANE")
    steel = materials.get("MI_BV_DarkSteel")
    yellow = materials.get("MI_BV_SafetyYellow")
    target_mat = materials.get("MI_BV_TrainingTarget")
    # Firing bench.
    box("BV_Range_Bench_Top", (-2100, 0, 95), (0.8, 6.0, 0.08), cube, material=steel)
    box("BV_Range_Bench_LegL", (-2100, -260, 45), (0.7, 0.08, 0.9), cube, material=steel)
    box("BV_Range_Bench_LegR", (-2100, 260, 45), (0.7, 0.08, 0.9), cube, material=steel)
    # Distance stripes across the lane (10/20/30/40 m from PlayerStart).
    for dist_m, x in ((10, -1400), (20, -400), (30, 600), (40, 1600)):
        box("BV_Range_Stripe_{}m".format(dist_m), (x, 0, 2), (0.08, 9.0, 0.03), cube,
            material=yellow, mobility="movable")
    # Cover barriers.
    barrier_mat = material_for("BV_Range_Barrier", materials)
    for i, (x, y) in enumerate(((-800, 700), (200, -750), (1200, 650))):
        box("BV_Range_Barrier_{:02d}".format(i), (x, y, 55), (0.6, 3.0, 1.1), cube,
            material=barrier_mat)
    # Paper targets on the back wall.
    for i, y in enumerate((-600, 0, 600)):
        box("BV_Range_PaperTarget_{:02d}".format(i), (3085, y, 180), (0.04, 1.2, 1.6), cube,
            material=target_mat)
    # Stairs up to a platform (posture / physics tests) + ramp back down.
    floor_mat = material_for("BV_Range_Stairs", materials)
    for i in range(6):
        box("BV_Range_Stairs_{:02d}".format(i), (-1700 + i * 35, 1000, 15 + i * 18),
            (0.35, 2.4, 0.3 + i * 0.36), cube, material=floor_mat)
    box("BV_Range_Stairs_Platform", (-1400, 1000, 118), (2.2, 2.4, 0.16), cube, material=floor_mat)
    box("BV_Range_Ramp", (1500, 980, 60), (4.6, 2.0, 0.14), cube,
        rot=rotation(pitch=-16.0), material=floor_mat)
    # Crate stacks + sandbag spheres by the bench.
    crate_mat = material_for("BV_Range_Crate", materials)
    for i, (x, y, z) in enumerate(((-2300, -700, 50), (-2300, -700, 150), (-2180, -700, 50),
                                   (2400, 900, 50), (2400, 900, 150))):
        box("BV_Range_Crate_{:02d}".format(i), (x, y, z), (1.0, 1.0, 1.0), cube, material=crate_mat)
    sphere = unreal.load_asset(SPHERE_PATH)
    fabric = materials.get("MI_BV_PaintedSteel")
    for i in range(6):
        actor = spawn(unreal.StaticMeshActor, "BV_Range_Sandbag_{:02d}".format(i),
                      (-2350 + (i % 3) * 90, 650, 26 + (i // 3) * 42), None, (1.15, 0.5, 0.38))
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        comp.set_static_mesh(sphere)
        comp.set_collision_profile_name("BlockAll")
        if fabric:
            comp.set_material(0, fabric)
    log("LANE_CREATED")


def build_door(door_class, cube, materials):
    log("STEP=DOOR")
    door = spawn(door_class, "BV_Range_Door", (-3180, 700, 0))
    steel = materials.get("MI_BV_DarkSteel")
    comp = door.get_component_by_class(unreal.StaticMeshComponent)
    if comp is not None and steel:
        comp.set_material(0, steel)
    box("BV_Range_Door_FrameTop", (-3190, 750, 235), (0.3, 1.6, 0.3), cube, material=steel)
    log("DOOR_CREATED=1")


def build_targets(target_class):
    log("STEP=TARGETS")
    spots = [(10, -1400, -350), (20, -400, 0), (30, 600, 250), (40, 1600, -150)]
    for dist_m, x, y in spots:
        spawn(target_class, "BV_Target_{}m".format(dist_m), (x, y, 0), rotation(yaw=180.0))
    log("TARGETS_CREATED=4")


def build_props(prop_class):
    log("STEP=PHYSICS_PROPS")
    spots = [(-1850, 820), (-1700, 820), (-1850, 970), (-1700, 970), (-1775, 895), (900, -950)]
    for i, (x, y) in enumerate(spots):
        actor = spawn(prop_class, "BV_Prop_R{:02d}".format(i + 1), (x, y, 40))
        component = actor.get_component_by_class(unreal.StaticMeshComponent)
        require(component is not None, "Missing prop component")
        component.set_mobility(unreal.ComponentMobility.MOVABLE)
        component.set_simulate_physics(False)
        actor.set_actor_scale3d(vector(0.6, 0.6, 0.6))
        component.set_collision_profile_name("PhysicsActor")
        component.set_simulate_physics(True)
    log("PHYSICS_PROPS_CREATED=6")


def build_characters(test_class, spawner_class):
    log("STEP=CHARACTERS")
    spawn(unreal.PlayerStart, "BV_PlayerStart", (-2400, 0, 120))
    spawn(spawner_class, "BV_TestCharacterSpawner", (0, 0, 0))
    dummies = [("BV_Dummy_01", (400, -500, 110)), ("BV_Dummy_02", (1000, 500, 110))]
    for label, location in dummies:
        actor = spawn(test_class, label, location, rotation(yaw=180.0))
        configure_skeletal(actor, label)
    log("CHARACTERS_CREATED=2+spawner+start")


def find_actor(world, label):
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if actor.get_actor_label() == label:
            return actor
    return None


def validate(world, mode_class):
    settings = get_world_settings(world)
    require(path_of(read(settings, "default_game_mode")) == path_of(mode_class),
            "World GameMode mismatch")
    labels = []
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        labels.append(actor.get_actor_label())
    for expected in ("BV_PlayerStart", "BV_Target_10m", "BV_Target_20m", "BV_Target_30m",
                     "BV_Target_40m", "BV_TestCharacterSpawner", "BV_Dummy_01", "BV_Dummy_02",
                     "BV_Range_Door", "BV_Range_Floor"):
        require(expected in labels, "Missing range actor: " + expected)
    require(labels.count("BV_PlayerStart") == 1, "PlayerStart count must be 1")
    log("RANGE_ACTORS_OK={}".format(len(labels)))


def run(mode):
    require(mode in ("CREATE", "VERIFY"), "Invalid range mode: " + mode)
    version = unreal.SystemLibrary.get_engine_version()
    require(version.startswith("5.4.4-"), "Unexpected Unreal Engine version: " + version)
    log("ENGINE=" + version)
    log("MODE=" + mode)
    log("MAP=" + MAP_PATH)

    cube = unreal.load_asset(CUBE_PATH)
    cylinder = unreal.load_asset(CYLINDER_PATH)
    require(cube is not None and cylinder is not None, "Engine basic shapes unavailable")

    mode_class = EAL.load_blueprint_class(MODE_PATH)
    player_class = EAL.load_blueprint_class(PLAYER_PATH)
    require(mode_class is not None, "GameMode Blueprint unavailable")
    require(player_class is not None, "Player Blueprint unavailable")

    prop_class = native_class("BVResettableProp")
    spawner_class = native_class("BVTestCharacterSpawner")
    test_class = native_class("BVTestCharacter")
    target_class = native_class("BVTrainingTarget")
    door_class = native_class("BVDoorActor")
    log("NATIVE_RANGE_CLASSES_OK=5")

    filename = map_disk_path()
    if mode == "CREATE":
        if os.path.exists(filename):
            log("REPLACING_PREVIOUS_RANGE (orchestrator backup already taken)")
            require(EAL.delete_asset(MAP_PATH), "Could not delete previous L_TrainingRange")
        if not EAL.does_directory_exist(MAP_DIR):
            require(EAL.make_directory(MAP_DIR), "Could not create map directory")
        require(LEVELS.new_level(MAP_PATH, False), "new_level failed")
    else:
        require(os.path.isfile(filename), "Range map missing on disk")
        require(LEVELS.load_level(MAP_PATH), "load_level failed")

    world = get_world()
    require(path_of(world).split(".")[0] == MAP_PATH, "Unexpected editor world")

    if mode == "CREATE":
        settings = get_world_settings(world)
        settings.modify()
        write(settings, "default_game_mode", mode_class)
        log("GAMEMODE_ASSIGNED")

        materials = load_materials()
        light_mat = materials.get("MI_BV_IndustrialLight")
        build_shell(cube, cylinder, materials)
        build_structure(cube, cylinder, materials)
        build_lights(light_mat)
        build_lane(cube, materials)
        build_door(door_class, cube, materials)
        build_targets(target_class)
        build_props(prop_class)
        build_characters(test_class, spawner_class)

    validate(world, mode_class)

    if mode == "CREATE":
        require(LEVELS.save_current_level(), "save_current_level failed")
        log("LEVEL_SAVE_OK")

    require(os.path.isfile(filename), "Saved map missing")
    require(os.path.getsize(filename) > 10000, "Saved map suspiciously small")
    log("MAP_BYTES={}".format(os.path.getsize(filename)))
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


run(_requested_mode("CREATE"))
