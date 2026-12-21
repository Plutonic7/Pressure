"""
Builds a really rough, recognisable blockout of every weapon that has no Blender file yet, one .blend each.

  blender -b --factory-startup --python Pressure/ArtSource/Weapons/build_weapon_blockouts.py

Writes next to this script:
  <Name>/<Name>.blend   one object named after the weapon, made of basic shapes; two flat materials (body, trim), no image textures
  <Name>/<Name>.png     a small workbench render, just to tell them apart

Also writes <Name>/SM_<Name>_Rough.fbx, which Scripts/import_weapon_blockouts.py brings into the game as the held placeholder. Units are metres; the origin is the grip / attach point and +X is forward
(the barrel or blade points along +X, +Z is up). The Grapple has its own file (build_weapons.py). Extra parts, projectiles and alternate forms are in <Weapon>/Parts/.
"""
import math
import os

import bpy
from mathutils import Euler, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
COLOURS = {"body": (0.09, 0.10, 0.11, 1.0), "trim": (0.85, 0.36, 0.08, 1.0)}  # gunmetal and worn orange, as in build_weapons.py


PARENT = {"KusaHandle": "ChainWhip", "KusaSickle": "ChainWhip", "KusaBall": "ChainWhip", "KusaLink": "ChainWhip", "KusaLinkGold": "ChainWhip",
          "ShotoSheath": "Shoto", "GrenadeShell": "GrenadeLauncher", "Stake": "StakeGun",
          "ReactorCore": "ReactorOrb", "TrickCleaverLong": "TrickCleaver"}  # a weapon's extra parts live in <Weapon>/Parts/<Part>/


def folder_of(root, name):
    return os.path.join(root, PARENT[name], "Parts", name) if name in PARENT else os.path.join(root, name)


def material(slot):
    mat = bpy.data.materials.get(slot) or bpy.data.materials.new(slot)
    mat.diffuse_color = COLOURS[slot]
    return mat


class Weapon:
    """Collects primitive parts; join() fuses them into one object with two material slots."""

    def __init__(self, name):
        self.name = name
        self.parts = []

    def _add(self, kind, loc, size, rot, slot):
        loc = Vector(loc)
        if kind == "box":
            bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc)
            scale = size
        elif kind == "cyl":  # along X, length size[0], radius size[1]
            bpy.ops.mesh.primitive_cylinder_add(vertices=16, radius=1.0, depth=1.0, location=loc)
            scale = (size[1], size[1], size[0])
            rot = (rot[0], rot[1] + 90.0, rot[2])
        elif kind == "cylz":  # along Z, length size[0], radius size[1]
            bpy.ops.mesh.primitive_cylinder_add(vertices=16, radius=1.0, depth=1.0, location=loc)
            scale = (size[1], size[1], size[0])
        elif kind == "cyly":  # along Y (a disc), length size[0], radius size[1]
            bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=1.0, depth=1.0, location=loc)
            scale = (size[1], size[1], size[0])
            rot = (rot[0] + 90.0, rot[1], rot[2])
        elif kind == "cone":  # tip toward +X, length size[0], base radius size[1]
            bpy.ops.mesh.primitive_cone_add(vertices=16, radius1=1.0, radius2=0.0, depth=1.0, location=loc)
            scale = (size[1], size[1], size[0])
            rot = (rot[0], rot[1] + 90.0, rot[2])
        elif kind == "torus":  # a chain link: lies in the XY plane, major radius size[0], stretched along X by size[1]
            bpy.ops.mesh.primitive_torus_add(major_radius=1.0, minor_radius=0.2, major_segments=14, minor_segments=6, location=loc)
            scale = (size[0] * size[1], size[0], size[0])
        elif kind == "poly":  # a flat outline in the XZ plane (size[0] = [(x, z), ...]) given thickness size[1] along Y
            import bmesh
            mesh = bpy.data.meshes.new("poly")
            obj = bpy.data.objects.new("poly", mesh)
            bpy.context.collection.objects.link(obj)
            bm = bmesh.new()
            face = bm.faces.new([bm.verts.new((x, -size[1] / 2.0, z)) for x, z in size[0]])
            out = bmesh.ops.extrude_face_region(bm, geom=[face])
            for v in [g for g in out["geom"] if isinstance(g, bmesh.types.BMVert)]:
                v.co.y += size[1]
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            bm.to_mesh(mesh)
            bm.free()
            for o in bpy.context.selected_objects:
                o.select_set(False)
            obj.select_set(True)
            bpy.context.view_layer.objects.active = obj
            scale = (1.0, 1.0, 1.0)
            rot = (0, 0, 0)
        elif kind == "ball":
            bpy.ops.mesh.primitive_uv_sphere_add(segments=12, ring_count=8, radius=1.0, location=loc)
            scale = size
        else:
            raise ValueError(kind)
        obj = bpy.context.active_object
        obj.scale = scale
        obj.rotation_euler = Euler([math.radians(a) for a in rot], "XYZ")
        obj.data.materials.append(material(slot))
        self.parts.append(obj)

    def box(self, loc, size, rot=(0, 0, 0), slot="body"): self._add("box", loc, size, rot, slot)
    def cyl(self, loc, length, radius, rot=(0, 0, 0), slot="body"): self._add("cyl", loc, (length, radius), rot, slot)
    def cylz(self, loc, length, radius, rot=(0, 0, 0), slot="body"): self._add("cylz", loc, (length, radius), rot, slot)
    def disc(self, loc, thickness, radius, rot=(0, 0, 0), slot="body"): self._add("cyly", loc, (thickness, radius), rot, slot)
    def cone(self, loc, length, radius, rot=(0, 0, 0), slot="body"): self._add("cone", loc, (length, radius), rot, slot)
    def link(self, loc, radius, stretch, rot=(0, 0, 0), slot="body"): self._add("torus", loc, (radius, stretch), rot, slot)
    def poly(self, points, thickness, slot="body"): self._add("poly", (0, 0, 0), (points, thickness), (0, 0, 0), slot)
    def ball(self, loc, radius, slot="body"): self._add("ball", loc, (radius, radius, radius), (0, 0, 0), slot)

    def join(self):
        bpy.ops.object.select_all(action="DESELECT")
        for obj in self.parts:
            obj.select_set(True)
        bpy.context.view_layer.objects.active = self.parts[0]
        bpy.ops.object.join()
        obj = bpy.context.active_object
        obj.name = self.name
        obj.data.name = self.name
        # Joining keeps the first primitive's origin.
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
        return obj


# ---------------------------------------------------------------- the weapons (X forward, Z up, origin at the grip)

