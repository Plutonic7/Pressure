"""Import the gauge sheets and build the glass reveal material from ArtSource/UI/gauge/export.cjs with -run=pythonscript -RenderOffscreen -AllowCommandletRendering."""
import os
import unreal

source = os.path.join(unreal.Paths.project_dir(), "ArtSource", "UI", "gauge")
dest = "/Game/Pressure/UI/Gauge"

edge_only = "-GaugeEdgeOnly" in unreal.SystemLibrary.get_command_line()
for suffix in (("Edge",) if edge_only else ("Panel", "Glass", "Reach", "Title", "Panes", "Edge")):
    if suffix == "Panel" and unreal.EditorAssetLibrary.does_asset_exist(dest + "/T_GaugePanel"):
        continue
    name = "T_Gauge" + suffix
    task = unreal.AssetImportTask()
    task.filename = os.path.abspath(os.path.join(source, name + ".png"))
    task.destination_path = dest
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(dest + "/" + name)
    # Preserve arrival precision and antialiased hairlines. Keep the soft edge free of block compression.
    codec = (unreal.TextureCompressionSettings.TC_EDITOR_ICON if suffix in ("Panel", "Glass", "Reach", "Edge")
             else unreal.TextureCompressionSettings.TC_BC7)
    tex.set_editor_property("compression_settings", codec)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("srgb", suffix != "Reach")
    if suffix == "Reach":
        tex.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
    if not unreal.EditorAssetLibrary.save_loaded_asset(tex, False):
        raise RuntimeError("Failed to save " + name)
    unreal.log_warning("GAUGE imported {} {}x{} {}".format(name, tex.blueprint_get_size_x(),
                                                          tex.blueprint_get_size_y(), codec))

if not edge_only:
    # Unlit canvas material. G controls the advancing tips. The flash only affects
    # texels between the previous amount and the snapped hit.
    lib = unreal.MaterialEditingLibrary
    name = "M_GaugeGlass"
    if unreal.EditorAssetLibrary.does_asset_exist(dest + "/" + name):
        mat = unreal.load_asset(dest + "/" + name)
        lib.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, dest, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)


    def node(kind, x, y, **props):
        expr = lib.create_material_expression(mat, getattr(unreal, "MaterialExpression" + kind), x, y)
        for key, value in props.items():
            expr.set_editor_property(key, value)
        return expr


    def wire(src, end, pin):
        expr, output = src if isinstance(src, tuple) else (src, "")
        if not lib.connect_material_expressions(expr, output, end, pin):
            raise RuntimeError("Cannot connect {}.{} to {}.{}".format(expr, output, end, pin))
        return end


    def op(kind, a, b, x, y):
        expr = node(kind, x, y)
        wire(a, expr, "A")
        return wire(b, expr, "B")


    reach = node("TextureSample", -1700, 290, texture=unreal.load_asset(dest + "/T_GaugeReach"),
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    ink = node("TextureSample", -1040, -260, texture=unreal.load_asset(dest + "/T_GaugeGlass"))
    decode = node("Constant3Vector", -1700, 600, constant=unreal.LinearColor(652.8, 2.55, 0.0, 1.0))
    arrival = op("DotProduct", (reach, "RGB"), decode, -1400, 440)
    g = node("ScalarParameter", -1350, 220, parameter_name="Glass", default_value=90.0)
    previous = node("ScalarParameter", -1300, 740, parameter_name="Previous")
    flash = node("ScalarParameter", -810, 750, parameter_name="Flash")
    gain = node("Constant", -1100, 600, r=20.0)
    delta = op("Subtract", g, arrival, -1080, 230)
    edge = op("Multiply", delta, gain, -870, 240)
    visible = wire(edge, node("Saturate", -635, 230), "")
    opacity = op("Multiply", (ink, "A"), visible, -360, 260)
    new = op("Subtract", arrival, previous, -1070, 410)
    new = wire(op("Multiply", new, gain, -870, 420), node("Saturate", -650, 440), "")
    amount = op("Multiply", new, flash, -450, 490)
    white = node("Constant3Vector", -670, 40, constant=unreal.LinearColor(.81, .96, 1., 1.))
    color = op("LinearInterpolate", (ink, "RGB"), white, -235, -90)
    wire(amount, color, "Alpha")
    # Canvas DrawMaterial writes uncorrected linear emissive to the display target.
    # Match the 1 / display gamma used by the batched DrawTexture path. Leave alpha alone.
    display = wire(color, node("Power", -60, -150, const_exponent=1.0 / 2.2), "Base")
    if not lib.connect_material_property(display, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("No glass ink")
    if not lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY):
        raise RuntimeError("No glass opacity")
    lib.recompile_material(mat)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mat, False):
        raise RuntimeError("Failed to save " + name)
