"""
Builds a really rough, recognisable blockout of every weapon that has no Blender file yet, one .blend each.

  blender -b --factory-startup --python Pressure/ArtSource/Weapons/build_weapon_blockouts.py

Writes next to this script:
  <Name>/<Name>.blend   one object named after the weapon, made of basic shapes; two flat materials (body, trim), no image textures
  <Name>/<Name>.png     a small workbench render, just to tell them apart

FreezeRay uses four flat colours and Cycles previews, including a warm first-person view in FreezeRay_FP.png.
Set PRESSURE_BLOCKOUT_ONLY=FreezeRay to rebuild it alone.
Use PRESSURE_BLOCKOUT_ONLY=Gauntlets,GauntletsLeft for the two fists and their shared Gauntlets_FP.png.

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
          "ReactorCore": "ReactorOrb", "TrickCleaverLong": "TrickCleaver",
          "GauntletsLeft": "Gauntlets"}  # a weapon's extra parts live in <Weapon>/Parts/<Part>/


def folder_of(root, name):
    return os.path.join(root, PARENT[name], "Parts", name) if name in PARENT else os.path.join(root, name)


def material(slot):
    mat = bpy.data.materials.get(slot) or bpy.data.materials.new(slot)
    mat.diffuse_color = COLOURS[slot]
    return mat


class Weapon:
    """Collects primitive parts. join() fuses them into one object, preserving the material slots."""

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


def _freeze_ray_finishes():
    # Linear Colour, Metallic, Roughness and GlowStrength, as in freeze_ray_materials() in the Unreal importer.
    finishes = {
        "body":  ((0.008, 0.035, 0.088), 0.81, 0.45, 0.0),
        "trim":  ((0.100, 0.255, 0.475), 0.86, 0.32, 0.0),
        "glass": ((0.003, 0.225, 0.835), 0.45, 0.26, 1.23),
        "frost": ((0.043, 0.670, 1.000), 0.40, 0.28, 1.65),
    }
    for slot, (colour, metallic, roughness, glow) in finishes.items():
        COLOURS[slot] = (*colour, 1.0)
        mat = material(slot)
        shader = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        shader.inputs["Base Color"].default_value = mat.diffuse_color
        shader.inputs["Metallic"].default_value = metallic
        shader.inputs["Roughness"].default_value = roughness
        shader.inputs["Emission Color"].default_value = mat.diffuse_color
        shader.inputs["Emission Strength"].default_value = glow


def _freeze_grip_inlay(grip):
    # Flush nickel lining on the three exposed faces. All eight corners and the hand contact planes stay put.
    import bmesh
    grip.data.materials.append(material("trim"))
    bm = bmesh.new()
    bm.from_mesh(grip.data)
    panels = [f for f in bm.faces if abs(f.normal.z) < 0.5 and f.normal.x < 0.5]
    bmesh.ops.inset_individual(bm, faces=panels, thickness=0.12, use_even_offset=True)
    for face in panels:
        for v in face.verts:
            v.co.z = math.copysign(0.30, v.co.z)
    frame = bmesh.ops.inset_individual(bm, faces=panels, thickness=0.032, use_even_offset=True)
    for f in frame["faces"]:
        f.material_index = 1
    bmesh.ops.inset_individual(bm, faces=panels, thickness=0.07, use_even_offset=True)
    for face in panels:
        coords = [v.co.copy() for v in face.verts]
        for i, v in enumerate(face.verts):
            v.co = coords[i].lerp(coords[i - 1], 0.5)
    edge = bmesh.ops.inset_individual(bm, faces=panels, thickness=0.034, use_even_offset=True)
    for f in edge["faces"]:
        f.material_index = 1
    bm.to_mesh(grip.data)
    bm.free()


def _freeze_ray_uv(mesh):
    # The casting is texture-free. Planar UVs keep its tangents well-defined on import, including end caps.
    layer = mesh.uv_layers[0] if mesh.uv_layers else mesh.uv_layers.new()
    mesh.uv_layers.active_index = 0
    layer.active_render = True
    centre = Vector((0.21, 0, 0.03))
    for face in mesh.polygons:
        axis = max(range(3), key=lambda i: abs(face.normal[i]))
        u, v = (axis + 1) % 3, (axis + 2) % 3
        direction = math.copysign(1, face.normal[axis])
        for index in face.loop_indices:
            p = mesh.vertices[mesh.loops[index].vertex_index].co - centre
            layer.uv[index].vector = (0.5 + direction * p[u], 0.5 + p[v])


class _FreezeRayCasting:
    """Profiled metalwork in model cm. Adjacent bands share edges, including the insides of the open rings."""

    slots = ("body", "trim", "glass", "frost")

    def __init__(self):
        import bmesh
        self.mesh = bmesh.new()

    def loft(self, contours, bands, hollow=False):
        # Each band joins two matching contours. On a hollow part the final band returns to the first contour.
        rings = [[self.mesh.verts.new(Vector(point) * 0.01) for point in section] for section in contours]
        if isinstance(bands, str):
            bands = [bands] * (len(rings) if hollow else len(rings) - 1)
        if hollow:
            rings.append(rings[0])
        else:
            self.mesh.faces.new(rings[0]).material_index = self.slots.index(bands[0])
            self.mesh.faces.new(rings[-1]).material_index = self.slots.index(bands[-1])
        for a, b, slot in zip(rings[:-1], rings[1:], bands, strict=True):
            for i in range(len(a)):
                face = self.mesh.faces.new((a[i - 1], a[i], b[i], b[i - 1]))
                face.material_index = self.slots.index(slot)

    def turn(self, profile, bands, *, y=0, z=7, sides=16, hollow=False):
        """Turn a sequence of (X, radius) pairs around a line parallel to the beam."""
        angles = [math.tau * i / sides for i in range(sides)]
        self.loft([[(x, y + r * math.sin(a), z + r * math.cos(a)) for a in angles] for x, r in profile], bands, hollow)

    def rear(self, yz, x0, x1, slot):
        self.loft([[(x, y, z) for y, z in yz] for x in (x0, x1)], slot)

    def side(self, xz, y0, y1, slot):
        self.loft([[(x, y, z) for x, z in xz] for y in (y0, y1)], slot)

    def stay(self, xr, half_width, angle, slot):
        """Radial brace on the focusing cage, defined by X and distance from the bore."""
        a = math.radians(angle)
        s, c = math.sin(a), math.cos(a)

        def point(x, r, t):
            # Pinch the six tips into spear points beyond the front hoop.
            t *= min(1.0, (52.76 - x) / 2.35)
            return x, r * s + t * c, 7 + r * c - t * s

        self.loft([[point(x, r, t) for x, r in xr] for t in (-half_width, half_width)], slot)

    def finish(self, w):
        import bmesh
        bmesh.ops.recalc_face_normals(self.mesh, faces=list(self.mesh.faces))
        mesh = bpy.data.meshes.new("FreezeRayCasting")
        self.mesh.to_mesh(mesh)
        self.mesh.free()
        for slot in self.slots:
            mesh.materials.append(bpy.data.materials[slot])
        obj = bpy.data.objects.new("FreezeRayCasting", mesh)
        bpy.context.collection.objects.link(obj)
        w.parts.append(obj)


def _freeze_crystal(cx, cz, radius):
    """A single cut-out with six forked arms. Broad stems keep the silhouette legible in the player's hand."""
    half = [(0.20, 0.094), (0.39, 0.075), (0.61, 0.28), (0.73, 0.215), (0.59, 0.07), (0.86, 0.07)]
    arm = [(x, -z) for x, z in half] + [(1, 0)] + list(reversed(half))
    points = []
    for i in range(6):
        a = math.radians(30 + 60 * i)
        for x, z in arm:
            points.append((cx + radius * (x * math.cos(a) - z * math.sin(a)),
                           cz + radius * (x * math.sin(a) + z * math.cos(a))))
    return points


