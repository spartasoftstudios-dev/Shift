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


def wheel(at, radius, axis, phase=0):
    x,y,z = at
    if axis == "x":
        bpy.ops.mesh.primitive_torus_add(location=at, rotation=(0,math.pi/2,0), major_segments=20,
            minor_segments=6, major_radius=radius*.89, minor_radius=radius*.12)
        bpy.context.object.data.materials.append(materials["Iron"])
        for angle in range(4):
            box(at,(.026,radius*1.84,.014),"Oak",(phase+angle*math.pi/4,0,0),.002)
        drum(at,radius*.26,.075,"Oak",(0,math.pi/2,0))
        return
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


def cart(phase):
    box((0,.29,.17), (.43,.473,.063), "Oak")
    for x in (-.229,.229):
        box((x,.29,.255), (.048,.46,.149), "Wood")
        box((x*.65,-.107,.155), (.037,.54,.033), "Oak")
        wheel((x,.29,.128),.107,"x",phase)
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
            bend += math.sin(phase) * (.44 if (x > 0) == (y < -.30) else -.44)
            box((x,y,.125), (.041,.045,.237),"Horse",(bend,0,0))
            box((x,y+math.sin(bend)*.087,.024), (.057,.063,.044),"Dark")
        box((x*.64,-.557,.526), (.035,.049,.089),"Horse",(.17,0,0))
    box((0,-.13,.248), (.056,.116,.185), "Dark", (-.41,0,0))
    box((0,-.338,.346), (.22,.037,.15), "Trim")


def terraces():
    box((0,0,.044),(1.79,1.41,.088),"Stone")
    box((0,-.07,.452),(1.53,1.02,.788),"Clay")
    gable(0,-.07,.846,1.53,1.02,.205,"Slate")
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


def oval(at, scale, paint):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=12, ring_count=8, location=at)
    obj = bpy.context.object
    obj.scale = scale
    obj.data.materials.append(materials[paint])
    for poly in obj.data.polygons:
        poly.use_smooth = True

def limb(a, b, radius, paint):
    start, end = Vector(a), Vector(b)
    drum((start + end) / 2, radius, (end - start).length, paint)
    bpy.context.object.rotation_euler = (end - start).to_track_quat('Z','Y').to_euler()

def villager(phase, worker):
    bob = .012 * abs(math.cos(phase))
    coat = "Teal" if worker else "Berry"
    oval((0,0,.31+bob),(.091,.066,.124),coat)
    drum((0,0,.25+bob),.085,.030,"Wood")
    oval((0,-.015,.477+bob),(.068,.061,.081),"Trim")
    oval((0,.006,.52+bob),(.072,.065,.045),"Wood")
    drum((0,-.012,.542+bob),.085 if worker else .095,.018,"Slate" if worker else "Wheat")
    oval((0,.001,.563+bob),(.068,.061,.035),"Slate" if worker else "Wheat")
    oval((0,-.072,.466+bob),(.017,.015,.019),"Trim")
    for x in (-.028,.028):
        oval((x,-.070,.49+bob),(.007,.006,.008),"Dark")
    box((0,-.061,.373+bob),(.044,.024,.073),"Berry" if worker else "Teal",(.15,0,0))
    for side in (-1,1):
        swing = side * math.sin(phase)
        knee = (side*.045,-.049*swing,.134+.014*max(0,swing))
        ankle = (side*.046,-.096*swing,.044+.028*max(0,math.cos(phase)*side))
        limb((side*.045,0,.247+bob),knee,.031,"Slate")
        limb(knee,ankle,.025,"Wood")
        oval((ankle[0],ankle[1]-.013,ankle[2]-.017),(.036,.053,.029),"Dark")
        elbow=(side*.10,.039*swing,.286+bob)
        hand=(side*.111,.069*swing-.012,.239+bob)
        limb((side*.071,0,.378+bob),elbow,.029,coat)
        limb(elbow,hand,.022,"Canvas")
        oval(hand,(.022,.021,.025),"Trim")

