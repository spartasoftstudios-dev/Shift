"""Build the River Valley housing and trade revisions at the two-metre lot scale."""

from pathlib import Path
import json
import math
import sys

import bpy
from mathutils import Matrix, Vector


output = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
output.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"

colors = {
    "Plaster": "F3D5A3", "Wood": "784C36", "Oak": "AC6F43", "Stone": "A99B84",
    "Trim": "D2AB7B", "Clay": "C76946", "Slate": "617C78", "Canvas": "EFE1BB",
    "Teal": "448A7C", "Berry": "AD5150", "Dark": "473831", "Soil": "80573F",
    "Grass": "75894E", "Wheat": "DFAB50", "Leaves": "9CAF55", "Water": "59A8B0",
    "Copper": "B47956", "Indigo": "334C70", "Ember": "FFD28A", "Iron": "665B53",
    "HearthBrick": "9C5947", "DeepSlate": "3B5366", "PaleStone": "D8C7AE",
    "HoneyThatch": "C28E47", "RoofStraw": "DBAE64", "Cedar": "AA6D49",
    "Porcelain": "E2DED1", "BlueGlass": "66A7BA", "SolarInk": "304C69",
    "HideOchre": "BE865C", "HideFawn": "D8AA72", "HideRust": "9F6249",
    "SignCream": "F0DAAD",
}


def linear(hex_value):
    value = int(hex_value, 16) / 255
    return value / 12.92 if value <= .04045 else ((value + .055) / 1.055) ** 2.4


palette = {}
materials = {}
for name, hex_value in colors.items():
    material = bpy.data.materials.new("RVM_" + name)
    material.diffuse_color = [linear(hex_value[i:i+2]) for i in (0, 2, 4)] + [1]
    materials[name] = material
    palette[material.name] = list(material.diffuse_color)


def block(name, at, size, paint, tilt=(0, 0, 0), bevel=.014):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        edge = obj.modifiers.new("Soft edges", "BEVEL")
        edge.width = min(bevel, min(size) * .24)
        edge.segments = 1
        bpy.ops.object.modifier_apply(modifier=edge.name)
    obj.rotation_euler = tilt
    obj.data.materials.append(materials[paint])
    return obj


def round_piece(name, at, radius, height, paint, top=None, sides=14, tilt=(0, 0, 0)):
    bpy.ops.mesh.primitive_cone_add(vertices=sides, radius1=radius,
        radius2=radius if top is None else top, depth=height, location=at, rotation=tilt)
    obj = bpy.context.object
    obj.name = name
    obj.data.materials.append(materials[paint])
    return obj


def mesh(name, vertices, faces, paints, indices=None):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    for paint in paints:
        data.materials.append(materials[paint])
    if indices:
        for face, index in zip(data.polygons, indices, strict=True):
            face.material_index = index
    return obj


def beam(name, a, b, width, paint):
    a, b = Vector(a), Vector(b)
    obj = block(name, (a+b)/2, (width, width, (b-a).length), paint)
    obj.rotation_euler = (b-a).to_track_quat('Z', 'Y').to_euler()
    return obj


def platform(x, y, width, depth, paint="Stone", height=.08):
    block("Lot surface", (x, y, height/2), (width, depth, height), paint)


def wall(x, y, width, depth, height, paint, bottom=.06):
    platform(x, y, width+.055, depth+.06, "Stone", .085)
    block("Building walls", (x, y, bottom+height/2), (width, depth, height), paint)


def entrance(x, y, paint="Wood", width=.205):
    block("Door jamb", (x, y+.013, .251), (width+.055, .048, .40), "Dark")
    block("Entrance", (x, y+.042, .242), (width, .031, .35), paint)
    block("Door lintel", (x, y+.022, .451), (width+.08, .062, .045), "Trim")
    block("Doorstep", (x, y+.075, .065), (width+.093, .14, .06), "Stone")
    block("Latch", (x+.061, y+.062, .238), (.026, .017, .025), "Copper")


def window(x, y, z, width=.23, height=.195, frame="Dark", sash="Trim"):
    block("Window surround", (x, y+.013, z), (width+.06, .046, height+.062), frame)
    block("Glazing", (x, y+.04, z), (width, .015, height), "Ember")
    block("Window mullion", (x, y+.05, z), (.019, .016, height), sash, bevel=0)
    block("Window sill", (x, y+.037, z-height*.58), (width+.102, .094, .033), sash)


