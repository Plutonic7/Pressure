"""Generate the three arena maps from ArtSource/ArenaStudies and Saved/ArenaStudies.

Run using UnrealEditor-Cmd on /Engine/Maps/Entry with -ExecutePythonScript.
Only this script's named outputs are rebuilt. Existing maps are never used as templates.
"""
import json
import math
from pathlib import Path

import unreal as ue

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
SRC = ROOT / "ArtSource" / "ArenaStudies"
OUT = ROOT / "Saved" / "ArenaStudies"
DEST = "/Game/Pressure/ArenaStudies"
ICONS = "/Game/Pressure/UI/Maps"
V = ue.Vector
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
maps = ue.EditorLoadingAndSavingUtils
tools = ue.AssetToolsHelpers.get_asset_tools()
assets = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
catalogue = json.loads((OUT / "catalogue.json").read_text(encoding="utf-8"))
names = {"DL": "DeadLetter", "NB": "Nightbloom", "FF": "FalseFront"}


def load(path):
    obj = ue.load_asset(path)
    assert obj, path
    return obj


def ensure_asset(folder, name, cls, factory):
    path = folder + "/" + name
    if assets.does_asset_exist(path):
        return load(path)
    return tools.create_asset(name, folder, cls, factory())


def imports():
    tasks = []
    for code, info in catalogue.items():
        sources = [OUT / ("SM_" + code + "_" + k + ".fbx") for k in info["meshes"]]
        image = OUT / ("T_" + names[code] + ".png")
        if image.exists():
            sources.append(image)
        for file in sources:
            mesh = file.suffix == ".fbx"
            folder = DEST if mesh else ICONS
            dest = ROOT / "Content" / folder[6:] / (file.stem + ".uasset")
            if dest.exists() and dest.stat().st_mtime > file.stat().st_mtime:
                continue
            task = ue.AssetImportTask()
            for key, value in dict(filename=str(file), destination_path=folder, destination_name=file.stem,
                                   automated=True, replace_existing=True, save=True).items():
                task.set_editor_property(key, value)
            if mesh:
                opts = ue.FbxImportUI()
                for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False,
                                       import_textures=False, mesh_type_to_import=ue.FBXImportType.FBXIT_STATIC_MESH).items():
                    opts.set_editor_property(key, value)
                data = opts.get_editor_property("static_mesh_import_data")
                data.set_editor_property("combine_meshes", True)
                data.set_editor_property("auto_generate_collision", False)
                data.set_editor_property("generate_lightmap_u_vs", False)
                task.set_editor_property("options", opts)
            tasks.append(task)
    if tasks:
        tools.import_asset_tasks(tasks)
    for key in names.values():
        tex = load(ICONS + "/T_" + key)
        tex.set_editor_property("never_stream", True)
        tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_UI)
        assets.save_loaded_asset(tex)


