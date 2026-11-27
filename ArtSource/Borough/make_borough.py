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
    "Copper": "B47956", "Indigo": "334C70", "Glass": "FFC881", "Horse": "986344", "Honey": "F5B567", "Ember": "FFD28A", "Iron": "665B53",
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
    vertices = [(x+dx, y+dy, base+dz) for dy in (-depth/2,depth/2)
                for dx,dz in ((-half,0),(half,0),(0,slope))]
    mesh = bpy.data.meshes.new("Gable masonry")
    mesh.from_pydata(vertices, [], [(0,1,2),(5,4,3),(0,3,4,1),(1,4,5,2),(2,5,3,0)])
    obj = bpy.data.objects.new("Gable end walls", mesh)
    bpy.context.collection.objects.link(obj)
    mesh.materials.append(materials["Clay" if roof == "Slate" else "Plaster"])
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


# River Valley original meshes. Dimensions in metres, fronts on positive Y.
def wall(x,y,w,d,h,paint, roof):
    box((x,y,.04),(w+.08,d+.08,.08),"Stone")
    box((x,y,h/2+.07),(w,d,h),paint)
    if roof:
        gable(x,y,h+.07,w,d,.27,roof)
    else:
        box((x,y,h+.09),(w+.075,d+.075,.065),"Slate")

def glazing(x,y,z,w,h):
    box((x,y,z),(w,.032,h),"Dark")
    box((x,y+.021,z),(w*.82,.025,h*.81),"Ember")

def windows(x,y,z,n,span):
    for i in range(n):
        glazing(x+span*((i+.5)/n-.5),y,z,span/n*.61,.17)

def door(x,y):
    box((x,y,.23),(.20,.045,.34),"Wood")
    box((x+.052,y+.029,.21),(.026,.016,.025),"Honey")

def awning(x,y,z,w,paint):
    for i in range(7):
        box((x+w*((i+.5)/7-.5),y,z),(w/7,.28,.045),paint if i%2==0 else "Canvas",(.15,0,0))
    for dx in (-.44,.44):
        box((x+dx*w,y+.11,z*.5),(.033,.033,z),"Oak")

def tub(x,y,r,liquid):
    drum((x,y,.20),r,.35,"Oak")
    drum((x,y,.353),r+.005,.045,"Iron")
    drum((x,y,.378),r*.85,.018,liquid)

def medieval(i):
    if i==0: # shepherd's longhouse, attached lamb pen
        wall(-.13,-.19,1.29,.68,.46,"Plaster","Wheat")
        for x in (-.73,-.37,.0,.45):
            box((x,.15,.30),(.048,.043,.45),"Wood")
        for x in (.15,.42,.69):
            box((x,.62,.17),(.045,.045,.31),"Oak")
        box((.42,.62,.20),(.59,.034,.057),"Wood")
        door(-.25,.16)
    elif i==1: # jettied merchant house
        wall(0,-.12,.83,.83,.49,"Stone",None)
        box((0,-.09,.80),(1.04,.98,.49),"Plaster")
        for x in (-.47,0,.47):
            box((x,.41,.79),(.057,.042,.49),"Dark")
        gable(0,-.09,1.05,1.10,1.0,.44,"Clay")
        windows(0,.414,.80,2,.86)
        door(.17,.31)
    elif i==2: # roundhouse with conical thatch
        drum((0,-.07,.30),.50,.60,"Plaster",vertices=14)
        bpy.ops.mesh.primitive_cone_add(vertices=14,radius1=.66,radius2=.07,depth=.47,location=(0,-.07,.81))
        bpy.context.object.data.materials.append(materials["Wheat"])
        door(0,.43)
        awning(0,.54,.39,.46,"Wheat")
    else:
        wall(-.16,-.26,1.05,.71,.52,"Plaster","Clay" if i in (3,5) else "Slate")
        door(-.46,.105)
        windows(.09,.114,.37,2,.56)
        if i==3: # butcher shop, striped stall and smoked sausages
            awning(0,.42,.65,1.26,"Berry")
            box((0,.56,.20),(1.08,.32,.35),"Wood")
            for x in (-.34,-.15,.04,.23):
                drum((x,.50,.425),.045,.19,"Berry",(0,1.25,0))
        elif i==4: # clothier, bolts and hanging banners
            awning(0,.39,.66,1.23,"Teal")
            for j,p in enumerate(("Berry","Indigo","Honey","Teal")):
                x=-.41+j*.26
                drum((x,.54,.24),.089,.36,p,(1.34,0,0))
                box((x,.22,.44),(.16,.033,.25),p)
        elif i==5: # tannery yard and drying rack
            tub(-.46,.47,.22,"Horse")
            tub(.08,.53,.18,"Water")
            for x in (.38,.77):
                box((x,.24,.41),(.045,.055,.8),"Wood")
            box((.575,.24,.75),(.47,.06,.055),"Wood")
            box((.575,.25,.51),(.32,.05,.41),"Horse")
        else: # smithy furnace and anvil
            chimney(.43,-.28,1.23)
            box((.44,-.08,.34),(.51,.48,.51),"Stone")
            glazing(.44,.172,.29,.27,.24)
            drum((-.17,.49,.15),.16,.30,"Wood")
            box((-.18,.49,.342),(.37,.16,.108),"Iron")
            box((-.17,.49,.412),(.48,.17,.057),"Slate")