def wagon(phase, steam):
    if steam:
        box((0,0,.202),(.53,.96,.098),"Teal")
        box((0,.19,.367),(.49,.54,.25),"Oak")
        for z in (.283,.408):
            box((0,.19,z),(.51,.55,.025),"Iron")
        box((0,-.29,.363),(.451,.31,.28),"Teal")
        box((0,-.31,.544),(.39,.23,.14),"Water")
        box((0,-.30,.633),(.50,.37,.05),"Slate")
        drum((.156,-.40,.56),.034,.31,"Iron")
        drum((.156,-.40,.72),.047,.024,"Iron")
        drum((0,-.464,.34),.115,.075,"Iron",(math.pi/2,0,0))
        drum((0,-.51,.34),.083,.024,"Oak",(math.pi/2,0,0))
        for x in (-.17,.17):
            drum((x,-.46,.401),.029,.035,"Honey",(math.pi/2,0,0))
        for x in (-.264,.264):
            for y in (-.31,.31):
                wheel((x,y,.13),.125,"x",phase)
    else:
        cart(phase)
        for x in (-.121,.121):
            box((x,-.324,.333),(.016,.045,.129),"Berry")
        oval((0,-.309,.307),(.116,.19,.105),"Horse")
        for x in (-.07,.07):
            oval((x,-.60,.467),(.013,.015,.014),"Dark")

def croft():
    cottage("Clay","Wood")
    for x in (-.52,.52):
        box((x,.469,.35),(.045,.042,.51),"Oak",(.0,x*.61,0))
    for x in (-.58,-.33,-.08,.17):
        box((x,.71,.157),(.045,.045,.26),"Oak")
    box((-.205,.71,.181),(.80,.036,.035),"Trim")
    for i in range(6):
        oval((-.64,.31-i*.108,.14),(.095,.08,.10),"Leaves")
        oval((-.65,.33-i*.108,.235),(.026,.022,.022),"Honey")

def terrace():
    terraces()
    for x in (-.51,0,.51):
        box((x,.51,.48),(.26,.14,.035),"Teal",(.13,0,0))
        box((x,.52,.556),(.20,.08,.05),"Oak")
        for dx in (-.05,.055):
            oval((x+dx,.532,.586),(.032,.027,.035),"Leaves")
    for x in (-.74,.74):
        box((x,.44,.45),(.025,.028,.72),"Iron")
def citizen(phase, role):
    worker = role == "Porter"
    bob = .012 * abs(math.cos(phase))
    coat = {"Scribe":"Indigo","Porter":"Clay","Cyclist":"Teal"}[role]
    oval((0,0,.31+bob),(.091,.066,.124),coat)
    drum((0,0,.25+bob),.085,.030,"Wood")
    oval((0,-.015,.477+bob),(.068,.061,.081),"Copper" if role != "Porter" else "Trim")
    oval((0,.006,.52+bob),(.072,.065,.045),"Wood")
    if role == "Scribe":
        oval((0,.014,.53+bob),(.078,.077,.081),"Indigo")
        drum((0,0,.247+bob),.099,.087,"Indigo")
        box((.064,-.065,.28+bob),(.08,.035,.104),"Wood",(.07,.17,.12))
    elif role == "Porter":
        drum((0,0,.54+bob),.087,.018,"Dark")
        drum((0,0,.575+bob),.055,.066,"Dark")
        box((0,-.064,.307+bob),(.118,.027,.125),"Canvas")
    else:
        oval((0,0,.55+bob),(.078,.068,.049),"Wheat")
        box((0,.071,.331+bob),(.121,.074,.15),"Berry",bevel=.025)
        for side in (-1,1):
            box((side*.052,-.055,.356+bob),(.015,.023,.093),"Honey")
    oval((0,-.072,.466+bob),(.017,.015,.019),"Copper" if role != "Porter" else "Trim")
    for x in (-.028,.028):
        oval((x,-.070,.49+bob),(.007,.006,.008),"Dark")
    box((0,-.061,.373+bob),(.044,.024,.073),"Berry" if worker else "Teal",(.15,0,0))
    for side in (-1,1):
        swing = side * math.sin(phase)
        knee = (side*.045,-.049*swing,.134+.014*max(0,swing))
        ankle = (side*.046,-.096*swing,.044+.028*max(0,math.cos(phase)*side))
        limb((side*.045,0,.247+bob),knee,.031,"Slate")
        limb(knee,ankle,.025,"Wood")
        oval((ankle[0],ankle[1]-.013,ankle[2]-.017),(.036,.053,.029),"Dark")
        elbow=(side*.10,.039*swing,.286+bob)
        hand=(side*.111,.069*swing-.012,.239+bob)
        limb((side*.071,0,.378+bob),elbow,.029,coat)
        limb(elbow,hand,.022,"Canvas")
        oval(hand,(.022,.021,.025),"Copper" if role != "Porter" else "Trim")