def materials():
    parent = ensure_asset(DEST, "M_ArenaEnamel", ue.Material, ue.MaterialFactoryNew)
    mel.delete_all_material_expressions(parent)

    def expression(cls, x, y, **props):
        node = mel.create_material_expression(parent, cls, x, y)
        for key, value in props.items():
            node.set_editor_property(key, value)
        return node

    prop = ue.MaterialProperty
    tint = expression(ue.MaterialExpressionVectorParameter, -680, 0, parameter_name="Tint",
                      default_value=ue.LinearColor(.4, .3, .2, 1))
    power = expression(ue.MaterialExpressionScalarParameter, -680, 280, parameter_name="Fill", default_value=.18)
    glow = expression(ue.MaterialExpressionMultiply, -280, 290)
    assert mel.connect_material_expressions(tint, "", glow, "A")
    assert mel.connect_material_expressions(power, "", glow, "B")
    assert mel.connect_material_property(tint, "", prop.MP_BASE_COLOR)
    assert mel.connect_material_property(glow, "", prop.MP_EMISSIVE_COLOR)
    rough = expression(ue.MaterialExpressionScalarParameter, -330, 50, parameter_name="Roughness", default_value=.67)
    assert mel.connect_material_property(rough, "", prop.MP_ROUGHNESS)
    mel.recompile_material(parent)
    assets.save_loaded_asset(parent)

    result = {}
    cache = {}
    for code, info in catalogue.items():
        result[code] = {}
        for k in sorted({s for spec in info["meshes"].values() for s in spec["slots"]}):
            color = info["palette"][k]
            if (k, color) not in cache:
                suffix = k if all(entry["palette"].get(k) == color for entry in catalogue.values()) else code + "_" + k
                mat = ensure_asset(DEST, "MI_Arena_" + suffix, ue.MaterialInstanceConstant,
                                   ue.MaterialInstanceConstantFactoryNew)
                mel.set_material_instance_parent(mat, parent)
                rgb = [(v / 255.) ** 2.2 for v in bytes.fromhex(color[1:])]
                mel.set_material_instance_vector_parameter_value(mat, "Tint", ue.LinearColor(*rgb, 1))
                power = {"Rail": 1.9, "Butter": 2.4, "Teal": 1.35, "Highlight": 1.07,
                         "Paper": .39, "Tint": .46}.get(k, .21)
                mel.set_material_instance_scalar_parameter_value(mat, "Fill", power)
                mel.set_material_instance_scalar_parameter_value(mat, "Roughness", .42 if k in ("Brass", "Metal") else .72)
                mel.update_material_instance(mat)
                assets.save_loaded_asset(mat)
                cache[(k, color)] = mat
            result[code][k] = cache[(k, color)]
    return result


def point(p):
    return V(*(x * 100. for x in p))


def spawn(cls, folder, label, xyz, yaw=0., pitch=0.):
    obj = actors.spawn_actor_from_class(cls, point(xyz), ue.Rotator(yaw=yaw, pitch=pitch))
    assert obj, label
    obj.set_actor_label(label)
    obj.set_folder_path(folder)
    return obj


