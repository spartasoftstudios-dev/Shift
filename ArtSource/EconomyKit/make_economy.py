"""Build River Valley's neighborhood economy models in Blender."""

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
    "EconomyHeadlight": "FFF0D9", "EconomyTaillight": "B55743",
}


def linear(channel):
    value = int(channel, 16) / 255
    return value / 12.92 if value <= .04045 else ((value + .055) / 1.055) ** 2.4


materials, colors = {}, {}
for name, hexc in palette.items():
    color = [linear(hexc[index:index + 2]) for index in (0, 2, 4)] + [1.0]
    mat = bpy.data.materials.new(f"RV_{name}")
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



def sign(text, x, y, z, width, paint="White", back=False):
    font = bpy.data.curves.new(text, type="FONT")
    font.body = text
    font.align_x = "CENTER"
    font.align_y = "CENTER"
    font.size = .15
    font.extrude = .002
    obj = bpy.data.objects.new(text, font)
    bpy.context.collection.objects.link(obj)
    obj.location = (x, y, z)
    obj.rotation_euler = (math.pi / 2, 0, 0 if back else math.pi)
    obj.data.materials.append(materials[paint])
    bpy.context.view_layer.update()
    scale = width / obj.dimensions.x
    obj.scale = (scale, scale, scale)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.convert(target="MESH")


def storefront(x, y, z, w, h, trim):
    box((x, y, z), (w + .045, .027, h + .043), trim, .005)
    box((x, y + .016, z), (w, .014, h), "CW_Glass", .004)
    box((x, y + .026, z), (.013, .009, h), trim, .003)
    box((x, y + .026, z + h * .24), (w, .009, .014), "CW_GlassLight", .002)


def planted(x, y):
    box((x, y, .095), (.18, .17, .12), "Brick", .014)
    cylinder((x, y, .166), .071, .108, "Pine")
    cylinder((x, y, .215), .061, .070, "Mint")


def alder_basket():
    box((0, 0, .018), (1.92, 1.83, .036), "Concrete")
    box((0, -.18, .363), (1.62, 1.12, .69), "Cream")
    box((0, -.19, .731), (1.71, 1.19, .099), "Green")
    box((0, -.20, .790), (1.56, 1.04, .035), "Deep")
    for x in (-.48, 0, .48):
        storefront(x, .389, .291, .4, .389, "Deep")
    box((0, .43, .591), (1.57, .122, .201), "Deep")
    sign("ALDER BASKET", .08, .495, .594, 1.08)
    box((0, -.754, .657), (1.38, .037, .167), "Deep")
    sign("ALDER BASKET", 0, -.776, .659, 1.08, back=True)
    cylinder((.63, .500, .59), .066, .015, "Lime", (math.pi / 2, 0, 0))
    box((.63, .510, .59), (.026, .008, .084), "Green", .004, (0, -.58, 0))
    for stripe in range(10):
        x = (stripe - 4.5) * .158
        box((x, .58, .467), (.157, .294, .035), "Cream" if stripe % 2 else "Mint", .005, (-.15, 0, 0))
    for x in (-.76, .76):
        box((x, .69, .233), (.031, .031, .39), "Green")
        planted(x, .795)
    for x in (-.52, .52):
        box((x, -.38, .833), (.22, .28, .058), "Steel")
        for offset in (-.055, 0, .055):
            box((x + offset, -.38, .866), (.022, .237, .009), "Deep")


