"""BLACK VEIL - UE 5.4 training range generation (Phase 017).

Builds /Game/BlackVeil/Maps/Development/L_TrainingRange: an industrial
indoor training hall (60 m lane) with firing bench, 5 swinging steel
targets at 10/20/30/40/50 m, paper targets on the back wall, cover barriers,
stairs + ramp, functional door, physics props corner, test characters and
distanced lane stripes. Materials are assigned from the MI_BV_* library
when present (created by bv_generate_materials.py). L_PhysicsLab is left
untouched. Modes: CREATE (UPSERT for this map only), VERIFY.
"""
import datetime
import hashlib
import json
import os
import shutil
import traceback
import unreal

ROOT = "/Game/BlackVeil"
MAP_DIR = ROOT + "/Maps/Development"
MAP_NAME = "L_TrainingRange"
MAP_PATH = MAP_DIR + "/" + MAP_NAME
TEMP_MAP_NAME = MAP_NAME + "_BVRepairTmp"
TEMP_MAP_PATH = MAP_DIR + "/" + TEMP_MAP_NAME
PLAYER_PATH = ROOT + "/Characters/Player/BP_BVPlayerCharacter"
MODE_PATH = ROOT + "/Developer/BP_BVLabGameMode"
CUBE_PATH = "/Engine/BasicShapes/Cube.Cube"
CYLINDER_PATH = "/Engine/BasicShapes/Cylinder.Cylinder"
SPHERE_PATH = "/Engine/BasicShapes/Sphere.Sphere"

EAL = unreal.EditorAssetLibrary
LEVELS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
EDITOR = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

CHECKPOINTS = []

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
    ("BV_Range_Sandbag", "MI_BV_Fabric"),
    ("BV_Range_Proxy", "MI_BV_SafetyYellow"),
    ("BV_Range_PaperTarget", "MI_BV_TrainingTarget"),
    ("BV_Range_Conduit", "MI_BV_BrushedSteel"),
]


def log(message):
    unreal.log("[BV_RANGE] " + str(message))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def checkpoint(stage):
    CHECKPOINTS.append(stage)
    log("CHECKPOINT=" + stage)


def asset_exists_soft(path):
    """Existence check that never triggers a doomed load (no LogUObjectGlobals spam)."""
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


def load_asset_if_exists(path, required=False, where=""):
    if asset_exists_soft(path):
        obj = EAL.load_asset(path)
        if obj is None and required:
            raise RuntimeError("Asset exists but failed to load: {} ({})".format(path, where))
        return obj
    log("ASSET_NOT_PRESENT {} ({}) - not loaded".format(path, where))
    if required:
        raise RuntimeError("Required asset missing: {} ({})".format(path, where))
    return None


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 256), b""):
            digest.update(chunk)
    return digest.hexdigest()


def script_sha256():
    try:
        candidate = os.path.abspath(__file__)
    except Exception:
        candidate = ""
    if candidate and os.path.isfile(candidate):
        return sha256_file(candidate)
    # Fallback: locate this script from the project directory.
    try:
        base = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
        candidate = os.path.join(base, "Tools", "Editor", "bv_generate_training_range.py")
        if os.path.isfile(candidate):
            return sha256_file(candidate)
    except Exception:
        pass
    return ""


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
        mat = load_asset_if_exists(base + name, where="material instance")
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
        obj = load_asset_if_exists(path, where="optional candidate")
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
    # HOTFIX 023C: asphalt apron at the firing bench + gravel margins
    # along both side walls (surface variety inside the hall).
    asphalt = materials.get("MI_BV_Asphalt")
    gravel = materials.get("MI_BV_Gravel")
    if asphalt:
        box("BV_Range_AsphaltApron", (-2400, 0, 1), (16.0, 20.0, 0.04), cube, material=asphalt)
    if gravel:
        box("BV_Range_GravelMarginL", (0, -1180, 1), (64.0, 2.2, 0.04), cube, material=gravel)
        box("BV_Range_GravelMarginR", (0, 1180, 1), (64.0, 2.2, 0.04), cube, material=gravel)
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


