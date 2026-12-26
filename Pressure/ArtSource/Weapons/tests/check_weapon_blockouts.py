"""Checks the rough weapon blockout .blend files. Run inside Blender:
  blender -b --factory-startup --python Pressure/ArtSource/Weapons/tests/check_weapon_blockouts.py
Set PRESSURE_BLOCKOUT_ONLY=FreezeRay to check just the projector. It has four materials and a second, warm-lit preview.
Use PRESSURE_BLOCKOUT_ONLY=Gauntlets,GauntletsLeft to check both fists, their three finishes and the mirror.
Other blockouts have at most two flat materials. Every weapon and part needs one named mesh, no image textures, a preview and an FBX.
"""
import math
import os
import sys

import bpy
from mathutils import Euler, Vector

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
# Every EPressureWeapon (Source/Pressure/Weapons/PressureArsenal.h) except the Grapple, which has its own build.
WEAPONS = ["AssaultRifle", "HandCannon", "Shotgun", "SuperShotgun", "Nailgun", "RocketArm", "Railcannon", "Knives", "ChainWhip",
           "FlameArm", "Axe", "Coin", "Greatsword", "Shoto", "LightningGun", "GrenadeLauncher", "StakeGun", "ReactorOrb", "TrickCleaver",
           "SniperRifle", "SawedOff", "BoneDie", "ChainHook", "ChainHookHead", "MachineGun", "FreezeRay", "Gauntlets"]
PARTS = {"ChainWhip": ["KusaHandle", "KusaSickle", "KusaBall", "KusaLink", "KusaLinkGold"],
         "Shoto": ["ShotoSheath"], "GrenadeLauncher": ["GrenadeShell"], "StakeGun": ["Stake"],
         "ReactorOrb": ["ReactorCore"], "TrickCleaver": ["TrickCleaverLong"], "Gauntlets": ["GauntletsLeft"]}


def check_freeze_ray(obj):
    errors = []
    mesh = obj.data
    tris = sum(len(face.vertices) - 2 for face in mesh.polygons)
    if tris > 8000:
        errors.append("FreezeRay: {} triangles (max 8000)".format(tris))
    slots = [mat.name if mat else "" for mat in mesh.materials]
    if (len(slots) != 4 or set(slots) != {"body", "trim", "glass", "frost"}
            or {face.material_index for face in mesh.polygons} != set(range(4))):
        errors.append("FreezeRay: expected four used importer slots, got {}".format(slots))
    if obj.location.length > 1e-6 or any(abs(a) > 1e-6 for a in obj.rotation_euler) or (obj.scale - Vector((1, 1, 1))).length > 1e-6:
        errors.append("FreezeRay: grip origin and axes must be unchanged")
    if abs(obj.dimensions.x - 0.6141) > 0.02 or abs(obj.dimensions.z - 0.3457) > 0.02:
        errors.append("FreezeRay: length or height changed by more than 2 cm")

    # Check the actual surfaces used by the hand poses and beam, in Blender metres.
    lean = Euler((0, math.radians(16), 0)).to_matrix()
    grip = Vector((-0.018, 0, -0.062))
    corners = [grip + lean @ Vector((x, y, z)) for x in (-0.028, 0.028) for y in (-0.024, 0.024) for z in (-0.074, 0.074)]
    if not all(any((v.co - corner).length < 1e-5 for v in mesh.vertices) for corner in corners):
        errors.append("FreezeRay: pistol grip moved or changed shape")
    hit, point, _, _ = obj.ray_cast((0.26, 0, -0.08), (0, 0, 1))
    if not hit or abs(point.z + 0.03) > 1e-5:
        errors.append("FreezeRay: support palm should meet the underside at (26, 0, -3) cm")
    hit, point, _, face = obj.ray_cast((0.60, 0, 0.07), (-1, 0, 0))
    if not hit or abs(point.x - 0.4245) > 1e-5 or "frost" not in slots or mesh.polygons[face].material_index != slots.index("frost"):
        errors.append("FreezeRay: expected an unobstructed frost lens at (42.45, 0, 7) cm")
    return errors


