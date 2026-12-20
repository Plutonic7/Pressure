"""Import the combo meter sheets from ArtSource/UI/combo/export.cjs and build its two canvas materials.

Run with -run=pythonscript -script=<this file> -RenderOffscreen -AllowCommandletRendering.
"""
import os
import unreal

source = os.path.join(unreal.Paths.project_dir(), "ArtSource", "UI", "combo")
dest = "/Game/Pressure/UI/Combo"
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary

for name in ["T_ComboSteel", "T_ComboCore", "T_ComboWords", "T_ComboParts"] + ["T_ComboGlass%d" % i for i in range(7)]:
    task = unreal.AssetImportTask()
    task.filename = os.path.abspath(os.path.join(source, name + ".png"))
    task.destination_path = dest
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    tools.import_asset_tasks([task])
    tex = unreal.load_asset(dest + "/" + name)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    # The letters and titles are drawn at half size or less at 1080p, so they need mips. The glass is drawn one to one.
    mips = "Glass" not in name
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE if mips
                            else unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("srgb", True)
    if not unreal.EditorAssetLibrary.save_loaded_asset(tex, False):
        raise RuntimeError("Failed to save " + name)
    unreal.log_warning("COMBO imported {} {}x{}".format(name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))

# Both materials blend in display space, like the canvas prototype they come from, so nothing converts back at the end.
LETTER = """
float4 s = Texture2DSample(Steel, SteelSampler, UV), k = Texture2DSample(Core, CoreSampler, UV);
s.rgb = pow(max(s.rgb, 0), 1 / 2.2); k.rgb = pow(max(k.rgb, 0), 1 / 2.2);
float2 p = float2(UV.x * 2048, frac(UV.y * 2) * 512);
// The metal is lit up to Fill. Between Fill and Bar it has cooled: charge earned, time lost.
float d = p.y - (451 - 398 * Fill) - lerp(1.25, 2.6, Hot) * (sin(p.x * .046 + Phase * 2) + .45 * sin(p.x * .1 - Phase));
float lit = saturate(d + .5);
float3 cool = lerp(k.rgb, lerp(float3(.25, .004, .05), float3(.21, .01, .075), Hot), .85);
float sheen = pow(.5 + .5 * sin((p.y + p.x * .46) * .105 - Phase * 2), 8);
float3 heat = k.rgb * (1 + .14 * Hot) + sheen * lerp(.08, .2, Hot) * float3(1, .9, .6);
heat = lerp(heat, lerp(float3(1, .35, .2), float3(1, .95, .66), Hot), .5 * saturate(1 - d / 36));
k.rgb = lerp(cool, heat, lit);
k.a *= lerp(.48, 1, lit);
k.rgb = lerp(k.rgb, lerp(float3(1, .81, .58), float3(1, .99, .88), Hot), exp(-d * d / 6));
k.a *= step(448 - 398 * Bar, p.y) * step(.001, Fill);
float3 c = lerp(s.rgb, k.rgb, k.a);
c += .35 * saturate(1 - abs(p.x + p.y * .3 - Glint) / 56);
c = lerp(c, float3(.008, .08, .16), Dim);
// Flying pieces carry their corners in the vertex colour, which draws a bright seam along two of their edges.
float third = 1 - Ink.r - Ink.g;
c = lerp(c, float3(.96, .98, 1), Edge * (1 - smoothstep(.05, .11, third)));
c = lerp(c, float3(.73, .87, .95), Edge * .8 * (1 - smoothstep(.03, .07, Ink.r)));
return float4(c, max(s.a, k.a) * Ink.a);
"""
GLASS = """
float2 p = UV * float2(840, 720) - float2(420, 360);
float2 at = UV;
at.x += Wobble * sin(Phase * 3 + p.y * .077) * smoothstep(55, 80, abs(p.x)) / 840;
float4 s = Texture2DSample(Panel, PanelSampler, at);
s.rgb = pow(max(s.rgb, 0), 1 / 2.2);
// A glow that runs outwards along the red cracks of the A.
float ring = saturate(1 - abs(Pulse - length(p)) / 58);
s.rgb = lerp(s.rgb, float3(1, .95, .75), .8 * ring * ring * saturate(3 * (s.r - max(s.g, s.b))));
s.rgb = lerp(s.rgb, float3(.96, .98, 1), Flash);
return float4(s.rgb, s.a * Ink.a);
"""


def build(name, code, textures, scalars):
    path = dest + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        lib.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(name, dest, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    body = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, -500, 0)
    body.set_editor_property("code", code.strip())
    body.set_editor_property("description", name)
    body.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    names = ["UV", "Ink"] + list(textures) + list(scalars)
    pins = []
    for pin in names:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", pin)
        pins.append(entry)
    body.set_editor_property("inputs", pins)

    def wire(expr, output, pin):
        if not lib.connect_material_expressions(expr, output, body, pin):
            raise RuntimeError("Cannot connect " + pin + " in " + name)

    wire(lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, -200), "", "UV")
    ink = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1100, -80)
    join = lib.create_material_expression(mat, unreal.MaterialExpressionAppendVector, -900, -80)
    lib.connect_material_expressions(ink, "", join, "A")
    lib.connect_material_expressions(ink, "A", join, "B")
    wire(join, "", "Ink")
    y = 60
    for pin, texture in textures.items():
        expr = lib.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -900, y)
        expr.set_editor_property("parameter_name", pin)
        expr.set_editor_property("texture", unreal.load_asset(dest + "/" + texture))
        wire(expr, "", pin)
        y += 160
    for pin, value in scalars.items():
        expr = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
        expr.set_editor_property("parameter_name", pin)
        expr.set_editor_property("default_value", value)
        wire(expr, "", pin)
        y += 90
    for prop, channels in ((unreal.MaterialProperty.MP_EMISSIVE_COLOR, "rgb"), (unreal.MaterialProperty.MP_OPACITY, "a")):
        mask = lib.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -200, 0 if "r" in channels else 160)
        for channel in "rgba":
            mask.set_editor_property(channel, channel in channels)
        lib.connect_material_expressions(body, "", mask, "")
        if not lib.connect_material_property(mask, "", prop):
            raise RuntimeError("No output in " + name)
    lib.recompile_material(mat)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mat, False):
        raise RuntimeError("Failed to save " + name)
    unreal.log_warning("COMBO built " + name)


build("M_ComboLetter", LETTER, {"Steel": "T_ComboSteel", "Core": "T_ComboCore"},
      {"Fill": 1.0, "Bar": 1.0, "Hot": 0.0, "Phase": 0.0, "Glint": -9999.0, "Dim": 0.0, "Edge": 0.0})
build("M_ComboGlass", GLASS, {"Panel": "T_ComboGlass0"}, {"Flash": 0.0, "Pulse": -999.0, "Phase": 0.0, "Wobble": 0.0})
