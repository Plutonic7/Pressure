"""
Generates /Game/Maps/Lvl_TestArena: a DOOM / ULTRAKILL-style test arena for movement and weapons.
Edit this script, not the map, and re-run it to rebuild:

  UnrealEditor-Cmd.exe Pressure.uproject -run=pythonscript -script=<path to this file> -unattended -nullrhi

Look: a dark, blocky hall open to a red sky. Dark grid surfaces (the grid is 1 m, so you can measure
anything by eye), bold red/orange/bone blocks, red and orange emissive strips, hard shadows.

Layout (90 m x 70 m inside the outer walls; +X east, +Y north; you spawn in the west bay facing +X):

  outer ring    SPEED LOOP: a 5 m lane inside 10 m walls (wall-runnable), chamfered corners
  west          SPAWN BAY + ARMORY (walk up, press E): GRAPPLE locker.
                Weapons come from your loadout (Esc > LOADOUT).
  west, south   DUMMIES: training targets with a floor ring at punch (2.6 m) range
  west, north   MONKEY BARS: three bars up to a 16.5 m perch
  south strip   WEAPON RANGE: firing line, targets at 10 / 25 / 50 m, backstop
  south         MANTLE LEDGES: 1.5 / 2.5 / 3.5 / 4 / 5 / 6 m
  south-east    WALL-JUMP SHAFT (10 m) and its deck
  middle west   SLIDE: 4 m deck with 20 and 30 degree ramps, crawl tunnel; WALL-RUN corridor
  middle        THE PIT: platforms at 2 / 4 / 6 / 8 / 10 m around a 12 m tower, two jump pads
  middle east   GRAPPLE: a line on the floor, anchors at 15 / 25 / 34 m, a 14 m grapple-only deck
  north         GAP RUN (2 m blocks, gaps sized from the jump numbers) and the DASH LANE (5 m ticks,
                a forward launch pad at its start)

Weapons: everyone carries the 7-slot arsenal and the harpoon. The dummies and range targets are
APressureTarget actors that show the damage you did. The armory stations are APressureStation actors.
ship hub used), so swapping a kit is: walk up, press E.

Numbers (UPressureMovementComponent on 2026-12-10, after PR #9): see METRICS below. Change them here
if the movement is retuned, and the gap/ledge/bar spacing follows.
"""
import math
import unreal

MAP_PATH = "/Game/Maps/Lvl_TestArena"
MAT_DIR = "/Game/Pressure/Arena/Materials"

CUBE = unreal.load_asset("/Game/LevelPrototyping/Meshes/SM_Cube")          # 100 cm, pivot at min corner
RAMP = unreal.load_asset("/Game/LevelPrototyping/Meshes/SM_Ramp")          # 100 cm wedge, high edge at y=0, falls toward +y
CYLINDER = unreal.load_asset("/Game/LevelPrototyping/Meshes/SM_Cylinder")  # r 50, h 100, pivot at bottom centre
JUMP_PAD = unreal.load_asset("/Game/LevelPrototyping/Interactable/JumpPad/BP_JumpPad").generated_class()
GAME_MODE = unreal.load_asset("/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode").generated_class()
GRID = unreal.load_asset("/Game/LevelPrototyping/Materials/M_PrototypeGrid")

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary

# ================================================================ metrics (cm, cm/s)

SPEED_SCALE = 520.0 / 325.0           # TargetWalkSpeed / BaseWalkSpeed
WALK = 325.0 * SPEED_SCALE            # 520
DASH = 750.0 * SPEED_SCALE            # 1200, horizontal, keeps the faster speed
GRAVITY = 980.0 * 0.65                # GravityScale 0.65 -> 637
JUMP_Z = 520.0
JUMP_H = JUMP_Z ** 2 / (2 * GRAVITY)                  # ~212: single jump apex
DOUBLE_H = 2 * JUMP_H                                 # ~424: double jump at the apex
T_SINGLE = 2 * JUMP_Z / GRAVITY                       # ~1.63 s in the air
T_DOUBLE = 2 * JUMP_Z / GRAVITY + math.sqrt(2 * DOUBLE_H / GRAVITY)  # ~2.79 s
MANTLE_MAX = 200.0                    # ledge top up to this far above your feet
WALLJUMP_RISE = 560.0 ** 2 / (2 * GRAVITY)            # ~246 per kick
MIN_WALLRUN = 225.0 * SPEED_SCALE     # 360
GRAPPLE_RANGE = 3500.0
BAR_RISE = 1100.0 ** 2 / (2 * GRAVITY)                # ~950: monkey-bar launch
EYE = 160.0                           # roughly where the grapple trace starts above the floor
PUNCH_RANGE = 260.0  # APressureCharacter::StrikeDummy


def r50(v):
    return int(round(v / 50.0) * 50)


# ================================================================ key dimensions

XO, YO = 4500, 3500        # inner face of the outer walls
LANE = 500                 # speed-loop lane width
XI, YI = XO - LANE, YO - LANE  # 4000, 3000: the stations stay inside this
WALL_H = 1000

# ================================================================ materials

