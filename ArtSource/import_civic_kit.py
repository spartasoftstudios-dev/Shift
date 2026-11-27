"""Import the civic kit with Unreal's Python commandlet."""

import json
import os
from pathlib import Path

import unreal


project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
source = project / "ArtSource" / "CivicKit"
destination = "/Game/City/Diorama/Civic"
material_folder = f"{destination}/Materials"
palette = json.loads((source / "materials.json").read_text(encoding="utf-8"))
library = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
editing = unreal.MaterialEditingLibrary
surface = unreal.load_asset("/Game/City/Diorama/Materials/M_MattePaint")
instances = {}
selected_meshes = {name for name in os.environ.get("CITY_CIVIC_MESHES", "").split(",") if name}


def civic_material(name):
    if name in instances:
        return instances[name]
    asset_name = f"MI_{name}"
    path = f"{material_folder}/{asset_name}"
    instance = unreal.load_asset(path) if library.does_asset_exist(path) else tools.create_asset(
        asset_name, material_folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    editing.set_material_instance_parent(instance, surface)
    editing.set_material_instance_vector_parameter_value(instance, "Color", unreal.LinearColor(*palette[name]))
    if name == "CC_Glass":
        editing.set_material_instance_scalar_parameter_value(instance, "Roughness", .46)
    editing.update_material_instance(instance)
    if not library.save_loaded_asset(instance):
        raise RuntimeError(f"Could not save {asset_name}")
    instances[name] = instance
    return instance


for path in sorted(source.glob("SM_Civic*.fbx")):
    if selected_meshes and path.stem not in selected_meshes:
        continue
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("import_animations", False)
    settings = options.get_editor_property("static_mesh_import_data")
    settings.set_editor_property("combine_meshes", True)
    settings.set_editor_property("convert_scene_unit", True)
    settings.set_editor_property("auto_generate_collision", False)
    settings.set_editor_property("generate_lightmap_u_vs", True)
    settings.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(path))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("factory", unreal.FbxFactory())
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", options)
    tools.import_asset_tasks([task])
    mesh = next((asset for asset in task.get_objects() if isinstance(asset, unreal.StaticMesh)), None)
    if mesh is None or mesh.get_name() != path.stem:
        raise RuntimeError(f"Could not import civic mesh {path.stem}")
    bounds = mesh.get_bounding_box()
    size = bounds.max - bounds.min
    if not (155 < size.x < 195 and 155 < size.y < 195 and 50 < size.z < 150 and abs(bounds.min.z) < 1):
        raise RuntimeError(f"{path.stem} must fit one lot at ground level: {bounds}")
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        name = str(slot.get_editor_property("imported_material_slot_name"))
        mesh.set_material(index, civic_material(name))
    if not library.save_loaded_asset(mesh):
        raise RuntimeError(f"Could not save {mesh.get_name()}")
    unreal.log(f"Civic kit: {mesh.get_name()} {size.x:.0f} x {size.y:.0f} x {size.z:.0f} cm")
