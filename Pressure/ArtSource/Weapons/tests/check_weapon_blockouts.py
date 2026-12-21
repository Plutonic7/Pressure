"""Checks the rough weapon blockout .blend files. Run inside Blender:
  blender -b --factory-startup --python Pressure/ArtSource/Weapons/tests/check_weapon_blockouts.py
Exits 0 when every weapon and part has one named mesh, at most two flat materials, no image textures, a preview and an FBX.
"""
import os
import sys

import bpy

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
# Every EPressureWeapon (Source/Pressure/Weapons/PressureArsenal.h) except the Grapple, which has its own build.
WEAPONS = ["AssaultRifle", "HandCannon", "Shotgun", "SuperShotgun", "Nailgun", "RocketArm", "Railcannon", "Knives", "ChainWhip",
           "FlameArm", "Axe", "Coin", "Greatsword", "Shoto", "LightningGun", "GrenadeLauncher", "StakeGun", "ReactorOrb", "TrickCleaver",
           "SniperRifle", "SawedOff", "BoneDie", "ChainHook", "ChainHookHead", "MachineGun"]
PARTS = {"ChainWhip": ["KusaHandle", "KusaSickle", "KusaBall", "KusaLink", "KusaLinkGold"],
         "Shoto": ["ShotoSheath"], "GrenadeLauncher": ["GrenadeShell"], "StakeGun": ["Stake"],
         "ReactorOrb": ["ReactorCore"], "TrickCleaver": ["TrickCleaverLong"]}


def check(name, parent=None):
    folder = os.path.join(ROOT, parent, "Parts", name) if parent else os.path.join(ROOT, name)
    path = os.path.join(folder, name + ".blend")
    if not os.path.isfile(path):
        return ["{}: missing {}".format(name, path)]
    bpy.ops.wm.open_mainfile(filepath=path)
    errors = []
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    if len(meshes) != 1 or meshes[0].name != name:
        errors.append("{}: expected exactly one mesh named {}, found {}".format(name, name, [o.name for o in meshes]))
        return errors
    if len(meshes[0].data.vertices) < 8:
        errors.append("{}: empty mesh".format(name))
    if len(bpy.data.materials) > 2:
        errors.append("{}: {} materials (max 2)".format(name, len(bpy.data.materials)))
    if len(bpy.data.images) > 0:
        errors.append("{}: has image textures".format(name))
    if not os.path.isfile(os.path.join(folder, name + ".png")):
        errors.append("{}: missing preview png".format(name))
    if not os.path.isfile(os.path.join(folder, "SM_%s_Rough.fbx" % name)):
        errors.append("{}: missing FBX".format(name))
    return errors


failures = []
for weapon in WEAPONS:
    for name in [weapon] + PARTS.get(weapon, []):
        problems = check(name, None if name == weapon else weapon)
        failures += problems
        print("PASS" if not problems else "FAIL", name, "; ".join(problems))
sys.exit(1 if failures else 0)
