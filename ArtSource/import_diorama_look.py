"""Import the daylight palette, shaders, and Blender kits into the Unreal project."""

import json
import os
from pathlib import Path

import unreal

project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
root = "/Game/City/Diorama"
shader_folder = f"{root}/Materials"
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
editing = unreal.MaterialEditingLibrary
mesh_filter = {name for name in os.environ.get("CITY_DIORAMA_MESH", "").split(",") if name}


def expression(material, expression_type, x, y, **properties):
    node = editing.create_material_expression(material, expression_type, x, y)
    for name, value in properties.items():
        node.set_editor_property(name, value)
    return node


def wire(source, destination, pin="", source_pin=""):
    if not editing.connect_material_expressions(source, source_pin, destination, pin):
        raise RuntimeError(f"Could not connect {source.get_name()} to {destination.get_name()} ({pin})")


def output(node, slot, pin=""):
    if not editing.connect_material_property(node, pin, slot):
        raise RuntimeError(f"Could not connect {node.get_name()} to {slot}")


def save(asset):
    if not library.save_loaded_asset(asset):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def tint(material, tint_value):
    return expression(material, unreal.MaterialExpressionVectorParameter, -600, -220,
                      parameter_name="Color", default_value=unreal.LinearColor(*tint_value, 1.0))


def scalar(material, parameter, default, x, y):
    return expression(material, unreal.MaterialExpressionScalarParameter, x, y,
                      parameter_name=parameter, default_value=default)


def multiply(material, a, b, x, y, a_pin="", b_pin=""):
    node = expression(material, unreal.MaterialExpressionMultiply, x, y)
    wire(a, node, "A", a_pin)
    wire(b, node, "B", b_pin)
    return node


def import_task(path, destination, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(path))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("save", False)
    if options:
        task.set_editor_property("factory", unreal.FbxFactory())
        task.set_editor_property("options", options)
    asset_tools.import_asset_tasks([task])
    return task.get_objects()


def meadow_texture():
    existing = unreal.load_asset(f"{shader_folder}/T_MeadowDetail") if library.does_asset_exist(
        f"{shader_folder}/T_MeadowDetail") else None
    if existing:
        return existing
    path = project / "ArtSource" / "DioramaEnvironment" / "T_MeadowDetail.png"
    texture = next((asset for asset in import_task(path, shader_folder)
                    if isinstance(asset, unreal.Texture2D)), None)
    if not texture:
        raise RuntimeError("Could not import the painted-ground texture")
    texture.set_editor_property("srgb", False)
    save(texture)
    return texture


