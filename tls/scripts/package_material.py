import argparse
import re
import shutil
import zipfile
from pathlib import Path
from PIL import Image

# texture suffixes and their corresponding property names 
TEXTURE_TYPES = {
    "arm": [
        "arm", "orm", "rma"
    ],
    "albedo": [
        "albedo", "basecolor", "base_color",
        "diffuse", "color", "col", "diff"
    ],
    "normal": [
        "normal", "normalgl", "normaldx",
        "nor", "nrm", "gl"
    ],
    "roughness": [
        "roughness", "rough", "rgh"
    ],
    "occlusion": [
        "occlusion", "ambientocclusion", "ao"
    ],
    "emission": [
        "emission", "emissive"
    ],
    "metallic": [
        "metallic", "metalness", "metal", "mtl"
    ],
}

# identifies textures from file name
def identify_texture(filename):
    stem = Path(filename).stem.lower()

    # remove common resolution / variant suffixes.
    stem = re.sub(r'_\d+k$', '', stem)

    # search
    for texture_type, aliases in TEXTURE_TYPES.items():
        for alias in aliases:
            if re.search(
                rf'(^|[_\-.]){re.escape(alias)}($|[_\-.])',
                stem
            ):
                return texture_type

    return None

# inspects an archive for textures
def inspect_archive(archive):
    textures = {}

    for name in archive.namelist():
        path = Path(name)

        if path.suffix.lower() not in {
            ".png", ".jpg", ".jpeg", ".tga", ".bmp"
        }:
            continue

        # get types
        texture_type = identify_texture(path.name)
        if texture_type:
            textures.setdefault(texture_type, []).append(name)

    return textures

# converts a texture to RLE-encoded .tga
def convert_texture(archive, source, destination):
    with archive.open(source) as src:
        with Image.open(src) as image:
            # preserve alpha when present.
            if image.mode in ("RGBA", "LA"):
                image = image.convert("RGBA")
            else:
                image = image.convert("RGB")

            image.save(
                destination,
                format="TGA",
                compression="tga_rle"
            )

# splits ARM (Ambient Occlusion, Roughnes, Metallic) textures
def split_arm(image, output_dir, material_name):
    image = image.convert("RGB")
    ao, roughness, metallic = image.split()

    # convert channel by channel
    channels = {
        "occlusion": ao,
        "roughness": roughness,
        "metallic": metallic,
    }
    for name, channel in channels.items():
        channel = channel.convert("RGB")
        channel.save(
            output_dir / f"{material_name}_{name}.tga",
            format="TGA",
            compression="tga_rle"
        )

    return channels.keys()

# writes material definition
def write_material(mtl, textures):
    lines = [
        "blend opaque",
        "",
        "# shaders",
        "",
        "vert dat/shader/standard_vert.glsl",
        "frag dat/shader/standard_frag.glsl",
        "",
        "# parameters",
        "",
        "opacity      1.0",
        "albedo_color 1.0 1.0 1.0",
        "roughness    1.0",
        "metallic     0.0",
        "emission     0.0",
        "",
        "# textures",
        "",
    ]

    for texture_type, filename in textures.items():
        lines.append(f"{texture_type}_map {filename}")

    mtl.write_text("\n".join(lines) + "\n")

# packages texture archive
def package_archive(archive_path, output_dir):
    with zipfile.ZipFile(archive_path) as archive:
        # get textures
        textures = inspect_archive(archive)
        if not textures:
            print(f"No textures found in archive {archive_path.name}")
            return

        # make material directory
        material_name = archive_path.stem
        material_dir = output_dir / material_name
        material_dir.mkdir(parents=True, exist_ok=True)

        # handle ARM textures
        arm = 0
        if "arm" in textures:
            arm = 1
            # choose the first candidate
            source = textures["arm"][0]
         
            # split texture
            with archive.open(source) as src:
                with Image.open(src) as image:
                    split_arm(image, material_dir, material_name)
            textures.pop("arm")
            textures["occlusion"] = ["occlusion"]
            textures["roughness"] = ["roughness"]
            textures["metallic"] = ["metallic"]

        # go through candidate textures
        for texture_type, candidates in textures.items():
            if arm and texture_type in {"occlusion", "roughness", "metallic"}:
                continue

            # choose the first candidate
            source = candidates[0]

            # get destination file 
            destination = material_dir / f"{material_name}_{texture_type}.tga"

            # convert texture
            convert_texture(archive, source, destination)

        # write definition in files
        material_textures = {
            key: str(material_dir / f"{material_name}_{key}.tga")
            for key in textures
        }

        write_material(
            material_dir / f"{material_name}.mtl",
            material_textures
        )

# setup arguments
parser = argparse.ArgumentParser(
    description="Package texture archives (.zip) into render2 materials"
)
parser.add_argument(
    "input",
    type=Path,
    help="Directory containing texture archives (.zip)"
)
parser.add_argument(
    "-o", "--output",
    type=Path,
    default=Path("dat/material"),
    help="Output materials directory"
)
args = parser.parse_args()
if not args.input.is_dir():
    parser.error(f"Not a directory: {args.input}")

# make output directory
args.output.mkdir(parents=True, exist_ok=True)

# go through all archives
for archive in sorted(args.input.glob("*.zip")):
    try:
        print(f"Packaging material {archive.stem} from archive {archive.name} ...")
        package_archive(archive, args.output)
    except (zipfile.BadZipFile, OSError) as exc:
        print(f"Error on archive {archive.name}: {exc}")