def build_lights(sphere_mat, cube):
    log("STEP=LIGHTS")
    for i, x in enumerate((-2000, -1000, 0, 1000, 2000)):
        fix = spawn(unreal.StaticMeshActor, "BV_Range_LightFix_{:02d}".format(i), (x, 0, 705))
        comp = fix.get_component_by_class(unreal.StaticMeshComponent)
        require(comp is not None, "Missing fixture component")
        comp.set_static_mesh(cube)
        comp.set_collision_profile_name("NoCollision")
        fix.set_actor_scale3d(vector(1.2, 0.18, 0.06))
        if sphere_mat:
            comp.set_material(0, sphere_mat)
        light = spawn(unreal.PointLight, "BV_Range_Point_{:02d}".format(i), (x, 0, 640))
        lc = light.get_component_by_class(unreal.PointLightComponent)
        require(lc is not None, "Missing point light component")
        lc.set_mobility(unreal.ComponentMobility.MOVABLE)
        write(lc, "intensity", 7000.0)  # HOTFIX 023C: night exposure rebalance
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
        safe_write(skc, "intensity", 0.18, "sky fill")  # HOTFIX 023C: night fill
    # HOTFIX 023C: light volumetric fog down the lane + cinematic grade
    # (manual darker exposure, vignette, a touch of film grain).
    fog = spawn(unreal.ExponentialHeightFog, "BV_Range_NightFog", (0, 0, 0))
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    if fc is not None:
        safe_write(fc, "fog_density", 0.010, "night fog")
        safe_write(fc, "fog_height_falloff", 0.15, "night fog")
        safe_write(fc, "fog_inscattering_color",
                   unreal.LinearColor(0.015, 0.02, 0.035, 1.0), "night fog")
    grade = spawn(unreal.PostProcessVolume, "BV_Range_NightGrade", (0, 0, 300))
    safe_write(grade, "unbound", True, "night grade")
    try:
        settings = grade.get_editor_property("settings")

        def grade_prop(prop, value):
            try:
                settings.set_editor_property(prop, value)
            except Exception as exc:
                log("WARN night grade .{}: {}".format(prop, exc))

        grade_prop("override_auto_exposure_bias", True)
        grade_prop("auto_exposure_bias", -0.35)
        grade_prop("override_vignette_intensity", True)
        grade_prop("vignette_intensity", 0.4)
        grade_prop("override_film_grain_intensity", True)
        grade_prop("film_grain_intensity", 0.12)
        grade.set_editor_property("settings", settings)
    except Exception as exc:
        log("WARN night grade settings: {}".format(exc))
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
    for dist_m, x in ((10, -1400), (20, -400), (30, 600), (40, 1600), (50, 2600)):  # HOTFIX 023C: +50 m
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
    sphere = load_asset_if_exists(SPHERE_PATH, where="sandbag sphere")
    fabric = materials.get("MI_BV_Fabric") or materials.get("MI_BV_PaintedSteel")
    if sphere is not None:
        for i in range(6):
            actor = spawn(unreal.StaticMeshActor, "BV_Range_Sandbag_{:02d}".format(i),
                          (-2350 + (i % 3) * 90, 650, 26 + (i // 3) * 42), None, (1.15, 0.5, 0.38))
            comp = actor.get_component_by_class(unreal.StaticMeshComponent)
            comp.set_static_mesh(sphere)
            comp.set_collision_profile_name("BlockAll")
            if fabric:
                comp.set_material(0, fabric)
    else:
        log("WARN sandbags skipped: engine sphere not present")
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
    spots = [(10, -1400, -350), (20, -400, 0), (30, 600, 250), (40, 1600, -150), (50, 2600, 150)]  # HOTFIX 023C
    for dist_m, x, y in spots:
        spawn(target_class, "BV_Target_{}m".format(dist_m), (x, y, 0), rotation(yaw=180.0))
    log("TARGETS_CREATED=5")


def build_props(prop_class, materials=None):  # HOTFIX 023C: materials for barrels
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
    # HOTFIX 023C: metal barrels - knockable physics cover down the lane.
    barrel_mat = (materials or {}).get("MI_BV_DarkSteel")
    for i, (x, y) in enumerate(((2350, -900), (2470, -770), (-2500, 950))):
        actor = spawn(prop_class, "BV_Barrel_{:02d}".format(i + 1), (x, y, 85))
        component = actor.get_component_by_class(unreal.StaticMeshComponent)
        require(component is not None, "Missing barrel component")
        component.set_mobility(unreal.ComponentMobility.MOVABLE)
        component.set_simulate_physics(False)
        actor.set_actor_scale3d(vector(1.15, 1.15, 1.7))
        component.set_collision_profile_name("PhysicsActor")
        component.set_simulate_physics(True)
        if barrel_mat:
            component.set_material(0, barrel_mat)
    log("PHYSICS_PROPS_CREATED=6")


def build_proxy_dummy(label, location, cube, sphere, materials):
    """Visible geometric training figure (clearly NOT a skeletal character).

    Used only when no engine mannequin is present in this installation, so
    hit targets never become invisible capsule proxies.
    """
    log("PROXY_DUMMY={} (geometric, non-skeletal)".format(label))
    x, y, z = location
    mat = materials.get("MI_BV_SafetyYellow")
    box(label + "_Proxy_Pelvis", (x, y, z + 45), (0.52, 0.30, 0.28), cube, material=mat)
    box(label + "_Proxy_Torso", (x, y, z + 105), (0.62, 0.34, 0.78), cube, material=mat)
    for side, dy, roll in (("L", -42, 12), ("R", 42, -12)):
        box(label + "_Proxy_Arm" + side, (x, y + dy, z + 100), (0.17, 0.17, 0.68), cube,
            rot=rotation(roll=float(roll)), material=mat)
    for side, dy in (("L", -16), ("R", 16)):
        box(label + "_Proxy_Leg" + side, (x, y + dy, z + 8), (0.20, 0.20, 0.55), cube, material=mat)
    if sphere is not None:
        head = spawn(unreal.StaticMeshActor, label + "_Proxy_Head", (x, y, z + 162), None, (0.30, 0.30, 0.34))
        comp = head.get_component_by_class(unreal.StaticMeshComponent)
        comp.set_static_mesh(sphere)
        comp.set_collision_profile_name("BlockAll")
        if mat:
            comp.set_material(0, mat)


def build_characters(test_class, spawner_class, cube, sphere, materials):
    log("STEP=CHARACTERS")
    spawn(unreal.PlayerStart, "BV_PlayerStart", (-2400, 0, 120))
    spawn(spawner_class, "BV_TestCharacterSpawner", (0, 0, 0))
    dummies = [("BV_Dummy_01", (400, -500, 110)), ("BV_Dummy_02", (1000, 500, 110))]
    skeletal = 0
    for label, location in dummies:
        actor = spawn(test_class, label, location, rotation(yaw=180.0))
        if configure_skeletal(actor, label):
            skeletal += 1
        else:
            build_proxy_dummy(label, location, cube, sphere, materials)
    log("CHARACTERS_CREATED=2+spawner+start skeletal={} proxy={}".format(
        skeletal, 2 - skeletal))


def find_actor(world, label):
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if actor.get_actor_label() == label:
            return actor
    return None


REQUIRED_LABELS = (
    "BV_PlayerStart", "BV_Target_10m", "BV_Target_20m", "BV_Target_30m",
    "BV_Target_40m", "BV_Target_50m", "BV_TestCharacterSpawner", "BV_Dummy_01", "BV_Dummy_02",
    "BV_Range_NightFog",
    "BV_Range_Door", "BV_Range_Floor", "BV_Range_Barrier_00", "BV_Prop_R01",
    "BV_Range_Point_00",
)


def audit_level(world, mode_class, map_path):
    failures = []
    gamemode_ok = False
    try:
        settings = get_world_settings(world)
        gamemode_ok = path_of(read(settings, "default_game_mode")) == path_of(mode_class)
    except Exception as exc:
        failures.append("WorldSettings/GameMode: {}".format(exc))
    if not gamemode_ok:
        failures.append("World GameMode mismatch")

    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
    labels = []
    counts = {
        "total": 0, "static_mesh": 0, "point_lights": 0, "spot_lights": 0,
        "sky_lights": 0, "player_starts": 0, "targets": 0, "barriers": 0,
        "props": 0, "doors": 0, "dummies": 0, "proxy_parts": 0,
        "materials_assigned": 0,
    }
    for actor in actors:
        label = actor.get_actor_label()
        labels.append(label)
        counts["total"] += 1
        try:
            class_name = actor.get_class().get_name()
        except Exception:
            class_name = ""
        if class_name == "StaticMeshActor":
            counts["static_mesh"] += 1
            try:
                comp = actor.get_component_by_class(unreal.StaticMeshComponent)
                if comp is not None and comp.get_material(0) is not None:
                    counts["materials_assigned"] += 1
            except Exception:
                pass
        elif class_name == "PointLight":
            counts["point_lights"] += 1
        elif class_name == "SpotLight":
            counts["spot_lights"] += 1
        elif class_name == "SkyLight":
            counts["sky_lights"] += 1
        if isinstance(actor, unreal.PlayerStart):
            counts["player_starts"] += 1
        if label.startswith("BV_Target_"):
            counts["targets"] += 1
        if label.startswith("BV_Range_Barrier_"):
            counts["barriers"] += 1
        if label.startswith("BV_Prop_"):
            counts["props"] += 1
        if label == "BV_Range_Door":
            counts["doors"] += 1
        if label in ("BV_Dummy_01", "BV_Dummy_02"):
            counts["dummies"] += 1
        if "_Proxy_" in label:
            counts["proxy_parts"] += 1

    for expected in REQUIRED_LABELS:
        if expected not in labels:
            failures.append("Missing range actor: " + expected)
        elif labels.count(expected) > 1:
            failures.append("Duplicate range actor: " + expected)
    if counts["player_starts"] != 1:
        failures.append("PlayerStart count must be 1, got {}".format(counts["player_starts"]))
    if counts["targets"] < 4:
        failures.append("Expected >=4 training targets, got {}".format(counts["targets"]))
    if counts["barriers"] < 3:
        failures.append("Expected >=3 barriers, got {}".format(counts["barriers"]))
    if counts["props"] < 6:
        failures.append("Expected >=6 physics props, got {}".format(counts["props"]))
    if counts["doors"] < 1:
        failures.append("Expected >=1 door, got {}".format(counts["doors"]))
    if counts["point_lights"] + counts["spot_lights"] < 5:
        failures.append("Expected >=5 range lights, got {}".format(
            counts["point_lights"] + counts["spot_lights"]))

    duplicates = sorted({label for label in labels if label and labels.count(label) > 1})
    return {
        "map": map_path, "status": "ok" if not failures else "failed",
        "failures": failures, "counts": counts,
        "game_mode_ok": gamemode_ok, "duplicate_labels": duplicates[:20],
        "total_actors": counts["total"],
    }


def validate(world, mode_class, map_path=MAP_PATH):
    audit = audit_level(world, mode_class, map_path)
    require(not audit["failures"], "Range audit failed: {}".format(audit["failures"][:6]))
    log("RANGE_ACTORS_OK={} targets={} props={} materials={}".format(
        audit["counts"]["total"], audit["counts"]["targets"],
        audit["counts"]["props"], audit["counts"]["materials_assigned"]))
    return audit


def write_range_report(payload):
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    path = os.path.join(saved, "BVTrainingRangeReport.json")
    payload = dict(payload)
    payload["checkpoints"] = list(CHECKPOINTS)
    payload["script_sha256"] = script_sha256()
    payload["written_at"] = datetime.datetime.now().isoformat()
    try:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as handle:
            json.dump(payload, handle, indent=2, ensure_ascii=False)
        log("RANGE_REPORT=" + path + " status=" + str(payload.get("status")))
    except Exception as exc:
        log("WARN could not write range report: {}".format(exc))
    return path


def map_file_for(package_path):
    content = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
    name = package_path.rsplit("/", 1)[-1]
    return os.path.join(content, "BlackVeil", "Maps", "Development", name + ".umap")


def ensure_map_directory():
    if not EAL.does_directory_exist(MAP_DIR):
        require(EAL.make_directory(MAP_DIR), "Could not create map directory")


def create_fresh_level(map_path, mode_class, label):
    checkpoint("CREATE_LEVEL_" + label)
    ensure_map_directory()
    if asset_exists_soft(map_path):
        require(EAL.delete_asset(map_path), "Could not delete stale level asset: " + map_path)
        checkpoint("DELETED_STALE_LEVEL_" + label)
    disk_file = map_file_for(map_path)
    if os.path.isfile(disk_file):
        os.remove(disk_file)
    require(LEVELS.new_level(map_path, False), "new_level failed for " + map_path)
    world = get_world()
    require(path_of(world).split(".")[0] == map_path, "Unexpected editor world for " + label)
    settings = get_world_settings(world)
    settings.modify()
    write(settings, "default_game_mode", mode_class)
    checkpoint("GAMEMODE_ASSIGNED_" + label)
    return world


def build_contents(classes, cube, cylinder, sphere):
    checkpoint("BUILD_MATERIALS")
    materials = load_materials()
    checkpoint("BUILD_SHELL")
    build_shell(cube, cylinder, materials)
    checkpoint("BUILD_STRUCTURE")
    build_structure(cube, cylinder, materials)
    checkpoint("BUILD_LIGHTS")
    build_lights(materials.get("MI_BV_IndustrialLight"), cube)
    checkpoint("BUILD_LANE")
    build_lane(cube, materials)
    checkpoint("BUILD_DOOR")
    build_door(classes["door"], cube, materials)
    checkpoint("BUILD_TARGETS")
    build_targets(classes["target"])
    checkpoint("BUILD_PROPS")
    build_props(classes["prop"], materials)
    checkpoint("BUILD_CHARACTERS")
    build_characters(classes["test"], classes["spawner"], cube, sphere, materials)
    checkpoint("BUILD_CONTENTS_OK")
    return materials


def load_range_classes():
    checkpoint("LOAD_CLASSES_START")
    cube = load_asset_if_exists(CUBE_PATH, required=True, where="basic cube")
    cylinder = load_asset_if_exists(CYLINDER_PATH, required=True, where="basic cylinder")
    sphere = load_asset_if_exists(SPHERE_PATH, where="basic sphere (optional)")
    mode_class = EAL.load_blueprint_class(MODE_PATH)
    player_class = EAL.load_blueprint_class(PLAYER_PATH)
    require(mode_class is not None, "GameMode Blueprint unavailable")
    require(player_class is not None, "Player Blueprint unavailable")
    classes = {
        "cube": cube, "cylinder": cylinder, "sphere": sphere,
        "mode": mode_class, "player": player_class,
        "prop": native_class("BVResettableProp"),
        "spawner": native_class("BVTestCharacterSpawner"),
        "test": native_class("BVTestCharacter"),
        "target": native_class("BVTrainingTarget"),
        "door": native_class("BVDoorActor"),
    }
    checkpoint("LOAD_CLASSES_OK")
    log("NATIVE_RANGE_CLASSES_OK=5")
    return classes


def backup_existing_map_file(stamp):
    src = map_file_for(MAP_PATH)
    if not os.path.isfile(src):
        return ""
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    dest_dir = os.path.join(saved, "BVMapBackups", stamp)
    os.makedirs(dest_dir, exist_ok=True)
    dest = os.path.join(dest_dir, MAP_NAME + ".umap")
    shutil.copy2(src, dest)
    checkpoint("MAP_BACKUP_FILE=" + dest)
    log("MAP_BACKUP=" + dest)
    return dest


def repair_via_temp(classes, stamp):
    checkpoint("REPAIR_START")
    backup_existing_map_file(stamp)
    world = create_fresh_level(TEMP_MAP_PATH, classes["mode"], "TEMP")
    build_contents(classes, classes["cube"], classes["cylinder"], classes["sphere"])
    audit = audit_level(world, classes["mode"], TEMP_MAP_PATH)
    log("TEMP_AUDIT status={} failures={}".format(audit["status"], audit["failures"][:4]))
    require(not audit["failures"], "Temporary range audit failed: {}".format(audit["failures"][:6]))
    require(LEVELS.save_current_level(), "save temp level failed")
    checkpoint("TEMP_LEVEL_SAVED")

    backup_asset_path = MAP_DIR + "/" + MAP_NAME + "_PreRepair_" + stamp
    replaced = False
    if asset_exists_soft(MAP_PATH):
        try:
            renamed = bool(EAL.rename_asset(MAP_PATH, backup_asset_path))
            log("MAP_ASSET_RENAMED={} -> {}".format(renamed, backup_asset_path))
            if renamed:
                replaced = bool(EAL.duplicate_asset(TEMP_MAP_PATH, MAP_PATH))
                log("MAP_ASSET_DUPLICATED={}".format(replaced))
        except Exception as exc:
            log("WARN map rename/duplicate: {}".format(exc))
    if not replaced:
        temp_file = map_file_for(TEMP_MAP_PATH)
        final_file = map_file_for(MAP_PATH)
        require(os.path.isfile(temp_file), "Temp map file missing for file-copy repair")
        shutil.copy2(temp_file, final_file)
        log("MAP_FILE_COPY_REPLACED=" + final_file)
        replaced = True
    checkpoint("REPAIR_REPLACED")

    try:
        if asset_exists_soft(TEMP_MAP_PATH):
            EAL.delete_asset(TEMP_MAP_PATH)
            log("TEMP_MAP_DELETED")
    except Exception as exc:
        log("WARN temp map cleanup: {}".format(exc))

    require(LEVELS.load_level(MAP_PATH), "load repaired level failed")
    world = get_world()
    audit_final = audit_level(world, classes["mode"], MAP_PATH)
    require(not audit_final["failures"],
            "Repaired range audit failed: {}".format(audit_final["failures"][:6]))
    require(LEVELS.save_current_level(), "save repaired level failed")
    checkpoint("FINAL_LEVEL_SAVED_AFTER_REPAIR")
    return audit_final


def run(mode):
    require(mode in ("CREATE", "VERIFY", "AUDIT", "REPAIR"), "Invalid range mode: " + mode)
    version = ""
    try:
        version = unreal.SystemLibrary.get_engine_version()
        require(version.startswith("5.4.4-"), "Unexpected Unreal Engine version: " + version)
        checkpoint("START_" + mode)
        log("ENGINE=" + version)
        log("MODE=" + mode)
        log("MAP=" + MAP_PATH)
        classes = load_range_classes()
        filename = map_disk_path()

        if mode in ("VERIFY", "AUDIT"):
            checkpoint("LOAD_EXISTING_FOR_AUDIT")
            require(asset_exists_soft(MAP_PATH) or os.path.isfile(filename),
                    "Range map missing (asset and file)")
            require(LEVELS.load_level(MAP_PATH), "load_level failed")
            world = get_world()
            require(path_of(world).split(".")[0] == MAP_PATH, "Unexpected editor world")
            audit = audit_level(world, classes["mode"], MAP_PATH)
            write_range_report({"engine": version, "map": MAP_PATH, "mode": mode,
                                "status": audit["status"], "audit": audit, "reused": True})
            require(not audit["failures"], "Range audit failed: {}".format(audit["failures"][:6]))
            checkpoint("AUDIT_OK")
            require(os.path.isfile(filename), "Range map missing on disk")
            log("MAP_BYTES={}".format(os.path.getsize(filename)))
            log("FINISHED=" + mode)
            return

        # CREATE / REPAIR: existing valid map is reused untouched; an
        # invalid one is backed up whole and replaced via a verified temp.
        if asset_exists_soft(MAP_PATH) or os.path.isfile(filename):
            checkpoint("EXISTING_MAP_FOUND")
            require(LEVELS.load_level(MAP_PATH), "load existing level failed")
            world = get_world()
            require(path_of(world).split(".")[0] == MAP_PATH, "Unexpected editor world")
            existing_audit = audit_level(world, classes["mode"], MAP_PATH)
            log("EXISTING_AUDIT status={} failures={}".format(
                existing_audit["status"], existing_audit["failures"][:4]))
            if not existing_audit["failures"]:
                write_range_report({"engine": version, "map": MAP_PATH, "mode": mode,
                                    "status": "ok", "audit": existing_audit, "reused": True})
                checkpoint("RANGE_REUSE_OK")
                log("MAP_BYTES={}".format(os.path.getsize(filename) if os.path.isfile(filename) else -1))
                log("FINISHED=" + mode)
                return
            stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
            audit = repair_via_temp(classes, stamp)
            write_range_report({"engine": version, "map": MAP_PATH, "mode": mode,
                                "status": "ok", "audit": audit, "repaired": True,
                                "previous_failures": existing_audit["failures"]})
            log("MAP_BYTES={}".format(os.path.getsize(filename)))
            log("FINISHED=" + mode)
            return

        checkpoint("NO_EXISTING_MAP_BUILD_FRESH")
        world = create_fresh_level(MAP_PATH, classes["mode"], "FINAL")
        build_contents(classes, classes["cube"], classes["cylinder"], classes["sphere"])
        audit = audit_level(world, classes["mode"], MAP_PATH)
        require(not audit["failures"], "Range audit failed: {}".format(audit["failures"][:6]))
        checkpoint("AUDIT_OK_BEFORE_SAVE")
        require(LEVELS.save_current_level(), "save_current_level failed")
        checkpoint("LEVEL_SAVE_OK")
        write_range_report({"engine": version, "map": MAP_PATH, "mode": mode,
                            "status": "ok", "audit": audit, "created_fresh": True})
        require(os.path.isfile(filename), "Saved map missing")
        require(os.path.getsize(filename) > 10000, "Saved map suspiciously small")
        log("MAP_BYTES={}".format(os.path.getsize(filename)))
        log("FINISHED=" + mode)
    except Exception as exc:
        log("BV_RANGE_ERROR {}: {}".format(type(exc).__name__, exc))
        log("BV_RANGE_TRACEBACK " + traceback.format_exc(limit=8).replace(chr(10), " | "))
        write_range_report({"engine": version, "map": MAP_PATH, "mode": mode,
                            "status": "failed", "error": "{}: {}".format(type(exc).__name__, exc)})
        raise


# --- Automation entry point (UnrealEditor-Cmd -run=pythonscript) ---
# The orchestrator passes the mode as a bare command-line token; fall back
# to this script's default when launched from the editor Python console.
def _requested_mode(default):
    try:
        cmd = unreal.SystemLibrary.get_command_line()
    except Exception:
        cmd = ""
    for token in ("REPAIR", "AUDIT", "UPSERT", "CONFIGURE", "VERIFY", "CREATE", "IMPORT"):
        if token in cmd:
            return token
    return default


run(_requested_mode("CREATE"))
