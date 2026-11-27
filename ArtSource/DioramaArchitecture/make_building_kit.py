"""Run with Blender in background mode and pass an output directory after --."""
import json
import math
from pathlib import Path
import sys

import bmesh
import bpy
from mathutils import Euler, Vector

OUT = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"

PALETTE = {
    "Paving": "BAAE96", "Path": "E8CF9E", "Lawn": "85AC5D", "Leaves": "659755",
    "Bark": "9B6C47", "Cream": "F7DDA7", "Plaster": "C6DDD0", "Brick": "D87F63",
    "Clay": "C76449", "Slate": "536C99", "Dark": "475772", "Wood": "995F48",
    "Ochre": "DBA65D", "Moss": "74B4A3", "Frame": "FFF0CD", "Glass": "4B7893",
    "GlassLight": "77B9CF", "Blue": "5887AA", "Metal": "A7BEC0", "Teal": "3E9F90",
    "Rust": "C67250", "Signal": "F4B84F", "Red": "D2655B", "White": "FFF0D5",
}


def linear_channel(value):
    v = value / 255
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


colors = {}
materials = {}
for key, hex_code in PALETTE.items():
    name = "CW_" + key
    rgba = [linear_channel(int(hex_code[i:i + 2], 16)) for i in (0, 2, 4)] + [1.0]
    colors[name] = rgba
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = rgba
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Roughness"].default_value = 0.82
    materials[key] = mat


def color(obj, material):
    obj.data.materials.append(materials[material])
    return obj


def box(pos, size, material, bevel=0.007):
    bpy.ops.mesh.primitive_cube_add(size=1, location=pos)
    obj = bpy.context.object
    obj.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        modifier = obj.modifiers.new("Edge highlights", "BEVEL")
        modifier.width = min(bevel, min(size) * 0.18)
        modifier.segments = 1
        bpy.ops.object.modifier_apply(modifier=modifier.name)
    return color(obj, material)


def cylinder(pos, radius, height, material, top=None, vertices=12):
    bpy.ops.mesh.primitive_cone_add(
        vertices=vertices, radius1=radius, radius2=radius if top is None else top,
        depth=height, location=pos,
    )
    return color(bpy.context.object, material)


def roof(x, y, z, width, depth, rise, material, saw=False):
    left, right = x - width / 2, x + width / 2
    near, far = y - depth / 2, y + depth / 2
    ridge = left + width * 0.18 if saw else x
    verts = [(left, near, z), (right, near, z), (ridge, near, z + rise),
             (left, far, z), (right, far, z), (ridge, far, z + rise)]
    mesh = bpy.data.meshes.new("Roof profile")
    mesh.from_pydata(verts, [], [(0, 2, 1), (3, 4, 5), (0, 1, 4, 3), (0, 3, 5, 2), (1, 2, 5, 4)])
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("Roof profile", mesh)
    bpy.context.collection.objects.link(obj)
    return color(obj, material)


def pad(material="Paving"):
    box((0, 0, 0.025), (1.66, 1.66, 0.05), material, 0.014)


def front_window(x, y, z, w=0.22, h=0.23, glass="GlassLight"):
    box((x, y - 0.006, z), (w + 0.05, 0.032, h + 0.05), "Frame")
    box((x, y - 0.026, z), (w, 0.02, h), glass)
    box((x, y - 0.04, z), (0.021, 0.01, h), "Frame")
    box((x, y - 0.028, z - h * 0.54), (w + 0.065, 0.06, 0.027), "Frame")


def back_window(x, y, z, w=0.22, h=0.23):
    box((x, y + 0.007, z), (w + 0.05, 0.036, h + 0.05), "Frame")
    box((x, y + 0.028, z), (w, 0.02, h), "Glass")
    box((x, y + 0.041, z), (0.018, 0.01, h), "Frame")
    box((x, y + 0.026, z - h * 0.55), (w + 0.063, 0.06, 0.028), "Frame")


def side_window(x, y, z, w=0.22, h=0.23):
    box((x + 0.006, y, z), (0.032, w + 0.05, h + 0.05), "Frame")
    box((x + 0.026, y, z), (0.02, w, h), "GlassLight")


def left_window(x, y, z, w=0.22, h=0.23):
    box((x - 0.007, y, z), (0.028, w + 0.05, h + 0.05), "Frame")
    box((x - 0.025, y, z), (0.02, w, h), "Glass")
    box((x - 0.039, y, z), (0.01, 0.018, h), "Frame")


