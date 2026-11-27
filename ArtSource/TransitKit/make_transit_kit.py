"""Build River Valley's bus and passenger rail assets in Blender."""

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
    "Foam": "C5F1EE", "Black": "26383E", "Green": "3F7669",
}


def linear(channel):
    value = int(channel, 16) / 255
    return value / 12.92 if value <= .04045 else ((value + .055) / 1.055) ** 2.4


materials, colors = {}, {}
for name, hexc in palette.items():
    color = [linear(hexc[index:index + 2]) for index in (0, 2, 4)] + [1.0]
    mat = bpy.data.materials.new(f"FT_{name}")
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


def container(x, y, base, length, width, height, paint):
    box((x, y, base + height / 2), (length, width, height), paint, .008)
    for step in range(1, 7):
        for side in (-1, 1):
            box((x - length / 2 + step * length / 7, y + side * width / 2, base + height / 2),
                (.022, .025, height * .84), paint, .003)
    for z in (base + .024, base + height - .032):
        box((x, y, z), (length + .01, width + .037, .021), "Steel", .004)


def warehouse(x, y, width, depth, roof):
    box((x, y, .305), (width, depth, .55), "Cream")
    for side in (-1, 1):
        box((x, y + side * depth * .247, .650), (width + .12, depth * .535, .045),
            roof, .01, (-side * .27, 0, 0))
    box((x, y, .723), (width + .14, .042, .040), "Deep")
    for bx in (-.31, .29):
        front = y - depth / 2
        box((x + bx, front - .009, .275), (.39, .036, .407), "White")
        for index in range(5):
            box((x + bx, front - .028, .118 + index * .067), (.34, .016, .047), "Steel", .005)
    box((x, y - depth / 2 - .112, .555), (width + .10, .26, .045), "Deep")
    box((x, y - depth / 2 - .246, .552), (width + .10, .021, .038), "Ochre")



def coach(length, width, rail):
    cab = 'Green' if rail else 'Blue'
    base = .094 if rail else .075
    box((0, 0, base + .095), (length, width, .22), cab, .033)
    box((0, 0, base + .243), (length * .98, width * 1.01, .128), 'Cream', .023)
    box((0, 0, base + .312), (length * .92, width * .94, .05), cab, .024)
    for sign in (-1, 1):
        box((sign * length * .494, 0, base + .237), (.021, width * .71, .091), 'Windows')
        box((sign * length * .492, 0, base + .067), (.024, width * .89, .047), 'Deep')
        for side in (-1, 1):
            box((sign * length * .501, side * width * .38, base + .117), (.017, .041, .028), 'White')
    for side in (-1, 1):
        y = side * width * .508
        box((0, y, base + .103), (length * .93, .014, .043), 'Ochre' if rail else 'Teal')
        for slot in (-.36, -.18, 0, .18, .36):
            if slot == .18 and rail:
                continue
            box((slot * length, y, base + .236), (length * .145, .015, .08), 'Windows', .005)
        door_x = length * .19 if rail else length * .33
        box((door_x, y + side * .007, base + .188), (length * .125, .011, .197), 'Deep', .006)
        for x in (-.33, .33):
            cylinder((length * x, side * width * .43, .062), .065, .046, 'Black', (math.pi / 2, 0, 0))
    if rail:
        box((0, 0, base + .34), (.30, .24, .069), 'Steel', .013)
        box((-.30, 0, base + .34), (.33, .23, .053), 'Deep', .012)
    else:
        box((-.19, 0, base + .35), (.20, .183, .041), 'Cream', .017)
        box((length * .505, 0, base + .325), (.015, width * .60, .032), 'Ochre')


def bus():
    coach(.78, .36, False)


def train():
    coach(1.72, .45, True)


def shelter(rail):
    length = 1.28 if rail else .74
    width = .45 if rail else .30
    paint = 'Green' if rail else 'Blue'
    box((0, 0, .035), (length + .08, width + .13, .071), 'Cream')
    if rail:
        box((0, -width * .60, .075), (length + .08, .044, .017), 'Ochre')
    for x in (-length * .44, length * .44):
        box((x, width * .37, .26), (.038, .039, .46), 'Deep')
    box((0, 0, .498), (length + .09, width + .08, .075), paint, .026)
    box((0, width * .38, .30), (length * .63, .026, .236), 'Windows')
    box((0, width * .26, .173), (length * .56, .105, .045), 'Ochre')
    cylinder((length * .58, 0, .29), .015, .54, 'Deep')
    box((length * .58, 0, .55), (.118, .045, .097), paint)
    box((length * .58, -.025, .554), (.073, .009, .046), 'Cream')


def bus_stop():
    shelter(False)


def station():
    shelter(True)


models = (
    ("SM_CityBus", bus), ("SM_PassengerTrain", train),
    ("SM_BusShelter", bus_stop), ("SM_RailPlatform", station),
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
bpy.ops.wm.save_as_mainfile(filepath=str(output / "RiverValley_TransitKit.blend"))
(output / "materials.json").write_text(json.dumps(colors, indent=2), encoding="utf-8")
