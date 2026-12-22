"""
Creates /Game/Pressure/Effects/M_Tracer: the glowing streak behind projectiles and bullets (APressureTracer, APressureProjectile).
Additive and unlit; two parameters: Colour (vector) and Opacity (scalar, 0..1) so one material serves every weapon colour and fades out.

Run with the editor closed:
  UnrealEditor-Cmd.exe Pressure.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
"""
import unreal

DEST = "/Game/Pressure/Effects"
NAME = "M_Tracer"

unreal.EditorAssetLibrary.make_directory(DEST)
path = "{}/{}".format(DEST, NAME)
if unreal.EditorAssetLibrary.does_asset_exist(path):
    unreal.EditorAssetLibrary.delete_asset(path)

mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

lib = unreal.MaterialEditingLibrary
colour = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, 0)
colour.set_editor_property("parameter_name", "Colour")
colour.set_editor_property("default_value", unreal.LinearColor(1.0, 0.8, 0.4, 1.0))
opacity = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, 200)
opacity.set_editor_property("parameter_name", "Opacity")
opacity.set_editor_property("default_value", 1.0)
glow = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, 320)
glow.set_editor_property("r", 6.0)
mul = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -350, 100)
lib.connect_material_expressions(colour, "", mul, "A")
lib.connect_material_expressions(opacity, "", mul, "B")
mul2 = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -150, 150)
lib.connect_material_expressions(mul, "", mul2, "A")
lib.connect_material_expressions(glow, "", mul2, "B")
lib.connect_material_property(mul2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

# The lightning gun's bolt draws it instanced (PressureArsenalBeam.cpp); without the flag it falls back to the default material.
mat.set_editor_property("used_with_instanced_static_meshes", True)
lib.recompile_material(mat)
unreal.EditorAssetLibrary.save_asset(path)
unreal.log_warning("Created {}".format(path))