def install_mesh(code, kind, spec, mats):
    mesh = load(DEST + "/SM_" + code + "_" + kind)
    b = mesh.get_bounding_box()
    for (low, high), l, h in zip(spec["bounds"], (b.min.x, b.min.y, b.min.z), (b.max.x, b.max.y, b.max.z)):
        assert abs(l - low*100) < 2 and abs(h - high*100) < 2, (code, kind, b, spec["bounds"])
    for i, slot in enumerate(mesh.get_editor_property("static_materials")):
        key = str(slot.material_slot_name)
        assert key in mats, (code, kind, key)
        mesh.set_material(i, mats[key])
    if kind in ("Collision", "Shutter"):
        body = mesh.get_editor_property("body_setup")
        body.set_editor_property("collision_trace_flag", ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assets.save_loaded_asset(mesh)
    return mesh


def geometry(code, data, mats):
    for kind, spec in catalogue[code]["meshes"].items():
        mesh = install_mesh(code, kind, spec, mats)
        if kind == "Shutter":
            for g in (o for o in data["parts"] if o["k"] == "gate"):
                x, y = [sum(coords) / len(coords) for coords in zip(*g["p"])]
                raised = bool(g["closed"])
                flat = spawn(ue.PressureStageFlat, "Shopfronts", g["n"], (x, y, 5.1 if raised else 0))
                flat.set_editor_property("starts_raised", raised)
                flat.static_mesh_component.set_static_mesh(mesh)
                flat.static_mesh_component.set_mobility(ue.ComponentMobility.MOVABLE)
                flat.static_mesh_component.set_collision_profile_name("BlockAllDynamic")
            continue
        actor = spawn(ue.StaticMeshActor, "Scenery", data["name"] + " " + kind, (0, 0, 0))
        c = actor.static_mesh_component
        c.set_static_mesh(mesh)
        c.set_collision_profile_name("BlockAll" if kind == "Collision" else "NoCollision")
        # The ceiling has skylight fill. Only the invisible, clean shell participates in traces.
        c.set_cast_shadow(False)
        if kind == "Collision":
            c.set_visibility(False)
            c.set_hidden_in_game(True)
        else:
            c.set_editor_property("affect_distance_field_lighting", False)

def area(name, label, level, centre, half_size, accent):
    zone = spawn(ue.PressureMapZone, "Callouts", label, centre)
    for key, value in dict(zone_name=label.upper(), sector_code=name.upper(), level=level,
                           extent=point(half_size), theme_color=ue.LinearColor(*accent, 1)).items():
        zone.set_editor_property(key, value)


def play(code, d):
    directions = {"DL": [26, -30, -140, -154, 150, 35],
                  "NB": [125, 150, 165, -114, -45, -10],
                  "FF": [10, 60, 145, -150, -45, 18]}
    for j, (p, yaw) in enumerate(zip(d["starts"], directions[code])):
        start = spawn(ue.PlayerStart, "Starts", "Player " + str(j + 1), (p[0], p[1], p[2] + 1.05), yaw)
        start.set_editor_property("player_start_tag", "Route" + str(j + 1))
        start.set_editor_property("tags", ["Pressure.AuthoredPickups"])

    pad_cls = assets.load_blueprint_class("/Game/LevelPrototyping/Interactable/JumpPad/BP_JumpPad")
    for j, pad in enumerate(d["pads"]):
        launch = spawn(pad_cls, "Traversal", "Launch " + str(j + 1), pad["a"])
        launch.set_editor_property("Velocity", V(*pad["requestedVelocityCmPerSec"]))
    for j, bar in enumerate(d["bars"]):
        b = spawn(ue.PressureMonkeyBar, "Traversal", "Batten " + str(j + 1), bar["p"], bar["angle"] - 90)
        b.set_editor_property("length", 100 * bar["l"])
        b.set_editor_property("thickness", 16.)
        b.get_component_by_class(ue.StaticMeshComponent).set_hidden_in_game(True)
    for j, hook in enumerate(d["hooks"]):
        anchor = spawn(ue.StaticMeshActor, "Traversal", "Eye " + str(j + 1), hook["b"])
        c = anchor.static_mesh_component
        c.set_static_mesh(load("/Engine/BasicShapes/Sphere"))
        c.set_collision_profile_name("BlockAll")
        c.set_cast_shadow(False)
        c.set_visibility(False)
        c.set_hidden_in_game(True)
        anchor.set_actor_scale3d(V(1.45, 1.45, 1.45))

    pickup = spawn(ue.PressureWeaponPickup, "Items", "Advanced", d["objective"])
    pickup.set_editor_property("weapon", getattr(ue.PressureWeapon,
                               {"DL": "RAILCANNON", "NB": "REACTOR_ORB", "FF": "GREATSWORD"}[code]))
    pickup.set_editor_property("tags", ["Pressure.Refill"])
    vents = {"DL": [(16, 24.6), (66, 25.4)], "NB": [(23, 11.5), (40.6, 53)],
             "FF": [(6.2, 26), (50.5, 40.5)]}
    for i, (x, y) in enumerate(vents[code]):
        spawn(ue.PressureHealthPack, "Items", "Vent " + str(i + 1), (x, y, .48))

    accent = {"DL": (1., .43, .16), "NB": (.14, .96, .75), "FF": (.75, .42, 1.)}[code]
    x, y = d["width"] * .5, d["depth"] * .5
    area(d["name"], d["name"], "GROUND", (x, y, 7), (x + 2, y + 2, 16), accent)
    heights = {"DL": {"Chute": 3.6, "Ledgers": 4.2, "Sorting": 4.2, "Slide": 3.6},
               "NB": {"Lily": 4, "Fern": 4, "Thorn": 4, "Crown": 7.5},
               "FF": {"Marquee": 4, "Canvas": 4.6}}
    for x, y, label in d["labels"]:
        z = heights[code].get(label, 0)
        area(d["name"], label, "UPPER" if z else "GROUND", (x, y, z + 1.9),
             (6.3, 5.8, 2.1 if z else 2.65), accent)


def letter(words, pos, angle, scale=.6):
    sign = spawn(ue.TextRenderActor, "Signs", words, pos, angle).text_render
    sign.set_text(words)
    sign.set_font(load("/Game/Pressure/Fonts/F_PressureSolid"))
    sign.set_world_size(100 * scale)
    sign.set_horizontal_alignment(ue.HorizTextAligment.EHTA_CENTER)
    sign.set_vertical_alignment(ue.VerticalTextAligment.EVRTA_TEXT_CENTER)
    sign.set_text_render_color(ue.Color(255, 225, 158, 255))
    sign.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)


