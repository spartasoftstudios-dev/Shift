"""Build the editable traffic meshes and export centimeter FBXs."""
import json
import math
from pathlib import Path
import sys

import bpy

output = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
output.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"

palette = {
    "Poppy": "D97B59", "Ocean": "4E96B5", "Cream": "E9C56E", "Rubber": "252D35",
    "Windows": "394F61", "Chrome": "CAD4D1", "Headlight": "FFF0B5", "Taillight": "A73334",
    "Jacket": "E2A451", "Coat": "4C8D83", "Skin": "DA9F75", "SkinDark": "95664D",
    "Hair": "3F3433", "Jeans": "536675", "Bag": "664B44",
}


def linear(channel):
    value = channel / 255.0
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


materials = {}
colors = {}
for key, hex_color in palette.items():
    name = f"TR_{key}"
    value = [linear(int(hex_color[i:i + 2], 16)) for i in (0, 2, 4)] + [1.0]
    material = bpy.data.materials.new(name)
    material.diffuse_color = value
    material.use_nodes = True
    material.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = value
    materials[key] = material
    colors[name] = value


def tint(obj, name):
    obj.data.materials.append(materials[name])
    return obj


def box(position, size, material, bevel=0.004):
    bpy.ops.mesh.primitive_cube_add(size=1, location=position)
    obj = bpy.context.object
    obj.dimensions = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    modifier = obj.modifiers.new("Soft edges", "BEVEL")
    modifier.width = min(bevel, min(size) / 3)
    modifier.segments = 1
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    return tint(obj, material)


def wheel(x, y):
    for radius, depth, offset, material in (
        (0.036, 0.025, 0.0, "Rubber"), (0.019, 0.003, math.copysign(0.013, y), "Chrome"),
    ):
        bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=radius, depth=depth,
                                           location=(x, y + offset, 0.036), rotation=(math.pi / 2, 0, 0))
        tint(bpy.context.object, material)


def car(body, kind):
    box((0, 0, 0.055), (0.335, 0.154, 0.047), "Rubber", 0.014)
    box((0, 0, 0.077), (0.36, 0.172, 0.061), body, 0.019)
    box((0.109, 0, 0.105), (0.122, 0.161, 0.022), body, 0.009)
    cabin_x, cabin_length, cabin_top = (-0.032, 0.156, 0.156) if kind == 0 else (-0.037, 0.207, 0.176)
    box((cabin_x, 0, (0.098 + cabin_top) / 2), (cabin_length, 0.137, cabin_top - 0.098), "Windows", 0.014)
    box((cabin_x, 0, cabin_top), (cabin_length - 0.043, 0.133, 0.018), body, 0.008)
    for side in (-1, 1):
        box((cabin_x, side * 0.069, 0.126), (0.012, 0.005, 0.049), body)
        box((0.177, side * 0.054, 0.081), (0.010, 0.031, 0.016), "Headlight")
        box((-0.177, side * 0.060, 0.076), (0.010, 0.024, 0.016), "Taillight")
        for x in (-0.111, 0.114):
            wheel(x, side * 0.074)
    box((0.174, 0, 0.055), (0.020, 0.137, 0.017), "Chrome")
    box((-0.172, 0, 0.053), (0.020, 0.137, 0.017), "Chrome")


def walker(dark):
    top, skin = ("Coat", "SkinDark") if dark else ("Jacket", "Skin")
    box((0, 0, 0.143), (0.062, 0.083, 0.104), top, 0.009)
    box((-0.036, 0, 0.151), (0.031, 0.069, 0.068), "Bag")
    box((0.004, 0, 0.199), (0.033, 0.034, 0.025), skin)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=0.036, location=(0.006, 0, 0.227))
    face = tint(bpy.context.object, skin)
    face.scale = (0.90, 0.86, 1.0)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=0.031, location=(-0.005, 0, 0.245))
    tint(bpy.context.object, "Hair")
    for side in (-1, 1):
        arm = box((0.003 if side > 0 else -0.011, side * 0.047, 0.142), (0.026, 0.025, 0.074), top)
        arm.rotation_euler.y = side * 0.15
        box((0.008 if side > 0 else -0.016, side * 0.047, 0.101), (0.022, 0.022, 0.025), skin)


def leg():
    box((0, 0, -0.042), (0.031, 0.027, 0.085), "Jeans", 0.005)
    box((0.012, 0, -0.092), (0.050, 0.030, 0.016), "Rubber")


builds = [
    ("SM_Car_Sedan", lambda: car("Poppy", 0)),
    ("SM_Car_Estate", lambda: car("Ocean", 1)),
    ("SM_Car_Compact", lambda: car("Cream", 0)),
    ("SM_Walker_Jacket", lambda: walker(False)),
    ("SM_Walker_Coat", lambda: walker(True)),
    ("SM_Walker_Leg", leg),
]
for index, (name, callback) in enumerate(builds):
    before = set(bpy.context.scene.objects)
    callback()
    parts = sorted(set(bpy.context.scene.objects) - before, key=lambda obj: obj.name)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in parts:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = name
    obj.data.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.export_scene.fbx(
        filepath=str(output / f"{name}.fbx"), use_selection=True, object_types={"MESH"},
        apply_scale_options="FBX_SCALE_NONE", bake_space_transform=True, axis_forward="-Y", axis_up="Z",
        add_leaf_bones=False, bake_anim=False, use_triangles=True, mesh_smooth_type="FACE",
    )
    obj.location = ((index % 3 - 1) * 0.47, (0.5 - index // 3) * 0.35, 0)
bpy.ops.object.select_all(action="DESELECT")
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type == "VIEW_3D":
            space = area.spaces.active
            space.shading.color_type = "MATERIAL"
            space.region_3d.view_distance = 1.8
            space.region_3d.view_perspective = "ORTHO"

bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(output / "CityWorkshop_TrafficKit.blend"))
(output / "materials.json").write_text(json.dumps(colors, indent=2) + "\n", encoding="utf-8")
