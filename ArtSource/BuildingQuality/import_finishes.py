"""Build four instanced surface materials and apply them to each existing paint palette."""

import json
from pathlib import Path

import unreal


root = "/Game/City/Diorama"
directory = f"{root}/Materials"
editor = unreal.MaterialEditingLibrary
library = unreal.EditorAssetLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()
layout = json.loads(Path(__file__).with_name("finishes.json").read_text(encoding="utf-8"))

# Each profile returns a color multiplier and perceptual roughness. Coordinates are in centimeters.
# fwidth attenuates detail below a pixel as the player zooms out.
profiles = {
    "Thatch": """
        float course = uv.y / 13.0 + 0.085 * sin(uv.x * 0.26);
        float straw = sin(uv.x * 1.16 + sin(uv.y * 0.087) * 0.71);
        float bundles = sin(uv.x * 0.31 + cos(uv.y * 0.074) * 1.35);
        float seam = 1.0 - smoothstep(0.043, 0.165, abs(frac(course + 0.5) - 0.5));
        float fine = 1.0 - smoothstep(0.38, 1.45, fwidth(uv.x) * 0.19);
        float band = 1.0 - smoothstep(0.25, 1.35, fwidth(course));
        float gain = 1.02 + 0.063 * bundles + 0.050 * straw * fine - 0.205 * seam * band;
        return float2(gain, 0.94);
    """,
    "Timber": """
        float drift = sin(uv.y * 0.065) + 0.28 * cos(uv.y * 0.185);
        float grain = uv.x * 0.106 + drift * 0.11;
        float rings = abs(frac(grain + 0.5) - 0.5);
        float fine = 1.0 - smoothstep(0.34, 1.37, fwidth(grain));
        float grainLine = (1.0 - smoothstep(0.05, 0.19, rings)) * fine;
        float glow = 0.09 * sin(uv.x * 0.27 + drift * 0.98);
        return float2(1.015 + glow - 0.145 * grainLine, 0.76 - 0.13 * grainLine);
    """,
    "Brick": """
        float2 tile = uv / float2(19.0, 8.7);
        float screenWidth = max(fwidth(tile.x), fwidth(tile.y));
        tile.x += fmod(abs(floor(tile.y)), 2.0) * 0.5;
        float2 edge = 0.5 - abs(frac(tile) - 0.5);
        float joint = min(edge.x * 2.15, edge.y);
        float fade = 1.0 - smoothstep(0.27, 1.23, screenWidth);
        float mortar = (1.0 - smoothstep(0.048, 0.071 + 0.27 * screenWidth, joint)) * fade;
        float jitter = frac(sin(dot(floor(tile), float2(16.37, 59.14))) * 117.11);
        float gain = 0.97 + (jitter - 0.32) * 0.205 * fade;
        return float2(lerp(gain, 1.43, mortar), lerp(0.84, 0.96, mortar));
    """,
    "Metal": """
        float brush = uv.x * 0.67 + 0.10 * sin(uv.y * 0.181);
        float fine = 1.0 - smoothstep(0.32, 1.25, fwidth(brush));
        float striation = sin(brush * 6.28318) * fine;
        float broad = sin(uv.x * 0.104 - uv.y * 0.062);
        return float2(1.025 + 0.061 * broad + 0.036 * striation, 0.34 + 0.046 * broad + 0.056 * striation);
    """,
}


def shader_body(profile):
    return """
    struct FFinish {
        float2 Project(float2 uv) {
    """ + profiles[profile] + """
        }
    };
    FFinish finish;
    // Select and blend projections by the local face normal. The coordinates follow each instance.
    float3 axes = abs(cross(ddx(SurfacePosition), ddy(SurfacePosition)));
    axes /= max(max(axes.x, max(axes.y, axes.z)), 0.00001);
    axes *= axes;
    axes /= max(dot(axes, float3(1,1,1)), 0.00001);
    return finish.Project(SurfacePosition.yz) * axes.x +
           finish.Project(SurfacePosition.xz) * axes.y +
           finish.Project(SurfacePosition.xy) * axes.z;
    """