def _freeze_instruments(cast):
    # The rear cap doubles as a rose window. Recess the luminous crystal inside a stepped, bolted bezel.
    tank = 14.75
    cast.turn([(-8.45, 4.1), (-8.25, 4.45), (-7.25, 4.45), (-6.6, 5.85), (-4.25, 5.85),
               (-4.0, 5.55), (-3.45, 5.55), (-3.2, 5.25)],
              ("body", "body", "trim", "body", "trim", "glass", "body"), z=tank, sides=24)
    cast.turn([(-7.25, 5.44), (-7.7, 5.58), (-8.4, 5.35), (-8.78, 5.02), (-8.78, 4.4),
               (-8.62, 4.18), (-8.6, 3.96), (-8.44, 3.85), (-7.25, 3.85)],
              ("trim", "body", "trim", "body", "trim", "glass", "trim", "body", "body"),
              z=tank, sides=24, hollow=True)
    cast.rear(_freeze_crystal(0, tank, 3.52), -8.37, -8.72, "frost")
    cast.turn([(-8.68, 0.66), (-8.86, 0.55), (-8.97, 0.37)], ("trim", "glass"), z=tank, sides=6)
    for i in range(6):
        a = math.radians(30 + i * 60)
        y, z = 4.71 * math.sin(a), tank + 4.71 * math.cos(a)
        cast.turn([(-8.68, 0.36), (-8.94, 0.36), (-9.02, 0.24)], ("body", "trim"), y=y, z=z, sides=6)
        panes = [(0, 2.59), (0.38, 3.32), (0, 3.70), (-0.38, 3.32)]
        cast.rear([(y * math.cos(a) + r * math.sin(a), tank + r * math.cos(a) - y * math.sin(a))
                   for y, r in panes], -8.38, -8.56, "glass")

    # Tapered shield under the tank. A fan gauge sits between two recessed blue sight tubes.
    shield = [(-5.3, 10.15), (-5.7, 8.9), (-5.3, 4.35), (-3.9, 2.2), (0, 0.55),
              (3.9, 2.2), (5.3, 4.35), (5.7, 8.9), (5.3, 10.15)]
    cast.loft([[(x, y * scale, 5.8 + (z - 5.8) * scale) for y, z in shield]
               for x, scale in ((-5.1, 0.95), (-7.7, 1), (-8.45, 0.91), (-8.77, 0.86))],
              ("body", "trim", "body"))
    escutcheon = [(-3.65, 8.25), (-3.75, 6.85), (-3.04, 3.45), (0, 2.02),
                  (3.04, 3.45), (3.75, 6.85), (3.65, 8.25), (0, 9.03)]
    cast.loft([[(x, y * scale, 5.6 + (z - 5.6) * scale) for y, z in escutcheon]
               for x, scale in ((-8.62, 1), (-9.12, 0.95), (-9.22, 0.87), (-9.08, 0.80))],
              ("body", "trim", "body"))
    for sign in (-1, 1):
        cast.rear([(sign * y, z) for y, z in ((3.45, 4.7), (3.93, 4.05), (4.58, 8.2), (4.01, 8.8))],
                  -8.45, -8.94, "glass")
    for i in range(-5, 6):
        a = math.radians(15 * i)
        length = 0.77 if i % 2 == 0 else 0.45
        tick = [(-0.115, 2.73), (0.115, 2.73), (0.085, 2.73 - length), (-0.085, 2.73 - length)]
        cast.rear([(y * math.cos(a) + r * math.sin(a), 5.12 + r * math.cos(a) - y * math.sin(a))
                   for y, r in tick], -9.0, -9.17, "frost" if i % 2 == 0 else "trim")
    cast.rear([(-1.43, 6.88), (0.55, 4.87), (0.32, 4.54)], -9.05, -9.29, "frost")
    cast.turn([(-9.07, 0.57), (-9.36, 0.57), (-9.46, 0.38)], ("trim", "glass"), z=5.12, sides=12)
    cast.rear([(-1.05, 3.94), (0, 3.52), (1.05, 3.94), (0, 3.02)], -8.99, -9.17, "trim")


def _freeze_reservoir(cast):
    # A faceted pressure vessel with three deep lancet windows on either side.
    shell = [(-4.7, 10.1), (-4.7, 16.8), (-3.3, 18.8), (-1.75, 19.72),
             (1.75, 19.72), (3.3, 18.8), (4.7, 16.8), (4.7, 10.1)]
    cast.rear(shell, -3.5, 15.65, "body")
    cast.turn([(15.2, 5.26), (15.5, 5.65), (16.3, 5.65), (16.63, 5.25), (17.9, 5.25),
               (18.4, 4.85), (18.4, 3.68), (18.62, 3.46), (18.62, 2.95), (18.43, 2.7)],
              ("trim", "glass", "trim", "body", "trim", "body", "trim", "glass", "body"), z=14.75)
    for sign in (-1, 1):
        for x in (-0.2, 6.0, 12.2):
            # A dark reveal between the nickel rim and the luminous pane.
            contours = []
            for y, width, bottom, top in ((4.12, 3.04, 10.25, 18.9), (5.35, 3.04, 10.25, 18.9),
                                          (5.61, 2.70, 10.61, 18.49), (5.61, 2.39, 10.89, 18.04),
                                          (5.19, 2.17, 11.15, 17.68), (5.15, 2.1, 11.22, 17.59)):
                arch = [(-width, bottom), (-width, 14.37), (-0.78 * width, top - 1.88), (0, top),
                        (0.78 * width, top - 1.88), (width, 14.37), (width, bottom)]
                contours.append([(x + dx, sign * y, z) for dx, z in arch])
            cast.loft(contours, ("body", "body", "trim", "body", "glass"))
            # Split the pane into a pair of lancets, with a frost diamond in the head.
            fork = [(-0.17, 11.05), (-0.17, 14.57), (-1.75, 15.95), (-1.56, 16.24),
                    (0, 15.13), (1.56, 16.24), (1.75, 15.95), (0.17, 14.57), (0.17, 11.05)]
            cast.side([(x + dx, z) for dx, z in fork], sign * 5.05, sign * 5.37, "body")
            cast.side([(x, 15.38), (x - 0.47, 16.18), (x, 17.16), (x + 0.47, 16.18)],
                      sign * 5.08, sign * 5.24, "frost")
        # Side feed tube with compression fittings and a thin highlight.
        cast.turn([(-5.7, 0.9), (-5.43, 1.03), (-3.3, 1.03), (-3.1, 0.68),
                   (15.28, 0.68), (15.48, 1.03), (16.86, 1.03), (17.12, 0.9)],
                  ("trim", "body", "trim", "glass", "trim", "body", "trim"),
                  y=sign * 5.53, z=9.92, sides=10)
        cast.side([(-3.2, 9.8), (15.34, 9.8), (15.34, 10.05), (-3.2, 10.05)],
                  sign * 6.09, sign * 6.23, "frost")
    # A ridged spine and steel straps bind the bottle to the receiver.
    cast.side([(-4.1, 19.25), (-2.14, 20.51), (13.45, 20.51), (16.2, 19.3)], -1.03, 1.03, "trim")
    for x in (2.9, 9.1):
        cast.turn([(x - 0.51, 5.41), (x - 0.32, 5.69), (x + 0.32, 5.69), (x + 0.51, 5.41)],
                  ("trim", "body", "trim"), z=14.75)
        for sign in (-1, 1):
            cast.side([(x - 0.49, 10.37), (x - 0.22, 11.88), (x - 0.22, 15.68), (x, 16.43),
                       (x + 0.22, 15.68), (x + 0.22, 11.88), (x + 0.49, 10.37)],
                      sign * 5.26, sign * 5.91, "trim")