def hip(x, y, eave, width, depth, rise, paint, ridge, trim):
    x0, x1 = x-width/2, x+width/2
    y0, y1 = y-depth/2, y+depth/2
    r0, r1 = y-ridge/2, y+ridge/2
    roof = [(x0,y0,eave),(x1,y0,eave),(x1,y1,eave),(x0,y1,eave),
            (x,r0,eave+rise),(x,r1,eave+rise)]
    undersides = [(px,py,pz-.043) for px,py,pz in roof[:4]]
    mesh("Hipped roof", roof+undersides,
         [(0,1,4),(1,2,5,4),(2,3,5),(3,0,4,5),(6,9,8,7),
          (6,7,1,0),(7,8,2,1),(8,9,3,2),(9,6,0,3)],
         [paint, trim], [0,0,0,0,1,1,1,1,1])
    beam("Ridge cap", (x,r0,eave+rise+.01), (x,r1,eave+rise+.01), .035, trim)


def gable(x, y, eave, width, depth, rise, paint, wall_paint, trim="Wood", ridge_x=0):
    x0, x1 = x-width/2, x+width/2
    y0, y1 = y-depth/2, y+depth/2
    top = x+ridge_x
    corners = [(x0,y0,eave),(x1,y0,eave),(top,y0,eave+rise),
               (x0,y1,eave),(x1,y1,eave),(top,y1,eave+rise)]
    mesh("Gable walls", corners, [(0,1,2),(3,5,4),(0,3,5,2),(1,2,5,4),(0,3,4,1)], [wall_paint])
    for side, edge in ((-1,x0),(1,x1)):
        span = abs(top-edge)
        slope = math.atan2(rise, span)
        block("Sloping roof", ((edge+top)/2, y, eave+rise/2+.028),
              (math.hypot(span,rise)+.095, depth+.16,.063), paint, (0,side*slope,0))
        for line in (.24, .53, .78):
            z = eave+rise*(1-line)+.057
            block("Roof course", (top+(edge-top)*line,y,z),
                  (.025,depth+.13,.022), trim, (0,side*slope,0), .004)
        beam("Bargeboard", (edge,y1+.075,eave+.02), (top,y1+.075,eave+rise+.054), .044, trim)


def shed(x, y, eave, width, depth, rise, paint, wall_paint):
    x0, x1 = x-width/2, x+width/2
    y0, y1 = y-depth/2, y+depth/2
    corners = [(x0,y0,eave),(x1,y0,eave),(x1,y1,eave),(x0,y1,eave),(x0,y0,eave+rise),(x0,y1,eave+rise)]
    mesh("Mono-pitch walls", corners, [(0,1,4),(1,2,5,4),(3,5,2),(0,4,5,3)], [wall_paint])
    angle = math.atan2(rise, width)
    block("Mono-pitch roof", (x,y,eave+rise/2+.033),
          (math.hypot(width,rise)+.12,depth+.145,.068), paint, (0,angle,0))
    beam("Front fascia", (x0-.04,y1+.057,eave+rise+.06), (x1+.04,y1+.057,eave+.035), .036, "DeepSlate")
    return angle


def chimney(x, y, bottom, top, width=.16, paint="HearthBrick"):
    block("Chimney", (x,y,(top+bottom)/2), (width, width*.95,top-bottom), paint)
    block("Chimney band", (x,y,top-.08), (width+.052,width+.043,.05), "Stone")
    block("Soot-dark flue", (x,y,top+.001), (width+.078,width+.066,.055), "Dark")


def planter(x, y, width, depth, z=.05):
    block("Planter", (x,y,z+.045), (width,depth,.09), "PaleStone")
    block("Planter soil", (x,y,z+.094), (width*.86,depth*.80,.019), "Soil")
    for i, offset in enumerate((-.32,0,.31)):
        round_piece("Clipped foliage", (x+offset*width,y,z+.147+(i%2)*.025),
                    min(width*.21,depth*.44), .12, "Leaves" if i%2 else "Grass",
                    top=min(width*.15,depth*.33), sides=8)


def cottage():
    wall(0,-.05,1.20,.87,.44,"Plaster")
    hip(0,-.05,.49,1.42,1.13,.32,"HoneyThatch",.42,"RoofStraw")
    chimney(.43,-.38,.44,.87)
    entrance(0,.392,"Wood")
    window(-.38,.391,.31,.205,.17)
    window(.37,.391,.31,.20,.17)
    for x in (-.53,.49):
        beam("Corner timber",(x,.407,.073),(x,.407,.467),.043,"Wood")


