from pathlib import Path
import bpy
import uuid

from . import message


# pending flag for material
MATERIALS_PENDING = False

# material property keys
TEXTURE_KEYS = {
    "albedo_map",
    "metallic_map",
    "roughness_map",
    "emission_map",
    "occlusion_map",
    "normal_map",
    "water_map",
}
FLOAT_KEYS = {
    "opacity",
    "metallic",
    "roughness",
    "emission",
    "amplitude",
    "wavelength",
    "speed",
}
VECTOR_KEYS = {
    "albedo_color": 3,
    "subsurface_color": 3,
}


# parse a render2 material directory
def parse_material(material_path, render2_dir):
    # find material .mtl file
    mtl_path = material_path / f"{material_path.name}.mtl"
    if not mtl_path.is_file():
        raise FileNotFoundError(mtl_path)

    # initialize material
    material = {
        "name": material_path.name,
        "blend": "opaque",
        "vert": "",
        "frag": "",
        "opacity": 1.0,
        "albedo_color": [1.0, 1.0, 1.0],
        "metallic": 0.0,
        "roughness": 1.0,
        "emission": 0.0,
        "amplitude": 0.0,
        "wavelength": 0.0,
        "speed": 0.0,
        "subsurface_color": [0.0, 0.0, 0.0],
    }

    # go through lines, parsing
    with mtl_path.open("r") as file:
        for line in file:
            line = line.strip()

            # ignore comments
            if not line or line.startswith("#"):
                continue

            # get key, value pairs
            parts = line.split(maxsplit=1)
            if len(parts) != 2:
                continue

            key, value = parts

            # get blend mode
            if key == "blend":
                if value not in ("opaque", "transparent"):
                    raise ValueError(f"Invalid blend mode: {value}")
                material[key] = value

            # get shaders
            elif key in ("vert", "frag"):
                material[key] = value

            # get float keys
            elif key in FLOAT_KEYS:
                material[key] = float(value)

            # get vector keys
            elif key in VECTOR_KEYS:
                values = [float(v) for v in value.split()]
                if len(values) != VECTOR_KEYS[key]:
                    raise ValueError(f"Invalid vector for {key}: {value}")
                material[key] = values

            # get texture keys
            elif key in TEXTURE_KEYS:
                texture_path = Path(value)
                if not texture_path.is_absolute():
                    texture_path = render2_dir / texture_path

                if not texture_path.is_file():
                    raise FileNotFoundError(
                        f"Couldn't load material texture: {texture_path}"
                    )

                material[key] = texture_path

    return material


# convert Blender material from render2 material
def convert_material(data):
    # initialize material
    material = bpy.data.materials.new(name=data["name"])

    # initialize nodes
    material.use_nodes = True
    nodes = material.node_tree.nodes
    links = material.node_tree.links
    nodes.clear()

    # create output and BSDF nodes
    output = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    links.new(bsdf.outputs["BSDF"], output.inputs["Surface"])

    # scalar properties
    bsdf.inputs["Metallic"].default_value = data["metallic"]
    bsdf.inputs["Roughness"].default_value = data["roughness"]
    bsdf.inputs["Alpha"].default_value = data["opacity"]

    # albedo
    color = data["albedo_color"]
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)

    # emission
    bsdf.inputs["Emission Color"].default_value = (*color, 1.0)
    bsdf.inputs["Emission Strength"].default_value = data["emission"]

    # textures
    def add_texture(key, socket, color_space):
        texture_path = data.get(key)
        if texture_path is None:
            return

        image = bpy.data.images.load(str(texture_path), check_existing=True)
        image.colorspace_settings.name = color_space

        texture = nodes.new("ShaderNodeTexImage")
        texture.image = image
        links.new(texture.outputs["Color"], bsdf.inputs[socket])

    add_texture("albedo_map", "Base Color", "sRGB")
    add_texture("metallic_map", "Metallic", "Non-Color")
    add_texture("roughness_map", "Roughness", "Non-Color")

    # normal texture
    normal_path = data.get("normal_map")
    if normal_path is not None:
        normal = nodes.new("ShaderNodeNormalMap")

        image = bpy.data.images.load(str(normal_path), check_existing=True)
        image.colorspace_settings.name = "Non-Color"

        texture = nodes.new("ShaderNodeTexImage")
        texture.image = image

        links.new(texture.outputs["Color"], normal.inputs["Color"])
        links.new(normal.outputs["Normal"], bsdf.inputs["Normal"])

    # transparency
    if data["blend"] == "transparent":
        material.surface_render_method = "BLENDED"

    # mark it
    material["render2_generated"] = True
    return material