def _master_emissive():
    path = MAT_DIR + "/M_AR_Emissive"
    if eal.does_asset_exist(path):
        m = unreal.load_asset(path)
        if not m.get_editor_property("used_with_nanite"):
            m.set_editor_property("used_with_nanite", True)
            mel.recompile_material(m)
            eal.save_loaded_asset(m)
        return m
    m = tools.create_asset("M_AR_Emissive", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    # SM_Cube is a Nanite mesh: without this flag a cooked game draws the default material instead.
    m.set_editor_property("used_with_nanite", True)
    col = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -500, 0)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    inten = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -500, 200)
    inten.set_editor_property("parameter_name", "Intensity")
    inten.set_editor_property("default_value", 5.0)
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -250, 100)
    mel.connect_material_expressions(col, "", mul, "A")
    mel.connect_material_expressions(inten, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def _instance(name, parent):
    path = MAT_DIR + "/" + name
    if eal.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = tools.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    return mi


def _lc(c, a=1.0):
    return unreal.LinearColor(c[0], c[1], c[2], a)


def surface(name, color, top=None, rough=0.8, grid=0.55):
    """A tinted prototype-grid instance (1 m grid). grid scales the line colour relative to the surface."""
    mi = _instance(name, GRID)
    top = top or color
    mel.set_material_instance_vector_parameter_value(mi, "SurfaceColor", _lc(color))
    mel.set_material_instance_vector_parameter_value(mi, "TopSurfaceColor", _lc(top))
    mel.set_material_instance_vector_parameter_value(mi, "GridColor", _lc([v * grid for v in color]))
    mel.set_material_instance_vector_parameter_value(mi, "SubGridColor", _lc([v * (grid + 0.25) for v in color]))
    mel.set_material_instance_vector_parameter_value(mi, "TopGridColor", _lc([v * grid for v in top]))
    mel.set_material_instance_vector_parameter_value(mi, "TopSubGridGridColor", _lc([v * (grid + 0.25) for v in top]))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
    eal.save_loaded_asset(mi)
    return mi


def glow(name, parent, color, intensity):
    mi = _instance(name, parent)
    mel.set_material_instance_vector_parameter_value(mi, "Color", _lc(color))
    mel.set_material_instance_scalar_parameter_value(mi, "Intensity", intensity)
    eal.save_loaded_asset(mi)
    return mi


def build_materials():
    em = _master_emissive()
    return {
        # Surfaces (linear base colours). Dark shell, bold blocks.
        "floor": surface("MI_AR_Floor", [0.03, 0.028, 0.028], rough=0.7, grid=0.45),
        "wall": surface("MI_AR_Wall", [0.05, 0.014, 0.01], rough=0.75),
        "steel": surface("MI_AR_Steel", [0.045, 0.045, 0.05], [0.06, 0.055, 0.055], rough=0.45),
        "red": surface("MI_AR_Red", [0.32, 0.018, 0.01], [0.38, 0.03, 0.015], rough=0.6),
        "orange": surface("MI_AR_Orange", [0.5, 0.14, 0.01], [0.55, 0.18, 0.02], rough=0.6),
        "bone": surface("MI_AR_Bone", [0.42, 0.36, 0.28], [0.48, 0.42, 0.33], rough=0.75, grid=0.7),
        "hazard": surface("MI_AR_Hazard", [0.45, 0.3, 0.01], rough=0.5, grid=0.8),
        "dark": surface("MI_AR_Dark", [0.012, 0.01, 0.01], rough=0.9, grid=0.9),
        # Emissive (opaque, unlit).
        "e_red": glow("MI_AR_E_Red", em, [1.0, 0.03, 0.02], 14.0),
        "e_orange": glow("MI_AR_E_Orange", em, [1.0, 0.32, 0.04], 12.0),
        "e_yellow": glow("MI_AR_E_Yellow", em, [1.0, 0.7, 0.1], 8.0),
        "e_white": glow("MI_AR_E_White", em, [1.0, 0.9, 0.8], 5.0),
        "e_cyan": glow("MI_AR_E_Cyan", em, [0.1, 0.85, 1.0], 10.0),  # grapple anchors (the HUD's grapple colour)
    }


M = {}

# ================================================================ geometry helpers

def _finish(actor, label, folder):
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


def _mesh(mesh, loc, rot, scale, mat, label, folder, collision=True, shadows=True):
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    comp.set_world_scale3d(scale)
    if mat:
        comp.set_material(0, M[mat] if isinstance(mat, str) else mat)
    if not collision:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    if not shadows:
        comp.set_editor_property("cast_shadow", False)
    return _finish(actor, label, folder)


def box(x0, x1, y0, y1, z0, z1, label, folder, mat="steel", **kw):
    """Axis-aligned box from min to max corner."""
    x0, x1 = min(x0, x1), max(x0, x1)
    y0, y1 = min(y0, y1), max(y0, y1)
    return _mesh(CUBE, unreal.Vector(x0, y0, z0), unreal.Rotator(0, 0, 0),
                 unreal.Vector((x1 - x0) / 100.0, (y1 - y0) / 100.0, (z1 - z0) / 100.0), mat, label, folder, **kw)


def strip(x0, x1, y0, y1, z0, z1, label, folder, mat, **kw):
    """Decorative glow box: no collision, no shadow."""
    kw.setdefault("collision", False)
    kw.setdefault("shadows", False)
    return box(x0, x1, y0, y1, z0, z1, label, folder, mat, **kw)


def ramp(x0, y0, z, length, width, height, rise, label, folder, mat="orange"):
    """Ramp whose footprint starts at (x0, y0). rise: '+X' or '-X' (the direction it climbs).
    Covers x0..x0+length, y0..y0+width."""
    s = unreal.Vector(width / 100.0, length / 100.0, height / 100.0)
    if rise == "+X":
        loc, yaw = (x0 + length, y0), 90
    else:
        loc, yaw = (x0, y0 + width), -90
    return _mesh(RAMP, unreal.Vector(loc[0], loc[1], z), unreal.Rotator(roll=0, pitch=0, yaw=yaw), s, mat, label, folder)


def cyl(x, y, z, r, h, label, folder, mat="steel", **kw):
    return _mesh(CYLINDER, unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0),
                 unreal.Vector(r / 50.0, r / 50.0, h / 100.0), mat, label, folder, **kw)


def line(ax, ay, bx, by, z, width, height, label, folder, mat, **kw):
    """A straight bar from point a to point b (any angle), centred on the line. Decorative unless
    collision=True is passed."""
    dx, dy = bx - ax, by - ay
    length = math.hypot(dx, dy)
    yaw = math.degrees(math.atan2(dy, dx))
    # Cube pivot is its min corner: shift so the bar is centred across its width.
    ox, oy = -math.sin(math.radians(yaw)) * width / 2.0, math.cos(math.radians(yaw)) * width / 2.0
    kw.setdefault("collision", False)
    kw.setdefault("shadows", False)
    return _mesh(CUBE, unreal.Vector(ax - ox, ay - oy, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw),
                 unreal.Vector(length / 100.0, width / 100.0, height / 100.0), mat, label, folder, **kw)


