"""
Build /Game/Pressure/Effects/M_IcePatch for a flat, 150 cm wide patch on a floor or wall.
Opacity controls the area covered by whole crystals. Reach0..3 cut it off where the floor ends. The pattern is frozen in the
world, along AxisA and AxisB: world X and Y on floors, along the wall and up it on walls (FPressureIceRules::Axes).

With the editor closed, run
  UnrealEditor-Cmd.exe Pressure.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
"""
import unreal

DEST = "/Game/Pressure/Effects"
NAME = "M_IcePatch"

# RGB is identical on every disc at a given world point. Only the binary coverage
# in A depends on the patch, so a fading neighbour can't leave a ring on fresh ice.
CODE = r"""
// Stagger the rows and jitter the crystal centres. Bounding the jitter lets
// us check just the two bracketing sites in each of the two nearest rows.
const float Pitch = 11.5;
float2 WorldXY = float2(dot(World, AxisA.xyz), dot(World, AxisB.xyz));
float2 Middle = float2(dot(Centre, AxisA.xyz), dot(Centre, AxisB.xyz));
float2 P = WorldXY / Pitch;
float D1 = 8.0, D2 = 8.0, Tint = 0.0;
float2 Nearest = 0.0;
[unroll]
for (int I = 0; I < 4; ++I)
{
    float Row = floor(P.y) + (I >> 1);
    float Shift = frac(0.5 * Row);
    float2 Site = float2(floor(P.x - Shift) + (I & 1), Row);
    uint2 ID = asuint(int2(Site));
    uint H = ID.x * 0x9e3779b9u + ID.y * 0x85ebca6bu + 0x165667b1u;
    H = (H ^ (H >> 16)) * 0x7feb352du;
    H ^= H >> 15;
    float2 Jitter = (float2(H & 255u, (H >> 8) & 255u) / 255.0 - 0.5) * 0.45;
    Site += float2(Shift, 0.0) + Jitter;
    float2 R = Site - P;
    float D = dot(R, R);
    D2 = min(D2, max(D1, D));
    Nearest = D < D1 ? Site : Nearest;
    Tint = D < D1 ? float(H >> 24) / 255.0 : Tint;
    D1 = min(D1, D);
}

// A thin white fracture and a wider, blue bevel. Fade just the fine detail
// when multiple cells fit in one pixel at a grazing angle.
float Gap = D2 - D1;
float Footprint = 0.0;
#if PIXELSHADER
Footprint = max(fwidth(P.x), fwidth(P.y));
#endif
float Detail = saturate(1.25 - Footprint * 1.5);
float Width = max(0.084, Footprint);
float Fracture = saturate(1.0 - Gap / Width) * (0.084 / Width);
float Facet = 0.42 + Detail * (0.52 * (Tint - 0.5) + dot(Nearest - P, float2(0.22, 0.32)));
float3 Ice = lerp(float3(0.13, 0.38, 0.64), float3(0.48, 0.83, 1.10), saturate(Facet));
Ice += Detail * (float3(0.10, 0.14, 0.16) * saturate(1.0 - Gap * 3.5)
               + float3(0.57, 0.64, 0.70) * Fracture);

// Test each crystal's centre, so the silhouette follows its straight sides.
// Leave a few cm for the tips before the mesh cuts them off at 75 cm.
float2 Seed = Nearest * Pitch - Middle;
float Covered = dot(Seed, Seed) < (72.0 * 72.0) * saturate(Opacity) ? 1.0 : 0.0;

// Stop where the floor does: a straight line between the ends of the two spokes
// either side of this pixel (FPressureIceRules::HasFloor, the same shape).
float Ends[16] = { Reach0.x, Reach0.y, Reach0.z, Reach0.w, Reach1.x, Reach1.y, Reach1.z, Reach1.w,
                   Reach2.x, Reach2.y, Reach2.z, Reach2.w, Reach3.x, Reach3.y, Reach3.z, Reach3.w };
float2 Off = WorldXY - Middle;
uint Spoke = uint(floor(frac(atan2(Off.y, Off.x) / 6.2831853 + 1.0) * 16.0)) & 15u;
float2 DirA, DirB;
sincos(6.2831853 * Spoke / 16.0, DirA.y, DirA.x);
sincos(6.2831853 * (Spoke + 1u) / 16.0, DirB.y, DirB.x);
float2 EndA = DirA * Ends[Spoke];
float2 Side = DirB * Ends[(Spoke + 1u) & 15u] - EndA;
float2 In = Off - EndA;
Covered *= Side.x * In.y - Side.y * In.x > 0.0 ? 1.0 : 0.0;
return float4(Ice, Covered);
"""

assets = unreal.EditorAssetLibrary
lib = unreal.MaterialEditingLibrary
path = DEST + "/" + NAME
assets.make_directory(DEST)
# Made afresh each time: clearing an existing material's nodes crashes the 5.9 commandlet.
if assets.does_asset_exist(path) and not assets.delete_asset(path):
    raise RuntimeError("Cannot replace " + path)
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("opacity_mask_clip_value", 0.5)


def node(cls, x, y, **props):
    expr = lib.create_material_expression(mat, cls, x, y)
    for key, value in props.items():
        expr.set_editor_property(key, value)
    return expr


def link(source, output, dest, pin):
    if not lib.connect_material_expressions(source, output, dest, pin):
        raise RuntimeError("Cannot connect {} to {}.{}".format(source.get_name(), dest.get_name(), pin))


ice = node(unreal.MaterialExpressionCustom, -540, 0, description="Ice crystals", code=CODE,
           output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4)
inputs = []
for name in ("World", "Centre", "AxisA", "AxisB", "Opacity", "Reach0", "Reach1", "Reach2", "Reach3"):
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    inputs.append(entry)
ice.set_editor_property("inputs", inputs)
link(node(unreal.MaterialExpressionWorldPosition, -900, -180), "", ice, "World")
link(node(unreal.MaterialExpressionObjectPositionWS, -900, 0), "", ice, "Centre")
link(node(unreal.MaterialExpressionScalarParameter, -900, 160, parameter_name="Opacity", default_value=1.0),
     "", ice, "Opacity")
for i, name in enumerate(("AxisA", "AxisB")):
    link(node(unreal.MaterialExpressionVectorParameter, -1200, 200 * i, parameter_name=name,
              default_value=unreal.LinearColor(1 - i, i, 0, 0)), "RGBA", ice, name)
# How far the floor goes along each of 16 directions, in cm. The default is past the disc's edge: no cut.
for i in range(4):
    link(node(unreal.MaterialExpressionVectorParameter, -900, 320 + 200 * i, parameter_name="Reach{}".format(i),
              default_value=unreal.LinearColor(100, 100, 100, 100)), "RGBA", ice, "Reach{}".format(i))

for prop, rgb in ((unreal.MaterialProperty.MP_EMISSIVE_COLOR, True), (unreal.MaterialProperty.MP_OPACITY_MASK, False)):
    mask = node(unreal.MaterialExpressionComponentMask, -240, 0 if rgb else 160, r=rgb, g=rgb, b=rgb, a=not rgb)
    link(ice, "", mask, "")
    if not lib.connect_material_property(mask, "", prop):
        raise RuntimeError("Cannot connect {} on {}".format(prop, path))

lib.recompile_material(mat)
if not assets.save_loaded_asset(mat, False):
    raise RuntimeError("Failed to save " + path)
unreal.log_warning("Created " + path)
