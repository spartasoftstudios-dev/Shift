"""Build the river landscape, native trees, and fountain square in Blender."""

import json
import math
import random
import struct
import sys
import zlib
from pathlib import Path

import bpy
from mathutils import Vector

out = Path(sys.argv[sys.argv.index("--") + 1])
trees_only = "--trees-only" in sys.argv
out.mkdir(parents=True, exist_ok=True)
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
bpy.context.scene.unit_settings.system = "METRIC"

colors = {
    "Meadow": (123, 174, 92), "GrassBank": (132, 182, 91),
    "Heather": (153, 185, 99), "Dune": (200, 174, 121),
    "Sand": (223, 192, 136), "Stone": (154, 156, 139),
    "RiverDeep": (44, 129, 165), "RiverMid": (55, 155, 180),
    "RiverShoal": (84, 184, 180), "RiverGlint": (139, 211, 197),
    "Limestone": (226, 199, 159), "Bluestone": (144, 152, 160),
    "Bronze": (73, 89, 98), "BenchWood": (173, 112, 68),
    "Bark": (131, 87, 55), "LeafDark": (49, 112, 98),
    "LeafMid": (90, 155, 88), "LeafLight": (159, 191, 91),
    "AmberDark": (184, 82, 69), "AmberMid": (225, 121, 73), "AmberLight": (244, 166, 93),
    "Reeds": (152, 169, 86), "Flowers": (225, 120, 115),
}


def linear(channel):
    value = channel / 255
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


palette = {key: [*map(linear, rgb), 1] for key, rgb in colors.items()}
materials = {}
for key, color in palette.items():
    material = bpy.data.materials.new(key)
    material.diffuse_color = color
    materials[key] = material


def mesh(name, verts, faces, slots, indices=None, smooth=False):
    data = bpy.data.meshes.new(name)
    data.from_pydata(verts, [], faces)
    data.update()
    uv = data.uv_layers.new(name="UVMap")
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    for slot in slots:
        data.materials.append(materials[slot])
    for polygon in data.polygons:
        polygon.use_smooth = smooth
        if indices is not None:
            polygon.material_index = indices[polygon.index]
        axis = max(range(3), key=lambda i: abs(polygon.normal[i]))
        s, t = (i for i in range(3) if i != axis)
        for loop in polygon.loop_indices:
            point = data.vertices[data.loops[loop].vertex_index].co
            uv.data[loop].uv = (point[s], point[t])
    return obj


def box(at, size, material):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    obj = bpy.context.object
    obj.dimensions = size
    obj.data.materials.append(materials[material])
    return obj


def taper(start, end, base, tip, material, sides=12):
    vector = Vector(end) - Vector(start)
    bpy.ops.mesh.primitive_cone_add(
        vertices=sides, radius1=base, radius2=tip, depth=vector.length,
        location=Vector(start) + vector / 2,
    )
    obj = bpy.context.object
    obj.rotation_euler = vector.to_track_quat("Z", "Y").to_euler()
    obj.data.materials.append(materials[material])
    for polygon in obj.data.polygons:
        polygon.use_smooth = len(polygon.vertices) == 4


def foliage(at, size, material, turn=0, subdivisions=2):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=subdivisions, radius=1, location=at)
    obj = bpy.context.object
    obj.scale = size
    obj.rotation_euler.z = turn
    obj.data.materials.append(materials[material])
    for polygon in obj.data.polygons:
        polygon.use_smooth = subdivisions == 2


def oak(x, y, scale, seed, z=0.0, autumn=False):
    rng = random.Random(seed)
    shades = ("AmberMid","AmberLight","AmberDark") if autumn else ("LeafMid","LeafLight","LeafDark")
    fork = (x - .027*scale, y + .025*scale, z + .57*scale)
    taper((x, y, z), fork, .074*scale, .045*scale, "Bark", 9)
    taper(fork, (x + .055*scale, y - .05*scale, z + 1.12*scale), .045*scale, .016*scale, "Bark", 8)
    for index in range(7):
        turn = math.tau * index / 7 + rng.uniform(-.20, .20)
        vx, vy = math.cos(turn), math.sin(turn)
        reach = rng.uniform(.205, .29) * scale
        leaf = (x + vx*reach, y + vy*reach, z + rng.uniform(.82, 1.08)*scale)
        joint = (x + vx*reach*.58, y + vy*reach*.58, leaf[2] - .15*scale)
        taper(fork, joint, .032*scale, .017*scale, "Bark", 7)
        taper(joint, leaf, .017*scale, .010*scale, "Bark", 7)
        crown = (rng.uniform(.215,.267)*scale, rng.uniform(.193,.242)*scale, rng.uniform(.205,.25)*scale)
        foliage(leaf, crown, shades[2 if index in (2, 5) else 0], turn)
        tuft = (leaf[0] + vx*.09*scale, leaf[1] + vy*.09*scale, leaf[2] + .103*scale)
        foliage(tuft, (.138*scale,.141*scale,.131*scale), shades[1 if index in (0, 1, 4, 6) else 0], turn, subdivisions=1)
    foliage((x + .02*scale,y - .06*scale,z + 1.21*scale), (.26*scale,.27*scale,.224*scale), shades[0])
    foliage((x - .15*scale,y + .014*scale,z + 1.17*scale), (.174*scale,.188*scale,.185*scale), shades[1])


