"""Import the ArtSource/BuildingKit FBXs into the open Unreal project."""
import json
import os
from pathlib import Path

import unreal

project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
source = Path(os.environ.get("CITY_BUILDING_KIT", project / "ArtSource" / "BuildingKit"))
destination = "/Game/City/Buildings"
palette_path = f"{destination}/Materials"
assets = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
material_edit = unreal.MaterialEditingLibrary
parent = unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
palette = json.loads((source / "materials.json").read_text(encoding="utf-8"))
instances = {}


def material_instance(name):
    if name not in instances:
        instance_name = "MI_" + name
        asset_path = f"{palette_path}/{instance_name}"
        if library.does_asset_exist(asset_path):
            instance = unreal.load_asset(asset_path)
        else:
            instance = assets.create_asset(
                instance_name, palette_path, unreal.MaterialInstanceConstant,
                unreal.MaterialInstanceConstantFactoryNew(),
            )
        material_edit.set_material_instance_parent(instance, parent)
        material_edit.set_material_instance_vector_parameter_value(
            instance, "Color", unreal.LinearColor(*palette[name]),
        )
        material_edit.update_material_instance(instance)
        if not library.save_loaded_asset(instance):
            raise RuntimeError(f"Could not save {instance_name}")
        instances[name] = instance
    return instances[name]


for path in sorted(source.glob("SM_*.fbx")):
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("import_animations", False)
    data = options.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("convert_scene_unit", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("generate_lightmap_u_vs", True)
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(path))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("factory", unreal.FbxFactory())
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", options)
    assets.import_asset_tasks([task])
    mesh = next((asset for asset in task.get_objects() if isinstance(asset, unreal.StaticMesh)), None)
    if mesh is None or mesh.get_name() != path.stem:
        raise RuntimeError(f"Expected a single static mesh named {path.stem}")
    material_slots = mesh.get_editor_property("static_materials")
    for index, slot in enumerate(material_slots):
        name = str(slot.get_editor_property("imported_material_slot_name"))
        if name not in palette:
            raise RuntimeError(f"Unexpected palette name {name} in {mesh.get_name()}")
        mesh.set_material(index, material_instance(name))
    bounds = mesh.get_bounding_box()
    size = bounds.max - bounds.min
    if not (155 < size.x < 200 and 155 < size.y < 200 and 50 < size.z < 195 and abs(bounds.min.z) < 1):
        raise RuntimeError(f"Unexpected Unreal scale or origin for {mesh.get_name()}: {bounds}")
    if not material_slots or not library.save_loaded_asset(mesh):
        raise RuntimeError(f"Could not save the colored mesh {mesh.get_name()}")
    unreal.log(f"City kit: {mesh.get_name()}, {size.x:.0f} x {size.y:.0f} x {size.z:.0f} cm, {len(material_slots)} materials")