def _freeze_receiver(cast):
    # Enamel escutcheons wrap down over the side panels. The same mark reads on a pickup and in hand.
    shield = [(-0.55, 8.96), (-0.55, 4.37), (0.55, 1.92), (4.1, -0.17),
              (7.65, 1.92), (8.75, 4.37), (8.75, 8.96), (4.1, 9.37)]
    for sign in (-1, 1):
        cast.loft([[(4.1 + (x - 4.1) * k, sign * y, 5 + (z - 5) * k) for x, z in shield]
                   for y, k in ((4.95, 1.0), (5.79, 1.0), (6.12, 0.91), (6.12, 0.84), (6.05, 0.79))],
                  ("body", "trim", "trim", "body"))
        cast.side([(-7.56, 4.84), (-6.28, 9.47), (-4.32, 9.47), (-5.45, 3.78), (-3.43, 1.12), (-4.98, 1.15)],
                  sign * 4.81, sign * 5.82, "body")
        cast.side([(-7.19, 5.04), (-6.16, 8.97), (-5.61, 8.97), (-6.81, 4.42)],
                  sign * 5.68, sign * 5.91, "trim")
        # A narrow reinforcing plate at the heel, with a recessed blue lozenge.
        heel = [(-4.63, 5.06), (-3.67, 8.88), (-0.79, 8.88), (-0.79, 4.03), (-1.7, 1.73), (-3.6, 2.62)]
        cast.loft([[(-2.55 + (x + 2.55) * k, sign * y, 5.3 + (z - 5.3) * k) for x, z in heel]
                   for y, k in ((5.03, 1), (5.62, 1), (5.89, 0.87), (5.78, 0.74))],
                  ("body", "trim", "body"))
        cast.side([(-3.42, 5.61), (-2.36, 7.86), (-1.81, 5.61), (-2.12, 3.25)],
                  sign * 5.6, sign * 5.86, "glass")
        cast.side([(8.14, 1.19), (15.33, 1.19), (17.51, 3.47), (17.51, 8.97), (9.83, 8.97)],
                  sign * 4.93, sign * 5.41, "trim")
        cast.side([(8.55, 1.6), (15.15, 1.6), (17.12, 3.7), (17.12, 8.6), (10.13, 8.6)],
                  sign * 5.26, sign * 5.59, "body")
        for x in (9.9, 11.85, 13.8):
            cast.side([(x, 2.77), (x + 0.82, 2.77), (x + 2.13, 7.71), (x + 1.31, 7.71)],
                      sign * 5.43, sign * 5.67, "glass")
    cast.side(_freeze_crystal(4.1, 5.18, 3.22), -6.29, 6.29, "frost")


def _freeze_projector(cast):
    # Five chamfered condenser fins and the blue sleeve between them, turned as one part.
    profile, bands = [], []
    for i in range(5):
        x = 18.6 + 3.05 * i
        r = 7.02 - 0.21 * i
        if i:
            bands.append("glass")
        profile.extend([(x, 5.03), (x, r - 0.52), (x + 0.52, r), (x + 1.65, r),
                        (x + 1.9, r - 0.4), (x + 1.9, 5.03)])
        bands.extend(("body", "glass" if i % 2 == 0 else "trim", "body", "trim", "body"))
    profile.append((34, 5.03))
    cast.turn(profile, bands + ["glass"], sides=16)
    for x in (21.65, 23.85, 26.05, 28.25, 30.45):
        cast.side([(x - 0.68, -2.47), (x + 0.47, -2.47), (x + 1.2, 1.84), (x, 1.84)],
                  -4.17, 4.17, "body")
    for x in (19.3, 32.7):
        cast.side([(x - 0.42, 1.81), (x + 0.42, 1.81), (x + 0.42, -2.18),
                   (x, -2.83), (x - 0.42, -2.18)], -4.49, 4.49, "trim")

    # Stepped flange, nozzle and the optical face at X=42.45, Y=0, Z=7.
    cast.turn([(33.4, 5.8), (33.84, 6.4), (34.9, 6.4), (35.13, 5.93), (35.89, 5.93),
               (36.16, 6.4), (37.06, 6.4), (37.46, 5.98), (37.46, 3.75), (38.11, 3.4),
               (39.7, 3.4), (40.1, 3.05), (41.45, 3.05), (41.85, 2.72), (41.85, 2.45),
               (42.28, 2.08), (42.45, 1.71)],
              ("trim", "body", "trim", "frost", "body", "body", "trim", "body",
               "trim", "body", "trim", "body", "trim", "body", "glass", "frost"), sides=18)
    # The open hoops have recessed luminous liners visible from both ends.
    for x, r in ((39.1, 6.5), (44.65, 7.63), (49.8, 9.12)):
        cast.turn([(x - 0.97, r - 1.78), (x - 0.97, r - 0.66), (x - 0.67, r - 0.3),
                   (x - 0.25, r), (x + 0.78, r), (x + 1.12, r - 0.4),
                   (x + 1.12, r - 1.16), (x + 0.82, r - 1.78)],
                  ("glass", "body", "trim", "body", "trim", "body", "frost", "glass"), sides=18, hollow=True)
    # Six swept buttresses anchor the flared crown to the condenser.
    for angle in range(0, 360, 60):
        cast.stay([(34.36, 5.62), (34.36, 6.48), (36.18, 7.24), (40.13, 7.24), (45.95, 8.73),
                   (49.66, 10.32), (52.46, 10.32), (50.41, 8.18), (45.51, 6.96), (39.21, 5.86)],
                  0.86, angle, "body")
        cast.stay([(36.56, 6.95), (40.05, 6.97), (46.18, 8.42), (49.74, 10.08),
                   (52.23, 10.22), (50.46, 10.84), (45.81, 9.02), (39.95, 7.55), (37.13, 7.55)],
                  0.47, angle, "trim")
        cast.stay([(38.06, 7.35), (40.03, 7.41), (45.81, 8.91), (50.48, 10.71),
                   (49.96, 10.91), (45.73, 9.22), (39.91, 7.77)], 0.22, angle, "frost")
        cast.stay([(50.78, 8.43), (52.31, 10.05), (52.16, 10.28), (50.65, 8.67)],
                  0.49, angle, "glass")