def ring(x, y, radius, label, folder, mat, sides=24):
    """A thin glowing ring on the floor."""
    pts = [(x + radius * math.cos(2 * math.pi * i / sides), y + radius * math.sin(2 * math.pi * i / sides)) for i in range(sides + 1)]
    for i in range(sides):
        line(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], 0, 8, 2, "{}_{}".format(label, i), folder, mat)


FACING = {"+X": 0, "-X": 180, "+Y": 90, "-Y": -90}
WHITE = (235, 225, 215)
RED = (255, 40, 25)
ORANGE = (255, 120, 20)
YELLOW = (255, 200, 40)
CYAN = (40, 220, 255)


def sign(text, x, y, z, folder, facing="-X", size=50.0, color=ORANGE, floor=False):
    """Text readable from the `facing` side ('-X' = from the west, where you spawn). floor=True lays it
    on the ground. Always the game's own font (Scripts/import_fonts.py bakes it)."""
    rot = unreal.Rotator(roll=0, pitch=90 if floor else 0, yaw=FACING[facing])
    actor = actors.spawn_actor_from_class(unreal.TextRenderActor, unreal.Vector(x, y, z), rot)
    tr = actor.text_render
    tr.set_text(text)
    face = "F_PressureTitle" if size >= 60 else "F_PressureSolid"
    tr.set_font(unreal.load_asset("/Game/Pressure/Fonts/" + face))
    tr.set_world_size(size)
    tr.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
    tr.set_vertical_alignment(unreal.VerticalTextAligment.EVRTA_TEXT_CENTER)
    tr.set_text_render_color(unreal.Color(color[0], color[1], color[2], 255))
    tr.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return _finish(actor, "Sign_" + text.split("\n")[0].replace(" ", "_")[:32], folder)


def light(x, y, z, color, intensity, radius, folder, shadows=True, label="Light"):
    actor = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0))
    lc = actor.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)  # no baked lighting in this map
    lc.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    lc.set_intensity(intensity)
    lc.set_light_color(unreal.LinearColor(color[0], color[1], color[2], 1.0))
    lc.set_attenuation_radius(radius)
    lc.set_cast_shadows(shadows)
    lc.set_editor_property("source_radius", 0.0)  # hard shadows
    return _finish(actor, label, "Lighting/" + folder)


def jump_pad(x, y, velocity, label, folder):
    pad = actors.spawn_actor_from_class(JUMP_PAD, unreal.Vector(x, y, 0), unreal.Rotator(0, 0, 0))
    pad.set_editor_property("Velocity", unreal.Vector(*velocity))
    return _finish(pad, label, folder)


def monkey_bar(x, y, z, length, label, folder):
    """A bar centred at (x, y, z) running along Y, with thin posts under each end."""
    bar = actors.spawn_actor_from_class(unreal.PressureMonkeyBar, unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0))
    bar.set_editor_property("length", length)
    _finish(bar, label, folder)
    for end in (-1, 1):
        cyl(x, y + end * length / 2.0, 0, 6, z, label + "_Post{}".format("L" if end < 0 else "R"), folder, "e_orange")
    return bar


def _enum(enum_type, *names):
    for n in names:
        if hasattr(enum_type, n):
            return getattr(enum_type, n)
    raise RuntimeError("no {} in {}".format(names, enum_type))


def station(x, y, kind, label, folder):
    """An APressureStation (walk up and press E). kind: 'Locker' (the grapple)."""
    a = actors.spawn_actor_from_class(unreal.PressureStation, unreal.Vector(x, y, 0), unreal.Rotator(0, 0, 0))
    upper = {"Locker": "LOCKER"}[kind]
    a.set_editor_property("kind", _enum(unreal.PressureStationKind, upper, kind))
    return _finish(a, label, folder)


def target(x, y, label, folder):
    """An APressureTarget: shoot it, cut it, punch it."""
    return _finish(actors.spawn_actor_from_class(unreal.PressureTarget, unreal.Vector(x, y, 0), unreal.Rotator(0, 0, 0)), label, folder)


def zone(x0, x1, y0, y1, z1, name, code, color):
    """A named area for the HUD (where zones overlap, the smallest wins)."""
    x0, x1 = min(x0, x1), max(x0, x1)
    y0, y1 = min(y0, y1), max(y0, y1)
    a = actors.spawn_actor_from_class(unreal.PressureMapZone, unreal.Vector((x0 + x1) / 2.0, (y0 + y1) / 2.0, z1 / 2.0), unreal.Rotator(0, 0, 0))
    a.set_editor_property("extent", unreal.Vector((x1 - x0) / 2.0, (y1 - y0) / 2.0, z1 / 2.0 + 200))
    a.set_editor_property("zone_name", name)
    a.set_editor_property("sector_code", code)
    a.set_editor_property("level", "TEST ARENA")
    a.set_editor_property("theme_color", unreal.LinearColor(color[0] / 255.0, color[1] / 255.0, color[2] / 255.0, 1.0))
    return _finish(a, "Zone_" + name.replace(" ", "_"), "Zones")


# ================================================================ shell, lighting, speed loop

