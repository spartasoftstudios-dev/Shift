"""Build the River Valley Industrial era kit in Blender, at the Unreal tile scale."""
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


def base(paint="Stone"):
    box((0, 0, .035), (1.80, 1.73, .07), paint)


def workshop(x, y, width, depth, height, roof="Slate"):
    box((x, y, (.07 + height) / 2), (width, depth, height - .07), "Clay")
    box((x, y, height - .035), (width + .04, depth + .04, .066), "Trim")
    gable(x, y, height, width, depth, .19, roof)
    for offset in (-.31, .31):
        window_x = x + offset * width
        box((window_x, y + depth/2 + .020, height*.69), (width*.23, .04, height*.29), "Stone")
        box((window_x, y + depth/2 + .045, height*.69), (width*.17, .018, height*.23), "Ember")
        box((window_x, y + depth/2 + .059, height*.69), (.015, .016, height*.23), "Iron")
    box((x, y + depth/2 + .03, .25), (width*.21, .06, .36), "Teal")


def monument():
    base()
    for level in range(3):
        side = .98 - level * .18
        box((0, 0, .115 + level*.08), (side, side, .097), "Trim")
    box((0, 0, .43), (.55, .55, .30), "Stone")
    box((0, .286, .43), (.28, .027, .14), "Oak")
    bpy.ops.mesh.primitive_cone_add(vertices=4, radius1=.28, radius2=.14, depth=.98,
                                    location=(0, 0, 1.05), rotation=(0, 0, math.pi/4))
    bpy.context.object.data.materials.append(materials["Plaster"])
    bpy.ops.mesh.primitive_cone_add(vertices=4, radius1=.15, depth=.23, location=(0, 0, 1.65), rotation=(0, 0, math.pi/4))
    bpy.context.object.data.materials.append(materials["Honey"])
    for x in (-.66, .66):
        for y in (-.62, .62):
            box((x, y, .27), (.12, .12, .46), "Stone")
            drum((x, y, .515), .083, .055, "Berry", vertices=8)


def village_granary():
    base("Soil")
    for x in (-.55, .55):
        for y in (-.49, .49):
            box((x, y, .15), (.15, .17, .30), "Stone")
    box((0, 0, .54), (1.28, 1.04, .58), "Oak")
    gable(0, 0, .83, 1.28, 1.04, .32, "Wheat")
    for x in (-.48, -.23, 0, .23, .48):
        box((x, .54, .55), (.046, .04, .56), "Wood")
    box((0, .58, .53), (.38, .09, .48), "Dark")
    for i in range(3):
        box((0, .63 + .052*i, .23 - .055*i), (.48, .15, .07), "Oak")


def farm(level):
    base("Soil")
    workshop(-.44, -.20, .64, .80, .52 + .09*level, "Clay")
    for i in range(5):
        x = .06 + i*.155
        box((x, .12, .084), (.085, 1.36, .042), "Grass")
        for j in range(6):
            y = -.45 + j*.228
            drum((x, y, .157), .039, .13, "Wheat", vertices=5)
    if level == 2:
        box((-.47, .52, .16), (.49, .48, .15), "Iron")
        box((-.44, .51, .29), (.31, .29, .12), "Berry")
        for x in (-.71, -.25):
            drum((x, .51, .18), .114, .076, "Dark", (0, math.pi/2, 0))


def pump(level):
    base()
    workshop(-.31, -.25, .82, .81, .64, "Slate")
    for x in ([.47] if level == 1 else [.25, .63]):
        radius = .19 if level == 2 else .27
        for offset in (-radius*.65, radius*.65):
            box((x+offset, -.32, .35), (.063, .075, .61), "Iron")
        drum((x, -.32, .76), radius, .31, "Teal")
        drum((x, -.32, .94), radius*1.10, .055, "Iron")
        box((x, -.09, .33), (.09, .16, .34), "Iron")
    box((.40, .41, .135), (.63, .43, .15), "Stone")
    box((.40, .41, .215), (.49, .28, .028), "Water")