def croft():
    wall(-.21,-.12,.95,1.02,.49,"Stone")
    gable(-.21,-.12,.54,.98,1.035,.28,"DeepSlate","Stone","Slate")
    wall(.47,-.29,.43,.73,.35,"Wood")
    shed(.47,-.29,.40,.44,.77,.14,"Clay","Wood")
    entrance(-.20,.40,"Teal")
    window(-.50,.40,.34,.183,.152)
    planter(.48,.53,.52,.36)
    for x in (.18,.74):
        block("Croft gate post", (x,.72,.13),(.055,.057,.26),"Oak")


def longhouse():
    wall(-.08,-.225,1.43,.76,.36,"Plaster")
    # Crosswise ridge keeps this building low and broad across the street.
    parts = set(bpy.context.scene.objects)
    hip(0,0,.408,.98,1.58,.21,"RoofStraw",.96,"HoneyThatch")
    turn = Matrix.Translation(Vector((-.08,-.225,0))) @ Matrix.Rotation(math.pi/2,4,'Z')
    bpy.context.view_layer.update()
    for obj in set(bpy.context.scene.objects) - parts:
        obj.matrix_world = turn @ obj.matrix_world
    entrance(-.25,.161,"Wood",.17)
    window(-.56,.17,.28,.137,.125)
    for x in (.18,.66):
        block("Pen post", (x,.59,.13), (.06,.057,.26), "Oak")
    block("Sheep pen rail", (.42,.59,.166), (.55,.039,.058), "Wood")
    block("Sheep pen ground", (.43,.36,.035), (.55,.47,.052), "Soil")


def jetty():
    wall(0,-.11,.83,.82,.47,"Stone")
    block("Jettied floor", (0,-.08,.582), (1.055,1.015,.104), "Wood")
    block("Upper hall", (0,-.08,.903), (1.01,.96,.60), "Plaster")
    gable(0,-.08,1.20,1.06,.98,.52,"Clay","Plaster","Wood",-.10)
    entrance(.17,.311,"Wood",.185)
    for x in (-.473,0,.473):
        beam("Upper posts",(x,.42,.616),(x,.42,1.19),.053,"Wood")
    for x in (-.24,.24):
        window(x,.422,.918,.21,.26)
    beam("Timber brace",(-.47,.427,.652),(-.26,.427,.815),.038,"Wood")
    beam("Timber brace",(.47,.427,.652),(.26,.427,.815),.038,"Wood")
    beam("Gable tie",(.0,.421,1.205),(-.094,.421,1.66),.045,"Wood")


def roundhouse():
    round_piece("Round stone base",(0,-.07,.044),.475,.088,"Stone")
    round_piece("Circular plaster wall",(0,-.07,.305),.45,.50,"Plaster")
    round_piece("Thatch flare",(0,-.07,.592),.622,.155,"HoneyThatch",top=.514)
    round_piece("Conical roof",(0,-.07,.836),.518,.417,"RoofStraw",top=.09)
    round_piece("Woven roof crown",(0,-.07,1.07),.105,.078,"Wood",top=.073)
    for i in range(12):
        angle = i*math.tau/12
        a = (math.cos(angle)*.60, math.sin(angle)*.60-.07,.55)
        b = (math.cos(angle)*.515, math.sin(angle)*.515-.07,.665)
        beam("Bundled eave reed",a,b,.02,"RoofStraw")
    entrance(0,.408,"Wood",.22)
    beam("Roundhouse porch post",(-.25,.55,.085),(-.25,.55,.50),.037,"Oak")
    beam("Roundhouse porch post",(.25,.55,.085),(.25,.55,.50),.037,"Oak")
    block("Porch thatch", (0,.51,.54), (.61,.26,.095), "HoneyThatch", (.20,0,0))


def cloth_roof(z, center_y, width, depth, stripe="Berry"):
    count = 9
    for index in range(count):
        x = width*((index+.5)/count-.5)
        shade = stripe if index%2==0 else "Canvas"
        block("Awning canvas", (x,center_y,z), (width/count+.003,depth,.048), shade, (.165,0,0))
        block("Awning valance", (x,center_y+depth/2-.006,z+.018),
              (width/count+.003,.027,.104), shade, (.085,0,0))