def assault_rifle(w):
    w.box((0.08, 0, 0.055), (0.26, 0.07, 0.094))  # receiver
    w.box((-0.01, 0, -0.038), (0.052, 0.045, 0.135), (0, 18, 0))
    w.box((0.06, 0, -0.023), (0.09, 0.022, 0.012))  # trigger guard
    w.box((0.044, 0, -0.002), (0.012, 0.014, 0.03), (0, -20, 0), "trim")
    w.cyl((-0.1, 0, 0.06), 0.15, 0.022)
    w.poly([(-0.25, 0.09), (-0.11, 0.09), (-0.11, 0.03), (-0.25, -0.04)], 0.058)
    w.box((-0.255, 0, 0.024), (0.022, 0.064, 0.145))
    # Swept magazine and flared floor plate
    w.box((0.144, 0, 0.004), (0.106, 0.065, 0.046))
    w.poly([(0.102, 0), (0.185, 0), (0.2, -0.08), (0.235, -0.15),
            (0.158, -0.182), (0.116, -0.096)], 0.045, "trim")
    w.box((0.197, 0, -0.166), (0.096, 0.052, 0.021), (0, -23, 0))
    w.box((0.306, 0, 0.059), (0.195, 0.061, 0.072))  # handguard
    for i in range(5):
        w.box((0.244 + i * 0.032, 0, 0.062), (0.014, 0.064, 0.035), (0, 20, 0), "trim")
    w.cyl((0.476, 0, 0.061), 0.156, 0.016)
    w.cyl((0.578, 0, 0.061), 0.068, 0.028)  # muzzle brake
    w.cyl((0.554, 0, 0.061), 0.012, 0.029, slot="trim")
    w.box((0.154, 0, 0.106), (0.336, 0.04, 0.014))  # sight rail
    w.box((0.069, 0, 0.122), (0.084, 0.047, 0.026))
    w.cyl((0.069, 0, 0.15), 0.106, 0.032)
    w.cyl((0.108, 0, 0.15), 0.013, 0.034, slot="trim")


def machine_gun(w):
    # The receiver outline keeps the joined mesh's origin at the pistol grip.
    w.poly([(-0.074, 0.035), (-0.074, 0.101), (-0.05, 0.12), (0.254, 0.12),
            (0.254, 0.024), (0.228, 0.004), (-0.024, 0.004)], 0.108)
    w.box((-0.012, 0, -0.043), (0.056, 0.048, 0.144), (0, 16, 0))
    w.box((-0.031, 0, -0.11), (0.064, 0.054, 0.018), (0, 16, 0))
    w.poly([(0.008, -0.035), (0.077, -0.035), (0.09, 0.01), (0.104, 0.01),
            (0.086, -0.048), (0.008, -0.048)], 0.022)
    w.box((0.046, 0, -0.008), (0.012, 0.016, 0.034), (0, -18, 0), "trim")
    w.poly([(-0.28, 0.1), (-0.068, 0.1), (-0.068, 0.042), (-0.134, 0.027),
            (-0.238, -0.055), (-0.28, -0.055)], 0.068)
    w.box((-0.282, 0, 0.022), (0.024, 0.08, 0.17))  # butt pad
    w.box((-0.186, 0, 0.1), (0.146, 0.075, 0.022))
    w.box((-0.094, 0, 0.07), (0.018, 0.076, 0.068), slot="trim")

    # Feed cover, front hinge and open carry handle.
    w.box((0.083, 0, 0.122), (0.28, 0.118, 0.018))
    w.box((0.087, 0, 0.138), (0.254, 0.096, 0.02))
    w.disc((0.224, 0, 0.12), 0.124, 0.019)
    w.disc((0.224, 0, 0.12), 0.13, 0.01, slot="trim")
    for x, lean in ((0.015, 18), (0.175, -18)):
        w.box((x, 0, 0.172), (0.021, 0.032, 0.078), (0, lean, 0))
    w.cyl((0.095, 0, 0.204), 0.16, 0.016)
    w.cyl((0.095, 0, 0.204), 0.108, 0.018, slot="trim")
    w.box((0.079, -0.055, 0.079), (0.144, 0.012, 0.027))
    w.disc((0.026, -0.069, 0.079), 0.032, 0.012, slot="trim")

    # Offset ammo box with a flanged lid, foot and pressed ribs.
    w.box((0.178, 0.058, -0.075), (0.144, 0.178, 0.15))
    for z in (0.0, -0.15):
        w.box((0.178, 0.058, z), (0.154, 0.188, 0.018))
    for x in (0.13, 0.226):
        w.box((x, 0.058, -0.075), (0.014, 0.186, 0.14))
    w.box((0.178, 0.058, -0.119), (0.146, 0.181, 0.017), slot="trim")
    # Linked rounds curl out of the box into the left (+Y) feed port.
    w.box((0.16, 0.06, 0.088), (0.106, 0.022, 0.04))
    for y, z in ((0.14, 0.014), (0.14, 0.036), (0.135, 0.058), (0.122, 0.076),
                 (0.102, 0.086), (0.08, 0.09), (0.058, 0.09)):
        w.cyl((0.154, y, z), 0.067, 0.009, slot="trim")
        w.cone((0.198, y, z), 0.024, 0.009, slot="trim")
        w.cyl((0.156, y, z), 0.016, 0.012)

    # Shroud ribs and hoops leave rows of slots over the orange barrel sleeve.
    bore = 0.074
    w.cyl((0.45, 0, bore), 0.42, 0.019)
    w.cyl((0.412, 0, bore), 0.31, 0.038, slot="trim")
    for i in range(8):
        angle = 22.5 + 45 * i
        y = 0.043 * math.cos(math.radians(angle))
        z = bore + 0.043 * math.sin(math.radians(angle))
        w.box((0.412, y, z), (0.31, 0.012, 0.021), (angle, 0, 0))
    for i in range(7):
        w.cyl((0.262 + 0.05 * i, 0, bore), 0.018, 0.051)
    w.cyl((0.576, 0, bore), 0.03, 0.054)
    w.cyl((0.652, 0, bore), 0.018, 0.032, slot="trim")
    w.cyl((0.666, 0, bore), 0.016, 0.034)
    for angle in range(0, 360, 60):
        y = 0.028 * math.cos(math.radians(angle))
        z = bore + 0.028 * math.sin(math.radians(angle))
        w.box((0.686, y, z), (0.032, 0.01, 0.018), (angle, 0, 0))
    w.link((0.702, 0, bore), 0.029, 1.0, (0, 90, 0))  # flash hider lip

    # Bipod legs fold back along the underside of the shroud.
    w.box((0.574, 0, 0.01), (0.032, 0.044, 0.056))
    w.disc((0.574, 0, -0.008), 0.098, 0.021)
    w.disc((0.574, 0, -0.008), 0.104, 0.011, slot="trim")
    for y in (-0.034, 0.034):
        w.cyl((0.446, y, -0.008), 0.26, 0.011)
        w.cyl((0.369, y, -0.008), 0.098, 0.014)
        w.box((0.314, y, -0.008), (0.021, 0.038, 0.046), (0, 12, 0))


