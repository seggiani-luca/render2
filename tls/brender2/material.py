from pathlib import Path
import bpy
import uuid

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
def parse_material(mtl_path, root_path):
    # find material .mtl file
    mtl = mtl_path / f"{mtl_path.name}.mtl"
    if not mtl.is_file():
        raise FileNotFoundError(mtl)

    # initialize material
    mat = {
        "name": mtl_path.name,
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

    # go through line, parsing
    with mtl.open("r") as file:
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
                mat[key] = value

            # get shaders
            elif key in ("vert", "frag"):
                mat[key] = value

            # get float keys
            elif key in FLOAT_KEYS:
                mat[key] = float(value)

            # get vector keys
            elif key in VECTOR_KEYS:
                values = [float(v) for v in value.split()]
                if len(values) != VECTOR_KEYS[key]:
                    raise ValueError(f"Invalid vector for {key}: {value}")
                mat[key] = values

            # get texture keys
            elif key in TEXTURE_KEYS:
                tex_path = Path(value)
                if not tex_path.is_absolute():
                    tex_path = root_path / tex_path

                if not tex_path.is_file():
                    raise FileNotFoundError(
                        f"Couldn't load material texture: {tex_path}"
                    )

                mat[key] = tex_path

    return mat

# convert Blender material from render2 material
def convert_material(data):
    # initialize material
    mat = bpy.data.materials.new(name=data["name"])

    # initialize nodes
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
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
    bsdf.inputs["Emission Color"].default_value = (
        *data["albedo_color"], 1.0
    )
    bsdf.inputs["Emission Strength"].default_value = data["emission"]

    # textures
    def add_texture(key, socket, color_space):
        path = data.get(key)
        if path is None:
            return

        image = bpy.data.images.load(str(path), check_existing=True)
        image.colorspace_settings.name = color_space

        node = nodes.new("ShaderNodeTexImage")
        node.image = image
        links.new(node.outputs["Color"], bsdf.inputs[socket])

    add_texture("albedo_map", "Base Color", "sRGB")
    add_texture("metallic_map", "Metallic", "Non-Color")
    add_texture("roughness_map", "Roughness", "Non-Color")

    # normal texture
    normal_path = data.get("normal_map")
    if normal_path is not None:
        normal = nodes.new("ShaderNodeNormalMap")

        image = bpy.data.images.load(str(normal_path), check_existing=True)
        image.colorspace_settings.name = "Non-Color"

        node = nodes.new("ShaderNodeTexImage")
        node.image = image

        links.new(node.outputs["Color"], normal.inputs["Color"])
        links.new(normal.outputs["Normal"], bsdf.inputs["Normal"])
    
    # transparency
    if data["blend"] == "transparent":
        mat.surface_render_method = 'BLENDED'
    
    # mark it
    mat["render2_generated"] = True
    return mat

# clears render2 materials
def clear_generated_materials():
    for mat in list(bpy.data.materials):
        if mat.get("render2_generated"):
            bpy.data.materials.remove(mat, do_unlink=True)

# creates material library
def create_catalog(library_dir):
    library_dir.mkdir(parents=True, exist_ok=True)

    catalog_file = library_dir / "blender_assets.cats.txt"

    if catalog_file.exists():
        return catalog_file.read_text().splitlines()[1].split(":")[0]

    catalog_uuid = str(uuid.uuid4())

    catalog_file.write_text(
        "VERSION 1\n"
        f"{catalog_uuid}:render2:render2\n"
    )

    return catalog_uuid

# saves materials to library
def save_material_assets(library_dir, mats):
    blend_path = library_dir / "render2_material.blend"

    # delete previous
    if blend_path.exists():
        blend_path.unlink()

    # save material
    bpy.data.libraries.write(
        str(blend_path),
        set(mats),
        fake_user=True
    )

# registers material library
def register_asset_library(library_dir):
    prefs = bpy.context.preferences.filepaths

    # find library
    library = next(
        (lib for lib in prefs.asset_libraries if lib.name == "render2"),
        None
    )

    # create it if it doesn't exist
    if library is None:
        bpy.ops.preferences.asset_library_add(directory=str(library_dir))
        library = bpy.context.preferences.filepaths.asset_libraries[-1]
        library.name = "render2"

# imports materials from render2
def import_materials(render2):
    # get and initialize library
    library_dir = Path(render2) / "tls" / "brender2_lib" / "material"
    catalog_uuid = create_catalog(library_dir)
    mats = []

    # remove previous generated datablocks
    clear_generated_materials()

    # go through materials
    root_path = Path(render2) / "dat" / "material"
    for mtl_path in root_path.glob('*'):
        if mtl_path.is_dir() and not mtl_path.name.startswith('.'):
            # parse the material
            mat = parse_material(mtl_path, root_path)

            # convert material to Blender material
            print(f"Importing material {mat['name']} ...")
            bmat = convert_material(mat)

            # mark as asset and append for library registration
            bmat.asset_mark()
            bmat.asset_data.catalog_id = catalog_uuid
            mats.append(bmat)
    
    # generate previews
    for bmat in mats:
            bmat.asset_generate_preview()

    # save library and register it
    save_after_previews(mats, library_dir)
    register_asset_library(library_dir)

# clears materials after generating previews and saving
def save_after_previews(mats, library_dir):
    for mat in mats:
        mat.asset_generate_preview()

    def wait():
        if bpy.app.is_job_running("RENDER_PREVIEW"):
            return 0.2

        save_material_assets(library_dir, mats)
        clear_generated_materials()
        return None

    bpy.app.timers.register(wait, first_interval=0.2)
