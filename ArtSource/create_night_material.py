"""Create the instanced glass shaders used by the city and vehicle lights."""

import unreal


def create_night_material(name, data_index):
    folder = "/Game/City/Diorama/Materials"
    if unreal.EditorAssetLibrary.does_asset_exist(f"{folder}/{name}"):
        return

    editing = unreal.MaterialEditingLibrary
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, folder, unreal.Material, unreal.MaterialFactoryNew()
    )
    if asset is None:
        raise RuntimeError("Could not create the city glass material")
    asset.set_editor_property("used_with_instanced_static_meshes", True)

    def node(kind, x, y, **properties):
        result = editing.create_material_expression(asset, kind, x, y)
        for key, value in properties.items():
            result.set_editor_property(key, value)
        return result

    def wire(source, target, pin="", source_pin=""):
        if not editing.connect_material_expressions(source, source_pin, target, pin):
            raise RuntimeError(f"Could not connect {source.get_name()} to {target.get_name()} ({pin})")

    def output(source, slot, pin=""):
        if not editing.connect_material_property(source, pin, slot):
            raise RuntimeError(f"Could not connect {source.get_name()} to {slot}")

    color = node(unreal.MaterialExpressionVectorParameter, -440, -280,
                 parameter_name="Color", default_value=unreal.LinearColor(.17, .33, .44, 1))
    tint = node(unreal.MaterialExpressionVectorParameter, -440, 0,
                parameter_name="GlowTint", default_value=unreal.LinearColor(1, .53, .22, 1))
    night = node(unreal.MaterialExpressionScalarParameter, -660, 250,
                 parameter_name="NightGlow", default_value=0.0)
    powered = node(unreal.MaterialExpressionPerInstanceCustomData, -880, 120, data_index=data_index)
    per_pixel = node(unreal.MaterialExpressionVertexInterpolator, -650, 115)
    wire(powered, per_pixel)
    gate = node(unreal.MaterialExpressionMultiply, -430, 185)
    wire(per_pixel, gate, "A")
    wire(night, gate, "B")
    glow = node(unreal.MaterialExpressionMultiply, -180, 90)
    wire(tint, glow, "A", "RGB")
    wire(gate, glow, "B")
    roughness = node(unreal.MaterialExpressionConstant, -280, -155, r=.46)

    output(color, unreal.MaterialProperty.MP_BASE_COLOR, "RGB")
    output(roughness, unreal.MaterialProperty.MP_ROUGHNESS)
    output(glow, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    editing.recompile_material(asset)
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset):
        raise RuntimeError("Could not save the city glass material")
    unreal.log(f"Saved {name}")


create_night_material("M_CityLitGlass", 0)
create_night_material("M_CityBrakeGlass", 1)