def lightning_gun(w):
    w.box((-0.01, 0, -0.038), (0.058, 0.05, 0.14), (0, 16, 0))
    w.poly([(-0.096, 0.052), (-0.045, 0.143), (0.16, 0.143),
            (0.195, 0.01), (0.116, -0.01), (-0.05, 0.008)], 0.138)
    w.box((0.065, 0, 0.146), (0.136, 0.09, 0.028))
    # Side-mounted cell with insulated ends and a retaining strap
    w.cyl((0.06, -0.078, 0.072), 0.166, 0.035, slot="trim")
    for x in (-0.024, 0.144):
        w.cyl((x, -0.078, 0.072), 0.03, 0.045)
    w.cyl((0.06, -0.078, 0.072), 0.018, 0.04)
    w.cyl((0.246, 0, 0.07), 0.19, 0.073)
    for i in range(4):
        w.cyl((0.191 + i * 0.038, 0, 0.07), 0.018, 0.086, slot="trim")
    w.cyl((0.341, 0, 0.07), 0.042, 0.1)  # emitter collar
    w.cyl((0.382, 0, 0.07), 0.05, 0.043)
    w.ball((0.41, 0, 0.07), 0.036, "trim")
    for angle in range(0, 360, 90):  # four electrodes around the core
        y = 0.092 * math.cos(math.radians(angle))
        z = 0.07 + 0.092 * math.sin(math.radians(angle))
        w.box((0.39, y, z), (0.132, 0.04, 0.048), (angle, 0, 0))
        w.cyl((0.462, y, z), 0.026, 0.028, slot="trim")
        w.cone((0.493, y, z), 0.04, 0.022, slot="trim")


def grenade_launcher(w):
    w.box((-0.024, 0, -0.057), (0.059, 0.05, 0.182), (0, 24, 0))
    w.poly([(-0.11, 0.05), (-0.055, 0.124), (0.158, 0.124), (0.158, -0.025),
            (0.094, -0.025), (0.078, 0.01), (-0.07, 0.01)], 0.089)
    w.disc((-0.029, 0, 0.068), 0.098, 0.026, slot="trim")
    w.disc((-0.029, 0, 0.068), 0.102, 0.014)
    w.box((0.055, 0, -0.026), (0.106, 0.028, 0.012))
    w.box((0.037, 0, -0.002), (0.012, 0.016, 0.029), (0, -22, 0), "trim")
    # Fluted drum between two heavy end plates
    w.cyl((0.212, 0, 0.028), 0.138, 0.09)
    for angle in range(0, 360, 60):
        a = math.radians(angle)
        w.cyl((0.212, 0.081 * math.cos(a), 0.028 + 0.081 * math.sin(a)), 0.12, 0.039, slot="trim")
    for x in (0.14, 0.284):
        w.cyl((x, 0, 0.028), 0.03, 0.123)
    w.box((0.156, 0, 0.15), (0.328, 0.058, 0.026))  # bridge over the drum
    w.box((0.014, 0, 0.173), (0.064, 0.046, 0.024))
    w.cyl((0.371, 0, 0.081), 0.19, 0.073)
    w.cyl((0.31, 0, 0.081), 0.042, 0.087)
    w.cyl((0.422, 0, 0.081), 0.024, 0.079, slot="trim")
    w.cyl((0.456, 0, 0.081), 0.044, 0.092)
    w.link((0.48, 0, 0.081), 0.074, 1.0, (0, 90, 0))  # raised muzzle lip
    w.box((0.456, 0, 0.181), (0.034, 0.02, 0.032), slot="trim")
    w.box((0.344, 0, -0.046), (0.058, 0.054, 0.14), (0, -12, 0))


def grenade_shell(w):
    w.cyl((-0.016, 0, 0), 0.104, 0.042)
    w.cyl((-0.066, 0, 0), 0.012, 0.048, slot="trim")
    w.cyl((-0.046, 0, 0), 0.009, 0.044, slot="trim")
    w.ball((0.031, 0, 0), 0.041, "trim")
    w.cyl((0.022, 0, 0), 0.021, 0.046)


def _stake(w, x, z):
    # Orange timber with a capped heel and a barbed iron head
    w.cyl((x - 0.072, 0, z), 0.494, 0.021, slot="trim")
    w.cyl((x - 0.306, 0, z), 0.038, 0.027)
    w.cyl((x + 0.159, 0, z), 0.044, 0.03)
    w.cone((x + 0.25, 0, z), 0.15, 0.028)
    w.poly([(x + 0.164, z + 0.055), (x + 0.325, z), (x + 0.164, z - 0.055),
            (x + 0.19, z)], 0.012)


def stake(w):
    _stake(w, 0, 0)


def stake_gun(w):
    w.box((-0.015, 0, -0.048), (0.054, 0.048, 0.146), (0, 19, 0))
    w.poly([(-0.204, 0.105), (0.13, 0.105), (0.204, 0.042), (0.128, -0.012),
            (-0.044, 0.008), (-0.204, -0.06)], 0.084)
    w.box((-0.208, 0, 0.022), (0.025, 0.09, 0.18))
    w.box((0.02, 0, 0.123), (0.126, 0.094, 0.076))  # raised striker
    for i in range(3):
        w.box((-0.104 + 0.035 * i, 0, 0.059), (0.015, 0.09, 0.064), (0, 23, 0), "trim")
    # Twin rails over a slung piston. Keep the top clear for the loaded stake.
    for y in (-0.028, 0.028):
        w.box((0.316, y, 0.085), (0.492, 0.036, 0.05))
    w.cyl((0.344, 0, 0.012), 0.414, 0.024)
    w.cyl((0.29, 0, 0.012), 0.18, 0.038)
    for x in (0.207, 0.374, 0.536):
        w.box((x, 0, 0.041), (0.036, 0.1, 0.134))
        w.disc((x, 0, 0.013), 0.106, 0.014, slot="trim")
    _stake(w, 0.405, 0.128)


