# Run with a normal Python that has Pillow:  python draw_map.py [level] [extent_cm]
# Draws MultiFPS/Saved/MapGen/<level>.json (from export_level.py) as a top-down map image, +X up and +Y right as
# AWDMapInfo expects, a square extent_cm across centred on the origin. Floor dark, cover lighter the taller it is,
# bomb sites orange with their letter (the last character of the site's label).
import json
import os
import sys
from PIL import Image, ImageDraw, ImageFont

LEVEL = sys.argv[1] if len(sys.argv) > 1 else "L_TestRange"
EXTENT = float(sys.argv[2]) if len(sys.argv) > 2 else 12800.0
SIZE = 1024
SUPERSAMPLE = 2

here = os.path.dirname(os.path.abspath(__file__))
gen_dir = os.path.join(here, "..", "..", "MultiFPS", "Saved", "MapGen")
data = json.load(open(os.path.join(gen_dir, LEVEL + ".json")))
name = "T_Map_" + LEVEL[2:] if LEVEL.startswith("L_") else "T_Map_" + LEVEL

full = SIZE * SUPERSAMPLE
image = Image.new("RGB", (full, full), (22, 24, 26))
draw = ImageDraw.Draw(image, "RGBA")


def to_pixel(x, y):
    return ((y + EXTENT / 2) / EXTENT * full, (EXTENT / 2 - x) / EXTENT * full)


def rect(x0, x1, y0, y1, fill, outline=None, width=0):
    top_left = to_pixel(x1, y0)
    bottom_right = to_pixel(x0, y1)
    draw.rectangle([top_left, bottom_right], fill=fill, outline=outline, width=width)


for box in sorted(data["boxes"], key=lambda b: b["loc"][2] + b["max"][2]):
    top = box["loc"][2] + box["max"][2]
    x0, x1 = box["loc"][0] + box["min"][0], box["loc"][0] + box["max"][0]
    y0, y1 = box["loc"][1] + box["min"][1], box["loc"][1] + box["max"][1]
    if top <= 1:
        rect(x0, x1, y0, y1, (70, 76, 80))
        continue
    fill = (120, 128, 120) if top < 150 else (150, 156, 146) if top < 300 else (196, 200, 190)
    rect(x0, x1, y0, y1, fill, (10, 12, 14), 2 * SUPERSAMPLE)

font = ImageFont.truetype("arialbd.ttf", 64 * SUPERSAMPLE)
for site in data["sites"]:
    (x, y, _), (ex, ey, _) = site["loc"], site["ext"]
    rect(x - ex, x + ex, y - ey, y + ey, (255, 140, 25, 45), (255, 140, 25, 200), 3 * SUPERSAMPLE)
    draw.text(to_pixel(x, y), site["label"][-1], fill=(255, 160, 40, 220), font=font, anchor="mm")

out_path = os.path.join(gen_dir, name + ".png")
image.resize((SIZE, SIZE), Image.LANCZOS).save(out_path)
print("Saved", out_path)
