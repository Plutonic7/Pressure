"""Export the same full-height set and a clean traversal mesh. Run in background Blender.

All plan coordinates are in metres with Y increasing south. A separate collision
mesh lets the player slide along a continuous wall over ornamental letter slots.
"""
import json
import sys
from pathlib import Path
from types import SimpleNamespace

import bpy

ROOT = Path(__file__).resolve().parent
OUT = ROOT.parents[1] / "Saved" / "ArenaStudies"
sys.path.insert(0, str(ROOT))
from arena_model import Model, decorate, join, sub, unit, mul, add, lane, box

OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
materials = {}
catalogue = {}


def physical_shell(a):
    skin = Model(a)
    skin.batch("Collision", "Shell")
    skin.prism(a.ring, -0.4, 0)
    for p, q in join(a.ring):
        along = unit(sub(q, p))
        offset = mul((along[1], -along[0]), 0.25)
        x = add(add(p, offset), mul(along, -0.23))
        y = add(add(q, offset), mul(along, 0.23))
        skin.prism(lane(x, y, 0.5), -0.3, 17.5)
    for o in a.parts:
        if o["k"] == "gate":
            continue
        if o["k"] == "ramp":
            # Slopes have a flush toe and a single planar upper face.
            skin.prism(o["p"], -0.05, [0.0, o["h"], o["h"], 0.0])
        else:
            skin.prism(o["p"], o["b"], o["h"])
    # The underside stops players escaping over the outer wall with a grapple.
    skin.prism(box(a.width / 2, a.depth / 2, a.width + 2, a.depth + 2), 17.6, 17.9)
    return skin


def write_mesh(name, model, visible):
    points, faces, colors = [], [], []
    for (group, label, state), (vs, fs, cs) in model.data.items():
        if state not in visible:
            continue
        base = len(points)
        points.extend(vs)
        faces.extend(tuple(base + i for i in reversed(face)) for face in fs)
        colors.extend(cs)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([(x, -y, z) for x, y, z in points], [], faces)
    mesh.update()
    assert not mesh.validate(), name
    # Material slots stay named. No FBX textures, smoothing groups or physics imports.
    slots = list(dict.fromkeys(colors))
    ids = {c: i for i, c in enumerate(slots)}
    for k in slots:
        if k not in materials:
            materials[k] = bpy.data.materials.new(k)
        mesh.materials.append(materials[k])
    mesh.polygons.foreach_set("material_index", [ids[c] for c in colors])
    uv = mesh.uv_layers.new()
    coords = []
    for poly in mesh.polygons:
        nx, ny, nz = (abs(c) for c in poly.normal)
        for idx in poly.vertices:
            x, y, z = points[idx]
            coords.extend((x, y) if nz > max(nx, ny) else ((x, z) if ny > nx else (y, z)))
    uv.data.foreach_set("uv", coords)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    obj.modifiers.new("Export triangles", "TRIANGULATE")
    bpy.context.view_layer.update()
    bpy.ops.export_scene.fbx(
        filepath=str(OUT / (name + ".fbx")), use_selection=True, axis_forward="X", axis_up="Z",
        apply_scale_options="FBX_SCALE_UNITS", bake_space_transform=True, mesh_smooth_type="FACE",
        use_custom_props=False, bake_anim=False,
    )
    obj.select_set(False)
    return {"bounds": [[min(c), max(c)] for c in zip(*points)], "slots": slots}


def build(stem, code):
    a = SimpleNamespace(**json.loads((ROOT / (stem + ".json")).read_text(encoding="utf-8")))
    scenery = decorate(Model(a).build())
    # A high paneled ceiling hides the edge of the set. Work lights hang above play.
    scenery.batch("Rig", "Roof")
    mid = (a.width * 0.5, a.depth * 0.5)
    scenery.cub((*mid, 17.77), a.width + 3, a.depth + 3, .3, "Shadow")
    for x in range(3, int(a.width), 6):
        scenery.cub((x, mid[1], 17.33), .36, a.depth + 1, .59, "Black")
        scenery.cub((x, mid[1], 17.02), .07, a.depth + 1, .05, "Brass")
    for y in range(3, int(a.depth), 6):
        scenery.cub((mid[0], y, 17.17), a.width + 1, .34, .43, "Metal")
        for x in range(6, int(a.width), 12):
            scenery.cub((x, y, 16.86), 3.65, .25, .10, "Butter")
    for p, q in join(a.ring):
        scenery.prism(lane(p, q, .52), 15, 17.72, "Shadow")
    # On the floor, the real weapon and pad actors sit above the inlaid markings.
    x, y, z = a.objective
    scenery.rod((x, y, z + .03), (x, y, z + .12), 1.02, "Black", 16)
    scenery.hoop((x, y, z + .13), .93, .06, "Butter")
    models = {
        "Hall": write_mesh("SM_" + code + "_Hall", scenery, {"both", "full"}),
        "Collision": write_mesh("SM_" + code + "_Collision", physical_shell(a), {"both"}),
    }
    # The two shutters have a shared local pivot at the threshold centre.
    if a.sigil == "mask":
        for gate in (o for o in a.parts if o["k"] == "gate"):
            offset = tuple(sum(c) / len(c) for c in zip(*gate["p"]))
            flat = Model(a)
            flat.part(0, gate)
            for vs, _, _ in flat.data.values():
                vs[:] = [(u - offset[0], v - offset[1], w) for u, v, w in vs]
            models["Shutter"] = write_mesh("SM_" + code + "_Shutter", flat, {"state0", "state1"})
            break
    catalogue[code] = {"slug": stem, "meshes": models, "palette": scenery.pal}


for slug, key in [("dead-letter", "DL"), ("nightbloom", "NB"), ("false-front", "FF")]:
    build(slug, key)
(OUT / "catalogue.json").write_text(json.dumps(catalogue, indent=2), encoding="utf-8")