def freeze_ray(w):
    # Keep the grip and guard in their original metre coordinates. The first outline fixes the origin at grip top.
    w.poly([(-0.077, 0.041), (-0.062, 0.106), (0.158, 0.106), (0.19, 0.081),
            (0.19, 0.013), (0.152, -0.006), (0.091, 0), (-0.035, 0)], 0.104)
    w.box((-0.018, 0, -0.062), (0.056, 0.048, 0.148), (0, 16, 0))
    _freeze_grip_inlay(w.parts[-1])
    w.box((-0.035, 0, -0.123), (0.066, 0.054, 0.022), (0, 16, 0))
    w.box((-0.032, 0, -0.111), (0.06, 0.051, 0.01), (0, 16, 0), "trim")
    w.poly([(0.008, -0.037), (0.071, -0.037), (0.088, 0.008), (0.104, 0.008),
            (0.08, -0.049), (0.008, -0.049)], 0.022)
    w.box((0.045, 0, -0.01), (0.013, 0.016, 0.034), (0, 20, 0), "trim")

    # The supporting hand still rests at (26, 0, -3) cm.
    w.poly([(0.151, 0.027), (0.351, 0.027), (0.339, -0.018), (0.312, -0.03),
            (0.204, -0.03), (0.17, -0.014)], 0.08)
    for x in (0.193, 0.327):
        w.box((x, 0, -0.005), (0.018, 0.088, 0.058))

    cast = _FreezeRayCasting()
    _freeze_instruments(cast)
    _freeze_reservoir(cast)
    _freeze_receiver(cast)
    _freeze_projector(cast)
    cast.finish(w)


def _gauntlet_finishes():
    # Linear Colour, Metallic, Roughness, GlowStrength. See gauntlets_materials() in the importer.
    finishes = {
        "body":  ((0.048, 0.037, 0.036), 0.75, 0.39, 0.0),
        "trim":  ((0.470, 0.259, 0.086), 0.83, 0.33, 0.0),
        "ember": ((0.860, 0.036, 0.001), 0.18, 0.32, 2.35),
    }
    for slot, (colour, metallic, roughness, glow) in finishes.items():
        mat = bpy.data.materials.new(slot)
        mat.diffuse_color = (*colour, 1)
        mat.metallic, mat.roughness = metallic, roughness
        shader = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        shader.inputs["Base Color"].default_value = mat.diffuse_color
        shader.inputs["Metallic"].default_value = metallic
        shader.inputs["Roughness"].default_value = roughness
        shader.inputs["Emission Color"].default_value = mat.diffuse_color
        shader.inputs["Emission Strength"].default_value = glow
        if glow:
            continue
        # Subtle cast-metal pitting for Cycles, as in AshenForge. The FBX needs no maps.
        tree = mat.node_tree
        coords = tree.nodes.new("ShaderNodeTexCoord")
        grain = tree.nodes.new("ShaderNodeTexNoise")
        wear = tree.nodes.new("ShaderNodeMath")
        bump = tree.nodes.new("ShaderNodeBump")
        coords.location, grain.location = (-1090, 70), (-875, 70)
        wear.location, bump.location = (-610, 190), (-610, -80)
        grain.inputs["Scale"].default_value = 260
        grain.inputs["Detail"].default_value = 3
        grain.inputs["Roughness"].default_value = 0.68
        wear.operation = "MULTIPLY_ADD"
        wear.inputs[1].default_value, wear.inputs[2].default_value = 0.73, roughness - 0.35
        bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 0.19, 0.00072
        tree.links.new(coords.outputs["Object"], grain.inputs["Vector"])
        tree.links.new(grain.outputs["Fac"], wear.inputs[0])
        tree.links.new(wear.outputs[0], shader.inputs["Roughness"])
        tree.links.new(grain.outputs["Fac"], bump.inputs["Height"])
        tree.links.new(bump.outputs["Normal"], shader.inputs["Normal"])


class _GauntletCasting(_FreezeRayCasting):
    """Use the projector's closed lofts and turned rings in cm, with just the three bell-metal finishes."""

    slots = ("body", "trim", "ember")

    def rivet(self, centre, normal, radius=0.36):
        n = Vector(normal).normalized()
        u = n.orthogonal().normalized()
        v = n.cross(u)
        rim = [math.cos(a * math.pi / 3) * u + math.sin(a * math.pi / 3) * v for a in range(6)]
        self.loft([[Vector(centre) + radius * (r * d + h * n) for d in rim]
                   for h, r in ((-0.42, 1.14), (0.62, 0.73))], "trim")

    def relief(self, outline, transform, levels, bands):
        """Stack scaled copies of a 2D border, including any bevel, gilt line and recessed field."""
        self.loft([[transform(x * scale, y * scale, h) for x, y in outline] for h, scale in levels], bands)

    def crack(self, path, transform, *, branch=False):
        # Variable-width fracture. A dark bevel separates the glowing bed from the surrounding metal.
        rim = 0.038 if branch else 0.052  # Step the forks down slightly where they meet.

        def section(i):
            x, y, half = path[i]
            x0, y0, _ = path[max(0, i - 1)]
            x1, y1, _ = path[min(len(path) - 1, i + 1)]
            length = math.hypot(x1 - x0, y1 - y0)
            u, v = (y0 - y1) / length, (x1 - x0) / length
            return [transform(x + r * u, y + r * v, h) for r, h in
                    ((-half - 0.09, -0.055), (half + 0.09, -0.055), (half, rim), (-half, rim))]

        rings = [[self.mesh.verts.new(Vector(p) * 0.01) for p in section(i)] for i in range(len(path))]
        self.mesh.faces.new(rings[0])
        self.mesh.faces.new(rings[-1])
        for a, b in zip(rings, rings[1:]):
            for j in range(4):
                face = self.mesh.faces.new((a[j - 1], a[j], b[j], b[j - 1]))
                if j == 3:
                    face.material_index = self.slots.index("ember")