def build_shell():
    f = "Shell"
    box(-XO - 100, XO + 100, -YO - 100, YO + 100, -100, 0, "Floor", f, "floor")
    box(-XO - 100, XO + 100, -YO - 100, -YO, 0, WALL_H, "Wall_South", f, "wall")
    box(-XO - 100, XO + 100, YO, YO + 100, 0, WALL_H, "Wall_North", f, "wall")
    box(-XO - 100, -XO, -YO, YO, 0, WALL_H, "Wall_West", f, "wall")
    box(XO, XO + 100, -YO, YO, 0, WALL_H, "Wall_East", f, "wall")
    # Glow trims on the inner faces (decorative, flush, so they never break a wall run).
    for name, (x0, x1, y0, y1) in (("S", (-XO, XO, -YO, -YO + 4)), ("N", (-XO, XO, YO - 4, YO)),
                                   ("W", (-XO, -XO + 4, -YO, YO)), ("E", (XO - 4, XO, -YO, YO))):
        strip(x0, x1, y0, y1, 90, 110, "Trim_{}_Low".format(name), f, "e_orange")
        strip(x0, x1, y0, y1, WALL_H - 30, WALL_H, "Trim_{}_Top".format(name), f, "e_red")
    # Vertical red ribs every 10 m.
    for x in range(-XO + 500, XO, 1000):
        strip(x - 15, x + 15, -YO, -YO + 4, 110, WALL_H - 30, "Rib_S_{}".format(x), f, "e_red")
        strip(x - 15, x + 15, YO - 4, YO, 110, WALL_H - 30, "Rib_N_{}".format(x), f, "e_red")
    for y in range(-YO + 500, YO, 1000):
        strip(-XO, -XO + 4, y - 15, y + 15, 110, WALL_H - 30, "Rib_W_{}".format(y), f, "e_red")
        strip(XO - 4, XO, y - 15, y + 15, 110, WALL_H - 30, "Rib_E_{}".format(y), f, "e_red")


def build_speed_loop():
    """The lane around the edge: chamfered corners so a wall run can carry round them."""
    f = "Stations/SpeedLoop"
    c = 700  # chamfer leg
    for sx in (-1, 1):
        for sy in (-1, 1):
            ax, ay = sx * XO, sy * (YO - c)
            bx, by = sx * (XO - c), sy * YO
            line(ax, ay, bx, by, 0, 100, WALL_H, "Chamfer_{}{}".format("E" if sx > 0 else "W", "N" if sy > 0 else "S"),
                 f, "wall", collision=True, shadows=True)
    # Inner edge of the lane: a glowing line on the floor.
    for name, (x0, x1, y0, y1) in (("S", (-XI, XI, -YI - 5, -YI + 5)), ("N", (-XI, XI, YI - 5, YI + 5)),
                                   ("W", (-XI - 5, -XI + 5, -YI, YI)), ("E", (XI - 5, XI + 5, -YI, YI))):
        strip(x0, x1, y0, y1, 0, 2, "LaneEdge_" + name, f, "e_red")
    lap = 2 * (2 * XO + 2 * YO) - 8 * c + 4 * math.hypot(c, c)
    sign("SPEED LOOP  {:.0f} m lap\nwall run the outer wall, bhop the straights".format(lap / 100.0),
         -XO + 250, -2200, 520, f, facing="+X", size=40, color=RED)
    for i, (x, y, facing, text) in enumerate(((-XO + 250, 0, "+X", "LOOP  >  north"), (0, YO - 250, "-Y", "LOOP  >  east"),
                                              (XO - 250, 0, "-X", "LOOP  >  south"), (0, -YO + 250, "+Y", "LOOP  >  west"))):
        sign(text, x, y, 330, f, facing=facing, size=45, color=RED)


def build_lighting():
    f = "Lighting/Sky"
    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 5000), unreal.Rotator(roll=0, pitch=-42, yaw=35))
    lc = sun.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_editor_property("atmosphere_sun_light", True)
    lc.set_intensity(6.0)
    lc.set_light_color(unreal.LinearColor(1.0, 0.38, 0.22, 1.0))
    lc.set_editor_property("light_source_angle", 0.0)  # hard shadows
    _finish(sun, "RedSun", f)
    atmo = actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
    _finish(atmo, "SkyAtmosphere", f)
    try:
        sac = atmo.get_component_by_class(unreal.SkyAtmosphereComponent)
        sac.set_editor_property("rayleigh_scattering", unreal.LinearColor(0.16, 0.03, 0.015, 1.0))
        sac.set_editor_property("mie_scattering_scale", 0.02)
    except Exception as e:
        unreal.log_warning("ARENA atmosphere tweak skipped: {}".format(e))
    sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 3000))
    sky.light_component.set_editor_property("real_time_capture", True)
    sky.light_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    sky.light_component.set_intensity(0.8)
    _finish(sky, "SkyLight", f)
    fog = actors.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, -100))
    fc = fog.component
    fc.set_editor_property("fog_density", 0.008)
    fc.set_editor_property("fog_height_falloff", 0.2)
    try:
        fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.012, 0.002, 0.001, 1.0))
    except Exception as e:
        unreal.log_warning("ARENA fog colour skipped: {}".format(e))
    _finish(fog, "Fog", f)

    ppv = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
    ppv.set_editor_property("unbound", True)
    _finish(ppv, "PostProcess", f)
    s = ppv.settings
    for name, value in (("auto_exposure_min_brightness", 1.0), ("auto_exposure_max_brightness", 1.0),  # fixed EV100
                        ("auto_exposure_bias", 1.2), ("bloom_intensity", 1.1), ("vignette_intensity", 0.25),
                        ("film_grain_intensity", 0.1)):
        try:
            s.set_editor_property("override_" + name, True)
            s.set_editor_property(name, value)
        except Exception as e:
            unreal.log_warning("ARENA post setting {} skipped: {}".format(name, e))
    try:
        s.set_editor_property("override_color_saturation", True)
        s.set_editor_property("color_saturation", unreal.Vector4(1.15, 1.0, 0.95, 1.0))
        s.set_editor_property("override_color_gain_highlights", True)
        s.set_editor_property("color_gain_highlights", unreal.Vector4(1.08, 0.97, 0.9, 1.0))
    except Exception as e:
        unreal.log_warning("ARENA grading skipped: {}".format(e))
    ppv.set_editor_property("settings", s)


# ================================================================ spawn, armory, dummies

