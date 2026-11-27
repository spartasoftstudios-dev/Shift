"""Import River Valley's original menu sounds using Unreal's Python commandlet."""

from pathlib import Path

import unreal


project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
source = project / "ArtSource" / "UIAudio"
destination = "/Game/City/UI/Audio"
assets = unreal.AssetToolsHelpers.get_asset_tools()
for name in ("SW_RiverMenuOpen", "SW_RiverMenuBack", "SW_RiverSelect", "SW_RiverValleyMorning"):
    if not (source / f"{name}.wav").is_file():
        continue
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source / f"{name}.wav"))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    assets.import_asset_tasks([task])
    clip = next((asset for asset in task.get_objects() if isinstance(asset, unreal.SoundWave)), None)
    if not clip or clip.get_name() != name:
        raise RuntimeError(f"Could not import {name}")
    if name == "SW_RiverValleyMorning":
        clip.set_editor_property("looping", True)
        if not unreal.EditorAssetLibrary.save_loaded_asset(clip):
            raise RuntimeError("Could not save the looping background score")
    unreal.log(f"River Valley audio ready: {clip.get_path_name()}")