def street(i):
    # Mill-era housing, shopfronts and yards have a shared brick palette.
    width=(1.35,.85,1.02)[i%3]
    h=(.60,1.13,.82)[i%3]
    wall(0,-.19,width,.83,h,"Clay" if i%2==0 else "Stone","Slate" if i%3!=2 else None)
    windows(0,.241,.41,3,width)
    if h>.75: windows(0,.241,h-.08,3,width)
    door(-width*.31,.248)
    if i<3:
        chimney(width*.31,-.45,h+.40)
        if i==0: # back-to-back terraces
            door(.35,.25)
            gable(.38,.26,.45,.34,.23,.14,"Teal")
        if i==1: # overseer's villa bay window
            box((.18,.33,.43),(.38,.30,.62),"Plaster")
            glazing(.18,.49,.48,.24,.21)
        if i==2: # canal loft dormer
            wall(-.54,.03,.43,.49,.43,"Plaster","Clay")
            box((.29,-.18,.99),(.40,.47,.30),"Clay")
    elif i<6:
        awning(0,.42,.63,1.20,("Wheat","Berry","Teal")[i-3])
        if i==3:
            for x in (-.38,0,.38): tub(x,.58,.14,"Leaves")
        if i==4:
            for j,p in enumerate(("Wheat","Canvas","Berry")):
                box((-.34+j*.29,.59,.24+j*.04),(.22,.34,.4),p)
        if i==5: # clockmaker's dial
            drum((0,.275,.92),.20,.055,"Canvas",(1.57,0,0))
            box((.042,.311,.94),(.10,.018,.025),"Iron")
            box((0,.311,1.0),(.023,.018,.14),"Iron")
    else:
        if i==6:
            drum((.52,-.43,.66),.105,1.31,"Clay")
            for j in range(3): box((-.42+j*.28,.49,.21),(.25,.35,.36),"Iron")
        if i==7:
            for x in (-.42,.42):
                drum((x,.45,.32),.22,.58,"Oak")
                drum((x,.45,.57),.225,.05,"Iron")
        if i==8:
            for j in range(3):
                box((.0,.48,.13+j*.085),(1.18,.29,.073),"Oak")
            gable(0,.30,.68,1.22,.61,.19,"Teal")

def modern(i):
    wall(-.12,-.10,1.14,.87,.60,"Canvas",None)
    if i==0: # split-level courtyard house
        wall(.32,-.30,.62,.64,.97,"Wood",None)
        glazing(-.15,.352,.41,.58,.25)
        box((-.53,.51,.11),(.33,.31,.15),"Leaves")
    else: # solar bungalow, wide shed roof
        box((0,-.14,.71),(1.39,1.08,.08),"Teal",(.13,0,0))
        for x in (-.42,0,.42):
            box((x,-.16,.773),(.32,.55,.032),"Indigo",(.13,0,0))
        windows(0,.348,.46,3,1.05)
    door(.27,.35)

def future(i):
    w=(1.04,1.27,.84,1.12,.91)[i%5]
    h=(.60,.80,1.32,.73,1.02)[i%5]
    if i in (2,6,9):
        drum((0,-.13,h/2+.05),w*.53,h,"Teal",vertices=12)
        for z in (.20,h*.59,h+.04): drum((0,-.13,z),w*.57,.07,"Canvas",vertices=12)
    else:
        wall(0,-.17,w,.9,h,"Plaster" if i%2==0 else "Indigo",None)
        for z in (.25,h*.78):
            box((0,.295,z),(w*.86,.035,.09),"Water")
    door(0,.36)
    if i in (0,5): # roof gardens or produce pavilion
        tub(.23,-.20,.20,"Leaves")
        box((.21,-.18,h+.17),(.49,.42,.17),"Leaves")
    if i in (1,7): # cantilevered upper storey
        box((.19,-.09,h+.22),(1.12,.85,.40),"Teal")
        windows(.19,.35,h+.22,4,.95)
    if i in (2,8): # solar fins
        for x in (-.49,.49):
            box((x,-.1,h+.13),(.26,.88,.06),"Water",(0,x*.62,0))
    if i in (3,6): # suspended canopy and kiosk
        for x in (-.65,.65): drum((x,.52,.37),.035,.74,"Iron")
        box((0,.45,.76),(1.49,.57,.065),"Canvas")
        glazing(.16,.51,.28,.38,.22)
    if i in (4,9): # elevated greenhouse
        box((0,-.06,h+.30),(.73,.57,.43),"Water")
        box((0,-.06,h+.54),(.83,.65,.07),"Teal")
    if i>=8:
        for x in (-.48,.48):
            drum((x,.49,.29),.16,.51,"Iron")
            drum((x,.49,.52),.166,.09,"Teal")
    if i==10:
        for x in (-.35,0,.35):
            drum((x,-.28,h+.14),.12,.38,"Water")
            drum((x,-.28,h+.35),.14,.04,"Canvas")

groups=[
    (medieval,["Longhouse","JettyHouse","Roundhouse","Butcher","Clothier","Tannery","Smithy"]),
    (street,["YardCottages","OverseerVilla","CanalLoft","Greengrocer","Draper","ClockShop","IronFoundry","Cooperage","Sawmill"]),
    (modern,["CourtyardHome","SolarBungalow"]),
    (future,["GardenPod","SkyDuplex","HelixHome","CanopyHome","GlassLoft","HydroMarket","ArcadeKiosk","DesignStudio","SolarWorks","BioWorks","CellFoundry"])
]
kit={"SM_"+name:(lambda fn=fn,i=i:fn(i)) for fn,names in groups for i,name in enumerate(names)}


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
                            bake_anim=False, mesh_smooth_type="FACE", object_types={"MESH"})
    bpy.context.view_layer.objects.active = next(iter(collection.objects))
    bpy.ops.object.join()
    bpy.context.object.name = name
    for obj in collection.objects:
        obj.location.x += 2.25 * (index % 3)
        obj.location.y += 2.20 * (index // 3)

bpy.ops.wm.save_as_mainfile(filepath=str(out / "BoroughBuildings.blend"))
(out / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")



