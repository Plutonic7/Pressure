"""
Creates /Game/Pressure/Effects/M_FrostScreen: the frost on a chilled player's own screen (2026-12-22).
A post-process material on that player's first-person camera (APressureCharacter::UpdateFrostScreen); nobody else sees it.

Parameter:
  Reach  how far the frost comes in from each edge, in screen heights (0 = none; FPressureChillRules::MaxFrostReach at full Chill)
It is frozen, so nothing in it moves (no time input): only Reach grows and shrinks it.

Look: inside the frost the view is warped and blurred like iced glass and tinted pale blue, with bright crystal borders;
the inner edge is broken up by a cellular (crystal) pattern instead of a smooth ring. The centre is never touched.

Run with the editor closed:
  UnrealEditor-Cmd.exe Pressure.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
"""
import unreal

DEST = "/Game/Pressure/Effects"
NAME = "M_FrostScreen"

unreal.EditorAssetLibrary.make_directory(DEST)
path = "{}/{}".format(DEST, NAME)
if unreal.EditorAssetLibrary.does_asset_exist(path):
    unreal.EditorAssetLibrary.delete_asset(path)

mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
# After tonemapping: the frost's colour is what you see, and it is not smeared by temporal anti-aliasing jitter.
mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

lib = unreal.MaterialEditingLibrary


def node(cls, x, y, **props):
    n = lib.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def link(a, a_out, b, b_in):
    if not lib.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("could not connect {}.{} -> {}.{}".format(a.get_name(), a_out, b.get_name(), b_in))


def mul(a, b, x, y, a_out="", b_out=""):
    n = node(unreal.MaterialExpressionMultiply, x, y)
    link(a, a_out, n, "A")
    link(b, b_out, n, "B")
    return n


def add(a, b, x, y, a_out="", b_out=""):
    n = node(unreal.MaterialExpressionAdd, x, y)
    link(a, a_out, n, "A")
    link(b, b_out, n, "B")
    return n


reach = node(unreal.MaterialExpressionScalarParameter, -2000, 0, parameter_name="Reach", default_value=0.0)
screen = node(unreal.MaterialExpressionScreenPosition, -2000, -200)
view = node(unreal.MaterialExpressionViewSize, -2000, 300)

# The frost mask and its crystal pattern. Distances are in screen heights, so the frame is equally thick on every side
# whatever the aspect. Out: x = how frosted (0..1), y = crystal border glint, z = the cell value (0..1) used for the warp.
CODE = r"""
float Aspect = ViewSize.x / max(ViewSize.y, 1.0);
float2 P = UV * float2(Aspect, 1.0) * 22.0;
float2 Cell = floor(P);
float2 F = frac(P);
float D1 = 8.0, D2 = 8.0, NearRand = 0.5;
for (int Y = -1; Y <= 1; ++Y)
{
    for (int X = -1; X <= 1; ++X)
    {
        float2 G = float2(X, Y);
        float2 H = frac(sin(float2(dot(Cell + G, float2(127.1, 311.7)), dot(Cell + G, float2(269.5, 183.3)))) * 43758.5453);
        float2 R = G + H - F;
        float D = dot(R, R);
        if (D < D1) { D2 = D1; D1 = D; NearRand = H.x; } else if (D < D2) { D2 = D; }
    }
}
float CellValue = saturate(sqrt(D1));
float Border = sqrt(D2) - sqrt(D1);
float Edge = min(min(UV.x, 1.0 - UV.x) * Aspect, min(UV.y, 1.0 - UV.y));
// Each crystal gets its own depth, so the frost's inner edge steps along straight crystal sides.
float Jagged = (NearRand - 0.5) * Reach * 0.8;
float Mask = saturate((Reach + Jagged - Edge) / 0.012);
float Thick = saturate((Reach - Edge) / max(Reach, 0.001));
float Glint = saturate(1.0 - Border * 12.0) * Mask * Thick * Thick;
return float3(Mask * (0.55 + 0.45 * Thick), Glint, CellValue);
"""
custom = node(unreal.MaterialExpressionCustom, -1500, 0, code=CODE,
              output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description="FrostMask")
