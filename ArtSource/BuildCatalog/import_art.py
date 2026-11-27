"""Install the catalog image as one Unreal UI texture with no mip bleed between cards."""

from pathlib import Path

import unreal


task = unreal.AssetImportTask()
for name, value in (
    ("filename", str(Path(__file__).with_name("T_BuildCatalog.png"))),
    ("destination_path", "/Game/City/UI"),
    ("automated", True),
    ("replace_existing", True),
    ("save", False),
):
    task.set_editor_property(name, value)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
texture = next((obj for obj in task.get_objects() if isinstance(obj, unreal.Texture2D)), None)
if not texture or texture.blueprint_get_size_x() != 1024 or texture.blueprint_get_size_y() != 1024:
    raise RuntimeError("Expected the 1024 px River Valley catalog texture")
texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
texture.set_editor_property("never_stream", True)
if not unreal.EditorAssetLibrary.save_loaded_asset(texture):
    raise RuntimeError("Could not save the catalog preview texture")
unreal.log("River Valley catalog texture ready")