def butcher():
    platform(0,.035,1.72,1.62,"Stone",.066)
    # Tall awning and a U-shaped service counter leave the customer side open.
    for x in (-.72,.72):
        for y in (-.55,.51):
            block("Oak awning post", (x,y,.441), (.085,.085,.84), "Wood")
        beam("Awning knee brace",(x,.515,.59),(x,.25,.84),.048,"Oak")
    block("Rear storage wall", (0,-.55,.361), (1.425,.084,.60), "Plaster")
    block("Rear storage shelf", (-.09,-.493,.561), (1.09,.19,.035), "Oak")
    block("Service counter", (0,.265,.245), (1.14,.33,.328), "Wood")
    block("Countertop", (0,.269,.427), (1.21,.37,.056), "PaleStone")
    for x in (-.451,-.303,-.15,0,.15,.303,.451):
        block("Counter plank", (x,.441,.25), (.10,.027,.272), "Oak")
    block("Wing counter", (-.61,-.041,.384), (.235,.48,.063), "PaleStone")
    cloth_roof(.903,.185,1.655,.89)
    block("Trade sign board", (0,.666,.717), (.411,.055,.14), "Dark")
    for x in (-.092,0,.092):
        round_piece("Painted maker's mark", (x,.701,.719), .046,.015, "SignCream",
                    sides=8, tilt=(math.pi/2,0,0))
    for i, x in enumerate((-.38,-.18,.08,.31)):
        round_piece("Displayed cured goods",(x,.27,.52),.061,.151 if i%2 else .14,
                    "HideRust" if i%2 else "Berry", sides=10, tilt=(.14,math.pi/2,0))
        block("Paper wrap", (x,.28,.544), (.054,.096,.03), "Canvas")
    for x,y in ((-.62,-.29),(.52,-.32),(.66,-.33)):
        block("Supply crate", (x,y,.16), (.22,.22,.18), "Oak")
        block("Crate lid", (x,y,.263), (.24,.236,.027), "Trim")


def tanning_rack(y, x0, x1, height, paints):
    for x in (x0,x1):
        beam("Drying trestle",(x,y-.13,.075),(x,y,height),.047,"Wood")
        beam("Drying trestle",(x,y+.13,.075),(x,y,height),.047,"Wood")
    block("Drying crossbar", ((x0+x1)/2,y,height), (x1-x0+.16,.08,.063), "Oak")
    for i, paint in enumerate(paints):
        center = x0+(x1-x0)*(i+.5)/len(paints)
        w = (x1-x0)/len(paints)*.45
        bottom = height - .44 - .045*(i%2)
        shapes = [(-.55,.02,height-.015),(.49,.00,height-.015),(.89,.035,height-.126),
                  (.60,.11,bottom+.17),(.87,.10,bottom+.087),(.36,.13,bottom),
                  (-.35,.144,bottom+.038),(-.84,.099,bottom+.108),(-.55,.085,bottom+.218),(-.92,.06,height-.158)]
        points = [(center+px*w,y+py,z) for px,py,z in shapes]
        points += [(px,py-.026,z) for px,py,z in points]
        faces = [tuple(range(10)),tuple(reversed(range(10,20)))]
        faces += [(i,i+10,(i+1)%10+10,(i+1)%10) for i in range(10)]
        mesh("Stretched leather", points, faces, [paint,"HideRust"], [0,0]+[1]*10)
        for x in (center-.46*w,center+.44*w):
            beam("Leather ties",(x,y+.01,height-.085),(x,y+.03,height+.042),.013,"Canvas")


def tannery():
    platform(0,0,1.78,1.76,"Soil",.045)
    wall(-.33,-.54,.85,.50,.38,"Wood")
    shed(-.33,-.54,.44,.9,.52,.16,"Slate","Wood")
    entrance(-.38,-.269,"Dark",.163)
    tanning_rack(.25,-.68,.64,.78,("HideOchre","HideFawn","HideRust"))
    tanning_rack(-.04,.17,.68,.74,("HideFawn","HideOchre"))
    for x,y,color in ((-.57,-.06,"Water"),(.43,-.52,"HideRust")):
        round_piece("Rinse vat", (x,y,.163), .16,.245, "Oak",top=.178)
        round_piece("Vat rim", (x,y,.291), .186,.039, "Iron")
        round_piece("Rinse surface", (x,y,.310), .148,.014,color)
    for x in (-.83,.83):
        for y in (-.46,.02,.74):
            block("Yard fence post", (x,y,.161), (.069,.062,.249), "Wood")
        block("Low yard fence", (x,.13,.176), (.045,1.255,.056), "Oak")
        block("Low yard fence", (x,.13,.257), (.039,1.255,.042), "Wood")
    for x in (-.44,.44):
        block("Open yard approach edge", (x,.79,.066), (.58,.077,.048), "Stone")