def _reactor_core(w, x, z):
    w.ball((x, 0, z), 0.127, "trim")
    w.cyl((x, 0, z), 0.025, 0.132)
    w.disc((x, 0, z), 0.268, 0.048)
    w.disc((x, 0, z), 0.278, 0.029, slot="trim")


def reactor_core(w):
    _reactor_core(w, 0, 0)


def reactor_orb(w):
    w.box((-0.023, 0, -0.064), (0.064, 0.054, 0.2), (0, 20, 0))
    w.poly([(-0.138, 0.071), (-0.08, 0.193), (0.145, 0.193),
            (0.145, -0.043), (0.086, -0.043), (0.05, 0.009), (-0.067, 0.009)], 0.184)
    for i in range(4):
        w.box((-0.053 + 0.04 * i, 0, 0.101), (0.018, 0.192, 0.087), (0, -21, 0), "trim")
    # Open-sided chamber with a bright core suspended between the two sockets
    _reactor_core(w, 0.298, 0.09)
    for x in (0.167, 0.429):
        w.cyl((x, 0, 0.09), 0.048, 0.154)
    for z in (-0.05, 0.23):
        w.box((0.298, 0, z), (0.338, 0.128, 0.043))
    w.box((0.285, 0, -0.089), (0.242, 0.084, 0.05))
    w.box((0.133, 0, 0.299), (0.218, 0.058, 0.038))  # carry handle
    for x in (0.042, 0.224):
        w.box((x, 0, 0.245), (0.037, 0.058, 0.12))
    w.cyl((0.515, 0, 0.09), 0.134, 0.112, slot="trim")
    w.cyl((0.526, 0, 0.09), 0.05, 0.129)
    w.cyl((0.6, 0, 0.09), 0.052, 0.15)
    w.cyl((0.628, 0, 0.09), 0.018, 0.086, slot="trim")
    for angle in (45, 135, 225, 315):  # armoured vanes around the emitter
        a = math.radians(angle)
        w.box((0.547, 0.138 * math.cos(a), 0.09 + 0.138 * math.sin(a)),
              (0.234, 0.046, 0.103), (angle, 0, 0))


def _cleaver(w, hinge):
    w.cyl((0, 0, 0), 0.222, 0.024)
    w.cyl((-0.115, 0, 0), 0.034, 0.034)
    for i in range(4):
        w.cyl((-0.081 + i * 0.045, 0, 0), 0.012, 0.026, slot="trim")
    w.cyl((0.103, 0, 0), 0.033, 0.036, slot="trim")
    w.cyl(((hinge + 0.1) / 2, 0, 0), hinge - 0.1, 0.021)
    w.cyl((hinge - 0.072, 0, 0), 0.058, 0.031)
    w.cyl((hinge - 0.061, 0, 0), 0.014, 0.033, slot="trim")
    # A notched spine, flared toe and continuous curved cutting edge
    spine = [(-0.036, 0.024), (0.025, 0.08)]
    for i in range(5):
        x = 0.055 + i * 0.055
        spine.extend([(x, 0.08), (x + 0.013, 0.055), (x + 0.024, 0.08)])
    spine.extend([(0.349, 0.08), (0.432, 0.116), (0.412, -0.042)])
    edge = [(0.375, -0.101), (0.304, -0.135), (0.071, -0.135)]
    w.poly([(hinge + x, z) for x, z in spine + edge + [(0.045, -0.057), (-0.036, -0.027)]], 0.029)
    w.poly([(hinge + x, z) for x, z in edge + [(0.078, -0.115), (0.301, -0.115),
                                               (0.363, -0.088), (0.412, -0.042)]], 0.031, "trim")
    w.disc((hinge, 0, 0), 0.078, 0.056)
    w.disc((hinge, 0, 0), 0.084, 0.036, slot="trim")
    w.disc((hinge, 0, 0), 0.09, 0.018)
    for x in (0.096, 0.334):
        w.disc((hinge + x, 0, 0.019), 0.036, 0.012, slot="trim")


def trick_cleaver(w):
    _cleaver(w, 0.206)


def trick_cleaver_long(w):
    _cleaver(w, 0.976)
    w.cyl((0.308, 0, 0), 0.396, 0.029)  # telescoping sleeve
    for x in (0.147, 0.463, 0.493):
        w.cyl((x, 0, 0), 0.016, 0.033, slot="trim")


def hand_cannon(w):
    w.cyl((0.18, 0, 0.05), 0.30, 0.035)
    w.box((0.04, 0, 0.04), (0.14, 0.06, 0.09))
    w.box((-0.02, 0, -0.04), (0.05, 0.05, 0.13), (0, 20, 0))
    w.cyl((0.34, 0, 0.05), 0.03, 0.04, slot="trim")


def shotgun(w):
    for y in (-0.022, 0.022):
        w.cyl((0.32, y, 0.05), 0.55, 0.02)
    w.box((0.1, 0, 0.03), (0.2, 0.07, 0.08))
    w.box((0.35, 0, 0.0), (0.16, 0.07, 0.05), slot="trim")  # pump
    w.box((-0.12, 0, 0.02), (0.22, 0.05, 0.1), (0, -8, 0))  # stock


def super_shotgun(w):
    for z in (0.035, 0.085):
        w.cyl((0.30, 0, z), 0.50, 0.027)
    w.box((0.08, 0, 0.05), (0.2, 0.09, 0.14))
    w.box((-0.14, 0, 0.03), (0.26, 0.07, 0.13), (0, -8, 0))
    w.box((0.3, 0, 0.0), (0.12, 0.06, 0.04), slot="trim")


def sawed_off(w):
    # Break-open receiver and the cut-down stock, with the grip at zero.
    w.poly([(-0.04, 0.044), (-0.024, 0.085), (0.135, 0.085), (0.135, 0.026),
            (0.115, 0.006), (0.011, 0.006)], 0.092)
    w.poly([(-0.035, 0.065), (0.045, 0.038), (0.016, -0.014), (-0.031, -0.084),
            (-0.095, -0.056), (-0.052, 0.01)], 0.054)
    w.box((-0.063, 0, -0.07), (0.072, 0.057, 0.012), (0, 24, 0), "trim")
    w.disc((0.108, 0, 0.029), 0.102, 0.019, slot="trim")  # hinge pin
    w.disc((0.108, 0, 0.029), 0.105, 0.009)
    w.poly([(0.006, 0.01), (0.012, -0.05), (0.09, -0.05), (0.11, 0.01),
            (0.1, 0.01), (0.084, -0.04), (0.02, -0.04), (0.016, 0.01)], 0.018)
    for x in (0.042, 0.069):
        w.box((x, 0, -0.005), (0.009, 0.013, 0.033), (0, 18, 0), "trim")

    for y in (-0.032, 0.032):
        w.cyl((0.24, y, 0.056), 0.22, 0.031)
        w.cyl((0.193, y, 0.056), 0.025, 0.034, slot="trim")
        w.link((0.35, y, 0.056), 0.026, 1.0, (0, 90, 0))  # cut muzzle lip
    w.box((0.24, 0, 0.071), (0.218, 0.014, 0.025))  # rib between the barrels
    w.box((0.333, 0, 0.087), (0.012, 0.009, 0.012), slot="trim")


