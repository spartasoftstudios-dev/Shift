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
out.mkdir(parents=True, exist_ok=True)
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
bpy.context.scene.unit_settings.system = "METRIC"

colors = {
    "Meadow": (109, 135, 78), "GrassBank": (116, 142, 78),
    "Heather": (128, 141, 84), "Dune": (148, 138, 101),
    "Sand": (164, 150, 112), "Stone": (128, 136, 131),
    "RiverDeep": (45, 82, 84), "RiverMid": (48, 93, 93),
    "RiverShoal": (62, 108, 105), "RiverGlint": (73, 119, 114),
    "Limestone": (184, 163, 136), "Bluestone": (105, 106, 100),
    "Bronze": (69, 85, 77), "BenchWood": (147, 111, 77),
    "Bark": (81, 64, 43), "LeafDark": (51, 79, 50),
    "LeafMid": (88, 113, 60), "LeafLight": (125, 144, 71),
    "AmberDark": (126, 65, 34), "AmberMid": (163, 83, 39), "AmberLight": (190, 107, 48),
    "Reeds": (131, 145, 77), "Flowers": (181, 117, 82),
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
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    for slot in slots:
        data.materials.append(materials[slot])
    for polygon in data.polygons:
        polygon.use_smooth = smooth
        if indices is not None:
            polygon.material_index = indices[polygon.index]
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
    taper((x,y,z), (x+.04*scale,y,z+.91*scale), .065*scale, .026*scale, "Bark")
    for index in range(6):
        turn = math.tau * index / 6 + rng.uniform(-.22,.22)
        reach = rng.uniform(.18,.36) * scale
        leaf = (x + math.cos(turn)*reach, y + math.sin(turn)*reach, z+rng.uniform(.82,1.04)*scale)
        taper((x,y,z+.53*scale), leaf, .026*scale, .013*scale, "Bark", 7)
        foliage(leaf, tuple(scale * a for a in (.29,.24,.29)), shades[index%3], turn)
        small = (leaf[0]+math.cos(turn)*.15*scale,leaf[1]+math.sin(turn)*.15*scale,leaf[2]+.10*scale)
        foliage(small, (.16*scale,.16*scale,.19*scale), shades[(index+1)%3], turn, subdivisions=1)
    foliage((x,y,z+1.16*scale), (.33*scale,.34*scale,.30*scale), shades[0])


def fir():
    taper((0,0,0), (.06,-.04,2.6), .085, .017, "Bark")
    for index, (z, width, height) in enumerate(((.35,.60,1.35),(.77,.53,1.29),(1.19,.46,1.24),(1.64,.36,1.04),(2.02,.24,.88))):
        taper((-.06*math.sin(index),.03*index,z),(.04,-.06,z+height),width,.012,
              ("LeafDark","LeafDark","LeafMid","LeafDark","LeafMid")[index], 11)


def bank(y):
    return -69 + 2.4 * math.sin(.071*y) + .7 * math.sin(.183*y+1)


def terrain_height(x, y):
    edge = max(abs(x),abs(y))
    blend = min(1, max(0, (edge-64)/15))
    if x < bank(y):
        return max(-4.5, -.21 + (x-bank(y))*.54)
    hills = 6.7 * math.exp(-((x-101)/25)**2 - ((y-24)/62)**2)
    hills += 7.1 * math.exp(-((x+3)/37)**2 - ((y+104)/27)**2)
    hills += 3.8 * math.exp(-((x-38)/48)**2 - ((y-107)/24)**2)
    undulation = .63 + .46 * math.sin(x*.20+y*.17) + .51 * math.cos(x*.12-y*.13)
    land = -.16 + (hills + undulation) * blend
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
            shade = int(158+76*value+10*rng.random())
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


export("SM_RiverValley", landscape)
for name, build, display_x in (
    ("SM_FountainSquare", park, 203), ("SM_ValleyOak", lambda: oak(0,0,1.9,9), 206),
    ("SM_ValleyFir", fir, 210), ("SM_ValleyAutumnOak", lambda: oak(0,0,1.76,12,autumn=True), 214),
    ("SM_CivicStreetlamp", lamp, 218),
):
    export(name, build).location.x = display_x

bpy.ops.object.select_all(action="DESELECT")
bpy.ops.wm.save_as_mainfile(filepath=str(out / "RiverValley.blend"))
(out / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")
meadow_texture()