def smithy():
    platform(0,0,1.78,1.66,"Stone",.071)
    wall(-.27,-.26,.94,.81,.58,"HearthBrick")
    gable(-.27,-.26,.64,.99,.84,.29,"Slate","HearthBrick","DeepSlate")
    entrance(-.43,.159,"Wood",.19)
    block("Forge masonry", (.43,-.21,.326), (.50,.70,.55), "Stone")
    block("Hearth opening", (.43,.151,.366), (.318,.047,.284), "Dark")
    block("Banked coals", (.43,.177,.306), (.233,.029,.083), "Ember")
    block("Firebrick arch lintel", (.43,.181,.514), (.337,.064,.066), "HearthBrick")
    round_piece("Tapered brick chimney", (.43,-.28,1.145), .19,1.18,"HearthBrick",top=.119,sides=9)
    for z,r in ((.71,.182),(1.10,.158),(1.51,.14)):
        round_piece("Chimney stone belt", (.43,-.28,z),r,.043,"Stone",sides=9)
    round_piece("Flared chimney cap", (.43,-.28,1.765),.17,.105,"Dark",top=.204,sides=9)
    round_piece("Flue mouth", (.43,-.28,1.821),.116,.012,"Iron",sides=9)
    for x in (-.72,.68):
        beam("Forge canopy post",(x,.58,.078),(x,.58,.657),.066,"Wood")
        beam("Forge knee brace",(x,.58,.485),(x,.33,.657),.043,"Oak")
    block("Forge lean-to roof", (-.01,.361,.753), (1.52,.699,.078), "DeepSlate", (.25,0,0))
    for x in (-.51,-.23,.03,.33,.53):
        block("Lean-to roof seam", (x,.363,.798), (.019,.681,.024), "Slate", (.25,0,0))
    round_piece("Anvil stump", (.18,.47,.212), .138,.272,"Oak")
    block("Anvil body", (.18,.47,.362), (.223,.122,.099), "Iron")
    block("Anvil table", (.18,.47,.421), (.358,.157,.046), "DeepSlate")
    beam("Anvil horn",(.30,.47,.419),(.42,.47,.414),.046,"Iron")
    for x in (-.61,-.48):
        beam("Forge tools",(x,.211,.181),(x+.04,.22,.505),.019,"Dark")


def industrial_trim(x, y, width, z):
    block("Stone string course", (x,y+.014,z), (width+.052,.064,.054), "PaleStone")
    for edge in (-1,1):
        for level in range(3):
            block("Corner quoin", (x+edge*width*.461,y+.016,.153+level*.196),
                  (.088,.058,.068), "PaleStone")


def workers_row():
    platform(0,-.042,1.81,1.41,"Stone",.064)
    for i,x in enumerate((-.575,0,.575)):
        wall(x,-.072,.545,.79,.58,"HearthBrick" if i!=1 else "Clay")
        gable(x,-.072,.638,.565,.805,.34 if i==1 else .27,
              "DeepSlate","HearthBrick","Slate")
        door_x = x-.08 if i%2==0 else x+.075
        entrance(door_x,.325,"Teal" if i==1 else "Wood",.132)
        window(x+.099 if i%2==0 else x-.099,.32,.403,.139,.147)
        if i!=1:
            chimney(x-.12,-.365,.66,1.12,.13)


def mill_terraces():
    platform(0,-.04,1.84,1.43,"Stone",.068)
    for x,y,h,paint in ((-.414,-.18,1.00,"HearthBrick"),(.405,-.04,.78,"Clay")):
        wall(x,y,.794,.93,h,paint)
        gable(x,y,h+.06,.813,.95,.31,"DeepSlate",paint,"Slate",-.07)
        front = y+.465
        entrance(x-.147,front,"DeepSlate",.173)
        window(x+.161,front,.37,.205,.216)
        window(x-.11,front,.769 if x<0 else .62,.231,.175)
        industrial_trim(x,front,.747,.529)
        chimney(x+.237,y-.28,h*.87,h+.39,.132)


def yard_cottages():
    platform(0,-.035,1.80,1.51,"Stone",.071)
    for x,y,h,paint in ((-.425,-.17,.46,"Clay"),(.405,-.09,.51,"HearthBrick")):
        wall(x,y,.758,.79,h,paint)
        shed(x,y,h+.06,.777,.83,.16,"Slate",paint)
        entrance(x-.040,y+.414,"DeepSlate",.176)
        window(x+.223,y+.395,.34,.158,.163)
    round_piece("Shared vent", (0,-.325,.767),.082,.192,"HearthBrick")
    round_piece("Vent collar", (0,-.325,.865),.109,.034,"Dark")
    block("Shared doorstep", (-.04,.496,.071), (.35,.26,.045), "PaleStone")