def build_spawn_and_armory():
    """A 10 m bay at the west end. Armory stations line its side walls: walk up and press E."""
    f = "Stations/Armory"
    x0, x1, yw = -XI, -XI + 1000, 800
    box(x0, x1, -yw - 100, -yw, 0, 450, "Bay_WallSouth", f, "wall")
    box(x0, x1, yw, yw + 100, 0, 450, "Bay_WallNorth", f, "wall")
    box(x0 - 100, x0, -yw - 100, yw + 100, 0, 450, "Bay_WallBack", f, "wall")
    strip(x0, x1, -yw, -yw + 4, 430, 450, "Bay_TrimS", f, "e_orange")
    strip(x0, x1, yw - 4, yw, 430, 450, "Bay_TrimN", f, "e_orange")
    strip(x0 - 60, x1, -500, 500, 0, 2, "Bay_FloorPlate", f, "e_red")
    strip(x0 - 50, x1 - 10, -490, 490, 0, 3, "Bay_FloorInner", f, "dark")

    for i, y in enumerate((-150, -50, 50, 150)):
        start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x0 + 400, y, 100), unreal.Rotator(0, 0, 0))
        _finish(start, "PlayerStart_{}".format(i + 1), "Spawn")
    sign("PRESSURE  //  TEST ARENA", x0 + 850, 0, 380, f, facing="-X", size=70, color=RED)
    sign("LOADOUT: Esc > LOADOUT   //   GRAPPLE: walk up, press E", x0 + 850, 0, 310, f, facing="-X", size=28, color=WHITE)
    sign("console: pressure.MovementDebug 1", x0 + 850, 0, 270, f, facing="-X", size=22, color=WHITE)

    # (x, wall side, kind, title, sub, colour)
    bays = (
        (x0 + 500, 1, "Locker", "GRAPPLE", "take the grapple (Q)", CYAN),
    )
    for x, side, kind, title, sub, color in bays:
        wall_y = side * yw
        face = "+Y" if side < 0 else "-Y"
        station(x, wall_y - side * 150, kind, "Armory_" + title.replace(" ", ""), f)
        # A glowing frame on the wall and a plinth under the sign.
        inner = wall_y - side * 4
        mat = {ORANGE: "e_orange", WHITE: "e_white", CYAN: "e_cyan", YELLOW: "e_yellow"}[color]
        for zz in (40, 300):
            strip(x - 110, x + 110, min(wall_y, inner), max(wall_y, inner), zz, zz + 10, "Frame_{}_{}".format(title, zz), f, mat)
        for xx in (x - 110, x + 100):
            strip(xx, xx + 10, min(wall_y, inner), max(wall_y, inner), 40, 310, "Frame_{}_{}".format(title, xx), f, mat)
        box(x - 80, x + 80, wall_y - side * 60, wall_y, 0, 60, "Plinth_" + title.replace(" ", ""), f, "red")
        sign(title, x, wall_y - side * 8, 230, f, facing=face, size=40, color=color)
        sign(sub, x, wall_y - side * 8, 180, f, facing=face, size=18, color=WHITE)
    light(x0 + 500, 0, 420, (1.0, 0.45, 0.2), 900, 1400, "Armory", shadows=True, label="Light_Armory")


def build_dummies():
    """Training targets for punches (they register within 2.6 m, APressureCharacter::StrikeDummy)."""
    f = "Stations/Dummies"
    cx, cy = -XI + 500, -1550
    sign("DUMMIES: punch inside the ring, or shoot them", cx, cy - 650, 300, f, facing="+Y", size=24, color=WHITE)
    for i, (x, y) in enumerate(((cx, cy), (cx + 600, cy + 250))):
        target(x, y, "Dummy_{}".format(i + 1), f)
        strip(x - 40, x + 40, y - 40, y + 40, 0, 2, "Dummy_{}_Base".format(i + 1), f, "e_red")
    ring(cx, cy, PUNCH_RANGE, "Ring_Punch", f, "e_orange")
    sign("2.6 m", cx + PUNCH_RANGE, cy, 8, f, size=20, color=ORANGE, floor=True)
    light(cx + 300, cy, 450, (1.0, 0.3, 0.1), 700, 1200, "Dummies", label="Light_Dummies")


# ================================================================ weapon range

def build_range():
    """Firing line at x = -XI + 1000; targets at 10 / 25 / 50 m; backstop behind the last."""
    f = "Stations/Range"
    fx, y0, y1 = -XI + 1000, -YI, -YI + 800
    yc = (y0 + y1) / 2.0
    strip(fx - 10, fx + 10, y0, y1, 0, 3, "FiringLine", f, "e_yellow")
    sign("WEAPON RANGE  //  FIRING LINE", fx + 100, yc, 320, f, size=40, color=YELLOW)
    sign("targets at 10 / 25 / 50 m: the number is your damage", fx + 100, yc, 270, f, size=20, color=WHITE)
    box(fx, XI - 1400, y1, y1 + 50, 0, 100, "Range_Divider", f, "hazard")
    for d in (10, 25, 50):
        x = fx + d * 100
        strip(x - 5, x + 5, y0, y1, 0, 3, "Range_Line_{}m".format(d), f, "e_orange")
        sign("{} m".format(d), x - 50, yc, 6, f, size=40, color=ORANGE, floor=True)
        for j, ty in enumerate((yc - 200, yc + 200)):
            target(x, ty, "Target_{}m_{}".format(d, j), f)
        sign("{} M".format(d), x - 5, yc, 260, f, size=50, color=RED)
    bx = fx + 5000 + 300
    box(bx, bx + 200, y0, y1 + 50, 0, 600, "Range_Backstop", f, "wall")
    strip(bx - 4, bx, y0, y1 + 50, 560, 580, "Range_BackstopTrim", f, "e_red")
    for x in (fx + 500, fx + 2000, fx + 4000):
        light(x, yc, 500, (1.0, 0.4, 0.15), 600, 1300, "Range", shadows=False, label="Light_Range")


# ================================================================ movement stations

