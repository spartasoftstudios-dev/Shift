"""Import the depot and trucks through Unreal's asset tools."""

import json
from pathlib import Path

import unreal

library = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
editing = unreal.MaterialEditingLibrary
project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
source = project / "ArtSource" / "TradeKit"
destination = "/Game/City/Diorama/Trade"
materials = f"{destination}/Materials"
palette = json.loads((source / "materials.json").read_text(encoding="utf-8"))
surface = unreal.load_asset("/Game/City/Diorama/Materials/M_MattePaint")
instances = {}


def material(name):
    if name in ("TR_Headlight", "TR_Taillight"):
        return unreal.load_asset(f"/Game/City/Traffic/Materials/MI_{name}")
    if name in instances:
        return instances[name]
    asset_name = f"MI_{name}"
    path = f"{materials}/{asset_name}"
    instance = unreal.load_asset(path) if library.does_asset_exist(path) else tools.create_asset(
        asset_name, materials, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if not instance or name not in palette:
        raise RuntimeError(f"Unknown trade paint {name}")
    editing.set_material_instance_parent(instance, surface)
    editing.set_material_instance_vector_parameter_value(instance, "Color", unreal.LinearColor(*palette[name]))
    editing.update_material_instance(instance)
    if not library.save_loaded_asset(instance):
        raise RuntimeError(f"Could not save {asset_name}")
    instances[name] = instance
    return instance


for name in ("SM_TradeDepot", "SM_TradeTruckInbound", "SM_TradeTruckOutbound"):
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    for key, value in (("import_mesh", True), ("import_materials", False), ("import_textures", False), ("import_animations", False)):
        options.set_editor_property(key, value)
    settings = options.get_editor_property("static_mesh_import_data")
    settings.set_editor_property("combine_meshes", True)
    settings.set_editor_property("convert_scene_unit", True)
    settings.set_editor_property("auto_generate_collision", False)
    settings.set_editor_property("generate_lightmap_u_vs", True)
    settings.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source / f"{name}.fbx"))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("factory", unreal.FbxFactory())
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", options)
    tools.import_asset_tasks([task])
    mesh = next((asset for asset in task.get_objects() if isinstance(asset, unreal.StaticMesh)), None)
    if not mesh or mesh.get_name() != name:
        raise RuntimeError(f"Could not import {name}")
    bounds = mesh.get_bounding_box()
    size = bounds.max - bounds.min
    fits = 170 < size.x < 195 and 170 < size.y < 195 if name == "SM_TradeDepot" else 55 < size.x < 75 and 18 < size.y < 30
    if not fits or abs(bounds.min.z) >= 1:
        raise RuntimeError(f"{name} has unexpected scale or pivot: {bounds}")
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        paint = material(str(slot.get_editor_property("imported_material_slot_name")))
        if not paint:
            raise RuntimeError(f"Could not load paint on {name}")
        mesh.set_material(index, paint)
    if not library.save_loaded_asset(mesh):
        raise RuntimeError(f"Could not save {name}")
    unreal.log(f"Regional trade: {name} {size.x:.0f} x {size.y:.0f} x {size.z:.0f} cm")
