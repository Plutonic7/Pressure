"""
Renders the pause menu's loadout icons: each weapon on a transparent background,
seen from the side with a slight turn, framed tight. The game loads these PNGs at runtime
(UI/PressureLoadoutIcons.h), the same way it loads its TTF fonts, so no editor import is needed.

  blender -b --factory-startup --python-exit-code 1 --python Pressure/ArtSource/UI/build_loadout_icons.py
  blender -b ... --python Pressure/ArtSource/UI/build_loadout_icons.py -- Shotgun Knives

Reads  Pressure/ArtSource/Styled/AshenForge/<Name>/<Name>.blend (its studio world lights the model); a weapon with no
       Ashen Forge version yet uses Pressure/ArtSource/Weapons/<Name>/<Name>.blend under the same studio world
Writes Pressure/Content/Pressure/UI/LoadoutIcons/<Name>.png, 512 x 288, RGBA
"""
import math
import pathlib
import sys

import bpy
from mathutils import Euler, Matrix, Vector

HERE = pathlib.Path(__file__).resolve().parent
SOURCE = HERE.parent / "Styled" / "AshenForge"
BLOCKOUT = HERE.parent / "Weapons"
OUT = HERE.parents[1] / "Content" / "Pressure" / "UI" / "LoadoutIcons"

# Every weapon the loadout offers (FPressureLoadoutRules::Weapons).
WEAPONS = ["AssaultRifle", "Shotgun", "Knives", "ChainWhip", "FlameArm", "LightningGun", "TrickCleaver", "Grapple",
           "SawedOff", "BoneDie", "SniperRifle", "ChainHook", "MachineGun", "SuperShotgun", "RocketArm", "HandCannon",
           "Nailgun", "Axe", "Coin", "GrenadeLauncher", "StakeGun", "FreezeRay", "Greatsword", "Railcannon", "ReactorOrb",
           "Gauntlets"]


def source(name):
    styled = SOURCE / name / (name + ".blend")
    return styled if styled.exists() else BLOCKOUT / name / (name + ".blend")


WIDTH, HEIGHT = 512, 288
MARGIN = 1.12  # empty space around the weapon, as a fraction of its size
# Side-on with the muzzle (+X) to the right, turned a little so the top and the near face both read.
VIEW = Euler((math.radians(78.0), 0.0, math.radians(-14.0)), "XYZ")


def frame(scene, meshes):
    """An orthographic camera that fits every vertex of the weapon, centred."""
    cam_data = bpy.data.cameras.new("IconCamera")
    cam_data.type = "ORTHO"
    cam = bpy.data.objects.new("IconCamera", cam_data)
    scene.collection.objects.link(cam)
    cam.rotation_euler = VIEW
    rot = VIEW.to_matrix().to_4x4()
    to_cam = rot.inverted()
    points = [to_cam @ (o.matrix_world @ v.co) for o in meshes for v in o.data.vertices]
    lo = Vector((min(p.x for p in points), min(p.y for p in points), min(p.z for p in points)))
    hi = Vector((max(p.x for p in points), max(p.y for p in points), max(p.z for p in points)))
    centre = (lo + hi) / 2
    aspect = WIDTH / HEIGHT
    cam_data.ortho_scale = max(hi.x - lo.x, (hi.y - lo.y) * aspect) * MARGIN
    # Back off along the view axis (camera looks down its own -Z) past the nearest point.
    depth = hi.z - lo.z
    cam.matrix_world = rot @ Matrix.Translation(Vector((centre.x, centre.y, hi.z + depth + 1.0)))
    cam_data.clip_end = depth * 3 + 10.0
    scene.camera = cam


def render(name):
    blend = source(name)
    if not blend.exists():
        raise FileNotFoundError(blend)
    bpy.ops.wm.open_mainfile(filepath=str(blend), load_ui=False)
    scene = bpy.context.scene
    meshes = [o for o in scene.objects if o.type == "MESH" and o.visible_get()]
    if name == "Grapple":  # its file holds the three upgrade levels side by side; the loadout's is level 1
        for o in [o for o in meshes if o.name != "SM_Grapple_L1"]:
            o.hide_render = True
            meshes.remove(o)
    if not meshes:
        raise RuntimeError(f"{name}: no visible mesh")
    frame(scene, meshes)
    if blend.parent.parent == BLOCKOUT:  # borrow the studio world, so every icon is lit alike
        with bpy.data.libraries.load(str(source(WEAPONS[0]))) as (library, loaded):
            loaded.worlds = library.worlds[:1]
        scene.world = loaded.worlds[0]
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 64
    scene.cycles.use_denoising = True
    scene.render.film_transparent = True  # the studio world still lights it
    scene.render.resolution_x, scene.render.resolution_y = WIDTH, HEIGHT
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.filepath = str(OUT / (name + ".png"))
    bpy.ops.render.render(write_still=True)
    print("ICON", name, "->", scene.render.filepath, flush=True)


if __name__ == "__main__":
    names = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else WEAPONS
    unknown = [n for n in names if not source(n).exists()]
    if unknown:
        raise ValueError(f"No model for: {unknown}")
    OUT.mkdir(parents=True, exist_ok=True)
    for n in names:
        render(n)
