"""
Imports the weapon models into /Game/Pressure/Arsenal/<Name>/SM_<Name>_Rough. The game shows them in your hand (and on other
players) in place of the placeholder cubes. The Grapple uses its existing SM_Grapple_L1.

Two art sets (2026-12-17), chosen with PRESSURE_ART_STYLE:
  AshenForge (the default): the darker Ashen Forge arsenal, ArtSource/Styled/AshenForge/<Name>/<Name>.fbx, with material
    instances MI_AF_<Slot> built from ArtSource/Styled/AshenForge/palette.json (blackened iron, copper, ember seams).
  Blockout: the rough blockouts, ArtSource/Weapons/<Name>/SM_<Name>_Rough.fbx, with the gunmetal / orange weapon materials.
Both land on the same asset names, so the game code does not change.

Run with the editor closed:
  UnrealEditor-Cmd.exe Pressure.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
"""
import json
import os

import unreal

ART = os.path.join(unreal.Paths.project_dir(), "ArtSource", "Weapons")
STYLE = os.environ.get("PRESSURE_ART_STYLE", "AshenForge")
STYLED = os.path.join(unreal.Paths.project_dir(), "ArtSource", "Styled", STYLE)
DEST_ROOT = "/Game/Pressure/Arsenal"
NAMES = ("AssaultRifle", "HandCannon", "Shotgun", "SuperShotgun", "Nailgun", "RocketArm", "Railcannon", "Knives", "ChainWhip",
         "FlameArm", "Axe", "Coin", "Greatsword", "Shoto", "ShotoSheath", "KusaHandle", "KusaSickle", "KusaBall", "KusaLink", "KusaLinkGold",
         "LightningGun", "GrenadeLauncher", "StakeGun", "ReactorOrb", "TrickCleaver",
         "GrenadeShell", "Stake", "ReactorCore", "TrickCleaverLong",
         "SniperRifle",  # 2026-12-20: Astra's blockout; no Ashen Forge version yet, so import it with PRESSURE_ART_STYLE=Blockout
         "SawedOff", "BoneDie", "ChainHook", "ChainHookHead",  # 2026-12-21: Astra's blockouts, the same way (ChainHookHead: the thrown hook)
         "MachineGun",  # 2026-12-21: Astra's blockout
         "FreezeRay",  # 2026-12-21: Astra's coolant beam projector, PRESSURE_ART_STYLE=Blockout
         "Gauntlets", "GauntletsLeft")  # The pair also uses PRESSURE_ART_STYLE=Blockout.

PARENT = {"KusaHandle": "ChainWhip", "KusaSickle": "ChainWhip", "KusaBall": "ChainWhip", "KusaLink": "ChainWhip", "KusaLinkGold": "ChainWhip",
          "ShotoSheath": "Shoto", "GrenadeShell": "GrenadeLauncher", "Stake": "StakeGun",
          "ReactorCore": "ReactorOrb", "TrickCleaverLong": "TrickCleaver",
          "GauntletsLeft": "Gauntlets"}  # a weapon's extra parts live in <Weapon>/Parts/<Part>/


def folder_of(root, name):
    return os.path.join(root, PARENT[name], "Parts", name) if name in PARENT else os.path.join(root, name)


asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary


def import_mesh(fbx, dest, name):
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_as_skeletal", False)
    opts.set_editor_property("import_materials", False)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = opts.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", fbx)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", opts)
    asset_tools.import_asset_tasks([task])
    mesh = unreal.load_asset(dest + "/" + name)
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError("Import of {} did not produce a StaticMesh (got {})".format(fbx, mesh))
    return mesh


