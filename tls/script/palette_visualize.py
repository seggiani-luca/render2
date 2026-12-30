import argparse
import csv
from pathlib import Path
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle


# is color dark?
def is_dark(hex_color):
    color = hex_color.lstrip("#")
    r, g, b = (int(color[i : i + 2], 16) for i in (0, 2, 4))

    luminance = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255
    return luminance < 0.5


# setup arguments
parser = argparse.ArgumentParser(description="Visualize palettes (.csv)")
parser.add_argument("input", type=Path, help="Palette file (.csv) in format name, hex")
args = parser.parse_args()
if not args.input.is_file():
    parser.error(f"Not a file: {args.input}")

# read palette
palette = []
with open(args.input, "r", newline="") as file:
    reader = csv.DictReader(file)
    reader.fieldnames = [key.strip() for key in reader.fieldnames]

    for row in reader:
        palette.append((row["name"].strip(), row["hex"].strip()))
if not palette:
    print("Palette is empty")
    exit()

# plot swatches
columns = 4
rows = (len(palette) + columns - 1) // columns

fig, ax = plt.subplots(figsize=(columns * 3, rows * 1.5))

for i, (name, color) in enumerate(palette):
    x = i % columns
    y = rows - 1 - i // columns

    ax.add_patch(Rectangle((x, y), 1, 1, facecolor=color))

    ax.text(
        x + 0.05,
        y + 0.1,
        f"{name}",
        va="center",
        ha="left",
        fontsize=9,
        color="white" if is_dark(color) else "black",
    )

ax.set_xlim(0, columns)
ax.set_ylim(0, rows)
ax.set_aspect("equal")
ax.axis("off")

plt.tight_layout()
plt.show()
