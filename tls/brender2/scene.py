import bpy
from pathlib import Path
import json

from . import message


# load render2 scene
def load_scene(scene_root):
    # find blender scene file
    scene_path = Path(scene_root)
    scene_file = scene_path / f"{scene_path.name}.blend"

    if not scene_file.is_file():
        message.message("Requested scene doesn't exist")
        return

    bpy.ops.wm.open_mainfile(filepath=str(scene_file))


# serializes render2 field
def serialize_field(name, field_type, value):
    return {
        "name": name,
        "type": field_type,
        "value": value,
    }


# derives the render2 material path from material name
def get_material_path(material, render2_dir):
    return str(
        Path(render2_dir) / "dat" / "material" / material.name / f"{material.name}.mtl"
    )


# serializes blender entity in render2 format
def serialize_entity(obj, obj_path, submeshes, render2_dir):
    entity = {
        "name": obj.name,
        "fields": [],
        "children": [],
    }

    # transform
    entity["fields"].append(
        serialize_field(
            "Transform",
            "transform",
            {
                "position": list(obj.location),
                "rotation": [
                    obj.rotation_quaternion.x,
                    obj.rotation_quaternion.y,
                    obj.rotation_quaternion.z,
                    obj.rotation_quaternion.w,
                ],
                "scale": list(obj.scale),
            },
        )
    )

    # mesh
    if obj.type == "MESH":
        entity["fields"].append(
            serialize_field(
                "Mesh",
                "mesh",
                {
                    "mesh": str(obj_path),
                    "submesh": submeshes.get(obj.name),
                },
            )
        )

        # material
        materials = [
            get_material_path(bpy.data.materials.get(name), render2_dir)
            if bpy.data.materials.get(name)
            else None
            for name in submeshes[obj.name]
        ]

        entity["fields"].append(
            serialize_field(
                "Material",
                "material",
                materials,
            )
        )

    # children
    for child in obj.children:
        entity["children"].append(
            serialize_entity(child, obj_path, submeshes, render2_dir)
        )

    return entity


# gets submeshes from .obj
def get_obj_submeshes(obj_path):
    submeshes = {}

    with open(obj_path, "r") as file:
        for line in file:
            if line.startswith("g "):
                object_name, material_name = line[2:].strip().split("_", 1)

                if object_name not in submeshes:
                    submeshes[object_name] = []

                if material_name not in submeshes[object_name]:
                    submeshes[object_name].append(material_name)

    return submeshes


# serializes blender scene in render2 format
def serialize_scene(obj_path, submeshes, render2_dir, scene_path, name):
    # load existing scene data
    if scene_path.is_file():
        with scene_path.open("r") as file:
            scene_data = json.load(file)
    else:
        scene_data = {
            "name": name,
            "root": [],
        }

    # serialize blender objects
    level = {
        "name": "Level",
        "fields": [],
        "children": [],
    }

    for obj in bpy.context.scene.objects:
        if obj.parent is None:
            level["children"].append(
                serialize_entity(obj, obj_path, submeshes, render2_dir)
            )

    # replace existing level
    for i, entity in enumerate(scene_data["root"]):
        if entity["name"] == "Level":
            scene_data["root"][i] = level
            break
    else:
        scene_data["root"].append(level)

    return scene_data


# exports level objects to .obj
def export_level(obj_path):
    # export selected objects
    bpy.ops.wm.obj_export(
        filepath=str(obj_path),
        export_selected_objects=False,
        export_materials=False,
        export_uv=True,
        export_normals=True,
        export_colors=True,
        apply_modifiers=True,
        export_triangulated_mesh=True,
        export_material_groups=True,
    )


# save render2 scene
def save_scene(scene_root, render2_dir):
    # create blender scene file
    scene_path = Path(scene_root)
    scene_path.mkdir(parents=True, exist_ok=True)

    blend_path = scene_path / f"{scene_path.name}.blend"
    bpy.ops.wm.save_as_mainfile(filepath=str(blend_path))
    message.message(f"Scene saved: {blend_path}")

    # create .obj file for level
    obj_path = scene_path / f"{scene_path.name}.obj"
    export_level(obj_path)

    # create scene data
    submeshes = get_obj_submeshes(obj_path)
    json_path = scene_path / f"{scene_path.name}.json"

    scene_data = serialize_scene(
        obj_path, submeshes, render2_dir, json_path, scene_path.name
    )

    # create .json representation of scene
    with json_path.open("w") as file:
        json.dump(scene_data, file, indent=4)

    message.message(f"Scene exported: {scene_path}")