inputs = []
for name in ("UV", "Reach", "ViewSize"):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", name)
    inputs.append(ci)
custom.set_editor_property("inputs", inputs)
link(screen, "ViewportUV", custom, "UV")
link(reach, "", custom, "Reach")
link(view, "", custom, "ViewSize")

mask = node(unreal.MaterialExpressionComponentMask, -1250, -100, r=True, g=False, b=False, a=False)
link(custom, "", mask, "")
glint = node(unreal.MaterialExpressionComponentMask, -1250, 50, r=False, g=True, b=False, a=False)
link(custom, "", glint, "")
cell = node(unreal.MaterialExpressionComponentMask, -1250, 200, r=False, g=False, b=True, a=False)
link(custom, "", cell, "")

# Warp: shift the view by the crystal cell, more where the frost is thicker.
centred = add(cell, node(unreal.MaterialExpressionConstant, -1250, 300, r=-0.5), -1050, 250)
warp_amount = mul(centred, mask, -900, 250)
warp = mul(warp_amount, node(unreal.MaterialExpressionConstant2Vector, -900, 380, r=0.014, g=0.010), -750, 250)
warped_uv = add(screen, warp, -600, 150, a_out="ViewportUV")

# Blur: five taps around the warped point, spread with the frost.
spread = mul(mask, node(unreal.MaterialExpressionConstant, -600, 400, r=0.006), -450, 350)
taps = []
for i, (ox, oy) in enumerate([(0.0, 0.0), (1.0, 0.0), (-1.0, 0.0), (0.0, 1.5), (0.0, -1.5)]):
    if ox == 0.0 and oy == 0.0:
        uv = warped_uv
    else:
        step = mul(spread, node(unreal.MaterialExpressionConstant2Vector, -450, 450 + i * 90, r=ox, g=oy), -300, 450 + i * 90)
        uv = add(warped_uv, step, -150, 450 + i * 90)
    tap = node(unreal.MaterialExpressionSceneTexture, 0, i * 160, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    link(uv, "", tap, "UVs")
    taps.append(tap)
total = taps[0]
total_out = "Color"
for i, tap in enumerate(taps[1:]):
    total = add(total, tap, 250, i * 120, a_out=total_out, b_out="Color")
    total_out = ""
blurred = mul(total, node(unreal.MaterialExpressionConstant, 400, 600, r=0.2), 450, 200)
blurred_rgb = node(unreal.MaterialExpressionComponentMask, 600, 200, r=True, g=True, b=True, a=False)
link(blurred, "", blurred_rgb, "")

# The ice: the blurred view, lifted toward pale blue, plus bright crystal borders.
ice_tint = node(unreal.MaterialExpressionConstant3Vector, 600, 350, constant=unreal.LinearColor(0.55, 0.8, 1.0, 1.0))
lifted = node(unreal.MaterialExpressionLinearInterpolate, 800, 250)
link(blurred_rgb, "", lifted, "A")
link(ice_tint, "", lifted, "B")
link(node(unreal.MaterialExpressionConstant, 650, 450, r=0.6), "", lifted, "Alpha")
glint_colour = mul(glint, node(unreal.MaterialExpressionConstant3Vector, 800, 450,
                                constant=unreal.LinearColor(0.25, 0.32, 0.38, 1.0)), 950, 400)
ice = add(lifted, glint_colour, 1100, 300)

# Outside the frost, the untouched view.
clear = node(unreal.MaterialExpressionSceneTexture, 800, -250, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
clear_rgb = node(unreal.MaterialExpressionComponentMask, 1000, -250, r=True, g=True, b=True, a=False)
link(clear, "Color", clear_rgb, "")
final = node(unreal.MaterialExpressionLinearInterpolate, 1300, 0)
link(clear_rgb, "", final, "A")
link(ice, "", final, "B")
link(mask, "", final, "Alpha")
lib.connect_material_property(final, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

lib.recompile_material(mat)
unreal.EditorAssetLibrary.save_asset(path)
unreal.log_warning("Created {} ({} expressions)".format(path, lib.get_num_material_expressions(mat)))