def freeze_ray_materials():
    """Match the projector's Blender preview. Only the coolant and inlays emit light."""
    mat_dir = "/Game/Pressure/Weapons/Materials"
    base = unreal.load_asset(mat_dir + "/M_Weapon_Base")
    mel = unreal.MaterialEditingLibrary
    # Linear Colour, Metallic, Roughness, GlowStrength. Keep MI_Weapon_FrostTrim on reimport.
    finishes = {
        "body":  ((0.008, 0.035, 0.088), 0.81, 0.45, 0.0),
        "trim":  ((0.100, 0.255, 0.475), 0.86, 0.32, 0.0),
        "glass": ((0.003, 0.225, 0.835), 0.45, 0.26, 1.23),
        "frost": ((0.043, 0.670, 1.000), 0.40, 0.28, 1.65),
    }
    slots = {}
    for slot, (colour, metallic, roughness, glow) in finishes.items():
        name = "MI_Weapon_Frost" + ("Inlay" if slot == "frost" else slot.capitalize())
        path = mat_dir + "/" + name
        mi = unreal.load_asset(path) if eal.does_asset_exist(path) else asset_tools.create_asset(
            name, mat_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, base)
        mel.set_material_instance_vector_parameter_value(mi, "Colour", unreal.LinearColor(*colour, 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metallic)
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
        mel.set_material_instance_scalar_parameter_value(mi, "GlowStrength", glow)
        if not eal.save_loaded_asset(mi, False):
            raise RuntimeError("Failed to save " + path)
        slots[slot] = mi
    return slots


def gauntlets_materials():
    """Both fists share three instances. Only the fractures and vents respond to charge."""
    mat_dir = "/Game/Pressure/Weapons/Materials"
    base = unreal.load_asset(mat_dir + "/M_Weapon_Base")
    mel = unreal.MaterialEditingLibrary
    # Linear Colour, Metallic, Roughness, GlowStrength. Match _gauntlet_finishes() in the builder.
    finishes = {
        "body":  ((0.048, 0.037, 0.036), 0.75, 0.39, 0.0),
        "trim":  ((0.470, 0.259, 0.086), 0.83, 0.33, 0.0),
        "ember": ((0.860, 0.036, 0.001), 0.18, 0.32, 2.35),
    }
    slots = {}
    for slot, (colour, metallic, roughness, glow) in finishes.items():
        name = "MI_Weapon_Gauntlets" + slot.capitalize()
        path = mat_dir + "/" + name
        mi = unreal.load_asset(path) if eal.does_asset_exist(path) else asset_tools.create_asset(
            name, mat_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, base)
        mel.set_material_instance_vector_parameter_value(mi, "Colour", unreal.LinearColor(*colour, 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metallic)
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
        mel.set_material_instance_scalar_parameter_value(mi, "GlowStrength", glow)
        if not eal.save_loaded_asset(mi, False):
            raise RuntimeError("Failed to save " + path)
        slots[slot] = mi
    return slots


def kusarigama_materials():
    """The kusarigama (item ChainWhip) is metal black and gold: two instances of the weapon master material."""
    base = unreal.load_asset("/Game/Pressure/Weapons/Materials/M_Weapon_Base")
    mat_dir = "/Game/Pressure/Weapons/Materials"
    # The chain is drawn as instanced meshes, which need the master material flagged for it (else the game shows a pale default material).
    base.set_editor_property("used_with_instanced_static_meshes", True)
    unreal.MaterialEditingLibrary.recompile_material(base)
    eal.save_loaded_asset(base)
    out = {}
    for name, slot, colour, metallic, rough in (("MI_Weapon_MetalBlack", "body", (0.012, 0.012, 0.016, 1.0), 0.95, 0.3), ("MI_Weapon_Gold", "trim", (1.0, 0.62, 0.08, 1.0), 1.0, 0.25)):
        path = mat_dir + "/" + name
        mi = unreal.load_asset(path) if eal.does_asset_exist(path) else asset_tools.create_asset(
            name, mat_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel = unreal.MaterialEditingLibrary
        mel.set_material_instance_parent(mi, base)
        mel.set_material_instance_vector_parameter_value(mi, "Colour", unreal.LinearColor(*colour))
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metallic)
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
        mel.set_material_instance_scalar_parameter_value(mi, "GlowStrength", 0.0)
        eal.save_loaded_asset(mi)
        out[slot] = mi
    # The thrown sickle glows gold so it can be followed across 5 m.
    path = mat_dir + "/MI_Weapon_GoldGlow"
    glow = unreal.load_asset(path) if eal.does_asset_exist(path) else asset_tools.create_asset(
        "MI_Weapon_GoldGlow", mat_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel = unreal.MaterialEditingLibrary
    mel.set_material_instance_parent(glow, base)
    mel.set_material_instance_vector_parameter_value(glow, "Colour", unreal.LinearColor(1.0, 0.6, 0.08, 1.0))
    mel.set_material_instance_scalar_parameter_value(glow, "Metallic", 0.3)
    mel.set_material_instance_scalar_parameter_value(glow, "Roughness", 0.4)
    mel.set_material_instance_scalar_parameter_value(glow, "GlowStrength", 6.0)
    eal.save_loaded_asset(glow)
    return out


def srgb_to_linear(hex_colour):
    out = []
    for i in (1, 3, 5):
        c = int(hex_colour[i:i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return out


def styled_materials():
    """One instance of the weapon master material per palette slot (AF_Iron, AF_Copper, ...), keyed by lower-case slot name."""
    with open(os.path.join(STYLED, "palette.json"), encoding="utf-8-sig") as f:
        palette = json.load(f)
    base = unreal.load_asset("/Game/Pressure/Weapons/Materials/M_Weapon_Base")
    mat_dir = "/Game/Pressure/Weapons/Materials/" + STYLE
    mel = unreal.MaterialEditingLibrary
    out = {}
    for slot, p in palette.items():
        name = "MI_" + slot
        path = mat_dir + "/" + name
        mi = unreal.load_asset(path) if eal.does_asset_exist(path) else asset_tools.create_asset(
            name, mat_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, base)
        glows = p["emissive_strength"] > 0
        # The master material glows in its own Colour, so a glowing slot takes its emissive colour.
        mel.set_material_instance_vector_parameter_value(mi, "Colour", unreal.LinearColor(*srgb_to_linear(p["emissive_color"] if glows else p["base_color"]), 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", p["metallic"])
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", p["roughness"])
        mel.set_material_instance_scalar_parameter_value(mi, "GlowStrength", p["emissive_strength"])
        eal.save_loaded_asset(mi)
        out[slot.lower()] = mi
    return out


def main_styled():
    slots = styled_materials()
    only = {s for s in os.environ.get("PRESSURE_BLOCKOUT_ONLY", "").split(",") if s}
    for item in NAMES:
        if only and item not in only:
            continue
        name = "SM_{}_Rough".format(item)  # the name the game loads, whichever art set
        mesh = import_mesh(os.path.join(STYLED, item, item + ".fbx"), "{}/{}".format(DEST_ROOT, item), name)
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            key = str(slot.get_editor_property("material_slot_name")).lower()
            match = next((k for k in slots if key.startswith(k)), None)
            if match is None:
                raise RuntimeError("{}: material slot {} is not in palette.json".format(item, key))
            mesh.set_material(i, slots[match])
        eal.save_loaded_asset(mesh)
        unreal.log_warning("{} imported {}/{}/{}".format(STYLE.upper(), DEST_ROOT, item, name))


def main():
    if STYLE != "Blockout":
        main_styled()
        return
    body = unreal.load_asset("/Game/Pressure/Weapons/Materials/MI_Weapon_Body")
    trim = unreal.load_asset("/Game/Pressure/Weapons/Materials/MI_Weapon_Trim")
    by_slot = {"body": body, "trim": trim}
    gauntlet_slots = None
    only = {s for s in os.environ.get("PRESSURE_BLOCKOUT_ONLY", "").split(",") if s}
    for item in NAMES:
        if only and item not in only:
            continue
        name = "SM_{}_Rough".format(item)
        mesh = import_mesh(os.path.join(folder_of(ART, item), name + ".fbx"), "{}/{}".format(DEST_ROOT, item), name)
        slots = kusarigama_materials() if item in ("ChainWhip", "KusaHandle", "KusaSickle", "KusaBall", "KusaLink", "KusaLinkGold") else by_slot
        if item == "FreezeRay":
            slots = freeze_ray_materials()
        elif item in ("Gauntlets", "GauntletsLeft"):
            if gauntlet_slots is None:
                gauntlet_slots = gauntlets_materials()
            slots = gauntlet_slots
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            key = str(slot.get_editor_property("material_slot_name")).lower()
            mesh.set_material(i, slots[next(k for k in slots if key.startswith(k))])
        eal.save_loaded_asset(mesh)
        unreal.log_warning("BLOCKOUT imported {}/{}/{}".format(DEST_ROOT, item, name))


main()
