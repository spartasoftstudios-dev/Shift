"""Import the River Valley lane topology kit and its soil material."""
from pathlib import Path
import unreal


project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
source = project / "ArtSource" / "DirtKit"
destination = "/Game/City/Diorama/DirtLanes"
assets = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
editing = unreal.MaterialEditingLibrary


def save(asset):
    if not library.save_loaded_asset(asset):
        raise RuntimeError(f"Could not save {asset.get_name()}")


def import_task(filename):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source / filename))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    return task


def create_material():
    path = f"{destination}/M_DirtLane"
    existing = unreal.load_asset(path) if library.does_asset_exist(path) else None
    if existing:
        return existing
    task = import_task("T_DirtGrain.png")
    assets.import_asset_tasks([task])
    texture = next(asset for asset in task.get_objects() if isinstance(asset, unreal.Texture2D))
    texture.set_editor_property("srgb", False)
    save(texture)

    material = assets.create_asset("M_DirtLane", destination, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("used_with_instanced_static_meshes", True)

    def node(cls, x, y, **properties):
        result = editing.create_material_expression(material, cls, x, y)
        for name, value in properties.items():
            result.set_editor_property(name, value)
        return result

    def wire(a, b, input_pin, output_pin=""):
        if not editing.connect_material_expressions(a, output_pin, b, input_pin):
            raise RuntimeError(f"Could not connect {a.get_name()} to {b.get_name()}")

    def property_link(expression, property_name):
        if not editing.connect_material_property(expression, "", property_name):
            raise RuntimeError(f"Could not connect {property_name}")

    world = node(unreal.MaterialExpressionWorldPosition, -960, 0)
    xy = node(unreal.MaterialExpressionComponentMask, -770, 0, r=True, g=True)
    wire(world, xy, "")
    uv = node(unreal.MaterialExpressionMultiply, -560, 0, const_b=.0068)
    wire(xy, uv, "A")
    grain = node(unreal.MaterialExpressionTextureSample, -350, 0, texture=texture,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    wire(uv, grain, "UVs")
    earth = node(unreal.MaterialExpressionVertexColor, -350, -190)
    surface = node(unreal.MaterialExpressionMultiply, -110, 0)
    wire(earth, surface, "A")
    wire(grain, surface, "B", "R")
    property_link(surface, unreal.MaterialProperty.MP_BASE_COLOR)
    property_link(node(unreal.MaterialExpressionConstant, -110, 165, r=.96), unreal.MaterialProperty.MP_ROUGHNESS)
    property_link(node(unreal.MaterialExpressionConstant, -110, 260, r=.19), unreal.MaterialProperty.MP_SPECULAR)
    editing.recompile_material(material)
    save(material)
    return material


material = create_material()
for mask in range(16):
    name = f"SM_DirtLane_{mask:02d}"
    task = import_task(f"{name}.fbx")
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    settings = options.get_editor_property("static_mesh_import_data")
    settings.set_editor_property("combine_meshes", True)
    settings.set_editor_property("convert_scene_unit", True)
    settings.set_editor_property("auto_generate_collision", False)
    settings.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
    settings.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task.set_editor_property("factory", unreal.FbxFactory())
    task.set_editor_property("options", options)
    assets.import_asset_tasks([task])
    mesh = next(asset for asset in task.get_objects() if isinstance(asset, unreal.StaticMesh))
    bounds = mesh.get_bounding_box()
    if any(abs(value) > 100.1 for value in (bounds.min.x, bounds.min.y, bounds.max.x, bounds.max.y)):
        raise RuntimeError(f"{name} exceeds the road tile: {bounds}")
    expected = (bounds.max.x, bounds.max.y, -bounds.min.x, -bounds.min.y)
    edges = sum(1 << index for index, extent in enumerate(expected) if extent > 99.9)
    if edges != mask or bounds.max.z > 4.2:
        raise RuntimeError(f"{name} has incorrect connectivity or elevation: {bounds}")
    mesh.set_material(0, material)
    save(mesh)
    unreal.log(f"Dirt kit: {name}, verified connection mask {mask}")