def build_mantle():
    """Ledges in a row. Jump + mantle reaches ~4.1 m, double jump + mantle ~6.2 m."""
    f = "Stations/Mantle"
    y0, y1 = -2000, -1500
    reach1 = JUMP_H + MANTLE_MAX
    reach2 = DOUBLE_H + MANTLE_MAX
    sign("MANTLE: jump at a ledge and keep pushing forward\nCtrl as you climb over = slide boost", -2350, y1 + 40, 720, f, size=26)
    heights = ((150, "jump"), (250, "jump + mantle"), (350, "jump + mantle"), (r50(reach1 - 25), "jump + mantle, max"),
               (500, "double jump + mantle"), (r50(reach2 - 25), "double + mantle, max"))
    for i, (h, how) in enumerate(heights):
        x = -2600 + i * 600
        box(x, x + 400, y0, y1, 0, h, "Ledge_{}cm".format(h), f, "bone" if i % 2 == 0 else "orange")
        strip(x, x + 400, y1, y1 + 4, h - 15, h, "Ledge_{}cm_Lip".format(h), f, "e_orange")
        sign("{:.1f} m".format(h / 100.0), x + 200, y1 + 10, h + 60, f, size=34, facing="+Y", color=ORANGE)
        sign(how, x + 200, y1 + 10, h + 25, f, size=18, facing="+Y", color=WHITE)
    light(-1100, -1200, 900, (1.0, 0.35, 0.12), 900, 2000, "Mantle", label="Light_Mantle")


def build_slide():
    """A 4 m deck: 30 degrees up, then 20 and 30 degree slide ramps down, and a crawl tunnel."""
    f = "Stations/Slide"
    h = 400
    up = h / math.tan(math.radians(30))
    d20 = h / math.tan(math.radians(20))
    d30 = h / math.tan(math.radians(30))
    xs = -2600
    ya, yb = -1000, -450        # the 20 degree lane
    yc, yd = -400, 0            # the 30 degree lane, then the tunnel
    ramp(xs, ya, 0, up, yd - ya, h, "+X", "Slide_RampUp", f, "steel")
    deck0 = xs + up
    box(deck0, deck0 + 400, ya, yd, 0, h, "Slide_Deck_4m", f, "steel")
    strip(deck0 + 400, deck0 + 404, ya, yd, h - 20, h, "Slide_DeckLip", f, "e_orange")
    ramp(deck0 + 400, ya, 0, d20, yb - ya, h, "-X", "Slide_Down_20deg", f, "orange")
    ramp(deck0 + 400, yc, 0, d30, yd - yc, h, "-X", "Slide_Down_30deg", f, "red")
    sign("SLIDE: hold Ctrl at speed, steer by strafing", deck0 + 200, (ya + yd) / 2.0, h + 180, f, size=26)
    sign("20 deg", deck0 + 450, (ya + yb) / 2.0, h + 70, f, size=24, color=WHITE)
    sign("30 deg", deck0 + 450, (yc + yd) / 2.0, h + 70, f, size=24, color=WHITE)
    # Crawl tunnel at the foot of the 30 degree ramp: 80 cm clearance (the slide capsule is 68 cm).
    tx = deck0 + 400 + d30 + 150
    box(tx, tx + 600, yc - 50, yc, 0, 250, "Tunnel_WallSouth", f, "wall")
    box(tx, tx + 600, yd, yd + 50, 0, 250, "Tunnel_WallNorth", f, "wall")
    box(tx, tx + 600, yc, yd, 80, 250, "Tunnel_Roof_80cm", f, "red")
    strip(tx - 4, tx, yc, yd, 80, 90, "Tunnel_Mouth", f, "e_yellow")
    sign("SLIDE UNDER: 80 cm", tx - 20, (yc + yd) / 2.0, 300, f, size=24, color=YELLOW)
    light(deck0 + 200, -500, h + 400, (1.0, 0.3, 0.1), 900, 1800, "Slide", label="Light_Slide")


def build_wallrun():
    """A corridor of two 6 m walls, 4.5 m apart: run one, jump across, run the other."""
    f = "Stations/WallRun"
    x0, x1 = -2600, -400
    box(x0, x1, 100, 200, 0, 600, "Corridor_WallSouth", f, "red")
    box(x0, x1, 650, 750, 0, 600, "Corridor_WallNorth", f, "red")
    strip(x0, x1, 200, 204, 280, 300, "Corridor_GuideS", f, "e_orange")
    strip(x0, x1, 646, 650, 280, 300, "Corridor_GuideN", f, "e_orange")
    sign("WALL RUN: jump at a wall moving {:.1f}+ m/s, hold toward it\njump to kick across".format(MIN_WALLRUN / 100.0),
         x0 - 20, 425, 520, f, size=24)
    light((x0 + x1) / 2.0, 425, 750, (1.0, 0.25, 0.1), 700, 1800, "WallRun", label="Light_WallRun")