def fir():
    taper((0, 0, 0), (.06, -.04, 2.66), .084, .019, "Bark", 8)
    sides = 12
    for tier, (z, radius, height) in enumerate(((.37,.65,1.25),(.80,.54,1.13),(1.20,.47,1.02),
                                                (1.62,.36,.91),(2.02,.253,.85))):
        verts = []
        for ring, (width, elevation) in enumerate(((.70,.10),(1.0,0),(.73,.31),(.34,.72))):
            for side in range(sides):
                angle = math.tau * side / sides + .32 * tier
                jagged = 1 if side % 2 == 0 else .83
                drift = .014 * tier
                verts.append((math.cos(angle)*radius*width*jagged+drift,
                              math.sin(angle)*radius*width*jagged-drift,
                              z + height*elevation - (.085 if ring == 1 and side % 2 == 0 else 0)))
        verts.append((.03+.018*tier,-.03,z+height))
        faces = [tuple(range(sides-1,-1,-1))]
        indices = [0]
        for ring in range(3):
            for side in range(sides):
                current, following = ring*sides+side, ring*sides+(side+1)%sides
                faces.append((current, following, following+sides, current+sides))
                indices.append(0 if ring == 0 else 2 if ring == 2 and side in (0, 1, 2, 3) else 1)
        for side in range(sides):
            faces.append((3*sides+side, 3*sides+(side+1)%sides, 4*sides))
            indices.append(2 if side in (0, 1, 2, 3) else 1)
        mesh("Fir canopy", verts, faces, ("LeafDark","LeafMid","LeafLight"), indices)


def bank(y):
    return -74.5 + 2.4 * math.sin(.071*y) + .7 * math.sin(.183*y+1)


def terrain_height(x, y):
    edge = max(abs(x),abs(y))
    blend = min(1, max(0, (edge-65)/15))
    if x < bank(y):
        return max(-4.5, -.21 + (x-bank(y))*.54)
    hills = 6.7 * math.exp(-((x-101)/25)**2 - ((y-24)/62)**2)
    hills += 7.1 * math.exp(-((x+3)/37)**2 - ((y+104)/27)**2)
    hills += 3.8 * math.exp(-((x-38)/48)**2 - ((y-107)/24)**2)
    undulation = .63 + .46 * math.sin(x*.20+y*.17) + .51 * math.cos(x*.12-y*.13)
    land = (hills + undulation) * blend * blend * (3 - 2 * blend)
    return land if x > bank(y)+5 else -.21 + (land + .21)*(x-bank(y))/5


def river_strip(name, columns, slots, bounds, height, select):
    rows = 193
    vertices = []
    for row in range(rows):
        y = -192 + 384 * row / (rows - 1)
        start, end = bounds(y)
        for column in range(columns):
            x = start + (end - start) * column / (columns - 1)
            vertices.append((x,y,height(x,y)))
    faces, indices = [], []
    for row in range(rows-1):
        for column in range(columns-1):
            a = row * columns + column
            faces.append((a,a+1,a+columns+1,a+columns))
            x, y = vertices[a][:2]
            indices.append(select(x,y,column))
    return mesh(name, vertices, faces, slots, indices, smooth=True)


def landscape():
    def ground_color(x, y, _column):
        tone = math.sin(x*.23+y*.16)+math.cos(y*.27-x*.04)
        if max(abs(x),abs(y)) < 69:
            return 0
        return 2 if tone > 1.45 else (1 if tone > .45 else 0)

    river_strip("Meadow hills", 131, ["Meadow","GrassBank","Heather"], lambda y: (bank(y)+3.4,192),
                terrain_height, ground_color)
    river_strip("Sandy bank", 3, ["Sand","Dune"], lambda y: (bank(y)-1.6,bank(y)+3.4),
                terrain_height, lambda x,y,column: column)
    river_strip("Shallow water", 3, ["RiverMid","RiverShoal"], lambda y: (bank(y)-9,bank(y)+1),
                lambda x,y: -.77, lambda x,y,column: column)
    river_strip("Open water", 65, ["RiverDeep","RiverMid"], lambda y: (-192,bank(y)-9),
                lambda x,y: -.77, lambda x,y,column: int(column >= 59))
    rng = random.Random(73)
    verts, faces = [], []
    for i in range(220):
        y = rng.uniform(-95,95)
        x = bank(y)-rng.uniform(2,64)
        length = rng.uniform(.28,2.0)
        width = rng.uniform(.014,.058)
        z = -.751
        a = len(verts)
        verts.extend([(x-width,y,z),(x,y-length,z),(x+width,y,z),(x+.035,y+length*.70,z)])
        faces.append((a,a+1,a+2,a+3))
    mesh("Current highlights", verts, faces, ["RiverGlint"])


