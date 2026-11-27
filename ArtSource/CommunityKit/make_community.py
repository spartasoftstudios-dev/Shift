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



def church():
    hall(1.33, 1.34, .79, "Slate")
    box((0,.44,.66),(.60,.56,1.28),"Stone")
    box((0,.44,1.31),(.69,.67,.08),"Trim")
    gable(0,.44,1.36,.68,.66,.31,"Teal")
    for side in (-1,1):
        box((side*.31,.44,1.16),(.035,.247,.24),"Dark")
    box((0,.73,.44),(.279,.044,.59),"Wood")
    box((0,.76,.92),(.105,.036,.14),"Ember")
    box((0,.46,1.74),(.034,.037,.19),"Honey")
    box((0,.46,1.78),(.139,.037,.035),"Honey")
    box((0,.79,.063),(.53,.19,.067),"Stone")


def infirmary():
    hall(1.47, 1.17, .66, "Teal", "Slate")
    box((0,.64,.61),(.36,.07,.238),"Canvas")
    box((0,.685,.61),(.073,.022,.159),"Teal")
    box((0,.685,.61),(.157,.022,.072),"Teal")
    for x in (-.55,.55):
        box((x,.70,.149),(.28,.19,.19),"Stone")
        box((x,.70,.24),(.24,.14,.096),"Leaves")
    box((0,.70,.067),(.39,.23,.070),"Stone")


def watch():
    box((0,0,.041),(1.14,1.11,.082),"Stone")
    for x in (-.432,.432):
        for y in (-.40,.40):
            box((x,y,.58),(.13,.126,1.16),"Wood")
        box((x,0,.55),(.075,1.18,.068),"Oak",(.61,0,0))
    box((0,0,.81),(1.05,.96,.102),"Oak")
    box((0,0,1.12),(1.11,1.01,.081),"Wood")
    gable(0,0,1.17,1.13,1.03,.27,"Clay")
    for x in (-.21,.21):
        drum((x,.60,.13),.114,.22,"Oak")
        drum((x,.60,.244),.089,.012,"Water")
    drum((0,.18,1.02),.143,.14,"Honey")


def solar():
    box((0,0,.05),(1.82,1.66,.1),"Stone")
    for y in (-.53,.00,.53):
        for x in (-.58,0,.58):
            box((x,y,.151),(.115,.14,.25),"Iron")
            box((x,y,.29),(.494,.369,.056),"Slate",(.36,0,0))
            box((x,y-.009,.326),(.441,.318,.023),"Teal",(.36,0,0))
            for offset in (-.10,.10):
                box((x+offset,y-.014,.34),(.012,.313,.012),"Canvas",(.36,0,0))
    box((.70,.69,.202),(.23,.25,.30),"Canvas")
    box((.70,.82,.244),(.15,.019,.071),"Teal")


def walker():
    box((0,0,.30),(.23,.14,.24),"Teal",bevel=.025)
    drum((0,0,.47),.079,.135,"Trim")
    drum((0,0,.551),.099,.048,"Wood")
    for side in (-1,1):
        box((side*.054,side*.015,.118),(.076,.083,.215),"Dark",(-side*.15,0,0),.013)
        box((side*.138,0,.30),(.049,.050,.179),"Oak",(side*.21,0,0),.009)


kit = {
    "SM_VillageChurch": church, "SM_VillageInfirmary": infirmary,
    "SM_VillageFireWatch": watch, "SM_VillageSolar": solar, "SM_VillageWalker": walker,
}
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

bpy.ops.wm.save_as_mainfile(filepath=str(out / "RiverValley_Community.blend"))
(out / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")

