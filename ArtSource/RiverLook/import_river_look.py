"""Import the daylight palette, shaders, and Blender kits into the Unreal project."""

import json
from pathlib import Path

import unreal

project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
root = "/Game/City/Diorama"
shader_folder = f"{root}/Materials"
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
editing = unreal.MaterialEditingLibrary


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
    settings.set_editor_property("generate_lightmap_u_vs", False)
    settings.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return options



destination = f"{root}/RiverLook"
source = project / "ArtSource" / "RiverLook"
palette = json.loads((source / "materials.json").read_text(encoding="utf-8"))
tex = unreal.load_asset(f"{shader_folder}/T_MeadowDetail")
if not tex:
    raise RuntimeError("Painted ground reference texture is missing")


def linear(c):
    c /= 255
    return c / 12.92 if c <= .04045 else ((c + .055) / 1.055) ** 2.4


def float3(rgb):
    return "float3(" + ", ".join(f"{linear(c):.6f}" for c in rgb) + ")"


position_code = '''
float3 at = LWCToFloat(WSToLWC(World));
float x = at.x * .01;
float y = -at.y * .01;
float bank = -74.5 + 2.4 * sin(.071*y) + .7 * sin(.183*y+1);
float shore = x - bank;
'''

ground = position_code + f'''
float breaks = (Patch - .5) * .42 + (Detail - .5) * .15;
float broad = .52 + .22*sin(x*.16+y*.11+sin(y*.23)) + .16*cos(y*.18-x*.093) + breaks;
float paint = smoothstep(.18, .87, broad);
float3 meadow = lerp({float3((77,133,60))}, {float3((145,177,72))}, paint);
meadow = lerp(meadow, {float3((168,190,79))}, smoothstep(.64,.96,broad) * .56);
meadow *= .86 + Detail * .27;
float3 shale = lerp({float3((139,133,109))}, {float3((201,178,126))}, saturate(Detail * .68 + Patch * .42));
float moss = smoothstep(.15, 2.9, shore + .65*sin(y*.92) + (Detail-.5)*1.55);
return lerp(shale, meadow, moss);
'''

water = position_code + f'''
float depth = saturate((-shore + (Detail-.5)*4.0)/31.0);
float3 teal = lerp({float3((128,205,173))}, {float3((45,157,175))}, smoothstep(.005,.34,depth));
float3 bed = lerp(teal, {float3((38,97,146))}, smoothstep(.24,1.0,depth));
float sweep = .5 + .5*sin(x*2.53 + sin(y*.37 + Clock*.29)*1.67 + y*.16 + Clock*.68);
float breakup = smoothstep(.43,.75,Detail*.58+(.5+.5*sin(y*1.13-x*.64-Clock*.23))*.42);
float ridge = smoothstep(.92,1.0,sweep) * breakup;
float fade = .42 + .58*smoothstep(.08,.65,depth);
return lerp(bed * (.91 + Detail*.14), {float3((162,218,211))}, ridge*fade*.24);
'''


def painted_material(name, code, roughness, specular, lift, moving=False):
    path = f"{shader_folder}/{name}"
    asset = unreal.load_asset(path) if library.does_asset_exist(path) else asset_tools.create_asset(
        name, shader_folder, unreal.Material, unreal.MaterialFactoryNew())
    if not asset:
        raise RuntimeError(f"Could not load {name}")
    editing.delete_all_material_expressions(asset)
    asset.set_editor_property("used_with_instanced_static_meshes", True)
    world = expression(asset, unreal.MaterialExpressionWorldPosition, -900, 0)
    xy = expression(asset, unreal.MaterialExpressionComponentMask, -720, 130, r=True, g=True)
    wire(world, xy)
    uv = expression(asset, unreal.MaterialExpressionMultiply, -520, 120, const_b=.00065 if moving else .0031)
    wire(xy, uv, "A")
    noise = expression(asset, unreal.MaterialExpressionTextureSample, -355, 120, texture=tex,
                       sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    wire(uv, noise, "UVs")
    slots = []
    for parameter in ("World", "Detail", "Clock" if moving else "Patch"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", parameter)
        slots.append(pin)
    color = expression(asset, unreal.MaterialExpressionCustom, -20, -50, inputs=slots,
                       output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, code=code)
    wire(world, color, "World")
    wire(noise, color, "Detail", "R")
    if moving:
        wire(expression(asset, unreal.MaterialExpressionTime, -410, 360), color, "Clock")
    else:
        patch_uv = expression(asset, unreal.MaterialExpressionMultiply, -520, 300, const_b=.00055)
        wire(xy, patch_uv, "A")
        patch = expression(asset, unreal.MaterialExpressionTextureSample, -355, 300, texture=tex,
                           sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        wire(patch_uv, patch, "UVs")
        wire(patch, color, "Patch", "G")
    output(color, unreal.MaterialProperty.MP_BASE_COLOR)
    output(multiply(asset, color, scalar(asset, "ShadeLift", lift, -240, 300), 240, 240),
           unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    output(scalar(asset, "Roughness", roughness, 130, 410), unreal.MaterialProperty.MP_ROUGHNESS)
    output(scalar(asset, "Specular", specular, 130, 530), unreal.MaterialProperty.MP_SPECULAR)
    editing.recompile_material(asset)
    save(asset)
    return asset


def foliage_paint():
    name = "M_RiverValleyFoliage"
    path = f"{shader_folder}/{name}"
    asset = unreal.load_asset(path) if library.does_asset_exist(path) else asset_tools.create_asset(
        name, shader_folder, unreal.Material, unreal.MaterialFactoryNew())
    editing.delete_all_material_expressions(asset)
    asset.set_editor_property("two_sided", True)
    asset.set_editor_property("used_with_instanced_static_meshes", True)
    output(tint(asset, (.18,.22,.09)), unreal.MaterialProperty.MP_BASE_COLOR, "RGB")
    output(scalar(asset, "Roughness", .86, -320, 160), unreal.MaterialProperty.MP_ROUGHNESS)
    editing.recompile_material(asset)
    save(asset)
    return asset


parents = {
    "LandPaint": painted_material("M_RiverValleyMeadow", ground, .89, .18, .028),
    "WaterPaint": painted_material("M_RiverValleyCurrent", water, .34, .32, .018, moving=True),
}
leaf = foliage_paint()
surface = unreal.load_asset(f"{shader_folder}/M_MattePaint")
paint = {}
for item in ("SM_RiverValleyPainted", "SM_RiverReeds", "SM_BankStones", "SM_MeadowTuft"):
    mesh = next((asset for asset in import_task(source / (item + ".fbx"), destination, mesh_options())
                 if isinstance(asset, unreal.StaticMesh)), None)
    if not mesh or mesh.get_name() != item:
        raise RuntimeError(f"Could not import {item}")
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        name = str(slot.get_editor_property("imported_material_slot_name"))
        if name in parents:
            material = parents[name]
        else:
            if name not in paint:
                parent = leaf if name in {"Reeds", "ReedShade", "ReedTip", "Flowers"} else surface
                paint[name] = instance(f"{destination}/Materials", name, parent, palette[name])
            material = paint[name]
        mesh.set_material(index, material)
    save(mesh)
    bounds = mesh.get_bounding_box()
    if item == "SM_RiverValleyPainted" and (abs(bounds.min.x + 19200) > 5 or abs(bounds.max.x - 19200) > 5):
        raise RuntimeError(f"Unexpected River Valley origin and scale {bounds}")
    unreal.log(f"River look: {item} {bounds.max - bounds.min}")