def bone_die(w):
    w.box((0, 0, 0), (0.14, 0.14, 0.14), slot="trim")
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    bevel = w.parts[0].modifiers.new("Rounded edges", "BEVEL")
    bevel.width = 0.012
    bevel.segments = 3
    bpy.ops.object.modifier_apply(modifier=bevel.name)

    # Raised dark pips. The game scores the upward local axis after the roll, in Unreal's axes (PressureBoneDie.h:
    # 1 +Z, 6 -Z, 2 +X, 5 -X, 3 +Y, 4 -Y). The import mirrors Blender's Y, so here the 3 goes on -Y and the 4 on +Y.
    diagonal = [(-1, -1), (1, 1)]
    corners = diagonal + [(-1, 1), (1, -1)]
    centre = [(0, 0)]
    faces = [(2, 1, centre), (2, -1, corners + [(-1, 0), (1, 0)]),
             (0, 1, diagonal), (0, -1, corners + centre),
             (1, -1, diagonal + centre), (1, 1, corners)]
    for axis, sign, pips in faces:
        disc = (w.cyl, w.disc, w.cylz)[axis]
        for i, j in pips:
            loc = [i * 0.037, j * 0.037]
            loc.insert(axis, sign * 0.07)
            disc(loc, 0.004, 0.013)


def chain_hook_head(w):
    # Eye at the chain end. A thick shank sweeps forward into a barbed return.
    w.poly([(0.027, -0.018), (0.166, -0.023), (0.203, -0.019), (0.234, -0.005),
            (0.258, 0.019), (0.273, 0.052), (0.276, 0.086), (0.266, 0.118),
            (0.244, 0.144), (0.214, 0.16), (0.178, 0.164), (0.142, 0.155),
            (0.093, 0.119), (0.174, 0.093), (0.158, 0.121), (0.188, 0.126),
            (0.211, 0.118), (0.228, 0.1), (0.234, 0.077), (0.228, 0.052),
            (0.211, 0.033), (0.184, 0.024), (0.027, 0.018)], 0.036)
    bevel = w.parts[-1].modifiers.new("Forged edges", "BEVEL")
    bevel.width = 0.005
    bpy.ops.object.modifier_apply(modifier=bevel.name)
    w.link((0, 0, 0), 0.029, 1.0, (90, 0, 0))
    w.cyl((0.046, 0, 0), 0.028, 0.03, slot="trim")
    w.cyl((0.07, 0, 0), 0.008, 0.026, slot="trim")


def chain_hook(w):
    w.cylz((0, 0, 0), 0.16, 0.022)
    for z in (-0.074, 0.074):
        w.cylz((0, 0, z), 0.02, 0.029, slot="trim")
    w.link((0.036, 0, 0.074), 0.019, 1.0, (90, 0, 0))
    w.link((0.049, 0, 0.045), 0.016, 1.5, (0, 62, 0))
    w.link((0.073, 0, 0.026), 0.016, 1.5, (90, 0, 0), "trim")
    w.link((0.099, 0, 0.046), 0.016, 1.5, (0, -40, 0))

    # Hang the same head vertically from the last link.
    start = len(w.parts)
    chain_hook_head(w)
    hang = Euler((0, math.pi / 2, 0))
    for part in w.parts[start:]:
        part.rotation_euler.rotate(hang)
        part.location.rotate(hang)
        part.location += Vector((0.133, 0, 0.074))


def nailgun(w):
    w.box((0.1, 0, 0.05), (0.26, 0.07, 0.11))
    w.cyl((0.28, 0, 0.06), 0.1, 0.02)
    w.box((0.06, 0, 0.14), (0.2, 0.05, 0.07), slot="trim")  # magazine
    w.box((-0.02, 0, -0.04), (0.05, 0.05, 0.13), (0, 15, 0))
    w.cone((0.34, 0, 0.06), 0.04, 0.012, slot="trim")


def rocket_arm(w):
    w.cyl((0.15, 0, 0), 0.35, 0.05)  # the forearm gauntlet
    w.cyl((0.22, 0, 0.09), 0.45, 0.06, slot="trim")  # the tube on top
    w.cone((0.5, 0, 0.09), 0.14, 0.06)  # the rocket's nose
    w.box((0.0, 0, 0.0), (0.06, 0.12, 0.12))


def railcannon(w):
    w.cyl((0.55, 0, 0.06), 1.0, 0.018)
    for y in (-0.035, 0.035):
        w.box((0.55, y, 0.06), (0.95, 0.012, 0.03), slot="trim")  # the rails
    w.box((0.06, 0, 0.05), (0.22, 0.08, 0.12))
    w.box((-0.06, 0, -0.03), (0.05, 0.05, 0.12), (0, 15, 0))
    w.ball((0.0, 0, 0.14), 0.03, "trim")