def elevator(level):
    base("Soil")
    workshop(-.43, .10, .56, .94, .58, "Slate")
    for index in range(level + 1):
        x = .15 + (index % 2)*.46
        y = -.43 + (index // 2)*.57
        drum((x, y, .62), .205, 1.06, "Stone")
        for z in (.24, .65, 1.09):
            drum((x, y, z), .220, .042, "Iron")
        bpy.ops.mesh.primitive_cone_add(vertices=12, radius1=.22, depth=.20, location=(x, y, 1.24))
        bpy.context.object.data.materials.append(materials["Slate"])
    box((-.045, -.43, 1.25), (.08, .085, .19), "Iron")
    box((.20, -.43, 1.407), (.58, .099, .11), "Iron")


def mill(level):
    base()
    workshop(-.14, -.08, 1.14, 1.05, .88 + .27*(level-1))
    chimney(.57, -.43, 1.38 + .32*(level-1))
    drum((.63, .16, .49), .19, .12, "Iron", (0, math.pi/2, 0))
    drum((.70, .16, .49), .075, .10, "Oak", (0, math.pi/2, 0))
    for x in (-.56, -.32, -.10):
        box((x, .68, .15), (.16, .22, .14), "Canvas")


def bakery():
    base()
    workshop(-.12, -.18, 1.31, .94, .69, "Clay")
    chimney(.40, -.39, 1.34)
    box((-.12, .48, .47), (1.32, .36, .065), "Berry", (.16, 0, 0))
    for x in (-.60, -.32, .21, .46):
        box((x, .56, .167), (.17, .19, .095), "Oak")
        box((x, .56, .233), (.125, .14, .057), "Wheat")


def covered_market():
    base()
    for x in (-.70, 0, .70):
        for y in (-.55, .55):
            box((x, y, .47), (.087, .092, .86), "Iron")
    gable(0, 0, .82, 1.51, 1.35, .36, "Teal")
    for x in (-.52, 0, .52):
        box((x, .29, .28), (.40, .39, .29), "Oak")
        box((x, .29, .44), (.46, .44, .06), "Trim")
        for offset, paint in ((-.12, "Wheat"), (0, "Leaves"), (.12, "Berry")):
            drum((x + offset, .28, .51), .046, .075, paint, vertices=8)


def rail_station():
    base()
    workshop(-.15, -.25, 1.28, .84, .85)
    box((.0, .44, .19), (1.55, .54, .21), "Oak")
    box((0, .43, .77), (1.63, .61, .095), "Teal", (.12, 0, 0))
    for x in (-.73, .73):
        box((x, .64, .47), (.075, .07, .65), "Iron")
    for x in (-.53, -.30, .20, .47):
        box((x, .47, .36), (.17, .21, .18), "Oak")


def steam_locomotive():
    box((0, 0, .27), (.62, 1.45, .14), "Berry")
    for y in (-.51, -.13, .25, .53):
        for x in (-.34, .34):
            drum((x, y, .17), .17, .075, "Dark", (0, math.pi/2, 0))
            drum((x*1.11, y, .17), .09, .025, "Clay", (0, math.pi/2, 0))
    drum((0, .25, .55), .21, .87, "Teal", (math.pi/2, 0, 0))
    drum((0, .70, .55), .20, .075, "Iron", (math.pi/2, 0, 0))
    box((0, -.39, .61), (.54, .40, .55), "Teal")
    box((0, -.39, .91), (.64, .53, .08), "Dark")
    for x in (-.276, .276):
        box((x, -.32, .73), (.024, .15, .16), "Ember")
    drum((0, .52, .85), .086, .27, "Iron")
    drum((0, .52, 1.00), .108, .054, "Dark")
    drum((0, .00, .795), .078, .09, "Honey")


def borough_hall():
    base()
    workshop(0, -.13, 1.40, .98, .83, "Slate")
    box((0, .399, .80), (.51, .18, .097), "Stone")
    box((0, -.15, 1.12), (.35, .36, .63), "Clay")
    gable(0, -.15, 1.43, .34, .38, .24, "Teal")
    drum((0, .035, 1.26), .091, .036, "Canvas", (math.pi/2, 0, 0))
    box((0, .059, 1.28), (.018, .016, .070), "Iron")


def borough_infirmary():
    base()
    workshop(-.16, -.11, 1.20, 1.03, .80, "Slate")
    box((.01, .48, .85), (.27, .047, .23), "Plaster")
    box((.01, .507, .85), (.18, .023, .055), "Berry")
    box((.01, .510, .85), (.055, .025, .17), "Berry")
    for y in (-.42, -.12, .20):
        box((.55, y, .19), (.30, .23, .18), "Oak")
        drum((.55, y, .30), .12, .13, "Leaves", vertices=7)


def borough_fire():
    base()
    workshop(-.10, -.14, 1.44, .99, .72, "Clay")
    for x in (-.37, .18):
        box((x, .387, .28), (.41, .047, .39), "Berry")
        for z in (.15, .31, .43):
            box((x, .414, z), (.37, .026, .033), "Oak")
    box((.53, -.37, .91), (.33, .36, 1.65), "Clay")
    gable(.53, -.37, 1.70, .36, .37, .16, "Slate")
    box((.53, -.17, 1.53), (.20, .032, .13), "Dark")
    drum((.53, -.145, 1.51), .064, .065, "Honey")


kit = {
    "SM_FoundersMonument": monument, "SM_VillageGranary": village_granary,
    "SM_SteamFarm": lambda: farm(1), "SM_MechanisedFarm": lambda: farm(2),
    "SM_SteamWell": lambda: pump(1), "SM_TwinPumpWell": lambda: pump(2),
    "SM_GrainElevator": lambda: elevator(1), "SM_GrainTerminal": lambda: elevator(2),
    "SM_RollerMill": lambda: mill(1), "SM_RollerMillAnnex": lambda: mill(2),
    "SM_BrickBakery": bakery, "SM_CoveredMarket": covered_market,
    "SM_IndustrialRailTerminal": rail_station, "SM_SteamFreightEngine": steam_locomotive,
    "SM_BoroughHall": borough_hall, "SM_BoroughInfirmary": borough_infirmary, "SM_BoroughFire": borough_fire,
}

for index, (name, build) in enumerate(kit.items()):
    previous = set(bpy.context.scene.objects)
    build()
    parts = sorted(set(bpy.context.scene.objects) - previous, key=lambda obj: obj.name)
    collection = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(collection)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in parts:
        for current in list(obj.users_collection):
            current.objects.unlink(obj)
        collection.objects.link(obj)
        obj.select_set(True)
    bpy.context.view_layer.update()
    floor = min((obj.matrix_world @ Vector(corner)).z for obj in parts for corner in obj.bound_box)
    for obj in parts:
        obj.location.z -= floor
    bpy.ops.export_scene.fbx(filepath=str(out / f"{name}.fbx"), use_selection=True, apply_unit_scale=True,
                            bake_anim=False, object_types={"MESH"})
    for obj in parts:
        obj.location.x += 2.31 * (index % 4)
        obj.location.y -= 2.31 * (index // 4)

bpy.ops.wm.save_as_mainfile(filepath=str(out / "RiverValley_IndustrialEra.blend"))
(out / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")




