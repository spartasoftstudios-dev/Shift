"""Build River Valley's trade depot and freight trucks in Blender."""

import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Euler, Vector


output = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
output.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"

palette = {
    "Pavement": "A9A69A", "Cream": "EAD6B0", "Trim": "FAEBCB", "Teal": "4B9A8E",
    "Deep": "2E5A53", "Shade": "324558", "Window": "76AEB7", "Steel": "ADBDBA",
    "Ochre": "E6AB51", "Rust": "B66149", "Timber": "AD8058", "Rubber": "28323C",
}

def linear(hex_channel):
    value = int(hex_channel, 16) / 255
    return value / 12.92 if value <= .04045 else ((value + .055) / 1.055) ** 2.4


materials = {}
colors = {}
for key, value in palette.items():
    name = f"RG_{key}"
    color = [linear(value[index:index + 2]) for index in (0, 2, 4)] + [1.0]
    material = bpy.data.materials.new(name)
    material.diffuse_color = color
    material.use_nodes = True
    material.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = color
    colors[name] = color
    materials[key] = material

for name, tint in (("Headlight", (1, .89, .66, 1)), ("Taillight", (.55, .05, .04, 1))):
    material = bpy.data.materials.new(f"TR_{name}")
    material.diffuse_color = tint
    materials[name] = material


def box(position, dimensions, paint, bevel=.008):
    bpy.ops.mesh.primitive_cube_add(size=1, location=position)
    obj = bpy.context.object
    obj.dimensions = dimensions
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        modifier = obj.modifiers.new("Edge bevel", "BEVEL")
        modifier.width = min(bevel, min(dimensions) * .22)
        modifier.segments = 2
        bpy.ops.object.modifier_apply(modifier=modifier.name)
    obj.data.materials.append(materials[paint])
    return obj


def depot():
    box((0, 0, .018), (1.84, 1.83, .036), "Pavement")
    box((-.05, .28, .365), (1.55, .98, .66), "Cream", .022)
    box((-.05, .28, .09), (1.56, 1.0, .11), "Deep")
    for side in (-1, 1):
        roof = box((-.05, .28 + side * .269, .76), (1.66, .585, .046), "Teal", .012)
        roof.rotation_euler.x = -side * .24
        for index in range(8):
            seam = box((-.76 + index * .205, roof.location.y, .786), (.021, .586, .020), "Deep", .004)
            seam.rotation_euler.x = roof.rotation_euler.x
    box((-.05, .28, .836), (1.67, .066, .035), "Deep")
    box((.03, -.305, .59), (1.58, .22, .044), "Deep")
    box((.03, -.42, .602), (1.58, .026, .040), "Ochre")
    for bay_x in (-.44, .13):
        box((bay_x, -.22, .327), (.43, .036, .45), "Trim")
        box((bay_x, -.242, .324), (.361, .025, .39), "Shade")
        for index in range(6):
            box((bay_x, -.260, .176 + index * .061), (.338, .011, .041), "Steel", .003)
        for side in (-1, 1):
            box((bay_x + side * .210, -.41, .106), (.034, .034, .157), "Ochre")
        for index in range(3):
            box((bay_x, -.79 + index * .083, .038), (.33, .018, .006), "Trim", 0)
    box((.63, -.232, .382), (.22, .026, .193), "Deep")
    box((.63, -.248, .382), (.168, .012, .143), "Window")
    box((.63, -.253, .382), (.015, .009, .146), "Trim")
    for crate_x, crate_y, crate_z in ((.65, -.59, .13), (.67, -.76, .108), (-.75, -.66, .12)):
        box((crate_x, crate_y, .057), (.19, .168, .032), "Timber")
        box((crate_x, crate_y, crate_z), (.139, .126, .13), "Rust" if crate_x < 0 else "Ochre")
        for offset in (-.043, .043):
            box((crate_x + offset, crate_y, crate_z + .021), (.019, .133, .12), "Timber", .003)
    for side in (-1, 1):
        box((-.05 + side * .734, .22, .48), (.036, .49, .14), "Shade")
        box((-.05 + side * .753, .22, .48), (.012, .429, .099), "Window")


def truck(cab, cargo):
    box((0, 0, .073), (.62, .189, .043), "Rubber", .008)
    box((.166, 0, .142), (.241, .233, .143), cab, .015)
    box((.127, 0, .228), (.153, .216, .089), "Shade", .016)
    box((.121, 0, .274), (.161, .225, .026), cab)
    box((.199, 0, .225), (.013, .179, .061), "Window", .004)
    box((.241, 0, .148), (.116, .224, .052), cab)
    box((.296, 0, .089), (.028, .242, .034), "Steel", .005)
    box((.298, 0, .143), (.009, .094, .031), "Shade")
    box((-.163, 0, .211), (.324, .248, .241), cargo, .013)
    for side in (-1, 1):
        wall = side * .125
        box((-.161, wall, .242), (.310, .006, .024), "Trim", .002)
        for index in range(6):
            box((-.303 + index * .055, wall, .216), (.013, .009, .211), cargo, .002)
        box((.298, side * .085, .139), (.012, .034, .025), "Headlight")
        box((-.326, side * .089, .1), (.013, .028, .023), "Taillight")
        for x in (-.247, -.155, .179):
            for radius, depth, point, paint in ((.043, .036, .105, "Rubber"), (.022, .005, .124, "Steel")):
                bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=radius, depth=depth,
                                                  location=(x, side * point, .043), rotation=(math.pi / 2, 0, 0))
                bpy.context.object.data.materials.append(materials[paint])
    box((-.326, 0, .224), (.012, .014, .185), "Trim", .002)
    box((-.332, 0, .079), (.023, .227, .026), "Steel")


models = [
    ("SM_TradeDepot", depot),
    ("SM_TradeTruckInbound", lambda: truck("Teal", "Deep")),
    ("SM_TradeTruckOutbound", lambda: truck("Rust", "Ochre")),
]
for index, (name, build) in enumerate(models):
    previous_objects = set(bpy.context.scene.objects)
    build()
    parts = sorted(set(bpy.context.scene.objects) - previous_objects, key=lambda obj: obj.name)
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = obj.data.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.export_scene.fbx(filepath=str(output / f"{name}.fbx"), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_NONE", bake_space_transform=True,
                             axis_forward="-Y", axis_up="Z", add_leaf_bones=False,
                             mesh_smooth_type="FACE", bake_anim=False, use_triangles=True)
    obj.location = (1.6 if index else 0, .55 - index * .55 if index else 0, 0)

bpy.ops.object.select_all(action="DESELECT")
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type == "VIEW_3D":
            space = area.spaces.active
            space.shading.color_type = "MATERIAL"
            space.region_3d.view_rotation = Euler((math.radians(55), 0, math.radians(32))).to_quaternion()
            space.region_3d.view_perspective = "ORTHO"
            space.region_3d.view_distance = 5.6
            space.region_3d.view_location = Vector((.65, 0, .25))
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(output / "RiverValley_TradeKit.blend"))
(output / "materials.json").write_text(json.dumps(colors, indent=2), encoding="utf-8")