def build_shaft():
    """A 10 m wall-jump shaft: two walls 2.2 m apart, open on the sides, a deck on top to the east."""
    f = "Stations/Shaft"
    h, gap = 1000, 220
    xa = 2000
    xb = xa + 100 + gap
    box(xa, xa + 100, -1900, -1300, 0, h, "Shaft_WallWest", f, "orange")
    box(xb, xb + 100, -1900, -1300, 0, h, "Shaft_WallEast", f, "orange")
    box(xb + 100, xb + 900, -2000, -1200, 0, h, "ShaftDeck_10m", f, "steel")
    strip(xb + 100, xb + 900, -1200, -1196, h - 20, h, "ShaftDeck_Lip", f, "e_orange")
    kicks = int(math.ceil(h / WALLJUMP_RISE))
    sign("WALL-JUMP SHAFT: kick between the walls\n10 m = about {} kicks".format(kicks), xa + 160, -1250, 400, f,
         facing="+Y", size=24)
    for z in range(200, h, 200):
        strip(xa + 100, xa + 104, -1900, -1300, z, z + 6, "Shaft_Mark_{}".format(z), f, "e_red")
        sign("{} m".format(z // 100), xa + 110, -1300, z + 30, f, facing="+X", size=18, color=WHITE)
    light(xa + 210, -1600, h + 300, (1.0, 0.3, 0.1), 800, 1800, "Shaft", label="Light_Shaft")


def build_pit():
    """Platforms at 2 / 4 / 6 / 8 / 10 m around a 12 m tower, plus two jump pads. Each step is a 2 m
    rise across a 3-4 m gap: a single jump (2.1 m apex) only just clears it, so you mantle or double."""
    f = "Stations/Pit"
    plats = (
        (200, 800, -900, -300, 200, "orange"),
        (1200, 1800, -1000, -500, 400, "red"),
        (2100, 2700, -400, 200, 600, "orange"),
        (1800, 2400, 600, 1000, 800, "red"),
        (900, 1500, 500, 1000, 1000, "orange"),
    )
    for i, (x0, x1, y0, y1, top, mat) in enumerate(plats):
        box(x0, x1, y0, y1, 0, top, "Pit_Platform_{}m".format(top // 100), f, mat)
        strip(x0, x1, y0, y0 + 4, top - 15, top, "Pit_Platform_{}m_LipS".format(top // 100), f, "e_orange")
        strip(x0, x1, y1 - 4, y1, top - 15, top, "Pit_Platform_{}m_LipN".format(top // 100), f, "e_orange")
        sign("{} m".format(top // 100), (x0 + x1) / 2.0, (y0 + y1) / 2.0, top + 60, f, size=40, color=ORANGE)
    tx0, tx1, ty0, ty1, th = 1200, 1600, -200, 200, 1200
    box(tx0, tx1, ty0, ty1, 0, th, "Pit_Tower_12m", f, "steel")
    box(tx0 - 20, tx1 + 20, ty0 - 20, ty1 + 20, th, th + 40, "Pit_TowerCap", f, "e_cyan")
    for z in range(150, th, 300):
        strip(tx0 - 4, tx0, ty0, ty1, z, z + 20, "Pit_TowerBand_{}".format(z), f, "e_red")
    sign("THE PIT: climb 2 > 4 > 6 > 8 > 10 > 12 m", 0, -100, 500, f, size=30)
    # Pad straight up beside the 10 m platform: the apex clears it, strafe east onto it.
    v_up = 1250.0
    jump_pad(600, 750, (0, 0, v_up), "JumpPad_Up", f)
    sign("PAD: up {:.1f} m, strafe east onto 10 m".format(v_up ** 2 / (2 * GRAVITY) / 100.0), 600, 750, 260, f, size=20, color=WHITE)
    light(1400, 0, 1700, (1.0, 0.3, 0.1), 2500, 3200, "Pit", shadows=True, label="Light_Pit")
    light(500, 750, 300, (1.0, 0.6, 0.2), 300, 700, "Pit", shadows=False, label="Light_PadUp")


def build_grapple():
    """Stand on the line, look west: anchors at 15 / 25 / 34 m (from your eyes), and a 14 m deck that
    only the grapple reaches. Range is 35 m."""
    f = "Stations/Grapple"
    gx, gy = 3600, -700
    strip(gx - 10, gx + 10, gy - 300, gy + 300, 0, 3, "Grapple_Line", f, "e_cyan")
    sign("GRAPPLE LINE: look west, Q to hook, jump or Q to let go\nrange {} m".format(int(GRAPPLE_RANGE / 100)),
         gx + 150, gy, 300, f, facing="-X", size=24, color=CYAN)
    for dist, z in ((1500, 900), (2500, 1000), (3400, 1100)):
        horiz = math.sqrt(dist ** 2 - (z + 60 - EYE) ** 2)
        x = gx - horiz
        box(x - 60, x + 60, gy - 60, gy + 60, z, z + 120, "Anchor_{}m".format(dist // 100), f, "e_cyan")
        sign("{} m".format(dist // 100), x, gy, z + 170, f, facing="+X", size=40, color=CYAN)
    # 14 m deck at the east wall, north of the line.
    dx0, dx1, dy0, dy1, dh = 3300, XI, 200, 1000, 1400
    box(dx0, dx1, dy0, dy1, 0, dh, "GrappleDeck_14m", f, "wall")
    box(dx0 - 10, dx1, dy0 - 10, dy1 + 10, dh - 30, dh, "GrappleDeck_Cap", f, "e_cyan")
    sign("14 m: grapple only", dx0 - 20, (dy0 + dy1) / 2.0, dh + 80, f, size=30, color=CYAN)
    light(gx - 300, gy, 600, (0.3, 0.8, 1.0), 400, 1200, "Grapple", shadows=False, label="Light_GrappleLine")


def build_monkey_bars():
    """Jump up to the first bar, then press jump on each bar to launch to the next. A launch rises
    ~9.5 m, so the bars are 6.5 m apart and drift a little east (the way the launch carries you)."""
    f = "Stations/MonkeyBars"
    y, width = 1500, 400
    step = r50(BAR_RISE - 300)
    bars = ((-3800, 300), (-3720, 300 + step), (-3640, 300 + 2 * step))
    for x, z in bars:
        monkey_bar(x, y, z, width, "MonkeyBar_{}cm".format(z), f)
        sign("{:.1f} m".format(z / 100.0), x - 40, y, z + 40, f, facing="+X", size=24, color=WHITE)
    top = bars[-1][1] + 50
    box(-3570, -3100, 1250, 1750, 0, top, "MonkeyPerch_{}cm".format(top), f, "red")
    strip(-3570, -3100, 1250, 1254, top - 20, top, "MonkeyPerch_Lip", f, "e_orange")
    sign("MONKEY BARS: jump to the bar, press jump to launch up", -3800, y, 220, f, facing="+X", size=22)
    sign("PERCH {:.1f} m".format(top / 100.0), -3335, 1500, top + 80, f, facing="+X", size=34, color=ORANGE)
    light(-3500, y, top + 200, (1.0, 0.3, 0.1), 800, 2000, "MonkeyBars", label="Light_MonkeyBars")


def build_gap_run():
    """2 m blocks with gaps sized from the jump numbers, west to east."""
    f = "Stations/GapRun"
    y0, y1, h = 1300, 1900, 200
    walk_jump = WALK * T_SINGLE      # ~8.5 m
    double = WALK * T_DOUBLE         # ~14.5 m
    dash_jump = DASH * T_SINGLE      # ~19.6 m
    gaps = ((r50(walk_jump * 0.55), "walk + jump"), (r50(walk_jump * 0.85), "full-speed jump"),
            (r50(double * 0.8), "double jump"), (r50(dash_jump * 0.8), "dash + jump"))
    x = -2600
    box(x, x + 600, y0, y1, 0, h, "Gap_Start", f, "steel")
    sign("GAP RUN", x + 300, (y0 + y1) / 2.0, h + 220, f, size=45, color=RED)
    x += 600
    for gap, how in gaps:
        strip(x, x + 4, y0, y1, h - 15, h, "Gap_Edge_{}".format(gap), f, "e_red")
        x += gap
        box(x, x + 300, y0, y1, 0, h, "Gap_Landing_{}cm".format(gap), f, "bone")
        strip(x, x + 4, y0, y1, h - 15, h, "Gap_Lip_{}".format(gap), f, "e_orange")
        sign("{:.1f} m: {}".format(gap / 100.0, how), x + 150, (y0 + y1) / 2.0, h + 70, f, size=24, color=WHITE)
        x += 300
    unreal.log_warning("ARENA gap run ends at x={}".format(x))
    light(0, (y0 + y1) / 2.0, 900, (1.0, 0.3, 0.1), 900, 2500, "GapRun", shadows=False, label="Light_GapRun")
    light(2000, (y0 + y1) / 2.0, 900, (1.0, 0.3, 0.1), 900, 2500, "GapRun", shadows=False, label="Light_GapRun2")


def build_dash_lane():
    """A flat lane with ticks every 5 m: dash and see how far it carries."""
    f = "Stations/DashLane"
    x0, x1, y0, y1 = -3000, 3000, YI - 700, YI
    yc = (y0 + y1) / 2.0
    strip(x0, x1, y0, y0 + 10, 0, 2, "Dash_EdgeS", f, "e_orange")
    strip(x0, x1, y1 - 10, y1, 0, 2, "Dash_EdgeN", f, "e_orange")
    for i, x in enumerate(range(x0, x1 + 1, 500)):
        strip(x - 5, x + 5, y0, y1, 0, 3, "Dash_Tick_{}m".format(i * 5), f, "e_white" if i % 2 == 0 else "e_red")
        if i % 2 == 0:
            sign("{} m".format(i * 5), x + 60, yc, 5, f, size=40, color=WHITE, floor=True)
    jump_pad(x0 - 300, yc, (1200, 0, 700), "JumpPad_Launch", f)
    sign("LAUNCH PAD: 12 m/s down the lane", x0 - 300, yc, 220, f, size=20, color=WHITE)
    sign("DASH LANE: Shift dashes {:.0f} m/s where you look\nticks every 5 m".format(DASH / 100.0), x0 + 100, yc, 250, f,
         size=26, color=ORANGE)


# ================================================================ zones

def build_zones():
    zone(-XO, XO, -YO, YO, WALL_H, "SPEED LOOP", "LOOP", RED)
    zone(-XI, -XI + 1000, -800, 800, 500, "ARMORY", "SPAWN", ORANGE)
    zone(-XI, -XI + 1300, -2150, -950, 500, "DUMMIES", "MELEE", ORANGE)
    zone(-XI + 1000, XI - 1100, -YI, -YI + 800, 600, "WEAPON RANGE", "10/25/50", YELLOW)
    zone(-2600, 1000, -2000, -1500, 800, "MANTLE LEDGES", "MANTLE", ORANGE)
    zone(-2600, -100, -1000, 0, 800, "SLIDE RAMPS", "SLIDE", ORANGE)
    zone(-2600, -400, 100, 750, 800, "WALL RUN", "WALLRUN", RED)
    zone(2000, 3240, -2000, -1200, 1200, "WALL-JUMP SHAFT", "SHAFT", ORANGE)
    zone(200, 2700, -1000, 1000, 1500, "THE PIT", "PIT", RED)
    zone(2800, XI, -1100, 1000, 1600, "GRAPPLE", "GRAPPLE", CYAN)
    zone(-XI, -3000, 1100, 1900, 1800, "MONKEY BARS", "BARS", ORANGE)
    zone(-2600, 3400, 1300, 1900, 600, "GAP RUN", "GAPS", RED)
    zone(-3000, 3000, YI - 700, YI, 600, "DASH LANE", "DASH", ORANGE)


# ================================================================ main

def main():
    global M
    M = build_materials()

    if eal.does_asset_exist(MAP_PATH):
        unreal.EditorLoadingAndSavingUtils.new_blank_map(False)  # make sure the old map isn't loaded
        eal.delete_asset(MAP_PATH)
    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)

    unreal.log_warning("ARENA metrics: jump {:.0f} cm, double {:.0f} cm, air {:.2f}/{:.2f} s, walk-jump {:.0f} cm, "
                       "dash-jump {:.0f} cm, wall kick {:.0f} cm, bar launch {:.0f} cm".format(
                           JUMP_H, DOUBLE_H, T_SINGLE, T_DOUBLE, WALK * T_SINGLE, DASH * T_SINGLE, WALLJUMP_RISE, BAR_RISE))
    for step in (build_shell, build_speed_loop, build_lighting, build_spawn_and_armory, build_dummies, build_range,
                 build_mantle, build_slide, build_wallrun, build_shaft, build_pit, build_grapple, build_monkey_bars,
                 build_gap_run, build_dash_lane, build_zones):
        step()
        unreal.log_warning("ARENA built {}".format(step.__name__))

    settings = world.get_world_settings() if hasattr(world, "get_world_settings") else world.k2_get_world_settings()
    settings.set_editor_property("default_game_mode", GAME_MODE)
    settings.set_editor_property("kill_z", -3000.0)

    if not unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH):
        raise RuntimeError("Saving {} failed".format(MAP_PATH))
    unreal.log_warning("ARENA saved {} with {} actors".format(MAP_PATH, len(actors.get_all_level_actors())))


main()
