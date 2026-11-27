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


def cottage(roof, trim):
    hall(1.10, .90, .61, roof, trim)
    chimney(.28, -.28, .92)
    box((-.47, .57, .116), (.30, .17, .14), "Oak")
    box((-.47, .57, .202), (.27, .13, .068), "Leaves")
    box((0, .56, .047), (.33, .17, .048), "Stone")


def farm():
    box((0, 0, .024), (1.79, 1.70, .048), "Soil")
    for x in (-.64, -.34, -.04, .26, .56):
        box((x, -.11, .057), (.21, 1.22, .033), "Grass", bevel=.009)
        for y in (-.61, -.38, -.15, .08, .31, .54):
            for offset in (-.051, .054):
                h = .13 + abs(math.sin(x*16 + y*11)) * .064
                box((x+offset, y, .068+h/2), (.032, .033, h), "Wheat", (.13,offset*3,0), .004)
    for x in (-.79, .79):
        for y in (-.72, .23, .72):
            box((x, y, .128), (.069,.069,.247), "Wood")
        box((x, 0, .151), (.044,1.4,.047), "Oak")
    for x, y in ((-.45,.70), (-.20,.69), (.12,.67)):
        drum((x,y,.12), .111, .217, "Wheat", (0,math.pi/2,0))


def well():
    for level in range(3):
        for stone in range(12):
            a = (stone + (level % 2) * .5) * math.tau / 12
            box((.318*math.cos(a),.318*math.sin(a), .052+level*.094),
                (.18,.104,.095), "Stone", (0,0,a+math.pi/2), .013)
    drum((0,0,.154), .271, .028, "Water")
    for x in (-.4,.4):
        box((x, 0, .45), (.095,.103,.85), "Wood")
    gable(0,0,.83,.94,.59,.22,"Slate")
    drum((0,0,.57), .044, .81, "Oak", (0,math.pi/2,0))
    box((0,0,.43), (.015,.016,.27), "Trim")
    drum((0,0,.284), .076, .102, "Oak")


def wheel(at, radius, axis):
    x,y,z = at
    for index in range(12):
        angle = index * math.tau / 12
        if axis == "y":
            box((x+radius*math.cos(angle),y,z+radius*math.sin(angle)),
                (.082,.11,.17), "Oak", (0,-angle,0), .009)
        else:
            box((x,y+radius*math.cos(angle),z+radius*math.sin(angle)),
                (.10,.071,.149), "Oak", (angle,0,0), .009)
    if axis == "y":
        drum(at, .066, .18, "Iron", (math.pi/2,0,0))
        for a in (0,math.pi/3,2*math.pi/3):
            box(at, (radius*1.87,.046,.037), "Wood", (0,a,0), .005)
    else:
        drum(at, .061, .16, "Iron", (0,math.pi/2,0))
        for a in (0,math.pi/3,2*math.pi/3):
            box(at, (.051,radius*1.84,.034), "Wood", (a,0,0), .005)


def mill():
    hall(1.11, 1.03, .85, "Slate")
    wheel((.07,.653,.49),.40,"y")
    box((-.49,.662,.143), (.21,.18,.255), "Canvas")
    box((-.25,.691,.101), (.18,.19,.187), "Wheat")


def bakery():
    hall(1.32, 1.10, .70, "Clay")
    chimney(.40,-.35,1.12)
    box((-.375,.68,.365), (.62,.23,.045), "Berry", (-.13,0,0))
    box((-.38,.67,.193), (.61,.24,.064), "Oak")
    for x in (-.59,-.44,-.24,-.125):
        drum((x,.69,.247),.053,.065,"Honey", (math.pi/2,0,0), 8)


def stalls():
    box((0,0,.03), (1.74,1.61,.06), "Stone")
    for x, banner in ((-.43, "Teal"), (.43, "Berry")):
        for sx in (-.33,.33):
            for sy in (-.29,.29):
                box((x+sx,sy,.42), (.065,.065,.78), "Wood")
        for strip in range(7):
            box((x-.327+strip*.109,0,.77), (.106,.72,.049), banner if strip%2==0 else "Canvas", (.10,0,0))
        box((x,.13,.34), (.65,.39,.077), "Oak")
        for i in range(4):
            drum((x-.244+i*.161,.13,.411), .053, .085, "Honey", (math.pi/2,0,0), 8)
        box((x,-.53,.117), (.28,.26,.212), "Oak")


def council():
    hall(1.48, 1.35, .92, "Teal")
    chimney(.46,-.43,1.19)
    for x in (-.39,.39):
        box((x,.707,.48), (.087,.033,.24), "Berry")
    box((0,.785,.109), (.54,.20,.078), "Stone")
    box((0,.847,.056), (.65,.17,.054), "Stone")


def cart():
    box((0,.29,.17), (.43,.473,.063), "Oak")
    for x in (-.229,.229):
        box((x,.29,.255), (.048,.46,.149), "Wood")
        box((x*.65,-.107,.155), (.037,.54,.033), "Oak")
        wheel((x,.29,.128),.107,"x")
    box((0,.51,.249), (.436,.044,.149), "Wood")
    for x in (-.116,.116):
        box((x,.30,.27), (.155,.23,.155), "Canvas", bevel=.034)
    box((0,-.31,.299), (.204,.36,.182), "Horse")
    box((0,-.465,.370), (.147,.177,.242), "Horse", (.37,0,0))
    box((0,-.59,.445), (.129,.192,.126), "Horse", (.29,0,0))
    box((0,-.657,.417), (.114,.087,.070), "Wood")
    box((0,-.458,.392), (.055,.171,.205), "Dark", (.37,0,0))
    for x in (-.061,.061):
        for y, bend in ((-.417,.18),(-.207,-.16)):
            box((x,y,.125), (.041,.045,.237),"Horse",(bend,0,0))
            box((x,y+math.sin(bend)*.087,.024), (.057,.063,.044),"Dark")
        box((x*.64,-.557,.526), (.035,.049,.089),"Horse",(.17,0,0))
    box((0,-.13,.248), (.056,.116,.185), "Dark", (-.41,0,0))
    box((0,-.338,.346), (.22,.037,.15), "Trim")


kit = {
    "SM_VillageCottage": lambda: cottage("Clay", "Wood"),
    "SM_VillageCottageSlate": lambda: cottage("Slate", "Teal"),
    "SM_VillageWell": well, "SM_VillageFarm": farm, "SM_VillageMill": mill,
    "SM_VillageBakery": bakery, "SM_VillageMarket": stalls, "SM_VillageHall": council,
    "SM_VillageCart": cart,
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

bpy.ops.wm.save_as_mainfile(filepath=str(out / "RiverValley_Medieval.blend"))
(out / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")
