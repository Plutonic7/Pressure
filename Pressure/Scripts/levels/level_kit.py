"""Shared blockout data in metres. Unreal and the route sheets use the same objects."""
from math import atan2, cos, degrees, hypot, radians, sin, sqrt

# build_test_arena.py METRICS updated against PressureMovementComponent and LaunchCharacter.
G = 9.8 * 1.15
FALL_G = 1.25 * G
JUMP = 6 ** 2 / (2 * G)              # 1.60 m
STEP = 1.5                            # single jump, inside the 2 m mantle limit
DASH_GAP = 12 * (6/G + sqrt(2*JUMP/FALL_G))
PAD_APEX = 5
GRAPPLE = 15


def velocity(source, target):
    """Solve the descending intersection, compensating for LaunchCharacter's XY scale."""
    x, y, z = source
    a, b, h = target
    assert 0 < h-z < PAD_APEX
    t = sqrt(2*PAD_APEX/G) + sqrt(2*(PAD_APEX-h+z)/FALL_G)
    assert hypot(a-x, b-y)/t < 14.4
    return ((a-x)*100/(t*.95), (b-y)*100/(t*.95), 100*sqrt(2*G*PAD_APEX))


class Arena:
    def __init__(self, name, w, d, height):
        self.name, self.w, self.d = name, w, d
        self.parts, self.starts, self.pads, self.bars, self.anchors, self.marks = [], [], [], [], [], []
        self.views, self.routes = {}, []
        self.box(0, 0, -1, w, d, 1, "floor")
        for s in (-1, 1):
            for x, y, a, b in [(s*(w+1)/2, 0, 1, d+2), (0, s*(d+1)/2, w, 1)]:
                self.box(x, y, 0, a, b, height, "wall")
                self.box(x, y, height, a, b, 65-height, "bound")

    def box(self, x, y, z, w, d, h, mat="deck", yaw=0, shape="Cube"):
        """Footprint centre, bottom elevation, dimensions and yaw about the centre."""
        self.parts.append((x, y, z, w, d, h, mat, yaw, shape))

    def column(self, x, y, z, diameter, h, mat="cover"):
        self.box(x, y, z, diameter, diameter, h, mat, 0, "Cylinder")

    def start(self, x, y, z, yaw):
        self.starts.append((x, y, z, yaw))

    def pad(self, src, dst):
        self.pads.append((src, dst, velocity(src, dst)))
        x, y, z = src
        a, b, h = dst
        yaw = degrees(atan2(b-y, a-x))
        self.column(x, y, z+.003, 2.35, .012, "launch")
        for s in (-1, 1):
            # Arrow ahead of the disc, brackets at the receiving end.
            angle = radians(yaw)
            self.box(x+1.52*cos(angle)-s*.28*sin(angle), y+1.52*sin(angle)+s*.28*cos(angle),
                     z+.01, 1, .15, .02, "launch", yaw-s*35)
            self.box(a-s*1.55*sin(angle), b+s*1.55*cos(angle), h+.01, 3.2, .16, .02, "launch", yaw)

    def bar(self, x, y, base, yaw=0):
        # Head height 1.92 + 1.60 m single jump. From hang, launch gains 5.37 m.
        self.bars.append((x, y, base+3.15, yaw))
        for s in (-1, 1):
            self.column(x-s*2*sin(radians(yaw)), y+s*2*cos(radians(yaw)), base, .105, 3.15, "rail")

    def anchor(self, x, y, z, approach):
        assert hypot(x-approach[0], y-approach[1], z-approach[2]-1.6) < GRAPPLE
        self.anchors.append((x, y, z))
        self.box(x, y, z-.55, 1.1, 1.1, 1.1, "anchor", 45)

    def mark(self, x, y, z):
        self.marks.append((x, y, z))
        self.box(x, y, z, 1.1, 1.1, .42, "prize", 45)


