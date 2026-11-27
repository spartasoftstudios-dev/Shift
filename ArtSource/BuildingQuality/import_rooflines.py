"""Import the reviewed Blender kit into its existing Unreal asset paths."""

import json
from pathlib import Path

import unreal


project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
source = project / "ArtSource" / "Rooflines"
root = "/Game/City/Diorama"
material_folder = f"{root}/Borough/Materials"
library = unreal.EditorAssetLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()
editing = unreal.MaterialEditingLibrary
palette = json.loads((source / "materials.json").read_text(encoding="utf-8"))
models = json.loads((source / "models.json").read_text(encoding="utf-8"))
surface = unreal.load_asset(f"{root}/Materials/M_MattePaint")
paints = {}


def save(asset):
    if not library.save_loaded_asset(asset):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def paint(name):
    if name in paints:
        return paints[name]
    identifier = f"MI_{name.removeprefix('RVM_')}"
    path = f"{material_folder}/{identifier}"
    instance = unreal.load_asset(path) if library.does_asset_exist(path) else assets.create_asset(
        identifier, material_folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if not instance or name not in palette:
        raise RuntimeError(f"Unknown paint {name}")
    editing.set_material_instance_parent(instance, surface)
    editing.set_material_instance_vector_parameter_value(instance, "Color", unreal.LinearColor(*palette[name]))
    editing.update_material_instance(instance)
    save(instance)
    paints[name] = instance
    return instance


def import_model(model):
    name = model["name"]
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    for key, value in (("import_mesh", True), ("import_materials", False), ("import_textures", False)):
        options.set_editor_property(key, value)
    mesh_settings = options.get_editor_property("static_mesh_import_data")
    for key, value in (("combine_meshes", True), ("convert_scene_unit", True), ("auto_generate_collision", False),
                       ("generate_lightmap_u_vs", False)):
        mesh_settings.set_editor_property(key, value)
    mesh_settings.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    for key, value in (("filename", str(source / f"{name}.fbx")),
                       ("destination_path", f"{root}/{model['category']}"), ("factory", unreal.FbxFactory()),
                       ("options", options), ("automated", True), ("replace_existing", True),
                       ("replace_existing_settings", True), ("save", False)):
        task.set_editor_property(key, value)
    assets.import_asset_tasks([task])
    asset = next((entry for entry in task.get_objects() if isinstance(entry, unreal.StaticMesh)), None)
    if not asset or asset.get_name() != name:
        raise RuntimeError(f"Could not import {name}")
    bounds = asset.get_bounding_box()
    height = bounds.max.z - bounds.min.z
    if abs(bounds.min.z) > .1 or abs(height - 100*model["height"]) > .2:
        raise RuntimeError(f"{name} has an unexpected height or ground pivot: {bounds}")
    if max(abs(bounds.min.x), abs(bounds.max.x), abs(bounds.min.y), abs(bounds.max.y)) > 100.1:
        raise RuntimeError(f"{name} crosses a tile edge: {bounds}")
    for slot, meta in enumerate(asset.get_editor_property("static_materials")):
        asset.set_material(slot, paint(str(meta.get_editor_property("imported_material_slot_name"))))
    save(asset)
    unreal.log(f"Roofline imported: {name} at {asset.get_path_name()}, {height:.1f} cm")


for model in models:
    import_model(model)
