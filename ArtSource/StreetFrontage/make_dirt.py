"""Build the 16 River Valley road connections in Blender, at two metres per tile."""
from pathlib import Path
from math import cos, exp, sin, sqrt, tau
import random
import sys

import bpy

output = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
output.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"


def linear(channel):
    return channel / 12.92 if channel < .04045 else ((channel + .055) / 1.055) ** 2.4


def blend(start, end, t):
    return start + (end - start) * t


def smooth(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def create_grain_image():
    width = 256
    rng = random.Random(8291)
    image = bpy.data.images.new("T_DirtGrain", width, width, alpha=False)
    image.colorspace_settings.name = "Non-Color"
    values = []
    for y in range(width):
        for x in range(width):
            a, b = x * tau / width, y * tau / width
            freckles = rng.random()
            grain = .88 + .044 * sin(6*a+3*b) * cos(4*b-2*a) + .029 * sin(17*a+11*b)
            grain += .101 * (freckles - .5)
            if freckles < .026:
                grain -= .18
            elif freckles > .975:
                grain += .09
            grain = min(1.0, max(.55, grain))
            values.extend((grain, grain, grain, 1.0))
    image.pixels.foreach_set(values)
    image.filepath_raw = str(output / "T_DirtGrain.png")
    image.file_format = "PNG"
    image.save()
    image.pack()
    return image


def surface_material():
    material = bpy.data.materials.new("Dirt lane")
    material.use_nodes = True
    nodes = material.node_tree.nodes
    links = material.node_tree.links
    shader = nodes.get("Principled BSDF")
    shader.inputs["Roughness"].default_value = .95
    shader.inputs["Specular IOR Level"].default_value = .19
    earth = nodes.new("ShaderNodeVertexColor")
    earth.layer_name = "Soil"
    grain = nodes.new("ShaderNodeTexImage")
    grain.image = create_grain_image()
    world = nodes.new("ShaderNodeNewGeometry")
    scale = nodes.new("ShaderNodeVectorMath")
    scale.operation = "SCALE"
    scale.inputs["Scale"].default_value = .68
    mix = nodes.new("ShaderNodeMixRGB")
    mix.blend_type = "MULTIPLY"
    mix.inputs[0].default_value = 1.0
    links.new(world.outputs["Position"], scale.inputs[0])
    links.new(scale.outputs["Vector"], grain.inputs["Vector"])
    links.new(earth.outputs["Color"], mix.inputs[1])
    links.new(grain.outputs["Color"], mix.inputs[2])
    links.new(mix.outputs["Color"], shader.inputs["Base Color"])
    return material


# FBX mirrors the Blender Y axis on import. These match the four Unreal road mask bits.
axes = [(1, 0), (0, -1), (-1, 0), (0, 1)]
material = surface_material()


def features(mask, x, y):
    nearest = sqrt(x*x + y*y)
    width = .654
    across = 0.0
    along = 0.0
    for bit, (dx, dy) in enumerate(axes):
        if not (mask & (1 << bit)):
            continue
        t = dx*x + dy*y
        if t <= 0:
            continue
        sideways = -dy*x + dx*y
        seam = smooth((1.0 - t) / .25)
        meander = .038 * seam * sin(7.6*t + bit*1.61)
        distance = abs(sideways - meander)
        if distance < nearest:
            nearest = distance
            along, across = t, sideways
            width = .654 + seam*(.034*sin(16.4*t + bit*2.3) + .017*cos(27*t + bit))
    return width - nearest, along, across


def dirt_color_height(mask, x, y):
    signed, along, across = features(mask, x, y)
    margin = smooth(signed / .25)
    seam = smooth((1.0 - max(abs(x), abs(y))) / .17)
    rut_offset = .26 + .022 * sin(along*11.0 + across*3.4) * seam
    track = exp(-((abs(across)-rut_offset) / .093)**2)
    track *= smooth(along / .42) * (.76 + .18*sin(19*along + 7*across)*seam)
    track *= bool(mask)
    for axis, cross, long in ((5, y, x), (10, x, y)):
        if mask & axis == axis:
            offset = .26 + .017 * sin(6.4 * long + 2.8 * cross) * seam
            track = max(track, .87 * exp(-((abs(cross) - offset) / .10)**2))
    grain = (sin(x*9 + y*6) + sin(y*11 - x*15) * .7) * .021 * seam
    shoulder = (.61, .51, .34)
    packed = (.76, .596, .397)
    dry = [blend(a,b,margin) for a,b in zip(shoulder,packed)]
    dry = [v + grain - track*d for v,d in zip(dry,(.15,.115,.066))]
    height = .003 + margin*(.023 - .010*track + .004*sin(x*13 + y*9)*seam)
    return height, tuple(linear(max(.15,v)) for v in dry) + (smooth(signed / .21),)


def build(mask):
    resolution = 38
    lattice = []
    for j in range(resolution + 1):
        for i in range(resolution + 1):
            x, y = 2*i/resolution - 1, 2*j/resolution - 1
            lattice.append((x, y, features(mask, x, y)[0]))
    vertices, faces, colors, point_index = [], [], [], {}

    def vertex(position):
        x,y = position[:2]
        key = (round(x, 6), round(y, 6))
        if key not in point_index:
            point_index[key] = len(vertices)
            z,color = dirt_color_height(mask,x,y)
            vertices.append((x,y,z))
            colors.append(color)
        return point_index[key]

    def trimmed_triangle(triangle):
        outline = []
        for a,b in zip(triangle, triangle[1:]+triangle[:1]):
            if a[2] >= 0:
                outline.append(a)
            if (a[2] >= 0) != (b[2] >= 0):
                t = a[2] / (a[2] - b[2])
                outline.append((blend(a[0],b[0],t),blend(a[1],b[1],t),0))
        if len(outline) >= 3:
            clipped = tuple(vertex(p) for p in outline)
            for n in range(1,len(clipped)-1):
                triangle_indices = (clipped[0], clipped[n], clipped[n+1])
                if len(set(triangle_indices)) == 3:
                    faces.append(triangle_indices)

    for j in range(resolution):
        for i in range(resolution):
            k = j*(resolution+1)+i
            a,b,d,c = lattice[k],lattice[k+1],lattice[k+resolution+1],lattice[k+resolution+2]
            trimmed_triangle((a,b,c))
            trimmed_triangle((a,c,d))

    name = f"SM_DirtLane_{mask:02d}"
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    for polygon in data.polygons:
        polygon.use_smooth = True
    coordinates, soil_colors = [], []
    for loop in data.loops:
        x, y, _ = vertices[loop.vertex_index]
        coordinates.extend(((x + 1) / 2, (y + 1) / 2))
        soil_colors.extend(colors[loop.vertex_index])
    data.uv_layers.new(name="Soil UV").uv.foreach_set("vector", coordinates)
    tint = data.color_attributes.new(name="Soil", type="FLOAT_COLOR", domain="CORNER")
    tint.data.foreach_set("color", soil_colors)
    data.color_attributes.active_color = data.color_attributes["Soil"]
    data.update()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    data.materials.append(material)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=str(output / (name + ".fbx")), use_selection=True,
                            object_types={"MESH"}, apply_unit_scale=True, bake_anim=False, colors_type="LINEAR")
    obj.location = (2.45*(mask%4),-2.45*(mask//4),0)
    print(f"{name}: {len(vertices)} vertices, {len(faces)} triangles")


for connection in range(16):
    build(connection)

bpy.ops.wm.save_as_mainfile(filepath=str(output / "RiverValley_DirtLanes.blend"))