def save(asset):
    if not library.save_loaded_asset(asset):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def master(profile):
    name = f"M_City{profile}"
    path = f"{directory}/{name}"
    material = unreal.load_asset(path) if library.does_asset_exist(path) else assets.create_asset(
        name, directory, unreal.Material, unreal.MaterialFactoryNew())
    if not material:
        raise RuntimeError(f"Could not set up {profile}")
    editor.delete_all_material_expressions(material)
    material.set_editor_property("used_with_instanced_static_meshes", True)

    def node(kind, x, y, **properties):
        value = editor.create_material_expression(material, kind, x, y)
        for key, setting in properties.items():
            value.set_editor_property(key, setting)
        return value

    def wire(source, target, pin="", output=""):
        if not editor.connect_material_expressions(source, output, target, pin):
            raise RuntimeError(f"Could not connect {source.get_name()} to {target.get_name()} ({pin})")

    def output(source, slot):
        if not editor.connect_material_property(source, "", slot):
            raise RuntimeError(f"Could not wire {slot}")

    world = node(unreal.MaterialExpressionWorldPosition, -1100, -75)
    position = node(unreal.MaterialExpressionTransformPosition, -910, -75,
                    transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                    transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE)
    wire(world, position)
    interpolated = node(unreal.MaterialExpressionVertexInterpolator, -714, -75)
    wire(position, interpolated)
    coords = unreal.CustomInput()
    coords.set_editor_property("input_name", "SurfacePosition")
    detail = node(unreal.MaterialExpressionCustom, -490, -70, inputs=[coords],
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT2, code=shader_body(profile))
    wire(interpolated, detail, "SurfacePosition")
    albedo_gain = node(unreal.MaterialExpressionComponentMask, -275, -85, r=True, g=False, b=False, a=False)
    roughness = node(unreal.MaterialExpressionComponentMask, -275, 100, r=False, g=True, b=False, a=False)
    wire(detail, albedo_gain)
    wire(detail, roughness)
    color = node(unreal.MaterialExpressionVectorParameter, -488, -280,
                 parameter_name="Color", default_value=unreal.LinearColor(.36, .36, .36))
    diffuse = node(unreal.MaterialExpressionMultiply, -45, -185)
    wire(color, diffuse, "A", "RGB")
    wire(albedo_gain, diffuse, "B")
    output(diffuse, unreal.MaterialProperty.MP_BASE_COLOR)
    output(roughness, unreal.MaterialProperty.MP_ROUGHNESS)
    metal = profile == "Metal"
    spec = node(unreal.MaterialExpressionConstant, -48, 265, r=.43 if metal else .22)
    output(spec, unreal.MaterialProperty.MP_SPECULAR)
    if metal:
        weight = node(unreal.MaterialExpressionScalarParameter, -50, 400, parameter_name="Metalness", default_value=.61)
        output(weight, unreal.MaterialProperty.MP_METALLIC)
    lift = node(unreal.MaterialExpressionMultiply, 148, 50, const_b=.021 if metal else .035)
    wire(diffuse, lift, "A")
    output(lift, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    editor.recompile_material(material)
    save(material)
    unreal.log(f"Finish compiled and saved: {profile}")
    return material


for profile, palettes in layout.items():
    surface = master(profile)
    for category, colors in palettes.items():
        for color_name in colors:
            path = f"{root}/{category}/Materials/MI_{color_name}"
            instance = unreal.load_asset(path)
            if not instance:
                raise RuntimeError(f"Missing palette instance {path}")
            color = editor.get_material_instance_vector_parameter_value(instance, "Color")
            editor.set_material_instance_parent(instance, surface)
            editor.set_material_instance_vector_parameter_value(instance, "Color", color)
            if profile == "Metal":
                weight = .71 if "Copper" in color_name else .42 if color_name in ("CW_Metal", "SolarInk", "CW_WaterMetal") else .60
                editor.set_material_instance_scalar_parameter_value(instance, "Metalness", weight)
            editor.update_material_instance(instance)
            save(instance)
            unreal.log(f"Finish assigned: {profile} {path}")
