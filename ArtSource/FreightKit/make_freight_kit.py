"""Build River Valley's rail and river freight assets in Blender."""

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


def rail_terminal():
    box((0, 0, .018), (1.86, 1.87, .036), "Ballast")
    warehouse(0, .25, 1.60, .85, "Teal")
    box((0, -.59, .104), (1.67, .36, .146), "Ballast")
    box((0, -.772, .178), (1.67, .038, .031), "Ochre")
    for x, material in ((-.61, "Rust"), (.61, "Blue")):
        container(x, -.48, .18, .37, .27, .24, material)
    for x in (-.70, .70):
        box((x, .79, .37), (.04, .04, .67), "Deep")
    box((0, .79, .652), (1.4, .046, .095), "Teal")
    for x in (-.32, 0, .32):
        box((x, .754, .66), (.14, .026, .046), "White")


def port():
    box((0, 0, .018), (1.86, 1.86, .036), "Ballast")
    warehouse(0, .25, 1.53, .83, "Blue")
    for x, y, color in ((-.60, -.48, "Teal"), (.03, -.57, "Rust"), (.60, -.57, "Ochre")):
        container(x, y, .037, .40, .32, .28, color)
    box((.83, 0, .055), (.082, 1.75, .071), "White")
    for y in (-.68, 0, .68):
        cylinder((.83, y, .105), .035, .19, "Deep")


def crane():
    box((0, 0, .071), (.50, .62, .13), "Deep")
    for y in (-.24, .24):
        box((0, y, .80), (.096, .096, 1.5), "Ochre")
        box((-.36, y, 1.53), (1.25, .072, .075), "Ochre", rotation=(0, -.22, 0))
        box((.08, y, .96), (.08, .08, .68), "Bolt", rotation=(.44 * (1 if y < 0 else -1), 0, 0))
    box((0, 0, 1.22), (.26, .25, .35), "Blue")
    box((-.12, 0, 1.26), (.036, .20, .18), "Windows")
    box((-.925, 0, 1.68), (.07, .55, .076), "Ochre")
    box((-.93, 0, 1.43), (.024, .024, .46), "Deep")
    box((-.93, 0, 1.18), (.19, .14, .08), "Steel")


def bogie(x):
    for side in (-1, 1):
        cylinder((x, side * .161, .071), .07, .041, "Black", (math.pi / 2, 0, 0))
        cylinder((x, side * .186, .071), .037, .014, "Steel", (math.pi / 2, 0, 0))


def engine():
    box((0, 0, .118), (1.03, .347, .084), "Deep")
    box((-.14, 0, .274), (.70, .34, .241), "Green", .022)
    box((.314, 0, .302), (.33, .347, .304), "Ochre", .024)
    box((.321, 0, .464), (.33, .379, .069), "Deep")
    box((.481, 0, .345), (.018, .285, .101), "Windows")
    box((.492, 0, .207), (.031, .329, .050), "White")
    for side in (-1, 1):
        box((.31, side * .174, .342), (.19, .018, .099), "Windows")
        box((-.12, side * .177, .24), (.58, .022, .046), "Ochre")
        for index in range(5):
            box((-.40 + index * .065, side * .175, .317), (.028, .014, .102), "Deep")
    box((.507, .098, .293), (.031, .047, .042), "White")
    box((.507, -.098, .293), (.031, .047, .042), "White")
    cylinder((-.25, 0, .41), .035, .075, "Deep")
    for x in (-.396, -.251, .251, .396):
        bogie(x)


def railcar():
    box((0, 0, .115), (.95, .35, .078), "Black")
    box((0, 0, .157), (.94, .375, .037), "Steel")
    container(-.045, 0, .176, .75, .34, .26, "Rust")
    for x in (-.344, -.218, .218, .344):
        bogie(x)
    for x in (-.485, .485):
        box((x, 0, .117), (.059, .102, .044), "Steel")


def ship():
    rings = [
        (-1.46, .155), (-1.31, .45), (-.87, .49), (.73, .48), (1.20, .37), (1.57, .015)
    ]
    vertices = [(x, sign * width * scale, z) for scale, z in ((.80, -.17), (1.0, .08), (.95, .293))
                for x, width in rings for sign in (-1, 1)]
    ring_size = len(rings) * 2
    faces = []
    for level in range(2):
        for section in range(len(rings) - 1):
            for side in (0, 1):
                index = level * ring_size + 2 * section + side
                face = (index, index + 2, index + 2 + ring_size, index + ring_size)
                faces.append(face[::-1] if side == 0 else face)
    for level in range(2):
        for offset in (0, ring_size - 2):
            index = level * ring_size + offset
            faces.append((index, index + 1, index + 1 + ring_size, index + ring_size))
    for section in range(len(rings) - 1):
        at = ring_size * 2 + section * 2
        faces.append((at, at + 2, at + 3, at + 1))
    mesh("Hull and deck", vertices, faces, "Blue")
    box((-1.105, 0, .451), (.48, .70, .32), "White", .018)
    box((-1.035, 0, .644), (.35, .63, .113), "Windows")
    box((-1.05, 0, .725), (.44, .68, .064), "White")
    for y in (-.21, .21):
        cylinder((-1.22, y, .771), .037, .27, "Rust")
    for x, color in ((-.53, "Ochre"), (.10, "Teal"), (.72, "Rust")):
        for y in (-.226, .226):
            container(x, y, .298, .57, .37, .29, color)
    for side in (-1, 1):
        box((-.045, side * .449, .314), (2.27, .029, .030), "White")
        wake = [(-1.38, .14), (-1.90, .31), (-2.81, .76), (-2.82, .63), (-2.08, .25), (-1.54, .07)]
        mesh("White wake", [(x, side * y, .013) for x, y in wake],
             [tuple(range(len(wake))) if side > 0 else tuple(reversed(range(len(wake))))], "Foam")


models = (
    ("SM_FreightRailTerminal", rail_terminal), ("SM_FreightPort", port), ("SM_FreightQuayCrane", crane),
    ("SM_FreightLocomotive", engine), ("SM_FreightRailcar", railcar), ("SM_FreightCargoShip", ship),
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
bpy.ops.wm.save_as_mainfile(filepath=str(output / "RiverValley_FreightKit.blend"))
(output / "materials.json").write_text(json.dumps(colors, indent=2), encoding="utf-8")
