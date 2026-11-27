"""Build River Valley's housing models in Blender."""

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
    "Cream": "E9D9B9", "White": "FFF0D9", "Windows": "76AEB9", "Blue": "46758A",
    "Teal": "4E9B88", "Deep": "28484E", "Steel": "A5B1AF", "Ochre": "E4AC57",
    "Rust": "B55743", "Bolt": "F7CE79", "Wood": "A77952", "Ballast": "8E887D",
    "Black": "26383E", "Green": "3F7669", "Mint": "9ACD83", "Lime": "D9DB74",
    "Berry": "953E41", "Navy": "30485D", "Brick": "C57660", "Concrete": "B6ADA0",
    "Asphalt": "626974", "Pine": "446F52", "CW_Glass": "598C9E", "CW_GlassLight": "9DCDCD",
    "Terracotta": "C97557", "Salmon": "DA9A74", "Sky": "82AFC2", "Sage": "7F9D79", "Tin": "79878A", "Dust": "B8A58B", "Cedar": "745649",
}


def linear(channel):
    value = int(channel, 16) / 255
    return value / 12.92 if value <= .04045 else ((value + .055) / 1.055) ** 2.4


materials, colors = {}, {}
for name, hexc in palette.items():
    color = [linear(hexc[index:index + 2]) for index in (0, 2, 4)] + [1.0]
    mat = bpy.data.materials.new(f"RVH_{name}")
    mat.diffuse_color = color
    mat.use_nodes = True
    mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = color
    materials[name] = mat
    colors[mat.name] = color


def mesh(name, vertices, faces, material):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    uv_map = data.uv_layers.new()
    for polygon in data.polygons:
        loops = list(polygon.loop_indices)
        first = data.vertices[data.loops[loops[0]].vertex_index].co
        second = data.vertices[data.loops[loops[1]].vertex_index].co
        u_axis = (second - first).normalized()
        v_axis = polygon.normal.cross(u_axis).normalized()
        for loop in loops:
            point = data.vertices[data.loops[loop].vertex_index].co - first
            uv_map.data[loop].uv = (0.5 + point.dot(u_axis) * 0.30, 0.5 + point.dot(v_axis) * 0.30)
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(materials[material])
    return obj


