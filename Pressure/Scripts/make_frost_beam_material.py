"""
Build /Game/Pressure/Effects/M_FrostBeam for both the mist and the white core.
Colour is linear RGB, Opacity controls intensity, and Motion = 0 freezes the streaks.

With the editor closed, run
  UnrealEditor-Cmd.exe Pressure.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
"""
import unreal

DEST = "/Game/Pressure/Effects"
NAME = "M_FrostBeam"

# /Engine/BasicShapes/Cylinder has radius 50 and runs from -50 to +50 along Z.
# Do the transforms at the vertices. XY describes the view ray in the cross-section,
# ZW are distances in world cm from the two ends, even on a stretched instance.
VERTEX = r"""
float2 P = LocalPos.xy / 50.0;
float2 Eye = LocalEye.xy / 50.0;
float Across = P.x * Eye.y - P.y * Eye.x;
float RayLengthSq = dot(Eye, Eye) + 1.0 - 2.0 * dot(Eye, P);
float2 Ends = float2(50.0 + LocalPos.z, 50.0 - LocalPos.z) * length(AxisWS);
return float4(Across, RayLengthSq, Ends);
"""

MIST = r"""
// Distance from the view ray to the axis, in radii. Projecting into the
// cross-section keeps the centre bright even looking almost down the barrel.
float Side = Beam.x * rsqrt(max(Beam.y, 0.0001));
float Feather = saturate(1.0 - Side * Side * 1.025);
float Tip = smoothstep(0.0, 3.5, min(Beam.z, Beam.w));

// Long, faint filaments drift from the muzzle at 18 cm/s. Only their phase moves.
float S = Beam.z - 18.0 * Seconds * saturate(Motion);
float Wave = sin(S * 0.083 + Side * 4.1);
float Strand = 0.5 + 0.5 * sin(Side * 17.0 + Wave * 1.25 + S * 0.038);
float Wisp = Strand * Strand * Strand * (0.5 + 0.5 * sin(S * 0.156 - Side * 5.3));
// Suppress fine lines when the beam is only a few pixels wide.
#if PIXELSHADER
Wisp = lerp(0.15625, Wisp, saturate(1.5 - 5.0 * fwidth(Side) - 0.05 * fwidth(Beam.z)));
#endif
return saturate(Opacity) * Tip * Feather * Feather * (0.74 + 0.26 * Wisp);
"""

assets = unreal.EditorAssetLibrary
lib = unreal.MaterialEditingLibrary
path = DEST + "/" + NAME
assets.make_directory(DEST)
# Made afresh each time: clearing an existing material's nodes crashes the 5.9 commandlet.
if assets.does_asset_exist(path) and not assets.delete_asset(path):
    raise RuntimeError("Cannot replace " + path)
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("used_with_instanced_static_meshes", True)


def node(cls, x, y, **props):
    expr = lib.create_material_expression(mat, cls, x, y)
    for key, value in props.items():
        expr.set_editor_property(key, value)
    return expr


def link(source, dest, pin=""):
    if not lib.connect_material_expressions(source, "", dest, pin):
        raise RuntimeError("Cannot connect {} to {}.{}".format(source.get_name(), dest.get_name(), pin))


def custom(x, y, description, code, output_type, **sources):
    expr = node(unreal.MaterialExpressionCustom, x, y, description=description, code=code, output_type=output_type)
    inputs = []
    for name in sources:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    expr.set_editor_property("inputs", inputs)
    for name, source in sources.items():
        link(source, expr, name)
    return expr


# The component may hold several cylinders. Use each instance's own frame.
local = node(unreal.MaterialExpressionLocalPosition, -1600, 80)
eye = node(unreal.MaterialExpressionTransformPosition, -1600, 260,
           transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
           transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE)
link(node(unreal.MaterialExpressionCameraPositionWS, -1900, 260), eye)
axis = node(unreal.MaterialExpressionTransform, -1600, 440,
            transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
            transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
link(node(unreal.MaterialExpressionConstant3Vector, -1900, 440, constant=unreal.LinearColor(0, 0, 1, 1)), axis)
coords = custom(-1240, 140, "Cylinder distances", VERTEX, unreal.CustomMaterialOutputType.CMOT_FLOAT4,
                LocalPos=local, LocalEye=eye, AxisWS=axis)
beam = node(unreal.MaterialExpressionVertexInterpolator, -950, 140)
link(coords, beam)

seconds = node(unreal.MaterialExpressionTime, -950, 290)
motion = node(unreal.MaterialExpressionScalarParameter, -950, 420, parameter_name="Motion", default_value=1.0)
opacity = node(unreal.MaterialExpressionScalarParameter, -950, 560, parameter_name="Opacity", default_value=1.0)
mist = custom(-560, 200, "Frost mist", MIST, unreal.CustomMaterialOutputType.CMOT_FLOAT1,
              Beam=beam, Seconds=seconds, Motion=motion, Opacity=opacity)
colour = node(unreal.MaterialExpressionVectorParameter, -950, -300, parameter_name="Colour",
              default_value=unreal.LinearColor(0.40, 0.93, 1.0, 1.0))
glow = node(unreal.MaterialExpressionMultiply, -520, -160)
link(colour, glow, "A")
link(node(unreal.MaterialExpressionConstant, -800, -60, r=5.0), glow, "B")
for expr, prop in ((glow, unreal.MaterialProperty.MP_EMISSIVE_COLOR), (mist, unreal.MaterialProperty.MP_OPACITY)):
    if not lib.connect_material_property(expr, "", prop):
        raise RuntimeError("Cannot connect {} on {}".format(prop, path))

lib.recompile_material(mat)
if not assets.save_loaded_asset(mat, False):
    raise RuntimeError("Failed to save " + path)
unreal.log_warning("Created " + path)
