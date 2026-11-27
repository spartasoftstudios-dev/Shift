"""Render an atlas of original River Valley models for the build catalog."""

from pathlib import Path
import json
import math
import sys

import bpy
from mathutils import Matrix, Vector

project, rooflines, destination = (Path(path).resolve() for path in sys.argv[sys.argv.index("--") + 1:])
assets = (
    ("Rooflines","SM_VillageCottage",0,[("VillageCottage",-1),("Residential",0)]),
    ("Rooflines","SM_BrickTerraces",0,[("Residential",1),("BrickTerrace",-1)]),
    ("Rooflines","SM_CourtyardHome",0,[("Residential",-1)]),
    ("Rooflines","SM_HelixHome",0,[("Residential",3)]),
    ("Rooflines","SM_Butcher",0,[("Butcher",-1)]),
    ("Rooflines","SM_Tannery",0,[("Tannery",-1)]),
    ("Rooflines","SM_Smithy",0,[("Smithy",-1)]),
    ("Borough","SM_Clothier",0,[("Clothier",-1)]),
    ("Borough","SM_Greengrocer",0,[("Butcher",1),("Commercial",1)]),
    ("Borough","SM_Draper",0,[("Clothier",1)]),
    ("Borough","SM_Cooperage",0,[("Tannery",1)]),
    ("Borough","SM_IronFoundry",0,[("Smithy",1),("Industrial",1)]),
    ("Borough","SM_HydroMarket",0,[("Commercial",3)]),
    ("Borough","SM_SolarWorks",0,[("Industrial",3)]),
    ("DioramaArchitecture","SM_Shop_Market",180,[("Commercial",-1)]),
    ("DioramaArchitecture","SM_Factory_Workshop",180,[("Industrial",-1)]),
    ("MedievalKit","SM_VillageMarket",0,[("VillageMarket",-1)]),
    ("MedievalKit","SM_VillageFarm",0,[("VillageFarm",-1)]),
    ("MedievalKit","SM_VillageWell",0,[("VillageWell",-1)]),
    ("MedievalKit","SM_VillageMill",0,[("VillageMill",-1)]),
    ("MedievalKit","SM_VillageBakery",0,[("VillageBakery",-1)]),
    ("MedievalKit","SM_VillageHall",0,[("VillageHall",-1)]),
    ("EraKit","SM_VillageGranary",0,[("VillageGranary",-1)]),
    ("EraKit","SM_FoundersMonument",0,[("FoundersMonument",-1)]),
    ("IndustryKit","SM_RiverBrickworks",0,[("Brickworks",-1)]),
    ("CommunityKit","SM_VillageInfirmary",0,[("VillageInfirmary",-1)]),
    ("CommunityKit","SM_VillageChurch",0,[("VillageChurch",-1)]),
    ("CommunityKit","SM_VillageFireWatch",0,[("VillageFireWatch",-1)]),
    ("CommunityKit","SM_VillageSolar",0,[("SolarFarm",-1)]),
    ("DioramaArchitecture","SM_PowerPlant",180,[("Plant",-1)]),
    ("WaterStation","SM_WaterPump",180,[("Pump",-1)]),
    ("CivicKit","SM_CivicClinic",180,[("Clinic",-1)]),
    ("CivicKit","SM_CivicHospital",180,[("Hospital",-1)]),
    ("CivicKit","SM_CivicPolice",180,[("Police",-1)]),
    ("CivicKit","SM_CivicFire",180,[("Fire",-1)]),
    ("CivicKit","SM_CivicSchool",180,[("School",-1)]),
    ("CivicKit","SM_CivicLibrary",180,[("Library",-1)]),
    ("CivicKit","SM_CivicCollege",180,[("College",-1)]),
    ("CivicKit","SM_CivicMuseum",180,[("Museum",-1)]),
    ("CivicKit","SM_CivicWasteTransfer",180,[("WasteTransfer",-1)]),
    ("CivicKit","SM_CivicRecycling",180,[("Recycling",-1)]),
    ("DioramaEnvironment","SM_CivicFountain",0,[("Park",-1)]),
    ("DioramaEnvironment","SM_ValleyOak",0,[("PlantTrees",-1),("ClearTrees",-1)]),
    ("TourismKit","SM_RiverfrontMarket",0,[("MarketGrounds",-1)]),
    ("TourismKit","SM_RiverInn",0,[("Hotel",-1)]),
    ("TradeKit","SM_TradeDepot",180,[("TradeDepot",-1)]),
    ("FreightKit","SM_FreightPort",180,[("Shipyard",-1)]),
    ("FreightKit","SM_FreightRailTerminal",180,[("RailTerminal",-1),("RailTrack",-1)]),
    ("TransitKit","SM_BusShelter",180,[("BusStop",-1)]),
    ("TransitKit","SM_RailPlatform",180,[("PassengerStation",-1)]),
    ("DirtKit","SM_DirtLane_05",0,[("Road",-1)]),
    # Architecture picker, in ECityArchitecture order after Regional Mix.
    ("Rooflines","SM_Roundhouse",0,[]),
    ("Rooflines","SM_JettyHouse",0,[]),
    ("Rooflines","SM_BrickTerraces",0,[]),
    ("Rooflines","SM_CanalLoft",0,[]),
    ("Rooflines","SM_SolarBungalow",0,[]),
    ("Rooflines","SM_House_Duplex",180,[]),
    ("Rooflines","SM_CanopyHome",0,[]),
    ("Rooflines","SM_GlassLoft",0,[]),
)