def build(arena):
    """Materialise a single prototype in a blank world. No edits to shared arena assets."""
    import unreal as u

    lib = u.EditorAssetLibrary
    edit = u.MaterialEditingLibrary
    tools = u.AssetToolsHelpers.get_asset_tools()
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    root = "/Game/LevelPrototyping/"
    grid = u.load_asset(root+"Materials/M_PrototypeGrid")
    glow = u.load_asset("/Game/Pressure/Arena/Materials/M_AR_Emissive")
    materials = {}
    folder, prefix = "/Game/Pressure/Levels", "MI_Proto_"
    palette = dict(floor=(.26,.28,.31), wall=(.21,.23,.26), deck=(.42,.44,.47),
                           cover=(.10,.115,.14), launch=(1,.22,.025), rail=(.015,.78,1),
                           prize=(.85,.06,.42))
    if hasattr(arena, "instances"):
        prefix = "MI_Citadel_"
        grid, glow = arena.parents(u, folder, grid, glow)
        palette.update(climb=(.1,1,.32), danger=(1,.015,.005), brass=(.68,.34,.09),
                       rim=(.56,.57,.59), iron=(.075,.094,.12))
    for key, color in palette.items():
        name = prefix+key.capitalize()
        path = folder+"/"+name
        if lib.does_asset_exist(path):
            materials[key] = u.load_asset(path)
            continue
        mi = tools.create_asset(name, folder, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
        if key in ("launch", "rail", "prize", "climb", "danger", "brass"):
            edit.set_material_instance_parent(mi, glow)
            edit.set_material_instance_vector_parameter_value(mi, "Color", u.LinearColor(*color, 1))
            edit.set_material_instance_scalar_parameter_value(mi, "Intensity", 4.)
        else:
            edit.set_material_instance_parent(mi, grid)
            for param, scale in (("SurfaceColor",1), ("GridColor",.47), ("SubGridColor",.87),
                                 ("TopSurfaceColor",1.12), ("TopGridColor",.54), ("TopSubGridGridColor",.99)):
                edit.set_material_instance_vector_parameter_value(mi, param, u.LinearColor(*(c*scale for c in color), 1))
            edit.set_material_instance_scalar_parameter_value(mi, "Roughness", .84)
        assert lib.save_loaded_asset(mi)
        materials[key] = mi
    materials.update(bound=materials["wall"], anchor=materials["rail"])
    meshes = {k:u.load_asset(root+"Meshes/SM_"+k) for k in ("Cube","Cylinder","Ramp")}
    bp = u.load_asset(root+"Interactable/JumpPad/BP_JumpPad").generated_class()
    path = "/Game/Maps/Lvl_Proto_"+arena.name
    world = u.EditorLoadingAndSavingUtils.new_blank_map(False)

    def spawn(cls, label, x, y, z, yaw=0, pitch=0):
        actor = actors.spawn_actor_from_class(cls, u.Vector(x*100,y*100,z*100), u.Rotator(yaw=yaw,pitch=pitch))
        actor.set_actor_label(label)
        return actor

    parts = arena.parts
    if hasattr(arena, "instances"):
        arena.instances(u, spawn, meshes, materials)
        parts = []
    for i, (x,y,z,w,d,h,key,yaw,shape) in enumerate(parts):
        if shape != "Cylinder":
            c, s = cos(radians(yaw)), sin(radians(yaw))
            x, y = x-(w*c-d*s)/2, y-(w*s+d*c)/2
        obj = spawn(u.StaticMeshActor, f"{key}_{i:03}", x,y,z,yaw)
        mesh = obj.static_mesh_component
        mesh.set_static_mesh(meshes[shape])
        mesh.set_world_scale3d(u.Vector(w,d,h))
        mesh.set_material(0, materials[key])
        if key in ("rail","launch","prize"):
            mesh.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        if key in ("rail","launch","prize","bound","anchor"):
            mesh.set_editor_property("cast_shadow", False)
        if key == "bound":
            obj.set_actor_hidden_in_game(True)
            mesh.set_visibility(False)
    for i, (x,y,z,yaw) in enumerate(arena.starts):
        spawn(u.PlayerStart, f"Start_{i+1}", x,y,z+1,yaw)
    for i, (src, dst, v) in enumerate(arena.pads):
        pad = spawn(bp, f"Launcher_{i+1}", *src)
        pad.set_editor_property("Velocity", u.Vector(*v))
    for i, (x,y,z,yaw) in enumerate(arena.bars):
        bar = spawn(u.PressureMonkeyBar, f"Vault_{i+1}", x,y,z,yaw)
        bar.set_editor_property("length", 400.)
        bar.get_component_by_class(u.StaticMeshComponent).set_material(0, materials["rail"])

    spawn(u.CameraActor, "Overview", *arena.views["overview"])
    sun = spawn(u.DirectionalLight, "Sun", 0,0,35,32,-59).light_component
    sun.set_mobility(u.ComponentMobility.MOVABLE)
    sun.set_editor_property("atmosphere_sun_light", True)
    sun.set_intensity(6)
    spawn(u.SkyAtmosphere, "Sky", 0,0,0)
    sky = spawn(u.SkyLight, "Fill", 0,0,30).light_component
    sky.set_editor_property("mobility", u.ComponentMobility.MOVABLE)
    sky.set_intensity(1.4)
    volume = spawn(u.PostProcessVolume, "Exposure", 0,0,0)
    volume.set_editor_property("unbound", True)
    settings = volume.settings
    for param, value in (("auto_exposure_min_brightness",1.), ("auto_exposure_max_brightness",1.),
                         ("auto_exposure_bias",.6), ("bloom_intensity",.25)):
        settings.set_editor_property("override_"+param, True)
        settings.set_editor_property(param, value)
    volume.set_editor_property("settings", settings)
    ws = world.get_world_settings() if hasattr(world,"get_world_settings") else world.k2_get_world_settings()
    ws.set_editor_property("default_game_mode",u.load_asset("/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode").generated_class())
    ws.set_editor_property("kill_z",-3000.)
    if not u.EditorLoadingAndSavingUtils.save_map(world, path):
        raise RuntimeError("Cannot save "+path)
    u.log(f"PROTO saved {path} with {len(actors.get_all_level_actors())} actors")
