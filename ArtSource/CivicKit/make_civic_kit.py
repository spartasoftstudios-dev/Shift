"""Export the River Valley civic buildings with Blender in background mode."""

import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Euler, Vector


OUT = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"

PALETTE = {
    "Path": "CDC0A7", "Cream": "F3DEC1", "Trim": "FFF1D6", "Glass": "5D9EB2",
    "Shade": "354D5F", "Seafoam": "68BBA9", "Blue": "5B79A3", "Badge": "EBBE60",
    "Brick": "C77A61", "Terracotta": "B45040", "Apricot": "EAC480", "Ochre": "D39752",
    "Plum": "816783", "Copper": "429283", "Leaf": "7CA16A",
}


def channel(component):
    value = int(component, 16) / 255.0
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


colors = {}
materials = {}
for key, hex_color in PALETTE.items():
    name = "CC_" + key
    tint = [channel(hex_color[i:i+2]) for i in (0, 2, 4)] + [1.0]
    colors[name] = tint
    material = bpy.data.materials.new(name)
    material.diffuse_color = tint
    materials[key] = material


def box(x, y, z, w, d, h, tint, bevel=0.008):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z))
    obj = bpy.context.object
    obj.scale = (w, d, h)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        edge = obj.modifiers.new("Beveled edges", "BEVEL")
        edge.width = min(bevel, min(w, d, h) * 0.18)
        edge.segments = 1
        bpy.ops.object.modifier_apply(modifier=edge.name)
    obj.data.materials.append(materials[tint])
    return obj


def cylinder(x, y, z, radius, height, tint, top=None, sides=12):
    bpy.ops.mesh.primitive_cone_add(vertices=sides, radius1=radius,
                                   radius2=radius if top is None else top, depth=height, location=(x, y, z))
    obj = bpy.context.object
    obj.data.materials.append(materials[tint])
    return obj


def window(x, y, z, width=0.23, height=0.20):
    box(x, y, z, width + .035, .035, height + .035, "Trim")
    box(x, y - .023, z, width, .02, height, "Glass")
    box(x, y - .035, z, .017, .013, height, "Trim")


def entrance(x, y, z=.25, width=.25):
    box(x, y, z, width + .055, .043, .40, "Trim")
    box(x, y - .029, z, width, .025, .35, "Shade")
    box(x, y - .045, z + .045, width * .77, .011, .19, "Glass")


def steps(x, y, width=.43):
    box(x, y, .07, width, .18, .045, "Trim")
    box(x, y + .043, .10, width, .10, .045, "Path")


def planters(xs, y):
    for x in xs:
        box(x, y, .085, .193, .123, .069, "Path")
        for dx in (-.056, 0, .056):
            cylinder(x + dx, y, .145, .045, .07, "Leaf", top=.025, sides=7)


def pad():
    box(0, 0, .024, 1.72, 1.72, .048, "Path", .014)
    box(0, -.694, .049, 1.58, .21, .012, "Cream")


def clinic():
    pad()
    box(0, .09, .334, 1.32, .92, .57, "Cream")
    box(0, .09, .642, 1.42, 1.03, .071, "Seafoam")
    box(.34, .31, .734, .35, .28, .12, "Cream")
    box(-.16, -.48, .454, .67, .24, .047, "Seafoam")
    for x in (-.45, .34, .56):
        window(x, -.375, .34, .15)
    entrance(-.09, -.375, width=.28)
    steps(-.09, -.52)
    box(.28, -.47, .55, .254, .055, .223, "Trim")
    box(.28, -.508, .55, .164, .02, .047, "Terracotta")
    box(.28, -.51, .55, .047, .02, .164, "Terracotta")
    planters((-.63, .59), -.65)


def police():
    pad()
    box(0, .06, .412, 1.29, .90, .72, "Cream")
    box(0, .06, .795, 1.40, 1.01, .069, "Blue")
    box(.37, .18, .871, .40, .36, .125, "Shade")
    box(0, -.40, .524, 1.30, .043, .081, "Blue")
    for x in (-.46, -.25, .25, .46):
        window(x, -.406, .654, .135, .155)
    for x in (-.46, .46):
        window(x, -.406, .314, .23, .22)
    entrance(0, -.407)
    steps(0, -.55)
    shield = cylinder(0, -.439, .628, .106, .036, "Badge", sides=6)
    shield.rotation_euler.x = math.pi / 2
    box(-.65, -.58, .25, .026, .025, .41, "Shade")
    box(-.65, -.58, .456, .083, .062, .068, "Blue")


