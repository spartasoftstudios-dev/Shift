"""Import the ArtSource/EnvironmentKit FBXs into the open Unreal project."""
import json
import os
from pathlib import Path

import unreal

project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
source = Path(os.environ.get("CITY_ENVIRONMENT_KIT", project / "ArtSource" / "EnvironmentKit"))
destination = "/Game/City/Environment"
palette_path = f"{destination}/Materials"
assets = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
material_edit = unreal.MaterialEditingLibrary
parent = unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
palette = json.loads((source / "materials.json").read_text(encoding="utf-8"))
instances = {}


def node(material, cls, x, y, **properties):
    expression = material_edit.create_material_expression(material, cls, x, y)
    for name, value in properties.items():
        expression.set_editor_property(name, value)
    return expression


def connect(source, destination, pin="", output=""):
    if not material_edit.connect_material_expressions(source, output, destination, pin):
        raise RuntimeError(f"Could not connect {source.get_name()} to {destination.get_name()} ({pin})")


def output(material, expression, slot, pin=""):
    if not material_edit.connect_material_property(expression, pin, slot):
        raise RuntimeError(f"Could not connect {material.get_name()} output {slot}")


def new_material(name):
    material = assets.create_asset(
        name, palette_path, unreal.Material, unreal.MaterialFactoryNew(),
    )
    if material is None:
        raise RuntimeError(f"Could not create {name}")
    material.set_editor_property("used_with_instanced_static_meshes", True)
    return material


def save_material(material):
    material_edit.recompile_material(material)
    if not library.save_loaded_asset(material):
        raise RuntimeError(f"Could not save {material.get_name()}")


def meadow_material():
    path = f"{palette_path}/M_Meadow"
    if library.does_asset_exist(path):
        return unreal.load_asset(path)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source / "T_MeadowDetail.png"))
    task.set_editor_property("destination_path", palette_path)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    assets.import_asset_tasks([task])
    texture = next((asset for asset in task.get_objects() if isinstance(asset, unreal.Texture2D)), None)
    if texture is None:
        raise RuntimeError("Could not import the tiled meadow texture")
    texture.set_editor_property("srgb", False)
    if not library.save_loaded_asset(texture):
        raise RuntimeError("Could not save the tiled meadow texture")

    material = new_material("M_Meadow")
    world = node(material, unreal.MaterialExpressionWorldPosition, -840, 0)
    xy = node(material, unreal.MaterialExpressionComponentMask, -660, 0, r=True, g=True)
    connect(world, xy)
    scale = node(material, unreal.MaterialExpressionMultiply, -480, 0, const_b=.00165)
    connect(xy, scale, "A")
    patch = node(material, unreal.MaterialExpressionTextureSample, -300, 0,
                 texture=texture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    connect(scale, patch, "UVs")
    tint = node(material, unreal.MaterialExpressionVectorParameter, -280, -190,
                parameter_name="Color", default_value=unreal.LinearColor(*palette["Meadow"]))
    surface = node(material, unreal.MaterialExpressionMultiply, -80, 0)
    connect(tint, surface, "A", "RGB")
    connect(patch, surface, "B", "R")
    output(material, surface, unreal.MaterialProperty.MP_BASE_COLOR)
    roughness = node(material, unreal.MaterialExpressionConstant, -70, 180, r=.94)
    output(material, roughness, unreal.MaterialProperty.MP_ROUGHNESS)
    save_material(material)
    return material


build_environment = not os.environ.get("CITY_PARTICLES_ONLY")
meadow = meadow_material() if build_environment else None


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
        material_edit.set_material_instance_parent(
            instance, meadow if name in {"Meadow", "GrassBank", "Heather"} else parent,
        )
        material_edit.set_material_instance_vector_parameter_value(
            instance, "Color", unreal.LinearColor(*palette[name]),
        )
        material_edit.update_material_instance(instance)
        if not library.save_loaded_asset(instance):
            raise RuntimeError(f"Could not save {instance_name}")
        instances[name] = instance
    return instances[name]


paths = sorted(source.glob("SM_*.fbx")) if build_environment else ()
for path in paths:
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
    if not (10 < size.x < 39500 and 10 < size.y < 39500 and size.z > 40):
        raise RuntimeError(f"Unexpected Unreal scale or origin for {mesh.get_name()}: {bounds}")
    if not material_slots or not library.save_loaded_asset(mesh):
        raise RuntimeError(f"Could not save the colored mesh {mesh.get_name()}")
    unreal.log(f"Environment kit: {mesh.get_name()}, {size.x:.0f} x {size.y:.0f} x {size.z:.0f} cm, {len(material_slots)} materials")


def particle_material():
    if library.does_asset_exist(f"{palette_path}/M_AtmosphereSprite"):
        return
    material = new_material("M_AtmosphereSprite")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -600, 0)
    center = node(material, unreal.MaterialExpressionConstant2Vector, -600, 140, r=.5, g=.5)
    mask = node(material, unreal.MaterialExpressionSphereMask, -360, 0,
                attenuation_radius=.48, hardness_percent=0)
    connect(uv, mask, "A")
    connect(center, mask, "B")
    opacity = node(material, unreal.MaterialExpressionPerInstanceCustomData, -360, 170,
                   data_index=0, const_default_value=.45)
    interpolator = node(material, unreal.MaterialExpressionVertexInterpolator, -270, 180)
    connect(opacity, interpolator)
    fade = node(material, unreal.MaterialExpressionMultiply, -120, 10)
    connect(mask, fade, "A")
    connect(interpolator, fade, "B")
    output(material, fade, unreal.MaterialProperty.MP_OPACITY)
    color = node(material, unreal.MaterialExpressionVectorParameter, -200, -180,
                 parameter_name="Tint", default_value=unreal.LinearColor(.56, .60, .62, 1.0))
    output(material, color, unreal.MaterialProperty.MP_EMISSIVE_COLOR, "RGB")
    save_material(material)


particle_material()