def park():
    box((0,0,.018),(1.88,1.88,.036),"Bluestone")
    for x in (-.58,.58):
        for y in (-.57,.57):
            box((x,y,.049),(.59,.57,.038),"Meadow")
            oak(x,y,.54,31+int((1+x)*(1+y)*17),.065)
            for dx,dy in ((-.17,.16),(.12,.15),(-.08,-.13)):
                foliage((x+dx,y+dy,.121),(.052,.045,.043),"Flowers")
    for axis in (-1,1):
        box((axis*.77,0,.041),(.30,.28,.012),"Limestone")
        box((0,axis*.77,.041),(.28,.30,.012),"Limestone")
        for y in (-.15,.15):
            box((axis*.51,y,.088),(.048,.024,.098),"Bronze")
        box((axis*.51,0,.142),(.115,.42,.026),"BenchWood")
        box((axis*.57,0,.190),(.023,.43,.067),"BenchWood")
    taper((0,0,.038),(0,0,.095),.416,.383,"Limestone",24)
    taper((0,0,.096),(0,0,.147),.364,.364,"RiverShoal",24)
    for i in range(24):
        theta = i*math.tau/24
        a = theta + math.tau/24
        center = lambda t,r,z: (math.cos(t)*r, math.sin(t)*r,z)
        mesh("Pool coping", [center(theta,.36,.14),center(theta,.409,.14),
             center(a,.409,.14),center(a,.36,.14),center(theta,.36,.175),
             center(theta,.409,.175),center(a,.409,.175),center(a,.36,.175)],
             [(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)], ["Limestone"])
    taper((0,0,.12),(0,0,.245),.073,.031,"Bronze")


def lamp():
    taper((0,0,0),(0,0,.12),.052,.040,"Bronze")
    taper((0,0,.09),(0,0,.95),.019,.011,"Bronze",8)
    taper((0,0,.91),(0,.12,.96),.012,.009,"Bronze",8)
    taper((0,.13,.89),(0,.13,.96),.055,.026,"Limestone",8)
    taper((0,.13,.95),(0,.13,1.00),.060,.018,"Bronze",8)


def meadow_texture():
    rng = random.Random(1865)
    fields = [(count, weight, [rng.random() for _ in range(count*count)])
              for count,weight in ((5,.40),(17,.29),(41,.20),(90,.11))]

    def sample(x, y, count, values):
        px,py = x*count,y*count
        a,b = int(px),int(py)
        u,v = px-a,py-b
        u,v = u*u*(3-2*u),v*v*(3-2*v)
        at = lambda dx,dy: values[((b+dy)%count)*count+(a+dx)%count]
        return (at(0,0)*(1-u)+at(1,0)*u)*(1-v)+(at(0,1)*(1-u)+at(1,1)*u)*v

    def chunk(kind, data):
        return struct.pack(">I",len(data)) + kind + data + struct.pack(">I",zlib.crc32(kind+data))

    size = 256
    scanlines = bytearray()
    for yy in range(size):
        scanlines.append(0)
        for xx in range(size):
            value = sum(weight*sample(xx/size,yy/size,n,values) for n,weight,values in fields)
            value = min(1,max(0,(value-.29)*2.3))
            # Broad irregular stains with a second finer mottling, wrapped in both axes.
            shade = int(26+203*value+10*rng.random())
            scanlines.extend((shade, shade, shade))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR",struct.pack(">2I5B",size,size,8,2,0,0,0))
    png += chunk(b"IDAT",zlib.compress(scanlines,9)) + chunk(b"IEND",b"")
    (out / "T_MeadowDetail.png").write_bytes(png)


def export(name, build):
    previous = set(bpy.data.objects)
    build()
    new = set(bpy.data.objects) - previous
    bpy.ops.object.select_all(action="DESELECT")
    for obj in new:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = sorted(new, key=lambda obj: obj.name)[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = name
    bpy.ops.export_scene.fbx(
        filepath=str(out / f"{name}.fbx"), use_selection=True, object_types={"MESH"},
        apply_scale_options="FBX_SCALE_NONE", bake_space_transform=True, axis_forward="-Y", axis_up="Z",
        mesh_smooth_type="FACE",
    )
    return obj


if not trees_only:
    export("SM_RiverValley", landscape)
    export("SM_CivicFountain", park).location.x = 203
    export("SM_CivicStreetlamp", lamp).location.x = 218
tree_origin = 0 if trees_only else 210
for name, build, offset in (
    ("SM_ValleyOak", lambda: oak(0,0,1.9,9), -4),
    ("SM_ValleyFir", fir, 0),
    ("SM_ValleyAutumnOak", lambda: oak(0,0,1.76,12,autumn=True), 4),
):
    export(name, build).location.x = tree_origin + offset

bpy.ops.object.select_all(action="DESELECT")
bpy.ops.wm.save_as_mainfile(filepath=str(out / ("RiverValley_Trees.blend" if trees_only else "RiverValley.blend")))
(out / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")
if not trees_only:
    meadow_texture()