def _gauntlet_cuff(cast):
    # Roll the mouth of the bell back on itself. Even between flats the opening admits an 11 cm forearm.
    cast.turn([(-28, 6.08), (-28, 7.72), (-27.57, 8.11), (-26.58, 8.11), (-26.19, 7.76),
               (-24.73, 7.45), (-24.45, 7.12), (-13.55, 6.15), (-13.2, 6.57), (-12.88, 6.79),
               (-11.68, 6.79), (-11.38, 6.43), (-11.38, 6.1), (-10.59, 6.1), (-10.59, 6.59),
               (-10.18, 6.97), (-8.57, 6.97), (-8.15, 6.49), (-6.82, 6.08), (-6.82, 5.72), (-27.54, 5.84)],
              ("body", "trim", "body", "trim", "body", "body", "body", "body", "trim", "body",
               "body", "body", "ember", "body", "trim", "body", "body", "body", "body", "body", "trim"),
              z=0, sides=16, hollow=True)

    # Eight pointed, deeply splayed sound slots follow the taper, like the windows of a belfry.
    arch = [(-4.94, -2.37), (0.60, -2.22), (2.54, -1.65), (4.88, 0),
            (2.54, 1.65), (0.60, 2.22), (-4.94, 2.37)]
    for i in range(8):
        a = i * math.pi / 4
        s, c = math.sin(a), math.cos(a)

        def panel(x, t, h):
            r = max(5.9, 6.64 - 0.089 * x + h)  # Keep the foot of each window outside the liner.
            return -19 + x, r * s + t * c, r * c - t * s

        cast.relief(arch, panel, ((-0.83, 1), (0.42, 1), (0.73, 0.89), (0.74, 0.77), (0.35, 0.67), (0.27, 0.62)),
                    ("body", "body", "trim", "body", "ember"))
        # Pierce the shutter down its centre to leave a pair of narrow, tapered vents.
        shutter = [(-3.74, -0.66), (0.63, -0.64), (1.73, -1.15), (2.41, 0),
                   (1.73, 1.15), (0.63, 0.64), (-3.74, 0.66)]
        cast.relief(shutter, panel, ((-0.16, 1), (0.56, 1)), "body")
        # Bridges break the recessed wrist vent into slots.
        bridge = [(-11.93, 6.32), (-11.87, 6.82), (-10.29, 6.94), (-10.09, 6.32)]
        cast.loft([[(x, r * s + t * c, r * c - t * s) for x, r in bridge] for t in (-0.51, 0.51)], "body")
        cast.rivet(panel(-6.48, 0, 0.42), (0, s, c), 0.35)
        cast.rivet((-9.31, 6.96 * s, 6.96 * c), (0, s, c), 0.41)


def _gauntlet_palm(cast):
    # A continuous palm fills the spaces between the curled fingers and meets the liner at wrist X = -7.
    palm = [(-1, 0.51), (-0.71, 0.92), (-0.43, 1), (0.55, 1), (0.94, 0.66), (1, 0.25),
            (1, -0.37), (0.71, -0.83), (0.14, -1), (-0.61, -0.93), (-1, -0.53)]
    cast.loft([[(x, centre + u * width, v * height + z) for u, v in palm] for x, centre, width, height, z in
               ((-7.35, 0, 5.74, 5.73, 0), (-5.74, 0.42, 6.88, 6.11, -0.22), (-1.6, 1.0, 8.24, 6.16, -0.45),
                (1.74, 1.17, 8.2, 5.84, -0.38), (4.33, 1.14, 7.58, 5.23, -0.2), (5.5, 0.8, 6.8, 3.63, 0))], "body")

    # Taper the articulated heel towards the finger pads on the palm side.
    heel = [(-4.9, -3.4), (-3.12, -6.17), (0.58, -6.78), (2.03, -4.31), (0.42, 5.81),
            (-0.57, 6.65), (-3.7, 5.76), (-5.67, 3.13)]
    cast.relief(heel, lambda x, y, h: (x, y + 0.91, -h), ((3.96, 1), (5.77, 1), (6.48, 0.86),
                (6.54, 0.78), (6.88, 0.64)), ("body", "body", "trim", "body"))
    for y in (-2.82, 4.32):
        cast.rivet((-2.74, y, -6.81), (0, 0, -1), 0.44)


def _gauntlet_fingers(cast):
    # Index to little finger. The crowns step down, and the fingertips curl back into the palm.
    fingers = [(-5.23, 2.11, -0.26, -0.38), (-0.79, 2.19, 0.0, 0.0),
               (3.59, 2.06, -0.54, -0.36), (7.52, 1.74, -1.74, -1.34)]
    fractures = [
        [(-1.97, 3.04, 0.06), (-1.44, 3.05, 0.09), (-1.07, 2.88, 0.11), (-0.46, 3.34, 0.18),
         (-0.63, 4.17, 0.14), (0.52, 4.81, 0.11), (1.44, 4.62, 0.12), (1.93, 4.61, 0.06)],
        [(-2, 4.41, 0.07), (-1.49, 4.41, 0.12), (-1.04, 4.73, 0.12), (-0.31, 4.15, 0.15),
         (0.20, 4.31, 0.15), (0.34, 3.17, 0.14), (1.49, 2.79, 0.09), (2.02, 2.77, 0.06)],
        [(-1.87, 2.88, 0.05), (-1.40, 2.88, 0.11), (-0.71, 3.31, 0.12), (0.23, 3.0, 0.14),
         (0.82, 4.27, 0.14), (1.40, 4.16, 0.09), (1.9, 4.17, 0.05)],
        [(-1.58, 4.68, 0.06), (-1.18, 4.68, 0.10), (-0.82, 3.61, 0.12), (0.15, 3.51, 0.14),
         (0.31, 2.92, 0.11), (1.18, 2.62, 0.06), (1.55, 2.61, 0.03)],
    ]
    for i, (y, w, dx, dz) in enumerate(fingers):
        # Each transverse course follows the clenched finger, from the pad under the hand up to the striking ridge.
        # The first two curl a little tighter to leave room for the tip of the thumb.
        tuck = 1.68 if i < 2 else 0
        sections = [
            (-8.13, 1.33, 5.73, 0.71), (-7.46, 0.63, 6.56, 0.96), (-5.53, 0.72, 7.4, 0.94),
            (-5.03, 1.41, 7.06, 0.81), (-4.76, 2.42, 7.01, 0.79), (-4.22, 3.82, 8.84 - tuck, 0.96),
            (-2.44, 4.21, 10.14 - tuck, 1), (-0.16, 4.6, 10.25 - tuck, 0.97),
            (0.27, 4.81, 9.13 - 0.6 * tuck, 0.82), (0.78, 4.77, 9.14 - 0.6 * tuck, 0.82),
            (1.54, 3.39, 10.92, 1), (5.12, 2.84, 10.92, 1), (6.11, 2.34, 10.42, 1),
            (7.79, 1.81, 8.96, 0.97), (8.13, 2.23, 8.59, 0.91), (8.79, 3.34, 7.12, 0.73)]
        contours = []
        for z, back, front, k in sections:
            z += dz * max(-0.6, z / 8.79)
            back += dx * 0.39
            front += dx
            bevel = min(0.78, (front - back) * 0.24)
            contours.append([(x, y + w * k * u, z) for x, u in
                             ((back, -0.61), (back, 0.61), (back + bevel, 1), (front - bevel, 1),
                              (front, 0.68), (front, -0.68), (front - bevel, -1), (back + bevel, -1))])
        cast.loft(contours, ["body"] * 4 + ["trim"] + ["body"] * 8 + ["trim", "body"])

        # Each flat striking face carries part of one wandering split across the line of knuckles.
        def impact(u, v, h):
            bevel = 0.78 * max(0, (abs(u) / w - 0.68) / 0.32)
            return 10.92 + dx - bevel + h, y + u, v * (1 + dz / 8.79)

        cast.crack(fractures[i], impact)
        if i == 0:
            cast.crack([(-0.49, 3.42, 0.12), (0.51, 2.94, 0.10), (0.63, 1.61, 0.03)], impact, branch=True)
        if i == 1:
            cast.crack([(0.24, 3.64, 0.10), (-0.64, 2.71, 0.08), (-0.6, 2.08, 0.025)], impact, branch=True)

        # Riveted caps over the knuckles. Leave enough dark metal between them to count four fingers at a distance.
        cap = [(-1.46, -0.64), (-0.63, -1.02), (0.65, -0.83), (1.85, 0),
               (0.65, 0.83), (-0.63, 1.02), (-1.46, 0.64)]
        cx = 5.05 + dx * 0.62
        cast.relief(cap, lambda u, v, h: (cx + u, y + 0.48 * w * v, 8.79 + dz + h),
                    ((-0.26, 1), (0.08, 1), (0.24, 0.80), (0.21, 0.63)), ("body", "trim", "body"))
        cast.rivet((cx - 0.31, y, 9.00 + dz), (0, 0, 1), 0.4)
        cast.rivet((3.1 + 0.4 * dx, y, -8.12 - 0.6 * dz), (0, 0, -1), 0.32)
        if i in (0, 3):
            # Wrap the fracture around the two exposed ends of the knuckle row.
            side = -1 if i == 0 else 1

            def cheek(u, v, h):
                return 6.84 + 0.69 * dx + u, y + side * (w + h), (4.1 + v) * (1 + dz / 8.79)

            guard = [(-2.8, -0.92), (-2.22, -1.88), (1.64, -1.92), (2.79, -0.81), (2.79, 1.11),
                     (0.12, 2.58), (-2.2, 2.12)]
            cast.relief(guard, cheek, ((-0.46, 1), (0.14, 1), (0.43, 0.86), (0.43, 0.78), (0.27, 0.67)),
                        ("body", "body", "trim", "body"))

            def enamel(u, v, h):
                return cheek(u, v, h + 0.27)

            cast.crack([(-1.58, 0.9, 0.03), (-0.53, 0.22, 0.1), (-0.87, -0.17, 0.14),
                        (0.34, -0.5, 0.12), (0.89, 0.01, 0.14), (1.86, -0.35, 0.04)], enamel)
            cast.crack([(0.82, -0.1, 0.1), (0.35, 0.88, 0.07), (0.51, 1.42, 0.03)], enamel, branch=True)