def fascia(x, y, z, w, d, material="Frame"):
    for side in (-1, 1):
        box((x + side * (w / 2 - .012), y, z), (.027, d, .032), material)


def planter(x, y):
    box((x, y, .083), (.23, .10, .07), "Clay")
    for offset, tint in ((-.07, "Ochre"), (0, "Leaves"), (.07, "Red")):
        cylinder((x + offset, y, .123), .044, .05, tint, vertices=7)


def entrance(x, y, door="Wood"):
    box((x, y - 0.011, 0.238), (0.24, 0.035, 0.382), "Frame")
    box((x, y - 0.034, 0.229), (0.181, 0.026, 0.335), door)
    box((x + 0.065, y - 0.051, 0.21), (0.025, 0.016, 0.025), "Signal")


def shrub(x, y, scale=1):
    cylinder((x, y, 0.105 * scale + 0.04), 0.021 * scale, 0.19 * scale, "Bark")
    bpy.ops.mesh.primitive_ico_sphere_add(
        subdivisions=1, radius=0.13 * scale, location=(x, y, 0.224 * scale + 0.05))
    color(bpy.context.object, "Leaves")


def house(variant):
    pad("Lawn")
    if variant == 0:
        box((0, 0.06, 0.33), (0.99, 0.91, 0.56), "Cream")
        roof(0, 0.06, 0.61, 1.13, 1.04, 0.29, "Clay")
        box((0.25, 0.30, 0.81), (0.14, 0.15, 0.36), "Brick")
        entrance(-0.15, -0.397)
        front_window(0.25, -0.397, 0.37)
        side_window(0.497, 0.18, 0.36)
        left_window(-0.497, 0.04, 0.37)
        for x in (-.25, .25):
            back_window(x, .516, .39, .20, .20)
        fascia(0, .06, .605, 1.13, 1.04)
        box((-0.15, -0.62, 0.049), (0.26, 0.41, 0.022), "Path")
        shrub(0.58, -0.58)
        planter(-.34, .68)
    elif variant == 1:
        box((-0.13, 0.10, 0.46), (0.87, 0.89, 0.82), "Plaster")
        roof(-0.13, 0.10, 0.87, 0.99, 1.02, 0.27, "Slate")
        box((0.45, 0.18, 0.26), (0.45, 0.73, 0.42), "Cream")
        box((0.45, 0.17, 0.475), (0.49, 0.77, 0.06), "Slate")
        entrance(-0.13, -0.347, "Teal")
        front_window(-0.36, -0.347, 0.65, 0.16, 0.23)
        front_window(0.08, -0.347, 0.65, 0.16, 0.23)
        side_window(0.307, 0.15, 0.67)
        left_window(-.567, .03, .65)
        left_window(-.567, .29, .34, .14, .19)
        for x in (-.38, .10):
            back_window(x, .547, .65, .16, .23)
        back_window(.44, .545, .30, .20, .20)
        fascia(-.13, .10, .866, .99, 1.02, "Blue")
        box((-0.13, -0.59, 0.052), (0.26, 0.47, 0.027), "Path")
        shrub(-0.62, -0.57)
        planter(.45, .72)
    else:
        for x in (-0.32, 0.32):
            box((x, 0.055, 0.35), (0.60, 0.96, 0.61), "Brick" if x < 0 else "Ochre")
            roof(x, 0.055, 0.655, 0.65, 1.06, 0.23, "Slate")
            entrance(x, -0.427, "Teal" if x < 0 else "Wood")
            front_window(x, -0.427, 0.53, 0.28, 0.12)
            back_window(x, .536, .42, .26, .22)
            fascia(x, .055, .652, .65, 1.06, "Blue")
            box((x, -0.63, 0.052), (0.27, 0.39, 0.026), "Path")
        side_window(.623, .18, .37, .23, .22)
        left_window(-.623, .18, .37, .23, .22)
        shrub(0.68, -0.62, 0.7)
        planter(.36, .70)


