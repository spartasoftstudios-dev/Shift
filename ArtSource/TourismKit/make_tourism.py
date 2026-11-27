"""Build River Valley's market and visitor models in Blender."""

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
    mat = bpy.data.materials.new(f"RVT_{name}")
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







def window(x, y, z, width=.26, height=.21):
    box((x, y, z), (width + .042, .025, height + .04), "Cream", .006)
    box((x, y + .018, z), (width, .015, height), "CW_Glass", .004)
    box((x, y + .027, z), (.012, .009, height), "Cream", .002)


def sign(text, at, width, paint="Cream"):
    lettering = bpy.data.curves.new(text, type="FONT")
    lettering.body = text
    lettering.align_x = "CENTER"
    lettering.align_y = "CENTER"
    lettering.extrude = .002
    obj = bpy.data.objects.new(text, lettering)
    bpy.context.collection.objects.link(obj)
    obj.location = at
    obj.rotation_euler = (math.pi / 2, 0, math.pi)
    obj.data.materials.append(materials[paint])
    bpy.context.view_layer.update()
    size = width / obj.dimensions.x
    obj.scale = (size,) * 3
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.convert(target="MESH")


def flower_box(x, y):
    box((x, y, .098), (.18, .21, .12), "Terracotta", .012)
    cylinder((x, y, .173), .064, .122, "Sage")
    cylinder((x + .024, y, .243), .035, .023, "Ochre")


def river_inn():
    box((0, 0, .017), (1.88, 1.84, .034), "Concrete")
    box((0, -.16, .679), (1.36, 1.20, 1.29), "Salmon")
    box((0, -.16, 1.349), (1.46, 1.32, .077), "Deep")
    box((0, -.18, 1.409), (1.34, 1.17, .055), "Teal")
    for x in (-.48, 0, .48):
        for z in (.69, 1.089):
            window(x, .449, z, .26, .22)
            box((x, .49, z - .128), (.30, .084, .022), "Teal", .004)
    for x in (-.47, .47):
        window(x, .449, .275, .26, .25)
    box((0, .457, .220), (.31, .029, .36), "Deep")
    box((0, .482, .233), (.224, .017, .306), "CW_GlassLight", .003)
    box((0, .495, .454), (1.19, .085, .134), "Deep")
    sign("RIVER INN", (0, .542, .455), .80)
    box((0, .590, .374), (.47, .32, .040), "Teal")
    for x in (-.55, .55):
        flower_box(x, .67)
    for z in (.64, 1.04):
        for y in (-.53, .04):
            box((.687, y, z), (.02, .25, .22), "Cream")
            box((.700, y, z), (.016, .20, .18), "CW_Glass")
    box((-.43, -.42, 1.477), (.23, .27, .091), "Tin")
    box((.29, -.32, 1.483), (.31, .24, .101), "Navy")


def market_stall(x, y, paint):
    box((x, y, .23), (.63, .31, .29), "Wood", .016)
    for end in (-1, 1):
        for edge in (-1, 1):
            box((x + end * .322, y + edge * .233, .336), (.032, .032, .608), "Cedar")
    for stripe in range(7):
        box((x + (stripe - 3) * .101, y, .647), (.102, .576, .034),
            "Cream" if stripe % 2 else paint, .004, (-.19, 0, 0))
    for i, fruit in enumerate(("Lime", "Ochre", "Terracotta")):
        at = x + (i - 1) * .18
        box((at, y + .024, .397), (.140, .151, .043), "Cedar", .006)
        for dx in (-.033, .034):
            cylinder((at + dx, y + .035, .434), .031, .041, fruit)


def river_market():
    box((0, 0, .021), (1.94, 1.86, .042), "Dust")
    for x in (-.67, 0, .67):
        box((x, .25, .043), (.32, .95, .011), "Cream", .003)
    market_stall(-.48, -.38, "Berry")
    market_stall(.47, -.35, "Teal")
    for x in (-.79, .77):
        box((x, .45, .387), (.037, .037, .68), "Cedar")
    box((0, .451, .718), (1.61, .024, .019), "Cedar", .003)
    for index, paint in enumerate(("Terracotta", "Teal", "Ochre", "Mint", "Berry", "Blue", "Ochre")):
        x = (index - 3) * .214
        verts = [(x - .061, .463, .708), (x + .061, .463, .708), (x, .458, .608)]
        mesh("Bunting", verts, [(0, 1, 2), (2, 1, 0)], paint)
    box((0, .471, .789), (.86, .067, .133), "Deep")
    sign("RIVER MARKET", (0, .509, .789), .72)
    for x in (-.7, .7):
        flower_box(x, .71)


def satchel():
    box((0, 0, .046), (.091, .129, .092), "Ochre", .011)
    box((-.048, 0, .061), (.014, .116, .049), "Berry", .006)
    for side in (-1, 1):
        box((.035, side * .049, .057), (.017, .017, .113), "Cedar", .003)


models = (
    ("SM_RiverfrontMarket", river_market),
    ("SM_RiverInn", river_inn),
    ("SM_VisitorSatchel", satchel),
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
bpy.ops.wm.save_as_mainfile(filepath=str(output / "RiverValley_TourismKit.blend"))
(output / "materials.json").write_text(json.dumps(colors, indent=2), encoding="utf-8")


