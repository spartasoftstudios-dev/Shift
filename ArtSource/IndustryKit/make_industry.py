"""Build the River Valley village kit in Blender, at the Unreal tile scale."""
from pathlib import Path
import json
import math
import sys
import bpy
from mathutils import Vector

out = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"

colors = {
    "Plaster": "F3D5A3", "Wood": "784C36", "Oak": "AC6F43", "Stone": "A99B84",
    "Trim": "D2AB7B", "Clay": "C76946", "Slate": "617C78", "Canvas": "EFE1BB",
    "Teal": "448A7C", "Berry": "AD5150", "Dark": "473831", "Soil": "80573F",
    "Grass": "75894E", "Wheat": "DFAB50", "Leaves": "9CAF55", "Water": "59A8B0",
    "Horse": "986344", "Honey": "F5B567", "Ember": "FFD28A", "Iron": "665B53",
}

def linear(c):
    x = int(c, 16) / 255
    return x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4

materials = {}
palette = {}
for name, value in colors.items():
    material = bpy.data.materials.new("RVM_" + name)
    material.diffuse_color = [linear(value[i:i+2]) for i in (0, 2, 4)] + [1]
    materials[name] = material
    palette[material.name] = list(material.diffuse_color)


def box(at, size, paint, tilt=(0, 0, 0), bevel=.012):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    obj = bpy.context.object
    obj.dimensions = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        edge = obj.modifiers.new("Carved edges", "BEVEL")
        edge.width = min(bevel, min(size) * .21)
        edge.segments = 1
        bpy.ops.object.modifier_apply(modifier=edge.name)
    obj.rotation_euler = tilt
    obj.data.materials.append(materials[paint])


def drum(at, radius, depth, paint, tilt=(0, 0, 0), vertices=12):
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices, radius=radius, depth=depth, location=at, rotation=tilt)
    bpy.context.object.data.materials.append(materials[paint])


def gable(x, y, base, width, depth, slope, roof):
    half = width / 2
    angle = math.atan2(slope, half)
    for side in (-1, 1):
        box((x + side * half / 2, y, base + slope / 2),
            (math.hypot(slope, half) + .12, depth + .16, .075), roof, (0, side * angle, 0))
        for row in range(3):
            fraction = .22 + row * .29
            box((x + side * half * fraction, y, base + slope * (1-fraction) + .05),
                (.014, depth + .14, .022), "Trim", (0, side * angle, 0), .004)


def hall(width, depth, height, roof, trim="Wood"):
    box((0, 0, .043), (width + .13, depth + .12, .086), "Stone")
    box((0, 0, (.08 + height) / 2), (width, depth, height - .08), "Plaster")
    box((0, 0, height - .035), (width + .055, depth + .055, .076), trim)
    gable(0, 0, height, width, depth, .31, roof)
    for x in (-width/2 + .035, width/2 - .035):
        for y in (-depth/2, depth/2):
            box((x, y, height / 2), (.08, .049, height), trim)
    box((0, depth/2 + .033, .232), (.26, .06, .40), trim)
    box((.067, depth/2 + .069, .238), (.026, .025, .031), "Honey")
    for x in (-width * .31, width * .31):
        box((x, depth/2 + .048, height * .65), (.177, .045, .165), "Wood")
        box((x, depth/2 + .078, height * .65), (.132, .015, .116), "Ember")
        box((x, depth/2 + .086, height * .65), (.019, .02, .125), trim)
    for side in (-1, 1):
        box((side * (width/2 + .01), -.07, height * .61), (.038, .227, .198), trim)
        box((side * (width/2 + .034), -.07, height * .61), (.014, .172, .139), "Ember")


def chimney(x, y, height):
    box((x, y, (height + .52)/2), (.17, .15, height - .52), "Clay")
    box((x, y, height), (.205, .182, .049), "Stone")



def brickworks():
    box((0,0,.032),(1.81,1.72,.064),"Soil")
    box((-.12,-.14,.36),(1.31,.98,.65),"Clay")
    box((-.12,-.14,.637),(1.34,1.01,.08),"Trim")
    gable(-.12,-.14,.691,1.33,1.04,.26,"Slate")
    for x in (-.55,-.21,.17,.46):
        box((x,.371,.456),(.18,.028,.226),"Stone")
        box((x,.391,.457),(.139,.019,.181),"Ember")
        box((x,.402,.457),(.013,.015,.181),"Wood")
    for x in (-.68,.23):
        for row in range(6):
            box((x,.374,.12+row*.087),(.15,.039,.032),"Trim")
    box((-.25,.409,.167),(.404,.039,.282),"Wood")
    for x,y,rot in ((.59,-.45,0),(.56,-.09,0)):
        drum((x,y,.788),.126,1.49,"Clay",vertices=12)
        for rim in (.43,1.16,1.51):
            drum((x,y,rim),.141,.072,"Trim",vertices=12)
        drum((x,y,1.556),.096,.017,"Dark",vertices=12)
    box((-.29,.66,.095),(.73,.29,.087),"Oak")
    for level in range(3):
        for col in range(4-level):
            box((-.534 + col*.157 + level*.077,.644,.159+level*.061),(.139,.166,.048),"Clay",bevel=.009)


def terraces():
    box((0,0,.044),(1.79,1.41,.088),"Stone")
    box((0,-.07,.452),(1.53,1.02,.788),"Clay")
    for side in (-1,1):
        box((side*.397,-.07,.923),(.83,1.18,.068),"Slate",(side*.255,0,0))
    for z in (.21,.43,.69,.835):
        box((0,.452,z),(1.58,.043,.035),"Trim")
    for x in (-.504,0,.504):
        box((x,.478,.244),(.181,.043,.333),"Teal")
        box((x,.464,.653),(.239,.047,.229),"Trim")
        box((x,.500,.655),(.176,.023,.166),"Ember")
        box((x,.513,.655),(.02,.016,.169),"Wood")
        box((x,.573,.100),(.219,.197,.059),"Stone")
    for x in (-.47,.30):
        box((x,-.37,1.061),(.166,.172,.373),"Clay")
        box((x,-.37,1.251),(.207,.202,.054),"Stone")


kit = {"SM_RiverBrickworks": brickworks, "SM_BrickTerraces": terraces}
for index, (name, build) in enumerate(kit.items()):
    existing = set(bpy.context.scene.objects)
    build()
    collection = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(collection)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in set(bpy.context.scene.objects) - existing:
        for previous in list(obj.users_collection):
            previous.objects.unlink(obj)
        collection.objects.link(obj)
        obj.select_set(True)
    bpy.context.view_layer.update()
    floor = min((obj.matrix_world @ Vector(corner)).z for obj in collection.objects for corner in obj.bound_box)
    for obj in collection.objects:
        obj.location.z -= floor
    bpy.ops.export_scene.fbx(filepath=str(out / (name + ".fbx")), use_selection=True, apply_unit_scale=True,
                            bake_anim=False, object_types={"MESH"})
    for obj in collection.objects:
        obj.location.x += 2.25 * (index % 3)
        obj.location.y += 2.20 * (index // 3)

bpy.ops.wm.save_as_mainfile(filepath=str(out / "RiverValley_Industrial.blend"))
(out / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")