def shop(variant):
    pad()
    wall, accent, height = [("Cream", "Teal", 0.61), ("Brick", "Ochre", 1.03), ("Plaster", "Blue", 0.78)][variant]
    box((0, 0.12, height / 2 + 0.05), (1.31, 0.94, height), wall)
    box((0, 0.12, height + 0.065), (1.38, 1.02, 0.055), "Slate")
    for x in (-0.42, 0.42):
        front_window(x, -0.352, 0.29, 0.31, 0.31)
    entrance(0, -0.352, accent)
    box((0, -0.393, 0.542), (1.19, 0.09, 0.145), accent)
    for x in (-0.28, -0.14, 0, 0.14, 0.28):
        box((x, -0.449, 0.543), (0.056, 0.022, 0.039), "Cream")
    if variant == 0:
        for i in range(9):
            x = (i - 4) * 0.132
            awning = box((x, -0.46, 0.451), (0.133, 0.209, 0.043), "Red" if i % 2 else "Cream")
            awning.rotation_euler.x = 0.21
            box((x, -0.551, 0.415), (0.133, 0.032, 0.065), "Red" if i % 2 else "Cream")
        box((0.46, 0.36, 0.738), (0.26, 0.27, 0.10), "Metal")
    elif variant == 1:
        for x in (-0.45, 0, 0.45):
            front_window(x, -0.351, 0.846, 0.23, 0.23)
        box((0, -0.334, 0.643), (1.36, 0.086, 0.058), "Ochre")
        for x in (-0.46, 0.46):
            box((x, 0.18, 1.148), (0.34, 0.55, 0.13), "Brick")
    else:
        box((0, 0.27, 0.965), (0.83, 0.63, 0.29), "Blue")
        box((0, -0.052, 0.975), (0.60, 0.04, 0.15), "GlassLight")
        box((0, 0.267, 1.119), (0.90, 0.70, 0.043), "Dark")
        box((0, -0.503, 0.467), (1.39, 0.28, 0.054), "Blue")
        for x in (-0.59, 0.59):
            box((x, -0.61, 0.252), (0.045, 0.045, 0.407), "Frame")
    side_window(0.657, 0.27, 0.33, 0.32, 0.21)
    left_window(-.657, .24, .34, .30, .23)
    for x in (-.38, .38):
        back_window(x, .592, .36, .25, .23)
    box((0, .618, .326), (.23, .035, .44), accent)
    box((-.46, .69, .11), (.22, .15, .11), "Wood")
    if variant == 1:
        for x in (-.42, 0, .42):
            back_window(x, .592, .82, .20, .21)


def roller_door(x, y, width, height):
    box((x, y - 0.018, height / 2 + 0.051), (width + 0.06, 0.046, height + 0.043), "Dark")
    box((x, y - 0.046, height / 2 + 0.05), (width, 0.022, height), "Metal")
    for i in range(1, 5):
        box((x, y - 0.062, 0.05 + height * i / 5), (width, 0.012, 0.010), "Dark")


def factory(variant):
    pad()
    if variant == 0:
        box((-0.08, 0.12, 0.355), (1.28, 1.0, 0.61), "Brick")
        for x in (-0.49, -0.08, 0.33):
            roof(x, 0.12, 0.663, 0.43, 1.10, 0.23, "Slate", saw=True)
            color_panel = box((x - 0.13, -0.443, 0.723), (0.108, 0.023, 0.083), "GlassLight")
            color_panel.rotation_euler.y = -0.14
        roller_door(0.25, -0.38, 0.42, 0.42)
        front_window(-0.42, -0.382, 0.38, 0.25, 0.20)
        cylinder((0.64, 0.40, 0.49), 0.088, 0.87, "Rust", top=0.063)
        cylinder((0.64, 0.40, 0.91), 0.092, 0.062, "Dark")
    elif variant == 1:
        box((-0.26, 0.27, 0.345), (0.93, 0.77, 0.59), "Blue")
        box((-0.26, 0.27, 0.664), (0.99, 0.81, 0.055), "Dark")
        roller_door(-0.27, -0.115, 0.47, 0.37)
        for y in (-0.32, 0.29):
            cylinder((0.48, y, 0.447), 0.235, 0.76, "Metal")
            cylinder((0.48, y, 0.865), 0.235, 0.15, "Metal", top=0.10)
            cylinder((0.48, y, 0.55), 0.242, 0.065, "Blue")
        box((0.31, 0.28, 0.63), (0.59, 0.105, 0.094), "Ochre")
    else:
        box((0, 0.06, 0.32), (1.39, 1.11, 0.54), "Metal")
        roof(0, 0.06, 0.596, 1.47, 1.19, 0.24, "Rust")
        for x in (-0.37, 0.39):
            roller_door(x, -0.497, 0.50, 0.40)
        for y in (-0.30, 0.13, 0.48):
            side_window(0.697, y, 0.40, 0.19, 0.15)
        box((-0.62, -0.58, 0.078), (0.16, 0.12, 0.057), "Signal")


