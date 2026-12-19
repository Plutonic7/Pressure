"""Makes the blood assets under /Game/Pressure/Blood: a 64 px pixel-art splat, M_BloodDecal and M_Blood.

Run:  UnrealEditor-Cmd.exe Pressure.uproject -run=pythonscript -script=<this file>
"""
import math
import os
import random
import struct
import tempfile
import zlib

import unreal

DEST = "/Game/Pressure/Blood"
SIZE = 64
GOLD = (0xD4, 0x9A, 0x1C)  # gold blood (Declan 2026-12-19), was red (0x5A, 0x0B, 0x06)


def splat_alpha():
    random.seed(7)  # same splat every run
    blobs = [(32, 32, 15)]
    for _ in range(26):
        angle, far = random.uniform(0, math.tau), random.uniform(10, 27)
        blobs.append((32 + far * math.cos(angle), 32 + far * math.sin(angle), random.uniform(1.5, 6)))
    return [[255 if any((x - bx) ** 2 + (y - by) ** 2 <= r * r for bx, by, r in blobs) else 0
             for x in range(SIZE)] for y in range(SIZE)]


def write_png(path):
    rows = b"".join(b"\x00" + b"".join(bytes(GOLD) + bytes([a]) for a in row) for row in splat_alpha())

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


assets = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

png = os.path.join(tempfile.gettempdir(), "T_BloodSplat.png")
write_png(png)
task = unreal.AssetImportTask()
for key, value in (("filename", png), ("destination_path", DEST), ("automated", True), ("replace_existing", True), ("save", False)):
    task.set_editor_property(key, value)
assets.import_asset_tasks([task])
texture = unreal.load_asset(DEST + "/T_BloodSplat")
assert texture, "texture import failed"
texture.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
unreal.EditorAssetLibrary.save_loaded_asset(texture, False)


def material(name):
    path = DEST + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    made = assets.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    assert made, name
    return made


decal = material("M_BloodDecal")
# With Substrate on, a deferred decal can't be plain Translucent (UE 5.9): use premultiplied alpha, so the colour is
# multiplied by the splat's alpha and nothing is added outside it.
decal.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
decal.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)  # after the blend mode, so it never compiles as an opaque decal
sample = mel.create_material_expression(decal, unreal.MaterialExpressionTextureSample, -400, 0)
sample.set_editor_property("texture", texture)
premul = mel.create_material_expression(decal, unreal.MaterialExpressionMultiply, -200, 0)
assert mel.connect_material_expressions(sample, "RGB", premul, "A")
assert mel.connect_material_expressions(sample, "A", premul, "B")
assert mel.connect_material_property(premul, "", unreal.MaterialProperty.MP_BASE_COLOR)
assert mel.connect_material_property(sample, "A", unreal.MaterialProperty.MP_OPACITY)
mel.recompile_material(decal)
unreal.EditorAssetLibrary.save_loaded_asset(decal, False)

drop = material("M_Blood")
drop.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
drop.set_editor_property("used_with_instanced_static_meshes", True)
color = mel.create_material_expression(drop, unreal.MaterialExpressionConstant3Vector, -300, 0)
color.set_editor_property("constant", unreal.LinearColor(0.55, 0.3, 0.03, 1.0))  # gold drops (were red 0.1, 0.003, 0.002)
assert mel.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(drop)
unreal.EditorAssetLibrary.save_loaded_asset(drop, False)

for name in ("T_BloodSplat", "M_BloodDecal", "M_Blood"):
    assert unreal.EditorAssetLibrary.does_asset_exist(DEST + "/" + name), name
unreal.log("BLOOD: done")