columns = 8
tile_size = 128
assert len(assets) <= columns**2
destination.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def assign_palette(objects, folder):
    palette_file = folder / "materials.json"
    palette = json.loads(palette_file.read_text(encoding="utf-8")) if palette_file.is_file() else {}
    for obj in objects:
        for slot in obj.material_slots:
            material = slot.material
            if not material:
                continue
            plain = material.name.rsplit(".", 1)[0]
            rgb = palette.get(plain)
            if isinstance(rgb, list) and len(rgb) >= 3:
                material.diffuse_color = (*rgb[:3], 1.0)
            if material.use_nodes:
                shader = next((node for node in material.node_tree.nodes if node.type == 'BSDF_PRINCIPLED'), None)
                if shader:
                    if rgb:
                        shader.inputs["Base Color"].default_value = material.diffuse_color
                    shader.inputs["Roughness"].default_value = .84


for index, (kit, name, reverse, _) in enumerate(assets):
    if kit == "Rooflines":
        folder = rooflines
    elif kit == "Borough":
        folder = destination.parent / "borough-work" / "LifeKit"
    elif kit == "DirtKit":
        folder = destination.parent / "street-work" / "DirtKit"
    else:
        folder = project / kit
    path = folder / (name + ".fbx")
    if not path.is_file() and kit == "DirtKit":
        path = project / "DirtKit" / (name + ".fbx")
    before = set(scene.objects)
    bpy.ops.import_scene.fbx(filepath=str(path))
    bpy.context.view_layer.update()
    objects = [obj for obj in set(scene.objects)-before if obj.type == "MESH"]
    if not objects:
        raise RuntimeError(f"No mesh in {path}")
    assign_palette(objects, folder)
    original = {obj:obj.matrix_world.copy() for obj in objects}
    rotation = (Matrix.Rotation(math.pi,4,'Z') @ Matrix.Rotation(math.radians(53),4,'X')
                @ Matrix.Rotation(math.radians(reverse-36),4,'Z'))
    if kit == "DirtKit":
        for material in {slot.material for obj in objects for slot in obj.material_slots if slot.material}:
            shader = material.node_tree.nodes.get("Principled BSDF") if material.use_nodes else None
            if shader:
                shader.inputs["Base Color"].default_value = (.43,.29,.15,1)
    points = [rotation @ pose @ Vector(p) for obj,pose in original.items() for p in obj.bound_box]
    lo = Vector(tuple(min(p[i] for p in points) for i in range(3)))
    hi = Vector(tuple(max(p[i] for p in points) for i in range(3)))
    scale = .83 / max(hi.x-lo.x, hi.y-lo.y)
    at = Vector((index % columns - 3.5, 3.5 - index // columns, 0))
    center = (lo+hi)/2
    layout = Matrix.Translation(at-center*scale) @ Matrix.Scale(scale,4)
    for obj in objects:
        obj.parent = None
        obj.matrix_world = layout @ rotation @ original[obj]
    print(f"Catalog preview {index}: {name}",flush=True)

bpy.ops.object.camera_add(location=(0,0,12))
scene.camera = bpy.context.object
scene.camera.rotation_euler = (0,0,0)
scene.camera.data.type = "ORTHO"
scene.camera.data.ortho_scale = columns
scene.world = bpy.data.worlds.new("Studio ambient")
scene.world.color = (.43, .43, .43)
bpy.ops.object.light_add(type="SUN", rotation=(.44,-.51,-.24))
bpy.context.object.data.energy = 2.5
bpy.context.object.data.angle = .18
scene.render.engine = "CYCLES"
scene.cycles.samples = 12
scene.cycles.use_denoising = True
scene.render.film_transparent = True
scene.render.resolution_x = scene.render.resolution_y = columns * tile_size
scene.render.resolution_percentage = 100
scene.render.image_settings.color_mode = "RGBA"
scene.render.filepath = str(destination/"T_BuildCatalog.png")
bpy.ops.render.render(write_still=True)

lines = []
for index, (_, _, _, tools) in enumerate(assets):
    lines.extend(f"    {{ECityTool::{tool}, {era}, {index}}}," for tool,era in tools)
(destination/"Private"/"MenuThumbnails.inl").write_text("\n".join(lines)+"\n",encoding="utf-8")