def box(at, size, paint, bevel=.011, rotation=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    obj = bpy.context.object
    obj.dimensions = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        edge = obj.modifiers.new("Edge bevel", "BEVEL")
        edge.width = min(bevel, min(size) * .24)
        edge.segments = 1
        bpy.ops.object.modifier_apply(modifier=edge.name)
    obj.rotation_euler = rotation
    obj.data.materials.append(materials[paint])


def cylinder(at, radius, length, paint, rotation=(0, 0, 0)):
    bpy.ops.mesh.primitive_cylinder_add(vertices=14, radius=radius, depth=length, location=at, rotation=rotation)
    bpy.context.object.data.materials.append(materials[paint])





def window(x, y, z, width=.27, height=.23):
    box((x, y, z), (width + .042, .025, height + .04), "Cream", .006)
    box((x, y + .018, z), (width, .015, height), "CW_Glass", .004)
    box((x, y + .027, z), (.013, .009, height), "Cream", .002)
    box((x, y + .028, z - height * .19), (width, .009, .015), "CW_GlassLight", .002)


def planting(x, y, paint="Sage"):
    box((x, y, .084), (.21, .18, .098), "Terracotta", .013)
    cylinder((x, y, .155), .076, .093, paint)
    cylinder((x, y, .192), .058, .059, "Mint")


def apartments():
    box((0, 0, .018), (1.91, 1.83, .036), "Concrete")
    box((0, -.13, .784), (1.43, 1.16, 1.50), "Cream")
    for x, paint in ((-.57, "Terracotta"), (.57, "Sage")):
        box((x, -.13, .811), (.34, 1.218, 1.57), paint)
    box((0, .469, .216), (.41, .047, .36), "Deep")
    box((0, .497, .221), (.32, .021, .29), "CW_Glass", .005)
    box((0, .573, .437), (.52, .249, .039), "Teal")
    for x in (-.43, .43):
        for z in (.298, .773, 1.251):
            window(x, .464, z, .32, .24)
        for z in (.56, 1.04):
            box((x, .558, z), (.44, .225, .052), "Concrete")
            box((x, .658, z + .11), (.43, .019, .025), "Deep", .003)
            for offset in (-.196, 0, .196):
                box((x + offset, .655, z + .065), (.019, .020, .12), "Deep", .003)
    for y in (-.51, .23):
        for z in (.31, .77, 1.25):
            box((.746, y, z), (.027, .32, .25), "Cream", .004)
            box((.764, y, z), (.015, .27, .20), "CW_Glass", .004)
    box((0, -.13, 1.595), (1.55, 1.29, .067), "Deep")
    box((-.31, -.31, 1.649), (.44, .36, .059), "Tin")
    for x in (-.31, .34):
        box((x, -.24, 1.706), (.30, .29, .033), "Navy", .004, (.19, 0, 0))
        for stripe in (-1, 1):
            box((x + stripe * .052, -.244, 1.725), (.006, .267, .005), "Sky", 0, (.19, 0, 0))
    for x in (-.62, .62):
        planting(x, .762)
    for y in (.66, .79):
        box((0, y, .041), (.34, .102, .012), "Cream", .003)


def shelter():
    box((0, -.055, .016), (1.67, 1.54, .032), "Dust", .025)
    box((-.18, -.12, .287), (1.11, .91, .505), "Sage", .011)
    box((-.175, -.116, .578), (1.21, 1.02, .052), "Tin", .009, (-.115, 0, 0))
    for x in (-.70, -.50, -.30, -.10, .10, .30):
        box((x, -.116, .605), (.018, .98, .022), "Steel", .003, (-.115, 0, 0))
    for x, paint in ((-.67, "Cedar"), (-.42, "Blue"), (.03, "Mint"), (.28, "Terracotta")):
        box((x, .345, .276), (.19, .021, .42), paint, .004)
    box((-.223, .374, .228), (.213, .036, .379), "Cedar")
    window(.22, .356, .349, .19, .154)
    box((.535, -.115, .195), (.31, .64, .321), "Ochre")
    box((.54, -.098, .373), (.36, .71, .035), "Blue", .006, (0, -.16, 0))
    box((-.31, -.224, .648), (.41, .29, .033), "Navy", .004, (-.115, 0, -.07))
    for x in (-.421, -.298, -.177):
        box((x, -.221, .669), (.009, .26, .008), "Sky", 0, (-.115, 0, -.07))
    for x, y in ((.51, .46), (.67, .60)):
        cylinder((x, y, .130), .073, .204, "Blue")
        cylinder((x, y, .240), .074, .031, "Cream")
    planting(-.65, .55)
    box((-.223, .448, .056), (.28, .125, .038), "Cedar")


models = (
    ("SM_CourtApartments", apartments),
    ("SM_RiversideShelter", shelter),
)

for index, (name, build) in enumerate(models):
    before = set(bpy.context.scene.objects)
    build()
    parts = sorted(set(bpy.context.scene.objects) - before, key=lambda obj: obj.name)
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
    obj.location = ((index % 3 - 1) * 3.7, (1 - index // 3) * 2.5, 0)

bpy.ops.object.select_all(action="DESELECT")
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type == "VIEW_3D":
            space = area.spaces.active
            space.shading.color_type = "MATERIAL"
            space.region_3d.view_rotation = Euler((math.radians(54), 0, math.radians(34))).to_quaternion()
            space.region_3d.view_perspective = "ORTHO"
            space.region_3d.view_distance = 10
            space.region_3d.view_location = Vector((0, 1, .4))
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(output / "RiverValley_HousingKit.blend"))
(output / "materials.json").write_text(json.dumps(colors, indent=2), encoding="utf-8")

