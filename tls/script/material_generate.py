import argparse
import cv2
import numpy as np
from PIL import Image
import json
from pathlib import Path


# gets scalar map configuration
def get_map_config(config, which):
    map_config = config.get(which)

    if map_config is None:
        raise ValueError(f"Missing configuration for map: {which}")

    return map_config

    # expect:
    # input: input channel (red, green, blue, alpha, luminance, constant)
    # value: if input is constant
    # invert: invert flag
    # range: [minimum value for remapping, maximum value for remapping]
    # gamma: gamma exponent


# extracts scalar values from image
def extract_scalar(image, config):
    source = config.get("source", "luminance")

    if source == "luminance":
        weights = np.array(
            config.get("weights", [0.2126, 0.7152, 0.0722]), dtype=np.float32
        )
        return np.dot(image[..., :3], weights)

    if source in {"red", "green", "blue", "alpha"}:
        index = {"red": 0, "green": 1, "blue": 2, "alpha": 3}[source]
        return image[..., index]

    if source == "constant":
        return np.full(image.shape[:2], config.get("value", 0.0), dtype=np.float32)

    raise ValueError(f"Unknown scalar source: {source}")


# remaps scalar value in image
def remap_scalar(values, config):
    # gamma expose
    gamma = config.get("gamma", 1.0)
    if gamma <= 0:
        raise ValueError("Gamma must be positive")
    values = np.power(values, gamma)

    # invert
    if config.get("invert", False):
        values = 1.0 - values
    
    # multiply
    values = values * config.get("multi", 1.0)

    # remap
    range_min, range_max = config.get("range", [0.0, 1.0])
    values = np.clip(values, range_min, range_max)

    return values


# gets scalar map (anything but normal) from image
def generate_scalar_map(image, config, which):
    map_config = get_map_config(config, which)

    values = extract_scalar(image, map_config)
    values = remap_scalar(values, map_config)

    return values


# gets normal map from image
def generate_normal_map(height, config):
    settings = config.get("normal", {})
    strength = settings.get("strength", 4.0)

    # calculate height gradients
    dx = cv2.Sobel(height, cv2.CV_32F, 1, 0, ksize=3, scale=1.0 / 8.0)
    dy = cv2.Sobel(height, cv2.CV_32F, 0, 1, ksize=3, scale=1.0 / 8.0)

    # construct normal vectors
    if settings.get("y_flip", False):
        dy = -dy

    normal = np.dstack((-dx * strength, -dy * strength, np.ones_like(height)))

    # normalize
    normal /= np.maximum(np.linalg.norm(normal, axis=2, keepdims=True), 1e-8)

    return normal * 0.5 + 0.5


# saves a scalar or RGB map as an RLE-encoded RGB TGA
def save_map(values, destination):
    values = np.clip(values, 0.0, 1.0)
    pixels = (values * 255.0).round().astype(np.uint8)

    if pixels.ndim == 2:
        pixels = np.repeat(pixels[..., None], 3, axis=2)

    mode = "RGBA" if pixels.shape[2] == 4 else "RGB"

    Image.fromarray(pixels, mode=mode).save(
        destination, format="TGA", compression="tga_rle"
    )


# writes render2 material definition
def write_material(destination, textures):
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

    destination.write_text("\n".join(lines) + "\n")


# generates material maps from a diffuse texture
def generate_material(input_path, output_dir, config):
    material_name = input_path.stem
    material_dir = output_dir / material_name
    material_dir.mkdir(parents=True, exist_ok=True)

    # load source image as normalized RGBA
    with Image.open(input_path) as source:
        image = np.asarray(source.convert("RGBA"), dtype=np.float32) / 255.0

    # generate maps
    height = generate_scalar_map(image, config, "height")
    normal = generate_normal_map(height, config)
    roughness = generate_scalar_map(image, config, "roughness")
    metallic = generate_scalar_map(image, config, "metallic")
    occlusion = generate_scalar_map(image, config, "occlusion")

    # save maps
    maps = {
        "albedo": image,
        "normal": normal,
        "roughness": roughness,
        "metallic": metallic,
        "occlusion": occlusion,
    }

    textures = {}

    for name, values in maps.items():
        filename = material_dir / f"{material_name}_{name}.tga"
        save_map(values, filename)
        textures[name] = filename

    # write material definition
    write_material(material_dir / f"{material_name}.mtl", textures)


# setup argument# setup arguments
parser = argparse.ArgumentParser(description="Generate PBR maps from a diffuse texture")
parser.add_argument(
    "input", type=Path, help="Diffuse texture to generate PBR maps from"
)
parser.add_argument(
    "-c",
    "--config",
    type=Path,
    default=Path("tls/script/material_generate_config/default.json"),
    help="Configuration file for generator",
)
parser.add_argument(
    "-o",
    "--output",
    type=Path,
    default=Path("dat/material"),
    help="Output materials directory",
)
args = parser.parse_args()
if not args.input.is_file():
    parser.error(f"Not a file: {args.input}")
if not args.config.is_file():
    parser.error(f"Configuration does not exist: {args.config}")

try:
    with args.config.open("r") as config_file:
        config = json.load(config_file)

    args.output.mkdir(parents=True, exist_ok=True)

    print(f"Generating material from {args.input.name} ...")
    generate_material(args.input, args.output, config)
    print(f"Material written to {args.output / args.input.stem}")

except (OSError, ValueError, json.JSONDecodeError) as exc:
    parser.error(str(exc))