def _gauntlet_thumb(cast):
    # Sweep a bent thumb from its saddle on the inner edge to a tip tucked across the index and middle fingers.
    rings = []
    for x, y, z, degrees, width, height in (
            (-5.49, -4.68, -1.76, -24, 1.65, 2.68), (-3.37, -6.28, -0.62, -17, 2.94, 3.78),
            (-0.42, -6.93, 0.25, -8, 3.13, 3.48), (1.21, -7.19, 0.42, 0, 2.96, 3.18),
            (1.72, -7.27, 0.38, 0, 2.39, 2.57), (2.18, -7.34, 0.26, 0, 2.36, 2.56),
            (2.72, -7.51, -0.03, 0, 2.71, 2.85), (5.25, -7.56, -0.96, 8, 2.68, 2.81),
            (6.91, -6.97, -1.81, 31, 2.71, 2.53), (7.44, -6.49, -2.16, 45, 2.36, 2.17),
            (7.69, -6.04, -2.48, 56, 2.13, 2.05), (8.02, -5.43, -2.75, 65, 2.42, 2.36),
            (8.29, -3.6, -3.38, 79, 2.15, 2.31), (8.36, -1.51, -3.96, 90, 1.87, 1.96),
            (8.05, -0.6, -4.21, 92, 1.34, 1.37)):
        a = math.radians(degrees)
        rings.append([(x - math.sin(a) * width * u, y + math.cos(a) * width * u, z + height * v)
                      for u, v in ((-1, 0.55), (-0.57, 1), (0.57, 1), (1, 0.55),
                                   (1, -0.55), (0.57, -1), (-0.57, -1), (-1, -0.55))])
    cast.loft(rings, ("body", "body", "body", "trim", "body", "body", "body",
                      "body", "trim", "body", "body", "body", "body", "body"))
    # A brass-edged nail and the last articulated plate follow the bend of the thumb.
    scale = [(-1.88, -0.83), (-1.58, -1.27), (0.58, -1.18), (1.91, 0),
             (0.58, 1.18), (-1.58, 1.27), (-1.88, 0.83)]
    levels = ((-0.55, 1), (0.08, 1), (0.21, 0.83), (0.18, 0.68))
    cast.relief(scale, lambda u, v, h: (4.9 + u, -10.19 - h, -0.65 + v - 0.37 * u),
                levels, ("body", "trim", "body"))
    cast.rivet((4.15, -10.37, -0.38), (0, -1, 0), 0.39)
    cast.relief(scale, lambda u, v, h: (10.34 + h, -3.52 + u, -3.46 + v - 0.29 * u),
                levels, ("body", "trim", "body"))


def _gauntlet_trefoil(cast, transform, size):
    # Three cusped lobes share one border, with the upper leaf pointing towards the crown of the arch.
    leaf = [(0.23, -0.39), (0.56, -0.44), (0.84, -0.33), (1, 0),
            (0.84, 0.33), (0.56, 0.44), (0.23, 0.39)]
    border = []
    for i in range(3):
        s, c = math.sin(i * math.tau / 3), math.cos(i * math.tau / 3)
        border.extend([(size * (u * c - v * s), size * (u * s + v * c)) for u, v in leaf[:-1]])
    cast.relief(border, transform, ((-0.13, 1), (0.17, 0.91), (0.18, 0.68), (0.04, 0.58)),
                ("body", "trim", "body"))


def _gauntlet_back(cast):
    # A low domed backplate steps down at the wrist and leaves the four knuckle crowns in silhouette.
    shield = [(-4.81, -5.36), (-2.36, -7.73), (0.88, -8.22), (4.26, -7.66), (5.12, -4.21),
              (5.44, 1.44), (4.15, 5.42), (2.64, 7.69), (0.36, 8.27), (-2.99, 7.42), (-5.07, 4.93)]
    cast.relief(shield, lambda x, y, h: (x - 1.14, y + 0.96, h), ((2.13, 1), (3.93, 1),
                (5.34, 0.93), (5.51, 0.88), (6.41, 0.77)), ("body", "body", "trim", "body"))
    arch = [(-4, -3.53), (0.59, -3.45), (2.31, -2.71), (4.83, 0), (2.31, 2.71),
            (0.59, 3.45), (-4, 3.53), (-4.35, 2.74), (-4.35, -2.74)]
    cast.relief(arch, lambda x, y, h: (x - 1.99, y + 0.88, h),
                ((4.89, 1), (6.65, 1), (7.1, 0.93), (7.14, 0.84), (6.86, 0.77)),
                ("body", "body", "trim", "body"))
    _gauntlet_trefoil(cast, lambda x, y, h: (x - 0.64, y + 0.88, h + 6.86), 1.76)

    def field(x, y, h):
        return x, y + 0.88, 6.86 + h

    cast.crack([(-5.38, -0.95, 0.18), (-4.58, -0.6, 0.22), (-3.73, -0.89, 0.16),
                (-2.94, 0.33, 0.2), (-2.27, 0.08, 0.15), (-1.67, 0.39, 0.15),
                (-0.84, -0.38, 0.10), (0.75, -0.82, 0.02)], field)
    cast.crack([(-3.12, 0.21, 0.07), (-3.54, 1.23, 0.13), (-3.24, 1.71, 0.08),
                (-3.58, 2.59, 0.02)], field, branch=True)
    for side in (-1, 1):
        # Paired louvres guard the sides of the central arch.
        fin = [(-2.67, -0.62), (0.93, -0.91), (2.73, 0), (0.93, 0.91), (-2.67, 0.62)]
        cast.relief(fin, lambda x, y, h: (x - 1.33, 0.96 + side * (4.88 + y - 0.22 * x), h),
                    ((4.99, 1), (6.75, 1), (7.01, 0.72), (6.76, 0.45), (6.71, 0.38)),
                    ("body", "trim", "body", "ember"))
        cast.rivet((-1.12, 0.96 + side * 6.47, 6.06), (0, side * 0.64, 0.77))