def check_freeze_ray_fbx(path, tris):
    # The importer uses this triangulated mesh. Check it in a clean scene so its slot names get no .001 suffixes.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=path)
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    if len(meshes) != 1 or meshes[0].name != "FreezeRay":
        return ["FreezeRay FBX: expected one named mesh"]
    obj = meshes[0]
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    # Blender reimports the FBX axis conversion as a rotation on the object. Test the resulting world geometry.
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    bpy.context.view_layer.update()
    errors = ["FBX " + error for error in check_freeze_ray(obj)]
    mesh = obj.data
    if len(mesh.polygons) != tris or any(len(p.vertices) != 3 for p in mesh.polygons):
        errors.append("FreezeRay FBX: triangle count differs from the source")
    elif not mesh.uv_layers.active:
        errors.append("FreezeRay FBX: missing UVs")
    else:
        mesh.calc_tangents()
        if any(loop.tangent.length < 0.9 for loop in mesh.loops):
            errors.append("FreezeRay FBX: degenerate tangents")
    return errors


def gauntlet_surface(obj, indices):
    # Canonical oriented triangles. FBX may reorder vertices, faces and material slots.
    mesh = obj.data
    faces = set()
    for triangle in mesh.loop_triangles:
        corners = tuple(indices[i] for i in triangle.vertices)
        if obj.name == "GauntletsLeft":
            corners = corners[::-1]
        key = min(corners, corners[1:] + corners[:1], corners[2:] + corners[:2])
        faces.add((key, mesh.materials[triangle.material_index].name))
    return faces


def check_gauntlet(obj, reference):
    import bmesh
    from mathutils.kdtree import KDTree

    mesh = obj.data
    name = obj.name
    errors = []
    side = -1 if name == "GauntletsLeft" else 1
    slots = [mat.name if mat else "" for mat in mesh.materials]
    if len(slots) != 3 or set(slots) != {"body", "trim", "ember"} or {p.material_index for p in mesh.polygons} != {0, 1, 2}:
        return [name + ": expected three used slots (body, trim, ember), got " + str(slots)]
    if obj.location.length > 1e-6 or any(abs(a) > 1e-6 for a in obj.rotation_euler) or (obj.scale - Vector((1, 1, 1))).length > 1e-6:
        errors.append(name + ": expected fist centre at zero, unapplied transforms found")
    if (abs(obj.dimensions.y - 0.20) > 0.01 or abs(obj.dimensions.z - 0.17) > 0.01
            or abs(obj.bound_box[0][0] + 0.28) > 0.005 or abs(obj.bound_box[6][0] - 0.11) > 0.005):
        errors.append(name + ": check fist width, height, reach and cuff length")
    hit, point, _, _ = obj.ray_cast((0.15, -side * 0.04, -0.032), (-1, 0, 0))
    if not hit or point.x < 0.103:
        errors.append(name + ": thumb should fold over the inner two fingers")
    # Check all the way to the wrist. A panel anchored too deeply can obstruct an otherwise open sleeve.
    for i in range(32):
        a = i * math.tau / 32
        hit, point, _, _ = obj.ray_cast((-0.3, 0.055 * math.sin(a), 0.055 * math.cos(a)), (1, 0, 0))
        if not hit or point.x < -0.075:
            errors.append(name + ": 11 cm forearm must fit through the cuff to the closed palm")
            break
    hit, point, _, _ = obj.ray_cast((-0.3, 0, 0), (1, 0, 0))
    if not hit or abs(point.x + 0.07) > 0.005:
        errors.append(name + ": wrist should start at X = -7 cm")

    tris = len(mesh.loop_triangles)
    if tris > 6000 or len(mesh.polygons) != tris or any(t.area < 1e-11 for t in mesh.loop_triangles):
        errors.append("{}: expected at most 6000 nondegenerate triangles, got {}".format(name, tris))
    if not mesh.uv_layers.active:
        errors.append(name + ": missing UVs")
    elif len(mesh.polygons) == tris:
        mesh.calc_tangents()
        if any(loop.tangent.length < 0.9 for loop in mesh.loops):
            errors.append(name + ": degenerate tangents")
    bm = bmesh.new()
    bm.from_mesh(mesh)
    if any(not edge.is_contiguous for edge in bm.edges):
        errors.append(name + ": open edge or inconsistent winding")
    # Check each rivet and plate separately. A positive total volume can hide a single reversed shell.
    for start in bm.faces:
        if start.tag:
            continue
        todo = [start]
        volume = 0
        while todo:
            face = todo.pop()
            if not face.tag:
                face.tag = True
                volume += face.calc_area() * face.normal.dot(face.verts[0].co)
                todo.extend(other for edge in face.edges for other in edge.link_faces if not other.tag)
        if volume <= 0:
            errors.append(name + ": inside-out shell")
            break
    bm.free()

    # Compare both saves and both exports against the first source mesh, undoing the left-hand reflection.
    points = [(v.co.x, side * v.co.y, v.co.z) for v in mesh.vertices]
    if not reference:
        tree = KDTree(len(points))
        for i, point in enumerate(points):
            tree.insert(point, i)
        tree.balance()
        reference["tree"] = tree
        reference["surface"] = gauntlet_surface(obj, range(len(points)))
    else:
        matches = [reference["tree"].find(p) for p in points]
        if (any(distance > 1e-5 for _, _, distance in matches)
                or gauntlet_surface(obj, [i for _, i, _ in matches]) != reference["surface"]
                or tris != len(reference["surface"])):
            errors.append(name + ": triangles, winding or materials differ from the source fist")
    return errors


