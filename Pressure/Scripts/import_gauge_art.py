"""Import the four sheets from ArtSource/UI/gauge/export.cjs with -run=pythonscript."""
import os
import unreal

source = os.path.join(unreal.Paths.project_dir(), "ArtSource", "UI", "gauge")
dest = "/Game/Pressure/UI/Gauge"

for suffix in ("Glass", "Reach", "Break", "Panel"):
    name = "T_Gauge" + suffix
    task = unreal.AssetImportTask()
    task.filename = os.path.abspath(os.path.join(source, name + ".png"))
    task.destination_path = dest
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(dest + "/" + name)
    # Keep typography uncompressed. BC7 retains graded alpha along the silver cracks.
    codec = (unreal.TextureCompressionSettings.TC_EDITOR_ICON if suffix == "Panel"
             else unreal.TextureCompressionSettings.TC_BC7)
    tex.set_editor_property("compression_settings", codec)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("srgb", True)
    if not unreal.EditorAssetLibrary.save_loaded_asset(tex, False):
        raise RuntimeError("Failed to save " + name)
    unreal.log_warning("GAUGE imported {} {}x{} {}".format(name, tex.blueprint_get_size_x(),
                                                          tex.blueprint_get_size_y(), codec))