def _gauntlet_hinges(cast):
    # The large, bolted thumb joint and its smaller counterpart over the outer heel.
    for side, x, y, z, radius in ((-1, -1.47, -9.78, 0.04, 3.54), (1, -1.77, 9.01, 0.36, 3.88)):
        def disk(u, v, h):
            return x + u, y + h * side, z + v

        outline = [(radius * math.cos(a * math.pi / 8), radius * math.sin(a * math.pi / 8)) for a in range(16)]
        cast.relief(outline, disk, ((-3.88, 0.93), (-0.02, 1), (0.4, 0.89), (0.4, 0.81),
                    (0.23, 0.73), (0.23, 0.58), (0.49, 0.52)), ("body", "body", "trim", "body", "body", "body"))
        _gauntlet_trefoil(cast, lambda u, v, h: disk(-v, u, h + 0.49), 0.46 * radius)
        for j in range(4):
            a = math.tau * j / 4
            cast.rivet(disk(radius * 0.66 * math.sin(a), radius * 0.66 * math.cos(a), 0.24), (0, side, 0), 0.28)


def _mirror_gauntlet(mesh):
    # Reflect the finished geometry, then reverse winding. Keep the object scale positive for FBX.
    for vertex in mesh.vertices:
        vertex.co.y *= -1
    mesh.flip_normals()
    mesh.update()


def gauntlets(w):
    import bmesh
    _gauntlet_finishes()
    cuff, hand = _GauntletCasting(), _GauntletCasting()
    _gauntlet_cuff(cuff)
    _gauntlet_palm(hand)
    _gauntlet_fingers(hand)
    _gauntlet_thumb(hand)
    _gauntlet_back(hand)
    _gauntlet_hinges(hand)
    for cast in (cuff, hand):
        # Choose diagonals once in the right-hand frame, including on the curled finger joints.
        cast.mesh.normal_update()
        bmesh.ops.triangulate(cast.mesh, faces=list(cast.mesh.faces))
        cast.finish(w)
        if w.name == "GauntletsLeft":
            _mirror_gauntlet(w.parts[-1].data)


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
    "LightningGun": lightning_gun, "FreezeRay": freeze_ray,
    "Gauntlets": gauntlets, "GauntletsLeft": gauntlets,
    "GrenadeLauncher": grenade_launcher, "GrenadeShell": grenade_shell, "StakeGun": stake_gun, "Stake": stake,
    "ReactorOrb": reactor_orb, "ReactorCore": reactor_core, "TrickCleaver": trick_cleaver, "TrickCleaverLong": trick_cleaver_long,
}


def export_fbx(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, use_mesh_modifiers=True, mesh_smooth_type="FACE",
                             apply_scale_options="FBX_SCALE_UNITS", axis_forward="X", axis_up="Z", bake_space_transform=True,
                             use_triangles=(obj.name in ("FreezeRay", "Gauntlets", "GauntletsLeft")), add_leaf_bones=False)