def check_gauntlet_fbx(path, name, reference):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=path)
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    if len(meshes) != 1 or meshes[0].name != name:
        return [name + " FBX: expected one named mesh"]
    bpy.context.view_layer.objects.active = meshes[0]
    meshes[0].select_set(True)
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    bpy.context.view_layer.update()
    return ["FBX " + error for error in check_gauntlet(meshes[0], reference)]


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
    if name == "FreezeRay":
        errors.extend(check_freeze_ray(meshes[0]))
        if not os.path.isfile(os.path.join(folder, "FreezeRay_FP.png")):
            errors.append("FreezeRay: missing warm first-person preview")
        for mat in bpy.data.materials:
            shader = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
            if not shader or (shader.inputs["Emission Strength"].default_value > 0) != (mat.name in ("glass", "frost")):
                errors.append("FreezeRay: unexpected emission on " + mat.name)
    elif name in ("Gauntlets", "GauntletsLeft"):
        errors.extend(check_gauntlet(meshes[0], gauntlet_reference))
        if name == "Gauntlets" and not os.path.isfile(os.path.join(folder, "Gauntlets_FP.png")):
            errors.append("Gauntlets: missing paired first-person preview")
        for mat in bpy.data.materials:
            shader = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
            if not shader or (shader.inputs["Emission Strength"].default_value > 0) != (mat.name == "ember"):
                errors.append(name + ": unexpected emission on " + mat.name)
    elif len(bpy.data.materials) > 2:
        errors.append("{}: {} materials (max 2)".format(name, len(bpy.data.materials)))
    if len(bpy.data.images) > 0:
        errors.append("{}: has image textures".format(name))
    if not os.path.isfile(os.path.join(folder, name + ".png")):
        errors.append("{}: missing preview png".format(name))
    fbx = os.path.join(folder, "SM_%s_Rough.fbx" % name)
    if not os.path.isfile(fbx):
        errors.append("{}: missing FBX".format(name))
    elif name == "FreezeRay":
        errors.extend(check_freeze_ray_fbx(fbx, len(meshes[0].data.loop_triangles)))
    elif name in ("Gauntlets", "GauntletsLeft"):
        errors.extend(check_gauntlet_fbx(fbx, name, gauntlet_reference))
    return errors


failures = []
gauntlet_reference = {}
only = {s for s in os.environ.get("PRESSURE_BLOCKOUT_ONLY", "").split(",") if s}
for weapon in WEAPONS:
    for name in [weapon] + PARTS.get(weapon, []):
        if only and name not in only:
            continue
        problems = check(name, None if name == weapon else weapon)
        failures += problems
        print("PASS" if not problems else "FAIL", name, "; ".join(problems))
unknown = only.difference(WEAPONS, *PARTS.values())
if unknown:
    print("FAIL unknown blockouts", sorted(unknown))
sys.exit(1 if failures or unknown else 0)