def overseer_villa():
    wall(-.02,-.16,1.24,.96,.88,"Plaster")
    industrial_trim(-.02,.32,1.20,.552)
    roof_at = (0,-.17)
    hip(*roof_at,.929,1.46,1.16,.30,"DeepSlate",.30,"Slate")
    block("Mansard upper roof", (0,-.17,1.214), (.92,.72,.091), "DeepSlate")
    for x in (-.34,.33):
        block("Mansard dormer", (x,.17,1.098), (.278,.246,.267), "PaleStone")
        window(x,.293,1.132,.148,.133)
        gable(x,.168,1.217,.289,.251,.106,"Slate","PaleStone","DeepSlate")
    entrance(-.26,.318,"Teal")
    block("Glazed bay surround", (.34,.445,.424), (.394,.29,.52), "Stone")
    window(.34,.595,.482,.252,.294)
    hip(.34,.437,.688,.46,.353,.12,"DeepSlate",.13,"Slate")
    planter(-.61,.58,.36,.24)


def canal_loft():
    wall(.22,-.18,1.08,1.05,1.20,"HearthBrick")
    shed(.22,-.18,1.26,1.10,1.09,.399,"DeepSlate","HearthBrick")
    wall(-.56,-.045,.439,.81,.477,"Plaster")
    shed(-.56,-.045,.534,.465,.86,.159,"Slate","Plaster")
    front = .347
    entrance(-.319,front,"DeepSlate",.201)
    for x in (.105,.47):
        window(x,front,.549,.215,.26,"DeepSlate","PaleStone")
        window(x,front,1.036,.224,.304,"DeepSlate","PaleStone")
    window(-.56,.36,.351,.228,.208)
    industrial_trim(.22,front,1.048,.767)
    chimney(.62,-.415,.95,1.59,.139)


def modern_cottage():
    wall(0,-.05,1.51,.978,.47,"Canvas")
    hip(0,-.055,.522,1.75,1.19,.238,"Cedar",.20,"Wood")
    entrance(.15,.452,"Teal")
    window(-.40,.445,.352,.42,.18,"DeepSlate","PaleStone")
    platform(.15,.658,.34,.34,"PaleStone",.055)
    planter(.59,.59,.343,.28)
    block("Low covered entry", (.22,.544,.531), (.65,.393,.062), "Cedar")


def modern_gable():
    wall(-.14,-.14,.925,.958,.985,"PaleStone")
    gable(-.14,-.14,1.044,.951,.982,.49,"DeepSlate","PaleStone","Slate",.159)
    wall(.474,-.11,.453,.813,.508,"Cedar")
    shed(.474,-.11,.565,.482,.833,.177,"Slate","Cedar")
    entrance(.13,.343,"DeepSlate")
    window(-.286,.347,.686,.373,.35,"DeepSlate","Wood")
    window(.457,.302,.367,.275,.173,"DeepSlate","Wood")
    planter(-.42,.554,.455,.25)


def modern_duplex():
    platform(0,-.04,1.78,1.41,"PaleStone",.067)
    for x,y,h,paint in ((-.347,-.04,.65,"HearthBrick"),(.347,-.13,.79,"Clay")):
        wall(x,y,.667,.804,h,paint)
        gable(x,y,h+.06,.698,.832,.227,"Slate",paint,"DeepSlate",.072 if x<0 else -.072)
        entrance(x,y+.407,"Teal" if x<0 else "DeepSlate",.182)
        window(x,y+.407,.557,.236,.168,"DeepSlate","PaleStone")
        platform(x,.547,.266,.39,"PaleStone",.072)
    block("Shared entry canopy", (0,.441,.704), (1.331,.34,.065), "DeepSlate")


def courtyard():
    wall(-.18,-.10,1.105,.84,.58,"Canvas")
    wall(.36,-.28,.612,.72,1.039,"Cedar")
    block("Wide cantilever", (-.18,-.105,.688), (1.273,.985,.090), "Porcelain")
    block("Upper roof cap", (.36,-.281,1.138), (.756,.89,.099), "DeepSlate")
    block("Entry canopy", (.28,.343,.663), (.516,.622,.054), "Slate")
    entrance(.27,.349,"DeepSlate")
    window(-.215,.325,.384,.597,.287,"DeepSlate","Wood")
    window(.355,.079,.921,.394,.191,"DeepSlate","Cedar")
    planner_x = -.57
    planter(planner_x,.604,.39,.302)
    platform(.27,.531,.362,.384,"PaleStone",.055)


