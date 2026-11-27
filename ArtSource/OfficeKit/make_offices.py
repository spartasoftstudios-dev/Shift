"""Author two original River Valley office buildings, in meters with a ground pivot."""

import json
from pathlib import Path
import sys

import bpy


output = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
output.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"

swatches = {
    "Stone": "EAD7AC", "Cornice": "FFF2D9", "Brick": "BB725A", "Teal": "407875",
    "Navy": "344D58", "Copper": "C48B54", "CW_Glass": "75ABB6",
    "CW_GlassLight": "A3CDCB", "Sidewalk": "B8AE9E", "Sage": "77866F",
    "Leaves": "76A05D", "Roof": "657779",
}


def linear_rgb(value):
    rgb = [int(value[index:index + 2], 16) / 255 for index in (0, 2, 4)]
    return [v / 12.92 if v < .04045 else ((v + .055) / 1.055) ** 2.4 for v in rgb] + [1]


materials = {}
palette = {}
for name, swatch in swatches.items():
    material = bpy.data.materials.new("RVD_" + name)
    material.diffuse_color = linear_rgb(swatch)
    material.use_nodes = True
    material.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = material.diffuse_color
    materials[name] = material
    palette[material.name] = list(material.diffuse_color)


def block(at, size, paint, name="Architectural detail"):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    bevel = obj.modifiers.new("Painted edges", "BEVEL")
    bevel.width = min(.011, min(size) * .19)
    bevel.segments = 1
    bpy.ops.object.modifier_apply(modifier=bevel.name)
    obj.data.materials.append(materials[paint])


def office(name, title, floors, accent, stone, stepped):
    existing = set(bpy.context.scene.objects)
    height = .48 + floors * .36
    block((0, 0, .026), (1.70, 1.57, .052), "Sidewalk", "Entrance plaza")
    block((0, -.04, .249), (1.38, 1.18, .402), stone, "Lobby")
    block((0, -.10, (.45 + height) / 2), (1.20, 1.05, height - .45), accent, "Office block")
    block((0, -.05, .45), (1.46, 1.22, .075), "Cornice")

    for floor in range(floors):
        z = .52 + floor * .36
        block((0, .433, z + .02), (1.24, .037, .048), stone, "Floor band")
        for x in (-.44, -.15, .15, .44):
            block((x, .433, z + .155), (.231, .028, .235), "Navy")
            block((x, .452, z + .155), (.199, .017, .199), "CW_GlassLight" if floor % 2 == 0 else "CW_Glass")
        for side in (-1, 1):
            for y in (-.43, -.13, .17):
                block((side * .608, y, z + .15), (.026, .21, .223), "Navy")
                block((side * .623, y, z + .15), (.014, .179, .185), "CW_Glass")
        for x in (-.40, 0, .40):
            block((x, -.635, z + .15), (.247, .021, .185), "CW_Glass")

    for x in (-.45, 0, .45):
        block((x, .558, .236), (.27, .022, .303), "Navy")
        block((x, .575, .225), (.23, .014, .266), "CW_GlassLight")
    for x in (-.18, .18):
        block((x, .68, .21), (.032, .032, .314), "Copper")
    block((0, .66, .379), (.61, .24, .046), "Copper", "Entry canopy")
    for x in (-.64, .64):
        block((x, .65, .105), (.23, .174, .106), "Stone")
        block((x, .65, .164), (.168, .132, .094), "Leaves")

    block((0, -.09, height + .029), (1.30, 1.15, .098), "Cornice", "Roof coping")
    block((0, -.09, height + .083), (1.16, 1.02, .045), "Roof")
    block((.19, -.34, height + .18), (.54, .38, .21), accent, "Mechanical penthouse")
    block((.19, -.34, height + .29), (.60, .44, .045), "Cornice")
    if stepped:
        block((-.31, -.06, height + .16), (.35, .50, .169), "Stone")
        block((-.31, -.06, height + .258), (.41, .54, .032), "Copper")
    else:
        for y in (-.36, -.13, .12):
            block((-.37, y, height + .139), (.18, .166, .07), "Sage")
    block((.38, -.33, height + .42), (.022, .022, .22), "Navy", "Antenna")

    lettering = bpy.data.curves.new(title, "FONT")
    lettering.body = title
    lettering.align_x = "CENTER"
    lettering.size = .056
    lettering.extrude = .0015
    sign = bpy.data.objects.new(title, lettering)
    bpy.context.collection.objects.link(sign)
    sign.location = (0, .78, .392)
    sign.rotation_euler = (1.570796, 0, 3.141593)
    sign.data.materials.append(materials["Navy"])
    bpy.ops.object.select_all(action="DESELECT")
    sign.select_set(True)
    bpy.context.view_layer.objects.active = sign
    bpy.ops.object.convert(target="MESH")

    collection = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(collection)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in set(bpy.context.scene.objects) - existing:
        for old_collection in list(obj.users_collection):
            old_collection.objects.unlink(obj)
        collection.objects.link(obj)
        obj.select_set(True)
    bpy.ops.export_scene.fbx(filepath=str(output / (name + ".fbx")), use_selection=True,
                            apply_unit_scale=True, bake_anim=False, object_types={"MESH"})


office("SM_QuayExchange", "QUAY EXCHANGE", 5, "Teal", "Stone", True)
office("SM_FoundryHouse", "FOUNDRY HOUSE", 4, "Brick", "Stone", False)
for collection, x in zip((bpy.data.collections["SM_QuayExchange"], bpy.data.collections["SM_FoundryHouse"]), (0, 2.2)):
    for obj in collection.objects:
        obj.location.x += x
bpy.ops.wm.save_as_mainfile(filepath=str(output / "RiverValley_Offices.blend"))
(output / "materials.json").write_text(json.dumps(palette, indent=2), encoding="utf-8")