def sniper_rifle(w):
    # The receiver outline keeps the joined mesh's origin at the grip.
    w.poly([(-0.05, 0.015), (-0.05, 0.05), (-0.034, 0.066), (0.224, 0.066),
            (0.224, 0.012), (0.18, -0.008), (0.09, -0.008), (0.075, 0), (-0.02, 0)], 0.058)
    w.disc((0.005, -0.049, 0.027), 0.064, 0.008, (32, 0, 0))  # right-hand bolt
    w.ball((0.005, -0.077, 0.01), 0.016, "trim")
    w.box((-0.014, 0, -0.05), (0.046, 0.038, 0.126), (0, 16, 0))
    w.box((0.05, 0, -0.038), (0.086, 0.018, 0.01))  # trigger guard
    w.box((0.087, 0, -0.02), (0.01, 0.018, 0.042))
    w.box((0.041, 0, -0.011), (0.01, 0.012, 0.029), (0, -18, 0), "trim")
    w.box((0.14, 0, -0.042), (0.076, 0.043, 0.08))  # box magazine
    w.box((0.14, 0, -0.084), (0.082, 0.048, 0.012), slot="trim")

    w.poly([(-0.285, 0.052), (-0.04, 0.052), (-0.04, 0.02), (-0.15, 0.009),
            (-0.246, -0.062), (-0.285, -0.062)], 0.046)
    w.box((-0.29, 0, -0.005), (0.02, 0.054, 0.134))  # butt pad
    w.box((-0.191, 0, 0.06), (0.146, 0.052, 0.022), slot="trim")  # cheek rest
    w.poly([(0.21, 0.054), (0.453, 0.054), (0.425, 0.008), (0.21, 0.008)], 0.05)
    for x in (0.352, 0.38, 0.408):
        w.box((x, 0, 0.031), (0.012, 0.053, 0.034), (0, 28, 0), "trim")
    w.cyl((0.61, 0, 0.04), 0.38, 0.012)
    w.cyl((0.816, 0, 0.04), 0.068, 0.022, slot="trim")  # muzzle brake
    w.cyl((0.8, 0, 0.04), 0.01, 0.023)

    scope_z = 0.11
    w.cyl((0.14, 0, scope_z), 0.24, 0.02)
    w.cyl((0.01, 0, scope_z), 0.06, 0.025)  # eyepiece
    w.cyl((0.268, 0, scope_z), 0.064, 0.032)  # objective
    w.cyl((0.286, 0, scope_z), 0.009, 0.033, slot="trim")
    for x in (0.068, 0.202):
        w.box((x, 0, 0.078), (0.03, 0.034, 0.032))
        w.cyl((x, 0, scope_z), 0.022, 0.024)
    w.cylz((0.135, 0, 0.136), 0.024, 0.015, slot="trim")
    w.disc((0.135, 0.026, scope_z), 0.024, 0.015, slot="trim")


def knives(w):
    # Three kunai held fanned out: a leaf blade, a wrapped grip and a ring pommel each.
    for angle in (-24.0, 0.0, 24.0):
        a = math.radians(angle)

        def at(x, z=0.0):
            return (x * math.cos(a), x * math.sin(a), z)

        w.box(at(0.125), (0.09, 0.008, 0.046), (0, 0, angle))  # the wide middle of the blade
        w.box(at(0.075), (0.04, 0.007, 0.03), (0, 0, angle))  # narrowing toward the grip
        w.cone(at(0.21), 0.07, 0.016, (0, 0, angle))  # the point
        w.cyl(at(0.01), 0.1, 0.009, (0, 0, angle), "trim")  # the grip
        w.disc(at(-0.055), 0.006, 0.022, (0, 0, angle), "trim")  # the ring


def _kusa_sickle(w, hx=0.235, hz=0.0):
    """The round head and the broad crescent sickle that rises from it and hooks back; the head's centre is (hx, hz)."""
    w.ball((hx, 0, hz), 0.04)
    cx, cz, Ro, sweep = hx - 0.15, hz + 0.03, 0.15, 150.0
    outer, inner, spine_o, spine_i = [], [], [], []
    for i in range(17):
        t = i / 16.0
        a = math.radians(sweep * t)
        ri = Ro - 0.062 * (1.0 - t) ** 0.8
        outer.append((cx + Ro * math.cos(a), cz + Ro * math.sin(a)))
        inner.append((cx + ri * math.cos(a), cz + ri * math.sin(a)))
        if t < 0.8:
            spine_o.append((cx + Ro * math.cos(a), cz + Ro * math.sin(a)))
            spine_i.append((cx + (Ro - 0.008) * math.cos(a), cz + (Ro - 0.008) * math.sin(a)))
    w.poly(outer + inner[::-1], 0.012)
    w.poly(spine_o + spine_i[::-1], 0.0135, "trim")  # a thin gold line along the blade's back


def _kusa_handle(w):
    w.cyl((0.06, 0, 0), 0.34, 0.026)  # the handle
    w.cyl((-0.025, 0, 0), 0.028, 0.0295, slot="trim")  # a gold band near the pommel
    w.cyl((0.2, 0, 0), 0.03, 0.031, slot="trim")  # the gold collar under the head
    w.disc((-0.12, 0, 0), 0.01, 0.032, slot="trim")  # the pommel ring


def kusa_handle(w):
    """The handle alone, with the head: what stays in your hand while the sickle is thrown."""
    _kusa_handle(w)
    w.ball((0.235, 0, 0.0), 0.04)


def kusa_sickle(w):
    """The sickle alone, origin at its head: the piece that flies out on the chain."""
    _kusa_sickle(w, 0.0, 0.0)


def kusa_link(w):
    """One chain link, origin at its centre, long axis along X: the chain thrown with the sickle is a row of these."""
    w.link((0, 0, 0), 0.0145, 1.45)


def kusa_link_gold(w):
    """A gold chain link (every fourth link of the thrown chain)."""
    w.link((0, 0, 0), 0.0145, 1.45, slot="trim")


def kusa_ball(w):
    """The weight alone, origin at its centre: the same black ball with its gold band as on the chain, tossed in the F inspect."""
    w.ball((0, 0, 0), 0.06)
    w.disc((0, 0, 0), 0.012, 0.061, slot="trim")


# The kusarigama's chain is 30 links: 8 from the pommel to a coil, 16 in the coil (held loosely by the left hand, well forward of the right), 6 hanging to the ball.
# PressureArsenal.h (FKusaChain) repeats this layout in cm with Y mirrored; keep the two in step.
KUSA_CONNECTOR, KUSA_COIL, KUSA_HANG = 8, 16, 6
KUSA_POMMEL = Vector((-0.135, 0.0, -0.012))
KUSA_COIL_CENTRE = Vector((0.20, 0.08, -0.07))
KUSA_COIL_RADIUS, KUSA_COIL_PITCH = 0.06, 0.028


def kusa_coil_link(k):
    """Link k of the coil: a loose spiral round the X axis (the hand closes round it), drifting 4 cm along X over its 1.6 turns."""
    theta = math.pi / 2 + k * KUSA_COIL_PITCH / KUSA_COIL_RADIUS
    c = KUSA_COIL_CENTRE
    return Vector((c.x - 0.01 + 0.04 * k / (KUSA_COIL - 1), c.y + KUSA_COIL_RADIUS * math.cos(theta), c.z + KUSA_COIL_RADIUS * math.sin(theta)))


def kusa_chain_points():
    """(position, is_gold) for the 30 links, in order from the pommel."""
    first, last = kusa_coil_link(0), kusa_coil_link(KUSA_COIL - 1)
    points = [KUSA_POMMEL.lerp(first, (i + 0.5) / KUSA_CONNECTOR) for i in range(KUSA_CONNECTOR)]
    points += [kusa_coil_link(k) for k in range(KUSA_COIL)]
    points += [last + Vector((0.004 * j, 0.0, -0.026 * j)) for j in range(1, KUSA_HANG + 1)]
    return points