# clears render2 materials
def clear_generated_materials():
    for material in list(bpy.data.materials):
        if material.get("render2_generated"):
            bpy.data.materials.remove(material, do_unlink=True)


# creates material library
def create_catalog(library_dir, name):
    library_dir.mkdir(parents=True, exist_ok=True)

    catalog_file = library_dir / "blender_assets.cats.txt"

    if catalog_file.exists():
        for line in catalog_file.read_text().splitlines():
            if line.startswith("#") or line.startswith("VERSION"):
                continue

            parts = line.split(":")
            if len(parts) == 3 and parts[1] == name:
                return parts[0]

    catalog_id = str(uuid.uuid4())

    with catalog_file.open("a") as file:
        if not catalog_file.stat().st_size:
            file.write("VERSION 1\n")

        file.write(f"{catalog_id}:{name}:{name}\n")

    return catalog_id


# saves materials to library
def save_material_assets(library_dir, materials):
    blend_path = library_dir / "materials.blend"

    if blend_path.exists():
        blend_path.unlink()

    bpy.data.libraries.write(
        str(blend_path),
        set(materials),
        fake_user=True,
    )


# registers material library
def register_asset_library(library_dir):
    prefs = bpy.context.preferences.filepaths

    # find library
    library = next(
        (library for library in prefs.asset_libraries if library.name == "render2"),
        None,
    )

    # create it if it doesn't exist
    if library is None:
        bpy.ops.preferences.asset_library_add(directory=str(library_dir))
        library = prefs.asset_libraries[-1]
        library.name = "render2"


# imports materials from render2
def import_materials(render2_dir):
    global MATERIALS_PENDING
    if MATERIALS_PENDING:
        message.message("Importing job already in progress, skipping ...")
        return

    render2_dir = Path(render2_dir)

    # get and initialize library
    library_dir = render2_dir / "tls" / "brender2_lib"
    catalog_id = create_catalog(library_dir, "material")
    materials = []

    # remove previous generated datablocks
    clear_generated_materials()

    # go through materials
    material_dir = render2_dir / "dat" / "material"
    for material_path in material_dir.glob("*"):
        if material_path.is_dir() and not material_path.name.startswith("."):
            # parse the material
            data = parse_material(material_path, render2_dir)

            # convert material to Blender material
            message.message(f"Importing material {data['name']} ...")
            material = convert_material(data)

            # mark as asset and append for library registration
            material.asset_mark()
            material.asset_data.catalog_id = catalog_id
            materials.append(material)

    # save library and register it
    save_after_previews(materials, library_dir)


# clears materials after generating previews and saving
def save_after_previews(materials, library_dir):
    global MATERIALS_PENDING

    message.message("Generating previews (this might take a long time) ...")

    # use EEVEE for previews
    scene = bpy.context.scene
    original_engine = scene.render.engine
    scene.render.engine = "BLENDER_EEVEE_NEXT"

    for material in materials:
        material.asset_generate_preview()

    MATERIALS_PENDING = True

    def wait():
        global MATERIALS_PENDING

        if bpy.app.is_job_running("RENDER_PREVIEW"):
            return 0.2

        # restore engine
        scene.render.engine = original_engine

        # finalize
        save_material_assets(library_dir, materials)
        clear_generated_materials()
        register_asset_library(library_dir)

        MATERIALS_PENDING = False
        message.message("Importing done")
        return None

    bpy.app.timers.register(wait, first_interval=0.2)
