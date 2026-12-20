"""
Imports the HUD textures built by ArtSource/UI/build_hud_textures.py into /Game/Pressure/UI.

  UnrealEditor-Cmd.exe Pressure.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
"""
import os

import unreal

SRC = os.path.join(unreal.Paths.project_dir(), "ArtSource", "UI")
DEST = "/Game/Pressure/UI"

for name in ("T_HudPlate", "T_HudPlateRed", "T_HudPaint", "T_HudIcons", "T_HudEdge0", "T_HudEdge1", "T_HudEdge2", "T_HudEdge3", "T_HudEdge4", "T_HudEdge5"):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SRC, name + ".png"))
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset("{}/{}".format(DEST, name))
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    # minified art (painted letters, backdrop, icons) needs mips or it sparkles; the rest is drawn near 1:1
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE if name in ("T_HudPaint", "T_HudPlate", "T_HudIcons") else unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("srgb", True)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    unreal.log_warning("HUDART imported {} {}x{}".format(name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