def solar_bungalow():
    wall(-.02,-.14,1.285,.94,.501,"Porcelain")
    shed(-.02,-.14,.56,1.31,.989,.322,"Teal","Porcelain")
    angle = math.atan2(.322,1.31)
    for x in (-.44,-.125,.191):
        z = .56+.322*(.635-x)/1.31+.087
        block("Flush solar panel", (x,-.219,z), (.277,.64,.026), "SolarInk", (0,angle,0))
        for y in (-.38,-.221,-.06):
            block("Panel line", (x,y,z+.016), (.252,.017,.009), "BlueGlass", (0,angle,0))
    block("Solar entry canopy", (.41,.335,.589), (.78,.57,.069), "DeepSlate", (-.24,0,0))
    entrance(.27,.346,"Teal")
    window(-.37,.333,.388,.414,.188,"DeepSlate","Porcelain")
    planter(.631,.482,.329,.228)


def garden_pod():
    platform(0,-.016,1.792,1.45,"PaleStone",.074)
    round_piece("Garden pod", (0,-.17,.356),.52,.58,"Porcelain",top=.46,sides=16)
    round_piece("Terraced roof skirt", (0,-.17,.652),.582,.10,"Teal",top=.526,sides=16)
    for x,y,w in ((-.273,-.36,.35),(.263,-.36,.34),(0,.04,.53)):
        planter(x,y,w,.235,.709)
    entrance(0,.353,"SolarInk")
    window(.262,.292,.391,.209,.19,"SolarInk","Porcelain")
    planter(.635,.549,.317,.234)


def sky_duplex():
    wall(0,-.102,.785,.85,.782,"Porcelain")
    block("South cantilever", (-.375,-.072,.845), (.792,1.022,.435), "Indigo")
    block("North cantilever", (.366,-.166,1.245), (.835,1.21,.462), "Teal")
    block("Lower fascia", (-.355,-.084,1.077), (.853,1.11,.067), "Porcelain")
    block("Upper fascia", (.348,-.155,1.495), (.913,1.294,.073), "Porcelain")
    for x,y,z in ((-.44,.445,.90),(.36,.45,1.264)):
        window(x,y,z,.594,.245,"SolarInk","Porcelain")
    entrance(0,.331,"SolarInk")
    planter(.62,.48,.357,.31)


def helix():
    platform(0,-.06,1.691,1.56,"PaleStone",.071)
    round_piece("Helix central shaft", (0,-.17,1.039),.347,1.93,"Indigo",top=.293,sides=14)
    for index,z in enumerate((.53,.856,1.185,1.512,1.838)):
        rotation = math.radians(-19+index*19)
        depth = .65 if index%2 else .763
        block("Offset helix floor", (0,-.17,z), (.93,depth,.138), "Teal", (0,0,rotation))
        block("Glass ribbon", (0,-.17,z+.115), (.71,depth*.78,.139), "BlueGlass", (0,0,rotation))
        block("Helix white deck", (0,-.17,z+.223), (.978,depth+.055,.062), "Porcelain", (0,0,rotation))
    round_piece("Crown lantern", (0,-.17,2.171),.235,.206,"Teal",top=.165,sides=10)
    entrance(0,.368,"SolarInk")
    planter(-.592,.457,.341,.36)


def canopy():
    platform(0,-.028,1.805,1.457,"PaleStone",.079)
    wall(.08,-.161,1.078,.746,.66,"Porcelain")
    block("Canopy roof", (.026,-.139,.962), (1.70,1.264,.126), "Teal", (.26,-.08,-.16))
    block("Canopy roof lightwell", (.125,-.314,1.079), (.915,.54,.115), "BlueGlass", (.26,-.08,-.16))
    for x in (-.68,.68):
        beam("Angled canopy legs",(x*.73,.43,.10),(x,.32,.99),.071,"Indigo")
    window(-.34,.215,.507,.296,.248,"SolarInk","Porcelain")
    entrance(0,.302,"SolarInk")


def glass_loft():
    platform(0,-.021,1.75,1.51,"PaleStone",.077)
    wall(.01,-.14,.834,.81,1.009,"Porcelain")
    round_piece("Glazed atrium", (0,-.024,1.118), .49,1.16,"BlueGlass",top=.438,sides=14)
    for z,r in ((.62,.509),(1.073,.488),(1.535,.464)):
        round_piece("Atrium bands", (0,-.024,z),r,.07,"Porcelain",sides=14)
    round_piece("Atrium cap", (0,-.024,1.708),.465,.076,"Teal",top=.432,sides=14)
    round_piece("Roof greenhouse", (0,-.024,1.851),.40,.246,"Water",top=.239,sides=16)
    round_piece("Greenhouse ridge", (0,-.024,1.981),.246,.044,"Porcelain",sides=14)
    for x in (-.214,.215):
        beam("Glazed frame",(x,.395,.254),(x,.384,1.65),.026,"Porcelain")
    entrance(0,.438,"SolarInk")
    planter(.619,.503,.329,.30)