def _render_freeze_ray(path):
    """A three-quarter catalogue view and a crop of the player's view under warm arena light."""
    from mathutils import Quaternion

    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 32
    scene.cycles.adaptive_threshold = 0.025
    scene.cycles.max_bounces = 3
    scene.cycles.use_denoising = True
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.compression = 90
    scene.render.dither_intensity = 0.35
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.world = bpy.data.worlds.new("Preview")
    # Keep the backdrop separate from the ambient colour reflected in the metal.
    tree = scene.world.node_tree
    coords = tree.nodes.new("ShaderNodeTexCoord")
    separate = tree.nodes.new("ShaderNodeSeparateXYZ")
    horizon = tree.nodes.new("ShaderNodeValToRGB")
    path_type = tree.nodes.new("ShaderNodeLightPath")
    mix = tree.nodes.new("ShaderNodeMixRGB")
    coords.location, separate.location = (-1390, 0), (-1180, 0)
    horizon.location, path_type.location, mix.location = (-970, 0), (-900, 460), (-545, 100)
    tree.links.new(coords.outputs["Window"], separate.inputs[0])
    tree.links.new(separate.outputs["Y"], horizon.inputs["Fac"])
    tree.links.new(path_type.outputs["Is Camera Ray"], mix.inputs[0])
    tree.links.new(horizon.outputs[0], mix.inputs[2])
    tree.links.new(mix.outputs[0], tree.nodes["Background"].inputs["Color"])
    horizon.color_ramp.elements.new(0.57)
    low, mid, high = horizon.color_ramp.elements
    horizon.color_ramp.interpolation = "EASE"
    cam = bpy.data.objects.new("Preview", bpy.data.cameras.new("Preview"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.clip_start = 0.01
    aim = Vector((0.14, 0, 0.074))

    def panel(name, location, size, height):
        light = bpy.data.lights.new(name, "AREA")
        light.shape = "RECTANGLE"
        light.size, light.size_y = size, height
        obj = bpy.data.objects.new(name, light)
        scene.collection.objects.link(obj)
        obj.location = location
        obj.rotation_euler = (aim - obj.location).to_track_quat("-Z", "Y").to_euler()
        return light

    key = panel("Key", (-0.42, -0.4, 0.74), 0.7, 0.45)
    fill = panel("Fill", (-0.32, 0.76, 0.25), 0.72, 0.55)
    rim = panel("Rim", (0.77, 0.29, 0.52), 0.28, 0.76)

    scene.render.resolution_x, scene.render.resolution_y = 1152, 768
    mix.inputs[1].default_value = (0.058, 0.077, 0.105, 1)
    low.color, mid.color, high.color = (0.031, 0.049, 0.071, 1), (0.082, 0.11, 0.15, 1), (0.020, 0.028, 0.046, 1)
    key.energy, key.color = 28, (0.90, 0.95, 1.0)
    fill.energy, fill.color = 18, (0.55, 0.73, 1.0)
    rim.energy, rim.color = 38, (1.0, 0.79, 0.60)
    cam.location = (0.87, -1.01, 0.395)
    cam.rotation_euler = (Vector((0.257, 0, 0.074)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = 64
    # The source file opens on the whole weapon. Keep the camera for the warm first-person render.
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            space = area.spaces.active
            space.region_3d.view_location = (0.23, 0, 0.042)
            space.region_3d.view_distance = 0.80
            space.region_3d.view_rotation = cam.rotation_euler.to_quaternion()
            space.overlay.show_extras = False
            space.shading.color_type = "MATERIAL"
            space.shading.show_cavity = True
            space.shading.cavity_type = "SCREEN"
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)

    # Approximate the off-axis projection of freezeray_held.png. Crop a square around
    # the weapon without turning the camera towards it, preserving the foreshortening.
    scene.render.resolution_x = scene.render.resolution_y = 960
    mix.inputs[1].default_value = (0.47, 0.102, 0.030, 1)
    low.color, mid.color, high.color = (0.20, 0.062, 0.03, 1), (0.85, 0.191, 0.030, 1), (0.25, 0.027, 0.011, 1)
    key.energy, key.color = 42, (1.0, 0.31, 0.07)
    fill.energy, fill.color = 23, (1.0, 0.39, 0.13)
    rim.energy, rim.color = 46, (1.0, 0.17, 0.037)
    cam.location = (-0.839, 0.441, 0.186)
    view = Vector((1, -0.084, -0.0056)).to_track_quat("-Z", "Y")
    cam.rotation_euler = (view @ Quaternion((0, 0, 1), -0.0354)).to_euler()
    crop = 468
    cam.data.lens = cam.data.sensor_width * 909 / crop
    cam.data.shift_x, cam.data.shift_y = 330 / crop, -145 / crop
    scene.render.filepath = os.path.splitext(path)[0] + "_FP.png"
    bpy.ops.render.render(write_still=True)
    scene.render.filepath = "//FreezeRay_FP.png"


def _render_gauntlet(obj, path):
    """Catalogue the individual fist. Temporarily stage both hands for the warm arena view."""
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 40
    scene.cycles.adaptive_threshold = 0.022
    scene.cycles.max_bounces = 3
    scene.cycles.use_denoising = True
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.compression = 90
    scene.render.dither_intensity = 0.35
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.world = bpy.data.worlds.new("Foundry")
    tree = scene.world.node_tree
    coords = tree.nodes.new("ShaderNodeTexCoord")
    split = tree.nodes.new("ShaderNodeSeparateXYZ")
    sky = tree.nodes.new("ShaderNodeValToRGB")
    rays = tree.nodes.new("ShaderNodeLightPath")
    mix = tree.nodes.new("ShaderNodeMixRGB")
    coords.location, split.location = (-1400, 0), (-1190, 0)
    sky.location, rays.location, mix.location = (-970, 0), (-920, 430), (-550, 80)
    tree.links.new(coords.outputs["Window"], split.inputs[0])
    tree.links.new(split.outputs["Y"], sky.inputs["Fac"])
    tree.links.new(rays.outputs["Is Camera Ray"], mix.inputs[0])
    tree.links.new(sky.outputs[0], mix.inputs[2])
    tree.links.new(mix.outputs[0], tree.nodes["Background"].inputs["Color"])
    sky.color_ramp.elements.new(0.46)
    sky.color_ramp.interpolation = "EASE"
    low, mid, high = sky.color_ramp.elements

    cam = bpy.data.objects.new("Catalogue", bpy.data.cameras.new("Catalogue"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.clip_start = 0.01

    def panel(name, position, target, size, height, power, colour):
        light = bpy.data.lights.new(name, "AREA")
        light.shape = "RECTANGLE"
        light.size, light.size_y = size, height
        light.energy, light.color = power, colour
        lamp = bpy.data.objects.new(name, light)
        scene.collection.objects.link(lamp)
        lamp.location = position
        lamp.rotation_euler = (Vector(target) - lamp.location).to_track_quat("-Z", "Y").to_euler()
        return lamp

    if obj.name == "Gauntlets":
        # With the camera looking down +X, Blender's +Y appears on the left of the frame.
        other = obj.copy()
        other.data = obj.data.copy()
        _mirror_gauntlet(other.data)
        scene.collection.objects.link(other)
        obj.location, other.location = (0.475, 0.235, -0.094), (0.437, -0.223, -0.125)
        obj.rotation_euler = Euler(tuple(map(math.radians, (15, -35, -12))))
        other.rotation_euler = Euler(tuple(map(math.radians, (-16, -31, 14))))
        scene.render.resolution_x, scene.render.resolution_y = 1600, 900
        cam.rotation_euler = Vector((1, 0, 0)).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = 20.6
        scene.view_settings.exposure = -0.47
        low.color, mid.color, high.color = (0.12, 0.026, 0.012, 1), (0.79, 0.17, 0.032, 1), (0.21, 0.031, 0.012, 1)
        mix.inputs[1].default_value = (0.28, 0.091, 0.047, 1)
        aim = (0.42, 0, -0.1)
        lamps = [
            panel("Furnace", (0.14, 0.18, 0.68), aim, 0.84, 0.4, 32, (1, 0.38, 0.105)),
            panel("Sky", (0.17, -0.07, 0.16), aim, 0.64, 0.065, 5.5, (0.51, 0.67, 1)),
            panel("Rim", (0.98, -0.08, 0.26), aim, 0.81, 0.39, 60, (1, 0.255, 0.045)),
        ]
        scene.render.filepath = os.path.splitext(path)[0] + "_FP.png"
        bpy.ops.render.render(write_still=True)
        for lamp in lamps:
            bpy.data.lights.remove(lamp.data, do_unlink=True)
        bpy.data.meshes.remove(other.data, do_unlink=True)
        obj.location = (0, 0, 0)
        obj.rotation_euler = (0, 0, 0)

    scene.render.resolution_x, scene.render.resolution_y = 1200, 900
    scene.view_settings.exposure = -0.19
    low.color, mid.color, high.color = (0.025, 0.034, 0.055, 1), (0.10, 0.133, 0.18, 1), (0.023, 0.033, 0.049, 1)
    mix.inputs[1].default_value = (0.115, 0.14, 0.18, 1)
    aim = Vector((-0.061, 0, 0))
    panel("Softbox", (-0.03, -0.48, 0.57), aim, 0.48, 0.34, 11.3, (0.9, 0.94, 1))
    panel("Fill", (0.63, 0.2, 0.22), aim, 0.31, 0.47, 9.45, (0.86, 0.91, 1))
    panel("Edge", (-0.41, 0.4, 0.23), aim, 0.54, 0.11, 9.2, (1, 0.56, 0.22))
    panel("Bounce", (-0.23, -0.44, -0.13), aim, 0.36, 0.17, 5.05, (0.42, 0.63, 0.99))
    if obj.name == "Gauntlets":
        view, aim, cam.data.lens = (0.95, -0.76, 0.61), Vector((-0.056, 0, -0.004)), 76
    else:
        view, aim, cam.data.lens = (-0.55, -0.71, 0.85), Vector((-0.095, 0, 0)), 71
    cam.location = aim + Vector(view).normalized() * 0.98
    cam.rotation_euler = (aim - cam.location).to_track_quat("-Z", "Y").to_euler()
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            space = area.spaces.active
            space.region_3d.view_location = aim
            space.region_3d.view_distance = 0.59
            space.region_3d.view_rotation = cam.rotation_euler.to_quaternion()
            space.overlay.show_extras = False
            space.shading.color_type = "MATERIAL"
            space.shading.show_cavity = True
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    scene.render.filepath = "//" + obj.name + ".png"


def render_preview(obj, path):
    if obj.name in ("Gauntlets", "GauntletsLeft"):
        return _render_gauntlet(obj, path)
    if obj.name == "FreezeRay":
        return _render_freeze_ray(path)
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
        if name == "FreezeRay":
            _freeze_ray_finishes()
        w = Weapon(name)
        build(w)
        obj = w.join()
        if name in ("FreezeRay", "Gauntlets", "GauntletsLeft"):
            _freeze_ray_uv(obj.data)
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
