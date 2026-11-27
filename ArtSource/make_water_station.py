"""Create the City Workshop pumping station and centimeter FBX."""
import json
from pathlib import Path
import sys

import bpy

out = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"

palette = {
    "Paving": "9FADAA", "Wall": "E0DDC7", "Roof": "416980", "Pipe": "3188B8",
    "Tank": "92BDC7", "Glass": "526B74", "Metal": "60747B", "Trim": "D8C47F",
}


def linear(value):
    v = value / 255
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


materials, colors = {}, {}
for key, hex_code in palette.items():
    name = "CW_Water" + key
    rgba = [linear(int(hex_code[i:i + 2], 16)) for i in (0, 2, 4)] + [1.0]
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = rgba
    mat.use_nodes = True
    mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = rgba
    materials[key] = mat
    colors[name] = rgba


def box(location, size, material):
    bpy.ops.mesh.primitive_cube_add(size=1, location=location)
    obj = bpy.context.object
    obj.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    bevel = obj.modifiers.new("Soft edges", "BEVEL")
    bevel.width = min(0.016, min(size) / 5)
    bevel.segments = 1
    bpy.ops.object.modifier_apply(modifier=bevel.name)
    obj.data.materials.append(materials[material])


def cylinder(location, radius, depth, material, top=None):
    bpy.ops.mesh.primitive_cone_add(
        vertices=16, radius1=radius, radius2=radius if top is None else top, depth=depth, location=location,
    )
    bpy.context.object.data.materials.append(materials[material])


box((0, 0, 0.025), (1.66, 1.66, 0.05), "Paving")
box((-0.24, 0.13, 0.36), (0.91, 1.10, 0.62), "Wall")
box((-0.24, 0.13, 0.67), (0.99, 1.18, 0.09), "Roof")
box((-0.24, 0.21, 0.76), (0.65, 0.88, 0.12), "Roof")
box((-0.24, -0.43, 0.275), (0.34, 0.045, 0.45), "Metal")
box((-0.51, -0.44, 0.47), (0.19, 0.039, 0.13), "Glass")
box((0.04, -0.44, 0.47), (0.19, 0.039, 0.13), "Glass")
box((-0.24, -0.44, 0.593), (0.75, 0.05, 0.056), "Pipe")
box((-0.24, -0.56, 0.064), (0.42, 0.25, 0.07), "Trim")
cylinder((0.46, 0.29, 0.11), 0.30, 0.12, "Metal")
cylinder((0.46, 0.29, 0.53), 0.265, 0.75, "Tank")
cylinder((0.46, 0.29, 0.95), 0.264, 0.13, "Pipe", top=0.17)
for z in (0.30, 0.79):
    cylinder((0.46, 0.29, z), 0.272, 0.045, "Pipe")
for x in (0.11, 0.46, 0.65):
    cylinder((x, -0.53, 0.21), 0.050, 0.31, "Pipe")
    cylinder((x, -0.53, 0.365), 0.079, 0.038, "Trim")
box((0.38, -0.53, 0.224), (0.58, 0.10, 0.11), "Pipe")
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.join()
obj = bpy.context.object
obj.name = obj.data.name = "SM_WaterPump"
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
bpy.ops.export_scene.fbx(
    filepath=str(out / "SM_WaterPump.fbx"), use_selection=True, object_types={"MESH"},
    apply_scale_options="FBX_SCALE_NONE", bake_space_transform=True, axis_forward="-Y", axis_up="Z",
    add_leaf_bones=False, bake_anim=False, use_triangles=True, mesh_smooth_type="FACE",
)
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type == "VIEW_3D":
            space = area.spaces.active
            space.shading.color_type = "MATERIAL"
            space.region_3d.view_distance = 4
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(out / "CityWorkshop_WaterStation.blend"))
(out / "materials.json").write_text(json.dumps(colors, indent=2) + "\n", encoding="utf-8")