def millbank():
    box((0, 0, .016), (1.94, 1.81, .032), "Asphalt")
    box((-.23, -.19, .412), (1.37, 1.23, .761), "Cream")
    box((-.23, -.19, .801), (1.42, 1.28, .074), "Berry")
    for x in (-.48, .13):
        box((x, -.31, .87), (.55, .72, .074), "Navy", .009)
        box((x, -.15, .926), (.49, .25, .043), "CW_Glass", .006, (.21, 0, 0))
        storefront(x, .437, .55, .43, .132, "Berry")
    box((-.24, .447, .716), (1.27, .047, .118), "Berry")
    sign("MILLBANK FOODS", -.22, .475, .716, 1.08)
    box((-.24, -.815, .731), (1.27, .038, .118), "Berry")
    sign("MILLBANK FOODS", -.24, -.838, .731, 1.08, back=True)
    for x in (-.65, -.14):
        box((x, .447, .274), (.36, .047, .34), "Navy")
        for z in (.16, .22, .28, .34, .40):
            box((x, .474, z), (.33, .010, .010), "Steel", .001)
        box((x, .536, .085), (.47, .16, .105), "Concrete")
        for side in (-1, 1):
            box((x + side * .206, .626, .105), (.021, .021, .147), "Ochre")
    for y in (-.50, .025):
        cylinder((.65, y, .394), .203, .724, "Steel")
        cylinder((.65, y, .654), .207, .064, "Berry")
        cylinder((.65, y, .770), .159, .032, "Cream")
        cylinder((.65, y, .804), .062, .046, "Navy")
    for x, y in ((.47, .53), (.62, .69), (.75, .52)):
        box((x, y, .102), (.14, .16, .15), "Wood")
        box((x, y, .057), (.161, .18, .031), "Ochre")
    for side in (-.81, -.31):
        box((side, .774, .035), (.026, .219, .008), "Ochre", .001)


def townhomes():
    box((0, 0, .017), (1.82, 1.80, .034), "Concrete")
    for x, paint, roof in ((-.55, "Brick", "Berry"), (0, "Cream", "Navy"), (.55, "Mint", "Green")):
        box((x, -.07, .559), (.535, 1.18, 1.024), paint)
        mesh("Gable infill", [(x - .26, -.66, 1.065), (x + .26, -.66, 1.065), (x, -.66, 1.177),
             (x - .26, .52, 1.065), (x + .26, .52, 1.065), (x, .52, 1.177)],
             [(0, 1, 2), (3, 5, 4), (0, 3, 4, 1), (0, 2, 5, 3), (1, 4, 5, 2)], paint)
        for side in (-1, 1):
            box((x + side * .146, -.07, 1.134), (.319, 1.27, .063), roof, .009, (0, side * .41, 0))
        for z in (.56, .861):
            storefront(x, .53, z, .31, .205, "Cream")
            box((x, .567, z - .12), (.36, .094, .04), roof)
        box((x - .095, .537, .193), (.153, .036, .30), roof)
        box((x - .095, .62, .059), (.22, .195, .047), "Cream")
        planted(x + .15, .74)


def delivery_van():
    box((-.085, 0, .165), (.54, .282, .231), "Cream")
    box((.215, 0, .145), (.235, .273, .192), "Berry")
    box((.243, 0, .214), (.14, .242, .073), "CW_Glass", .014)
    box((-.070, 0, .057), (.66, .287, .039), "Navy")
    for x in (-.223, .22):
        for y in (-.137, .137):
            cylinder((x, y, .056), .055, .037, "Black", (math.pi / 2, 0, 0))
    for y in (-.148, .148):
        box((-.093, y, .176), (.462, .007, .061), "Berry", .001)
    sign("MILLBANK", -.085, .155, .176, .324)
    sign("MILLBANK", -.085, -.155, .176, .324, back=True)
    for y in (-.086, .086):
        box((.334, y, .131), (.013, .044, .038), "EconomyHeadlight", .003)
        box((-.360, y, .128), (.013, .039, .040), "EconomyTaillight", .003)


models = (
    ("SM_AlderBasket", alder_basket),
    ("SM_MillbankFoods", millbank),
    ("SM_Townhomes", townhomes),
    ("SM_MillbankVan", delivery_van),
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
bpy.ops.wm.save_as_mainfile(filepath=str(output / "RiverValley_EconomyKit.blend"))
(output / "materials.json").write_text(json.dumps(colors, indent=2), encoding="utf-8")
