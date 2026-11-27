"""Build the river landscape, native trees, and fountain square in Blender."""

import json
import math
import random
import sys
from pathlib import Path

import bpy
from mathutils import Vector

out = Path(sys.argv[sys.argv.index("--") + 1])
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
    "Reeds": (134, 156, 74), "Flowers": (228, 183, 86),
    "ReedShade": (75, 107, 67), "ReedTip": (139, 95, 51),
    "RiverStone": (140, 144, 131), "StoneShade": (102, 115, 108),
    "WaterPaint": (61, 132, 152), "LandPaint": (140, 167, 101),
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



def landscape():
    river_strip("Valley floor", 131, ["LandPaint"], lambda y: (bank(y) + 5, 192),
                terrain_height, lambda x, y, column: 0)
    river_strip("River bank", 10, ["LandPaint"], lambda y: (bank(y) - 2.1, bank(y) + 5),
                terrain_height, lambda x, y, column: 0)
    river_strip("River surface", 66, ["WaterPaint"], lambda y: (-192, bank(y) + 1.1),
                lambda x, y: -.77, lambda x, y, column: 0)


def blade(x, y, height, angle, width, shade):
    dx, dy = math.cos(angle), math.sin(angle)
    bend = height * .36
    mesh("Blade", [(x - dy*width, y + dx*width, 0),
                   (x + dy*width, y - dx*width, 0),
                   (x + dx*bend*.55 + dy*width*.53, y + dy*bend*.55 - dx*width*.53, height*.60),
                   (x + dx*bend, y + dy*bend, height),
                   (x + dx*bend*.55 - dy*width*.53, y + dy*bend*.55 + dx*width*.53, height*.60)],
         [(0, 1, 2, 3, 4)], [shade])


def reeds():
    rng = random.Random(701)
    for i in range(25):
        x, y = rng.uniform(-.27,.27), rng.uniform(-.24,.24)
        blade(x, y, rng.uniform(.32,.68), rng.uniform(0,math.tau), rng.uniform(.015,.032),
              "ReedShade" if i % 3 == 0 else "Reeds")
    for i in range(5):
        x, y = rng.uniform(-.24,.24), rng.uniform(-.18,.18)
        height = rng.uniform(.50,.76)
        taper((x,y,0), (x+.075,y-.02,height), .014, .008, "ReedShade", 6)
        taper((x+.075,y-.02,height-.065), (x+.092,y-.025,height+.045),
              .025, .017, "ReedTip", 7)


def stonebank():
    rng = random.Random(177)
    for i, (x,y,sx,sy,sz) in enumerate(((-.16,.03,.34,.23,.20),
                                               (.16,.12,.26,.19,.14),
                                               (.20,-.15,.24,.19,.13),
                                               (-.23,-.15,.19,.14,.10),
                                               (.42,-.04,.13,.095,.08))):
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1 if i > 1 else 2, radius=1,
                                             location=(x,y,sz*.28))
        obj = bpy.context.object
        rng_angle = rng.uniform(0,math.tau)
        for vertex in obj.data.vertices:
            vertex.co *= rng.uniform(.76,1.17)
            vertex.co.z += .12 * vertex.co.x
        obj.scale = (sx,sy,sz)
        obj.rotation_euler.z = rng_angle
        obj.data.materials.append(materials["RiverStone" if i % 2 == 0 else "StoneShade"])
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)


def meadow():
    rng = random.Random(611)
    for i in range(18):
        x,y = rng.uniform(-.30,.30), rng.uniform(-.25,.25)
        h = rng.uniform(.10,.27)
        blade(x,y,h,rng.uniform(0,math.tau), rng.uniform(.012,.024), "ReedShade" if i % 3 == 0 else "Reeds")
        if i % 6 == 1:
            taper((x,y,0), (x+.04,y,h+.06), .009, .006, "ReedShade", 5)
            foliage((x+.04,y,h+.062), (.026,.026,.017), "Flowers", subdivisions=1)


valley = export("SM_RiverValleyPainted", landscape)
for name, model, placement in (
    ("SM_RiverReeds", reeds, 197),
    ("SM_BankStones", stonebank, 199),
    ("SM_MeadowTuft", meadow, 201),
):
    export(name, model).location.x = placement
bpy.ops.object.select_all(action="DESELECT")
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(out / "RiverValleyPainted.blend"))
(out / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")