def fire():
    pad()
    box(-.12, .043, .322, 1.20, .93, .54, "Brick")
    box(-.12, .043, .614, 1.28, 1.02, .084, "Terracotta")
    box(.48, .23, .473, .38, .56, .841, "Brick")
    box(.48, .23, .925, .48, .65, .083, "Terracotta")
    window(.48, -.055, .758, .21, .19)
    for x in (-.44, .13):
        box(x, -.429, .266, .463, .057, .421, "Trim")
        box(x, -.471, .258, .40, .032, .358, "Terracotta")
        for z in (.172, .231, .29, .349):
            box(x, -.494, z, .404, .012, .009, "Brick")
        box(x, -.498, .328, .27, .011, .083, "Glass")
    box(-.15, -.45, .543, .34, .064, .065, "Shade")
    for x in (-.25, -.15, -.05):
        box(x, -.49, .543, .055, .02, .025, "Badge")
    planters((.59,), -.59)


def school():
    pad()
    for x in (-.477, .477):
        box(x, .12, .263, .50, .88, .422, "Apricot")
        box(x, .12, .496, .56, .96, .062, "Plum")
        for dx in (-.135, .135):
            window(x + dx, -.326, .306, .16, .20)
    box(0, .122, .364, .52, .91, .628, "Cream")
    box(0, .122, .702, .57, 1.00, .083, "Plum")
    entrance(0, -.349, width=.27)
    steps(0, -.49)
    clock = cylinder(0, -.359, .571, .097, .036, "Trim")
    clock.rotation_euler.x = math.pi / 2
    box(0, -.382, .591, .014, .012, .063, "Shade")
    box(.023, -.382, .570, .055, .012, .012, "Shade")
    for x in (-.53, .53):
        box(x, -.638, .138, .278, .067, .04, "Ochre")
        for dx in (-.09, .09):
            box(x + dx, -.638, .092, .035, .051, .08, "Shade")


def library():
    pad()
    box(0, .087, .36, 1.36, .91, .61, "Cream")
    box(0, .087, .701, 1.45, 1.01, .089, "Copper")
    cylinder(0, .12, .823, .338, .184, "Cream", sides=8)
    cylinder(0, .12, .994, .376, .204, "Copper", top=.075, sides=8)
    cylinder(0, .12, 1.125, .047, .061, "Badge", top=.02, sides=8)
    for x in (-.49, .49):
        window(x, -.379, .364, .26, .29)
    for x in (-.28, .28):
        box(x, -.534, .318, .070, .076, .529, "Trim")
    box(0, -.528, .594, .67, .25, .080, "Copper")
    entrance(0, -.381, width=.24)
    steps(0, -.572, .53)
    for side in (-1, 1):
        book = box(side * .073, -.662, .597, .145, .027, .081, "Badge")
        book.rotation_euler.y = side * .16


def hospital():
    pad()
    box(.05, .18, .531, 1.38, .89, .96, "Cream")
    box(.05, .18, 1.038, 1.44, .97, .075, "Seafoam")
    box(-.41, -.11, .428, .61, .61, .76, "Cream")
    box(-.41, -.11, .835, .66, .66, .071, "Blue")
    for z in (.49, .74, .92):
        for x in (-.08, .14, .36, .59):
            window(x, -.277, z, .145, .125)
    for x in (-.59, -.31):
        window(x, -.425, .64, .164, .18)
    box(.24, -.384, .42, .75, .29, .069, "Seafoam")
    entrance(.24, -.282, width=.30)
    steps(.24, -.47, .52)
    box(.64, -.379, .553, .177, .033, .18, "Trim")
    box(.64, -.401, .553, .126, .015, .038, "Brick")
    box(.64, -.401, .553, .038, .015, .126, "Brick")
    box(.26, .14, 1.09, .66, .60, .035, "Shade")
    for x in (.145, .375):
        box(x, .14, 1.113, .039, .31, .018, "Trim")
    box(.26, .14, 1.113, .23, .04, .018, "Trim")
    box(-.48, .37, 1.133, .32, .26, .135, "Path")
    planters((-.58, .62), -.62)


def college():
    pad()
    for side in (-1, 1):
        x = side * .466
        box(x, .062, .391, .52, .93, .682, "Apricot")
        box(x, .062, .765, .57, 1.01, .07, "Plum")
        box(x, .062, .82, .43, .83, .066, "Terracotta")
        for z in (.355, .627):
            for dx in (-.124, .124):
                window(x + dx, -.407, z, .147, .18)
    box(0, .197, .392, .47, .81, .68, "Cream")
    box(0, .191, .837, .40, .48, .33, "Brick")
    box(0, .19, 1.02, .48, .56, .065, "Trim")
    cylinder(0, .19, 1.115, .34, .146, "Plum", top=.24, sides=8)
    cylinder(0, .19, 1.238, .242, .102, "Plum", top=.052, sides=8)
    cylinder(0, .19, 1.323, .032, .078, "Badge", top=.016, sides=7)
    clock = cylinder(0, -.055, .928, .086, .04, "Trim")
    clock.rotation_euler.x = math.pi / 2
    box(0, -.078, .947, .015, .013, .055, "Shade")
    box(.02, -.078, .926, .054, .013, .012, "Shade")
    entrance(0, -.219, width=.26)
    steps(0, -.357, .41)
    planters((-.49, .49), -.648)