def lighting(code, data):
    tint = {"DL": (1., .61, .32), "NB": (.25, 1., .73), "FF": (.70, .51, 1.)}[code]
    for yaw, pitch, power, color in [(-138, -56, 3.35, (1., .84, .68)),
                                    (45, -25, 1.95, (.55, .67, 1.))]:
        sun = spawn(ue.DirectionalLight, "Light", "Hall light", (0, 0, 18), yaw, pitch).light_component
        sun.set_mobility(ue.ComponentMobility.MOVABLE)
        sun.set_intensity(power)
        sun.set_light_color(ue.LinearColor(*color, 1))
        sun.set_cast_shadows(False)
    for i, (x, y, label) in enumerate(data["labels"]):
        c = spawn(ue.PointLight, "Light", label, (x, y, 6.1)).light_component
        c.set_mobility(ue.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity_units", ue.LightUnits.CANDELAS)
        c.set_intensity(190.)
        c.set_light_color(ue.LinearColor(*(tint if i % 2 else (.64, .79, 1.)), 1))
        c.set_attenuation_radius(1050.)
        c.set_cast_shadows(False)
    volume = spawn(ue.PostProcessVolume, "Light", "Exposure", (0, 0, 0))
    volume.set_editor_property("unbound", True)
    settings = volume.settings
    for key, value in dict(auto_exposure_min_brightness=1., auto_exposure_max_brightness=1.,
                           auto_exposure_bias=.72, bloom_intensity=.32, vignette_intensity=.22).items():
        settings.set_editor_property("override_" + key, True)
        settings.set_editor_property(key, value)
    volume.set_editor_property("settings", settings)

    if code == "DL":
        for label, p, yaw in [("DISPATCH", (10.82, 11.5, 4.45), 180), ("RETURNS", (71.18, 38.5, 4.45), 0),
                              ("EXPRESS   01", (21.5, 14.22, 7), 90), ("EXPRESS   02", (60.5, 35.78, 7), -90),
                              ("SCALE", (28, 27.22, 4.9), 90), ("STAMP", (54, 22.78, 4.9), -90)]:
            letter(label, p, yaw, .64)
    elif code == "NB":
        for j, label in enumerate(["LILY", "FERN", "THORN"]):
            theta = math.radians(120 * j)
            letter(label, (33.0788 + 19.65*math.sin(theta), 35 - 19.65*math.cos(theta), 5.32), 90+120*j, .54)
    else:
        for x, text in [(15, "MARKET"), (43, "STAGE")]:
            for sign in [-1, 1]:
                letter(text, (x, 34 + 1.62 * sign, 6.6), 90 * sign, .65)
        letter("MARQUEE", (29, 13.85, 7.), 90, .8)
        letter("CANVAS", (29, 54.25, 7.), -90, .8)


def main():
    imports()
    mats = materials()
    for code, info in catalogue.items():
        d = json.loads((SRC / (info["slug"] + ".json")).read_text(encoding="utf-8"))
        level = "/Game/Maps/Lvl_" + names[code]
        world = maps.new_blank_map(False)
        settings = world.get_world_settings() if hasattr(world, "get_world_settings") else world.k2_get_world_settings()
        settings.set_editor_property("default_game_mode",
                                     assets.load_blueprint_class("/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode"))
        geometry(code, d, mats[code])
        play(code, d)
        lighting(code, d)
        eye, target = d["shots"][0]
        ue.get_editor_subsystem(ue.UnrealEditorSubsystem).set_level_viewport_camera_info(
            point(eye), ue.MathLibrary.find_look_at_rotation(point(eye), point(target)))
        actors.select_nothing()
        assert maps.save_map(world, level), level
        ue.log("ARENAS SAVED " + level)
    maps.new_blank_map(False)
    ue.log("ARENAS ALL SAVED")


main()