def vehicle(phase, bus):
    box((0,0,.23),(.53,1.12,.116),"Indigo" if bus else "Clay")
    for y in (-.37,.37):
        for x in (-.264,.264):
            wheel((x,y,.149),.143,"x",phase)
    if bus:
        box((0,.05,.434),(.46,.86,.32),"Berry")
        for side in (-1,1):
            for i in range(4):
                box((side*.233,-.245+i*.193,.478),(.022,.146,.134),"Water")
            box((side*.243,.041,.365),(.024,.85,.022),"Honey")
        box((0,.04,.62),(.54,.97,.06),"Canvas")
        box((0,-.433,.411),(.43,.11,.245),"Indigo")
        box((0,-.387,.49),(.34,.025,.12),"Water")
    else:
        drum((0,.18,.395),.157,.61,"Teal",(math.pi/2,0,0))
        for y in (-.082,.43):
            drum((0,y,.395),.163,.031,"Iron",(math.pi/2,0,0))
        drum((0,.18,.557),.057,.034,"Honey")
        box((0,-.327,.367),(.454,.29,.19),"Clay")
        for x in (-.19,.19):
            box((x,-.26,.52),(.031,.031,.22),"Iron")
        box((0,-.30,.644),(.49,.365,.045),"Slate")
    for x in (-.182,.182):
        drum((x,-.505,.323),.035,.033,"Honey",(math.pi/2,0,0))

def tower(kind):
    floors=(14,20,17)[kind]
    material=("Indigo","Teal","Clay")[kind]
    box((0,0,.12),(1.72,1.59,.24),"Stone")
    for floor in range(floors):
        width=1.41-(.23 if floor>floors*.60 else 0)-(.24 if floor>floors*.84 else 0)
        depth=width*.91
        z=.24+floor*.29
        box((0,0,z+.145),(width,depth,.29),material)
        box((0,0,z+.035),(width+.045,depth+.045,.06),"Stone" if kind==2 else "Slate")
        for i in range(4):
            for side in (-1,1):
                paint="Glass" if (floor*3+i+side)%5 else "Water"
                box(((i-1.5)*width*.232,side*depth*.502,z+.165),(width*.157,.020,.137),paint,bevel=0)
                box((side*width*.502,(i-1.5)*depth*.232,z+.165),(.020,depth*.15,.137),paint,bevel=0)
    roof=.24+floors*.29
    box((0,0,roof+.098),(.57,.48,.196),material)
    if kind==1:
        drum((0,0,roof+.42),.039,.67,"Honey")

kit={}
for role in ("Scribe","Porter","Cyclist","Omnibus","Cistern"):
    for i in range(8):
        phase=math.tau*i/8
        kit[f"SM_{role}{i}"]=(lambda a=phase,r=role: vehicle(a,r=="Omnibus") if r in ("Omnibus","Cistern") else citizen(a,r))
for i in range(3):
    kit[f"SM_Skyline{i}"]=lambda k=i:tower(k)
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

bpy.ops.wm.save_as_mainfile(filepath=str(out / "FoundingCityLife.blend"))
(out / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")