def chain_whip(w):
    # A kusarigama (2026-12-12, after the "Magpie kusarigama" reference): a thick black handle, a broad crescent sickle on a round head,
    # a gold pommel ring, a 30-link chain of round links (mostly coiled in the left hand, the end hanging) and a heavy round iron weight.
    # "body" = metal black, "trim" = gold accents.
    from mathutils import Quaternion
    _kusa_handle(w)
    _kusa_sickle(w)
    points = kusa_chain_points()
    for i, p in enumerate(points):
        tangent = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        q = Vector((1.0, 0.0, 0.0)).rotation_difference(tangent) @ Quaternion((1.0, 0.0, 0.0), math.radians(90.0 if i % 2 else 0.0))
        w.link(p, 0.0145, 1.45, [math.degrees(a) for a in q.to_euler("XYZ")], slot="trim" if i % 4 == 3 else "body")
    ball = points[-1] + Vector((0.004, 0.0, -0.06))
    w.ball(ball, 0.06)  # the weight, a heavy black ball
    w.disc(ball, 0.012, 0.061, slot="trim")  # with a gold band round its middle

def flame_arm(w):
    w.cyl((0.15, 0, 0), 0.35, 0.05)  # the gauntlet
    w.cone((0.42, 0, 0), 0.14, 0.05, slot="trim")  # the nozzle (wide end flares forward)
    w.cylz((0.12, 0, 0.1), 0.14, 0.045, slot="trim")  # the fuel tank
    w.cyl((0.28, 0, 0.07), 0.2, 0.012)  # the feed pipe
    w.box((0.0, 0, 0.0), (0.06, 0.12, 0.12))


def axe(w):
    w.cyl((0.28, 0, 0), 0.7, 0.018)  # the haft
    w.box((0.56, 0, 0.0), (0.07, 0.04, 0.1), slot="trim")  # the head's back, on the haft
    for x, h in ((0.57, 0.26), (0.62, 0.19), (0.67, 0.12), (0.71, 0.05)):  # the blade, stepped into a wedge
        w.box((x, 0, 0.0), (0.05, 0.012, h))
    w.ball((-0.07, 0, 0), 0.03, "trim")


def coin(w):
    w.disc((0.0, 0, 0), 0.008, 0.04, slot="trim")
    w.disc((0.0, 0, 0), 0.012, 0.026)


def greatsword(w):
    # Zweihander. The blade is built in grip space so join() keeps the main hand at zero.
    # YZ section from edge to edge, with a recessed fuller on both flats.
    flat = [(0.006, -0.018), (0.006, -0.008), (0.003, 0), (0.006, 0.008), (0.006, 0.018)]
    section = [(0, -0.030)] + flat + [(0, 0.030)] + [(-y, z) for y, z in reversed(flat)]
    n = len(section)
    verts = [(x, y * scale, z * scale) for x, scale in ((0.26, 1.0), (1.065, 0.72)) for y, z in section]
    verts.append((1.20, 0, 0))
    faces = [tuple(reversed(range(n)))]
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
        faces.append((n + i, n + j, 2 * n))
    mesh = bpy.data.meshes.new("blade")
    mesh.from_pydata(verts, [], faces)
    blade = bpy.data.objects.new("blade", mesh)
    bpy.context.collection.objects.link(blade)
    mesh.materials.append(material("body"))
    w.parts.append(blade)

    # Long grip with a swell between the hands and a pear-shaped counterweight.
    w.cyl((-0.12, 0, 0), 0.37, 0.016)
    w.cyl((-0.12, 0, 0), 0.116, 0.019)
    for i in range(9):
        w.cyl((-0.28 + i * 0.04, 0, 0), 0.029, 0.022 if 2 < i < 6 else 0.019, slot="trim")
        for v in w.parts[-1].data.vertices:  # Slant the seams while keeping the wrap snug.
            v.co.z -= 0.15 * v.co.x
    w.cyl((-0.295, 0, 0), 0.017, 0.024)
    w.ball((-0.33, 0, 0), 0.039, "trim")
    for v in w.parts[-1].data.vertices:
        v.co.y *= 1 - 0.35 * v.co.x
        v.co.z *= 1 - 0.35 * v.co.x
    w.cyl((-0.367, 0, 0), 0.009, 0.015)

    # Turn the guard outline into the XY plane. Its tips sweep forward around the blade.
    arm = [(0.059, 0), (0.068, 0.155), (0.071, 0.19), (0.097, 0.21),
           (0.122, 0.207), (0.098, 0.177), (0.093, 0.152), (0.101, 0)]
    w.poly(arm + [(x, -y) for x, y in reversed(arm[1:-1])], 0.026, "trim")
    w.parts[-1].rotation_euler.x = math.pi / 2
    bevel = w.parts[-1].modifiers.new("Guard edges", "BEVEL")
    bevel.width = 0.004
    bpy.ops.object.modifier_apply(modifier=bevel.name)
    w.cyl((0.08, 0, 0), 0.052, 0.034)
    w.cyl((0.08, 0, 0), 0.034, 0.037, slot="trim")
    for side in (-1, 1):
        w.link((0.08, 0, side * 0.024), 0.049, 0.77, (0, 90, 0))

    # Wrapped ricasso, with the two parrying hooks swept back in the blade plane.
    w.cyl((0.185, 0, 0), 0.178, 0.015)
    for i in range(4):
        w.cyl((0.127 + i * 0.038, 0, 0), 0.033, 0.018, slot="trim")
    w.cyl((0.267, 0, 0), 0.03, 0.023)
    hook = [(0.254, 0.012), (0.253, 0.042), (0.222, 0.088),
            (0.26, 0.069), (0.292, 0.032), (0.301, 0.019)]
    for side in (-1, 1):
        w.poly([(x, side * z) for x, z in hook], 0.018, "trim")
        bevel = w.parts[-1].modifiers.new("Hook edges", "BEVEL")
        bevel.width = 0.002
        bpy.ops.object.modifier_apply(modifier=bevel.name)