def shade_pattern(material, texture, scale, low, high):
    world = expression(material, unreal.MaterialExpressionWorldPosition, -1040, 40)
    xy = expression(material, unreal.MaterialExpressionComponentMask, -870, 40, r=True, g=True)
    wire(world, xy)
    uv = expression(material, unreal.MaterialExpressionMultiply, -700, 40, const_b=scale)
    wire(xy, uv, "A")
    pattern = expression(material, unreal.MaterialExpressionTextureSample, -500, 40,
                         texture=texture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    wire(uv, pattern, "UVs")
    dark = expression(material, unreal.MaterialExpressionConstant3Vector, -480, 320,
                      constant=unreal.LinearColor(*low, 1.0))
    bright = expression(material, unreal.MaterialExpressionConstant3Vector, -480, 480,
                        constant=unreal.LinearColor(*high, 1.0))
    blend = expression(material, unreal.MaterialExpressionLinearInterpolate, -240, 80)
    wire(dark, blend, "A")
    wire(bright, blend, "B")
    wire(pattern, blend, "Alpha", "R")
    return blend


def material(name, kind, texture=None):
    path = f"{shader_folder}/{name}"
    if library.does_asset_exist(path):
        return unreal.load_asset(path)
    asset = asset_tools.create_asset(name, shader_folder, unreal.Material, unreal.MaterialFactoryNew())
    if asset is None:
        raise RuntimeError(f"Could not create {name}")
    asset.set_editor_property("used_with_instanced_static_meshes", True)
    color = tint(asset, (0.36, 0.36, 0.36))
    if kind == "ink":
        asset.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        output(color, unreal.MaterialProperty.MP_EMISSIVE_COLOR, "RGB")
    else:
        if kind == "ground":
            pattern = shade_pattern(asset, texture, .00135, (.69, .86, .87), (1.18, 1.13, .78))
        elif kind == "water":
            pattern = shade_pattern(asset, texture, .00044, (.85, .94, .98), (1.06, 1.15, 1.16))
        else:
            pattern = None
        albedo = multiply(asset, color, pattern, 0, -180, "RGB") if pattern else color
        pin = "" if pattern else "RGB"
        output(albedo, unreal.MaterialProperty.MP_BASE_COLOR, pin)
        lift = scalar(asset, "ShadeColor", .04 if kind != "water" else .10, -220, 330)
        output(multiply(asset, albedo, lift, 80, 270, pin), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        gloss = scalar(asset, "Roughness", .46 if kind == "water" else .84, 0, 400)
        specular = scalar(asset, "Specular", .39 if kind == "water" else .18, 0, 500)
        output(gloss, unreal.MaterialProperty.MP_ROUGHNESS)
        output(specular, unreal.MaterialProperty.MP_SPECULAR)
    editing.recompile_material(asset)
    save(asset)
    return asset


def instance(folder, name, parent, rgb, roughness=None):
    asset_name = f"MI_{name}"
    path = f"{folder}/{asset_name}"
    asset = unreal.load_asset(path) if library.does_asset_exist(path) else asset_tools.create_asset(
        asset_name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if asset is None:
        raise RuntimeError(f"Could not create {path}")
    color = unreal.LinearColor(*rgb)
    same_color = editing.get_material_instance_vector_parameter_value(asset, "Color") == color
    same_roughness = roughness is None or abs(
        editing.get_material_instance_scalar_parameter_value(asset, "Roughness") - roughness) < 1e-5
    if asset.get_editor_property("parent") == parent and same_color and same_roughness:
        return asset
    editing.set_material_instance_parent(asset, parent)
    editing.set_material_instance_vector_parameter_value(asset, "Color", color)
    if roughness is not None:
        editing.set_material_instance_scalar_parameter_value(asset, "Roughness", roughness)
    editing.update_material_instance(asset)
    save(asset)
    return asset


def mesh_options():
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
    return options


def import_kit(source, category, surface, ground, water):
    destination = f"{root}/{category}"
    palette = json.loads((source / "materials.json").read_text(encoding="utf-8"))
    instances = {}
    for path in sorted(source.glob("SM_*.fbx")):
        if mesh_filter and path.stem not in mesh_filter:
            continue
        mesh = next((asset for asset in import_task(path, destination, mesh_options())
                     if isinstance(asset, unreal.StaticMesh)), None)
        if not mesh or mesh.get_name() != path.stem:
            raise RuntimeError(f"Could not import {path}")
        slots = mesh.get_editor_property("static_materials")
        if not slots:
            raise RuntimeError(f"No material slots on {path.stem}")
        for index, slot in enumerate(slots):
            name = str(slot.get_editor_property("imported_material_slot_name"))
            if name not in palette:
                raise RuntimeError(f"Missing material {name} for {path.stem}")
            if name not in instances:
                parent = ground if name in {"Meadow", "GrassBank", "Heather", "CW_Lawn"} else surface
                if name.startswith("River"):
                    parent = water
                roughness = .46 if name in {"CW_Glass", "CW_GlassLight", "CW_WaterGlass"} else None
                instances[name] = instance(f"{destination}/Materials", name, parent, palette[name], roughness)
            mesh.set_material(index, instances[name])
        bounds = mesh.get_bounding_box()
        size = bounds.max - bounds.min
        if category != "Environment" and (not 150 < size.x < 200 or not 150 < size.y < 200
                                          or abs(bounds.min.z) > 1):
            raise RuntimeError(f"{path.stem} must fit one city lot: {bounds}")
        save(mesh)
        unreal.log(f"Diorama: {mesh.get_name()} with {len(slots)} painted materials")


texture = meadow_texture()
surface = material("M_MattePaint", "surface")
ground = material("M_PaintedGround", "ground", texture)
water = material("M_RiverColor", "water", texture)
material("M_MapInk", "ink")
for kit, category in (("DioramaEnvironment", "Environment"), ("DioramaArchitecture", "Architecture"),
                      ("WaterStation", "Utilities")):
    import_kit(project / "ArtSource" / kit, category, surface, ground, water)