def museum():
    pad()
    box(0, .12, .362, 1.37, .91, .628, "Cream")
    box(0, .12, .708, 1.45, .99, .095, "Copper")
    box(0, .14, .802, .84, .57, .129, "Trim")
    cylinder(0, .14, .951, .375, .201, "Glass", top=.205, sides=8)
    cylinder(0, .14, 1.069, .205, .065, "Copper", top=.048, sides=8)
    box(0, -.475, .578, 1.04, .29, .092, "Cream")
    for x in (-.44, -.24, .24, .44):
        box(x, -.542, .312, .075, .081, .469, "Trim")
    for x in (-.527, .527):
        window(x, -.339, .374, .189, .238)
    entrance(0, -.353, width=.28)
    steps(0, -.664, .84)
    box(.64, -.675, .078, .23, .20, .08, "Cream")
    sculpture = cylinder(.64, -.675, .238, .091, .303, "Copper", top=.042, sides=4)
    sculpture.rotation_euler.y = -.32


def waste_transfer():
    pad()
    box(-.19, .172, .323, .97, .86, .55, "Apricot")
    box(-.19, .172, .627, 1.05, .95, .078, "Shade")
    box(-.185, -.379, .522, 1.07, .325, .080, "Ochre")
    for x in (-.64, .26):
        box(x, -.473, .302, .065, .074, .49, "Shade")
    box(-.18, -.286, .259, .63, .058, .43, "Trim")
    box(-.18, -.328, .246, .54, .039, .37, "Shade")
    for z in (.132, .205, .279, .352):
        box(-.18, -.354, z, .494, .012, .016, "Blue")
    box(.48, .214, .236, .386, .68, .375, "Brick")
    box(.48, .214, .449, .44, .72, .058, "Terracotta")
    window(.49, -.137, .301, .175, .126)
    box(.51, -.407, .153, .35, .256, .204, "Ochre")
    box(.51, -.407, .264, .367, .271, .043, "Shade")
    for x in (-.55, -.39, -.23, -.07, .09):
        stripe = box(x, -.688, .06, .035, .126, .009, "Badge")
        stripe.rotation_euler.z = -.44
    box(-.54, .38, .707, .23, .24, .13, "Blue")


def recycling():
    pad()
    box(0, .161, .321, 1.39, .85, .55, "Cream")
    box(0, .161, .614, 1.47, .93, .066, "Copper")
    for x in (-.47, .0, .47):
        box(x, .255, .661, .35, .24, .05, "Glass")
        window(x, -.271, .427, .236, .141)
    box(0, -.409, .393, 1.41, .28, .054, "Seafoam")
    for x in (-.66, .66):
        box(x, -.464, .226, .05, .052, .345, "Shade")
    for x, color in ((-.46, "Blue"), (0, "Leaf"), (.46, "Ochre")):
        box(x, -.552, .15, .323, .264, .202, color)
        box(x, -.552, .264, .345, .281, .043, "Shade")
        box(x, -.694, .165, .139, .017, .059, "Trim")
    box(-.52, .398, .694, .27, .23, .128, "Path")
    cylinder(.53, .409, .706, .072, .137, "Path", sides=8)


for index, (name, build) in enumerate((
    ("SM_CivicClinic", clinic), ("SM_CivicPolice", police), ("SM_CivicFire", fire),
    ("SM_CivicSchool", school), ("SM_CivicLibrary", library),
    ("SM_CivicHospital", hospital), ("SM_CivicCollege", college), ("SM_CivicMuseum", museum),
    ("SM_CivicWasteTransfer", waste_transfer), ("SM_CivicRecycling", recycling),
)):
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
    assert all(abs(c) < .95 for vertex in obj.data.vertices for c in vertex.co.xy)
    assert min(vertex.co.z for vertex in obj.data.vertices) >= -.001
    bpy.ops.export_scene.fbx(filepath=str(OUT / (name + ".fbx")), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_NONE", bake_space_transform=True,
                             axis_forward="-Y", axis_up="Z", add_leaf_bones=False,
                             mesh_smooth_type="FACE", bake_anim=False, use_triangles=True)
    obj.location = ((index % 3 - 1) * 2.13, (1 - index // 3) * 2.16, 0)

bpy.ops.object.select_all(action="DESELECT")
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type == "VIEW_3D":
            area.spaces.active.shading.color_type = "MATERIAL"
            region = area.spaces.active.region_3d
            region.view_rotation = Euler((math.radians(54), 0, math.radians(33)), "XYZ").to_quaternion()
            region.view_perspective = "ORTHO"
            region.view_distance = 10
            region.view_location = Vector((0, 0, .4))
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(OUT / "RiverValley_CivicKit.blend"))
(OUT / "materials.json").write_text(json.dumps(colors, indent=2) + "\n", encoding="utf-8")