def shoto(w):
    # A katana (2026-12-12): a gently curved single-edged blade of angled segments, a square tsuba, a wrapped handle. Red edge line along the cutting edge.
    bend, x, z = 0.0, 0.07, 0.0
    for i in range(6):
        seg = 0.1
        a = math.radians(bend)
        cx, cz = x + math.cos(a) * seg * 0.5, z - math.sin(a) * seg * 0.5
        w.box((cx, 0, cz), (seg * 1.04, 0.006, 0.036 - 0.003 * i), rot=(0, bend, 0))
        w.box((cx, 0, cz - 0.016), (seg * 1.04, 0.0066, 0.005), rot=(0, bend, 0), slot="trim")  # the cutting edge
        x, z = x + math.cos(a) * seg, z - math.sin(a) * seg
        bend += 1.8
    w.cone((x + 0.025, 0, z - 0.004), 0.05, 0.02, rot=(0, bend, 0))  # the kissaki point
    w.box((0.07, 0, 0), (0.012, 0.09, 0.09), slot="trim")  # the square tsuba
    w.box((-0.03, 0, 0), (0.2, 0.03, 0.032))  # the handle
    for k in range(4):
        w.box((-0.09 + 0.045 * k, 0, 0), (0.012, 0.034, 0.036), slot="trim")  # its wrap
    w.box((-0.14, 0, 0), (0.022, 0.04, 0.04), slot="trim")  # the pommel


def shoto_sheath(w):
    # The Shoto's scabbard, in the Shoto's own frame (origin at the tsuba): a black lacquered case that follows the blade's curve segment
    # for segment, so the blade sits inside it. Gold mouth, tip cap and binding band.
    bend, x, z = 0.0, 0.07, 0.0
    for i in range(6):
        seg = 0.1
        a = math.radians(bend)
        cx, cz = x + math.cos(a) * seg * 0.5, z - math.sin(a) * seg * 0.5
        w.box((cx, 0, cz), (seg * 1.05, 0.02, 0.054), rot=(0, bend, 0))  # the case, around the blade
        if i == 0:
            w.box((cx - 0.035, 0, cz), (0.03, 0.024, 0.06), rot=(0, bend, 0), slot="trim")  # the mouth
        if i == 2:
            w.box((cx, 0, cz), (0.012, 0.024, 0.058), rot=(0, bend, 0), slot="trim")  # a binding band
        x, z = x + math.cos(a) * seg, z - math.sin(a) * seg
        bend += 1.8
    a = math.radians(bend)
    w.box((x + 0.02, 0, z - 0.004), (0.045, 0.022, 0.05), rot=(0, bend, 0), slot="trim")  # the tip cap


WEAPONS = {
    "MachineGun": machine_gun,
    "AssaultRifle": assault_rifle, "HandCannon": hand_cannon, "Shotgun": shotgun, "SuperShotgun": super_shotgun, "Nailgun": nailgun,
    "RocketArm": rocket_arm, "Railcannon": railcannon, "Knives": knives, "ChainWhip": chain_whip, "KusaHandle": kusa_handle, "KusaSickle": kusa_sickle, "KusaBall": kusa_ball, "KusaLink": kusa_link, "KusaLinkGold": kusa_link_gold, "FlameArm": flame_arm,
    "Axe": axe, "Coin": coin, "Greatsword": greatsword, "Shoto": shoto, "ShotoSheath": shoto_sheath,
    "SniperRifle": sniper_rifle,
    "SawedOff": sawed_off, "BoneDie": bone_die, "ChainHook": chain_hook, "ChainHookHead": chain_hook_head,
    "LightningGun": lightning_gun,
    "GrenadeLauncher": grenade_launcher, "GrenadeShell": grenade_shell, "StakeGun": stake_gun, "Stake": stake,
    "ReactorOrb": reactor_orb, "ReactorCore": reactor_core, "TrickCleaver": trick_cleaver, "TrickCleaverLong": trick_cleaver_long,
}


def export_fbx(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, use_mesh_modifiers=True, mesh_smooth_type="FACE",
                             apply_scale_options="FBX_SCALE_UNITS", axis_forward="X", axis_up="Z", bake_space_transform=True, add_leaf_bones=False)


def render_preview(obj, path):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.render.resolution_x = scene.render.resolution_y = 384
    scene.display.shading.color_type = "MATERIAL"
    scene.display.shading.light = "STUDIO"
    scene.world = bpy.data.worlds.new("w")
    scene.world.color = (0.5, 0.5, 0.52)
    dims = max(obj.dimensions)
    centre = Vector([sum(c) / 8.0 for c in zip(*[obj.matrix_world @ Vector(v) for v in obj.bound_box])])
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    # Show the gap between the electrodes and the core in the emitter preview.
    view = (0.85, -1.0, 0.55) if obj.name == "LightningGun" else (0.25, -1.0, 0.45)
    if obj.name in ("GrenadeLauncher", "ReactorCore"):
        view = (0.56, -1.0, 0.38)
    if obj.name == "ReactorOrb":
        view = (0.38, -1.0, 0.28)
    distance = dims * 2.4 if obj.name in ("GrenadeShell", "ReactorCore") else max(0.8, dims * 2.4)
    cam.location = centre + Vector(view).normalized() * distance
    direction = centre - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    only = {s for s in os.environ.get("PRESSURE_BLOCKOUT_ONLY", "").split(",") if s}
    for name, build in WEAPONS.items():
        if only and name not in only:
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        COLOURS.update({'body': (0.09, 0.10, 0.11, 1.0), 'trim': (0.85, 0.36, 0.08, 1.0)} if not name.startswith(('ChainWhip', 'Kusa')) else {'body': (0.015, 0.015, 0.02, 1.0), 'trim': (0.95, 0.68, 0.12, 1.0)})
        if name in ("LightningGun", "ReactorOrb", "ReactorCore"):
            COLOURS["trim"] = (0.15, 0.7, 1.0, 1.0)
        w = Weapon(name)
        build(w)
        obj = w.join()
        if name in ("AssaultRifle", "LightningGun", "GrenadeLauncher", "GrenadeShell", "StakeGun", "Stake",
                    "ReactorOrb", "ReactorCore", "TrickCleaver", "TrickCleaverLong"):
            bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)  # grip at world zero
        folder = folder_of(HERE, name)
        os.makedirs(folder, exist_ok=True)
        render_preview(obj, os.path.join(folder, name + ".png"))
        for image in list(bpy.data.images):  # the render leaves a "Render Result" image behind: not a texture
            bpy.data.images.remove(image)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(folder, name + ".blend"))
        export_fbx(obj, os.path.join(folder, "SM_%s_Rough.fbx" % name))
        print("BLOCKOUT", name, "tris", sum(len(p.vertices) - 2 for p in obj.data.polygons), "dims", tuple(round(d, 3) for d in obj.dimensions))


main()