# Only the original Modern houses use the older outward axis in Unreal.
models = (
    ("Medieval", "Medieval", "SM_VillageCottage", cottage, False),
    ("Medieval", "EraLife", "SM_GardenCroft", croft, False),
    ("Medieval", "Borough", "SM_Longhouse", longhouse, False),
    ("Medieval", "Borough", "SM_JettyHouse", jetty, False),
    ("Medieval", "Borough", "SM_Roundhouse", roundhouse, False),
    ("Industrial", "EraLife", "SM_WorkersRow", workers_row, False),
    ("Industrial", "Industry", "SM_BrickTerraces", mill_terraces, False),
    ("Industrial", "Borough", "SM_YardCottages", yard_cottages, False),
    ("Industrial", "Borough", "SM_OverseerVilla", overseer_villa, False),
    ("Industrial", "Borough", "SM_CanalLoft", canal_loft, False),
    ("Modern", "Architecture", "SM_House_Cottage", modern_cottage, True),
    ("Modern", "Architecture", "SM_House_Gable", modern_gable, True),
    ("Modern", "Architecture", "SM_House_Duplex", modern_duplex, True),
    ("Modern", "Borough", "SM_CourtyardHome", courtyard, False),
    ("Modern", "Borough", "SM_SolarBungalow", solar_bungalow, False),
    ("Futuristic", "Borough", "SM_GardenPod", garden_pod, False),
    ("Futuristic", "Borough", "SM_SkyDuplex", sky_duplex, False),
    ("Futuristic", "Borough", "SM_HelixHome", helix, False),
    ("Futuristic", "Borough", "SM_CanopyHome", canopy, False),
    ("Futuristic", "Borough", "SM_GlassLoft", glass_loft, False),
    ("Trades", "Borough", "SM_Butcher", butcher, False),
    ("Trades", "Borough", "SM_Tannery", tannery, False),
    ("Trades", "Borough", "SM_Smithy", smithy, False),
)

manifest = []
groups = {}
for era, category, name, build, flip in models:
    existing = set(bpy.context.scene.objects)
    build()
    parts = sorted(set(bpy.context.scene.objects)-existing,key=lambda obj:obj.name)
    if era not in groups:
        groups[era] = bpy.data.collections.new(era)
        bpy.context.scene.collection.children.link(groups[era])
    group = bpy.data.collections.new(name)
    groups[era].children.link(group)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in parts:
        for previous in list(obj.users_collection):
            previous.objects.unlink(obj)
        group.objects.link(obj)
        obj.select_set(True)
    bpy.context.view_layer.update()
    points = [obj.matrix_world @ vertex.co for obj in parts for vertex in obj.data.vertices]
    floor = min(point.z for point in points)
    if max(max(abs(point.x),abs(point.y)) for point in points) > 1.0:
        raise RuntimeError(f"{name} extends beyond its two-metre lot")
    for obj in parts:
        obj.location.z -= floor
    bpy.context.view_layer.update()
    resting_poses = {obj:obj.matrix_world.copy() for obj in parts}
    if flip:
        for obj in parts:
            obj.matrix_world = Matrix.Rotation(math.pi,4,'Z') @ resting_poses[obj]
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.export_scene.fbx(filepath=str(output/(name+".fbx")), use_selection=True,
                            apply_unit_scale=True, bake_anim=False,
                            mesh_smooth_type="FACE", object_types={"MESH"})
    col = sum(item["era"] == era for item in manifest)
    offset = Vector(((col-(1 if era=="Trades" else 2))*2.47, -list(groups).index(era)*3.3, 0))
    for obj in parts:
        obj.matrix_world = Matrix.Translation(offset) @ resting_poses[obj]
    manifest.append({"era":era,"category":category,"name":name,"height":max(p.z for p in points)-floor,
                     "position":list(offset),"flipped_for_unreal":flip})
    print(f"Roofline kit: {name} {manifest[-1]['height']:.3f} m",flush=True)

bpy.ops.object.select_all(action="DESELECT")
bpy.ops.wm.save_as_mainfile(filepath=str(output/"RiverValley_Rooflines.blend"))
(output/"materials.json").write_text(json.dumps(palette,indent=2),encoding="utf-8")
(output/"models.json").write_text(json.dumps(manifest,indent=2),encoding="utf-8")