def plant():
    pad("Paving")
    box((-0.23, 0.18, 0.40), (0.91, 1.0, 0.70), "Cream")
    box((-0.23, 0.18, 0.774), (0.96, 1.04, 0.064), "Slate")
    box((-0.23, 0.18, 0.857), (0.58, 0.86, 0.13), "Teal")
    box((-0.23, -0.26, 0.858), (0.44, 0.044, 0.059), "GlassLight")
    roller_door(-0.36, -0.323, 0.36, 0.40)
    front_window(0.02, -0.324, 0.48, 0.17, 0.18)
    for x in (-.47, -.04):
        back_window(x, .682, .53, .22, .22)
    left_window(-.686, .32, .48, .32, .24)
    for y, h in ((0.45, 1.62), (0.05, 1.35)):
        cylinder((0.50, y, 0.13), 0.155, 0.17, "Dark")
        cylinder((0.50, y, h / 2 + 0.06), 0.113, h, "Rust", top=0.073)
        cylinder((0.50, y, h * 0.81), 0.093, 0.18, "White")
        cylinder((0.50, y, h + 0.065), 0.091, 0.065, "Dark")
    for x in (-0.61, -0.43, -0.25, -0.07):
        box((x, -0.58, 0.16), (0.12, 0.32, 0.22), "Metal")
        box((x, -0.58, 0.28), (0.085, 0.10, 0.04), "Signal")
    box((0.30, -0.55, 0.095), (0.59, 0.24, 0.09), "Teal")
    for x in (0.11, 0.30, 0.49):
        cylinder((x, -0.55, 0.25), 0.043, 0.235, "Metal")
        cylinder((x, -0.55, 0.37), 0.065, 0.032, "Signal")


kit = [
    ("Houses", "SM_House_Cottage", house, 0),
    ("Houses", "SM_House_Gable", house, 1),
    ("Houses", "SM_House_Duplex", house, 2),
    ("Shops", "SM_Shop_Market", shop, 0),
    ("Shops", "SM_Shop_Corner", shop, 1),
    ("Shops", "SM_Shop_Showroom", shop, 2),
    ("Factories", "SM_Factory_Workshop", factory, 0),
    ("Factories", "SM_Factory_Silos", factory, 1),
    ("Factories", "SM_Factory_Warehouse", factory, 2),
    ("Utilities", "SM_PowerPlant", plant, None),
]

scene = bpy.context.scene
collections = {}
for index, (group, name, build, variant) in enumerate(kit):
    before = set(scene.objects)
    build() if variant is None else build(variant)
    parts = sorted(set(scene.objects) - before, key=lambda obj: obj.name)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in parts:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = name
    obj.data.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    assert all(abs(c) < 0.99 for v in obj.data.vertices for c in v.co.xy)
    assert min(v.co.z for v in obj.data.vertices) > -0.001
    bpy.ops.export_scene.fbx(
        filepath=str(OUT / (name + ".fbx")), use_selection=True, object_types={"MESH"},
        apply_scale_options="FBX_SCALE_NONE", bake_space_transform=True, axis_forward="-Y", axis_up="Z",
        add_leaf_bones=False, mesh_smooth_type="FACE", bake_anim=False, use_triangles=True,
    )
    if group not in collections:
        collection = bpy.data.collections.new(group)
        scene.collection.children.link(collection)
        collections[group] = collection
    for collection in list(obj.users_collection):
        collection.objects.unlink(obj)
    collections[group].objects.link(obj)
    obj.location = ((index % 3 - 1) * 2.2, (1.5 - index // 3) * 2.4, 0)

bpy.ops.object.select_all(action="DESELECT")
camera_angles = Euler((math.radians(53), 0, math.radians(34)), "XYZ").to_quaternion()
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type == "VIEW_3D":
            space = area.spaces.active
            space.shading.color_type = "MATERIAL"
            space.region_3d.view_rotation = camera_angles
            space.region_3d.view_perspective = "ORTHO"
            space.region_3d.view_distance = 12
            space.region_3d.view_location = Vector((0, 0, 0.35))

bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(OUT / "CityWorkshop_BuildingKit.blend"))
(OUT / "materials.json").write_text(json.dumps(colors, indent=2) + "\n", encoding="utf-8")
