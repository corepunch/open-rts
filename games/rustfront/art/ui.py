#!/usr/bin/env python3
"""Paint Rustfront's gray console atlas directly with Pillow.

Run from any directory. The source rectangles and nine-slice borders match
the layout in sprites.inc. pack8.py carries that layout into future builds.
"""
import json
import math
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

GAME = Path(__file__).resolve().parents[1]
PARTS = [
    ("panel", (160, 160), 14),
    ("well", (64, 64), 8),
    ("button", (96, 40), 9),
    ("button_focus", (96, 40), 9),
    ("button_pressed", (96, 40), 9),
    ("button_disabled", (96, 40), 9),
]


def noise(size, rng):
    """Two scales of smooth, isotropic value noise for matte metal."""
    out = Image.new("L", size, 128)
    for step, weight in ((20, 0.26), (6, 0.10)):
        grid = Image.new("L", tuple(math.ceil(n / step) + 1 for n in size))
        grid.putdata([rng.randrange(256) for _ in range(grid.width * grid.height)])
        out = Image.blend(out, grid.resize(size, Image.Resampling.BICUBIC), weight)
    return out.point(lambda v: 128 + (v - 128) // 5)


def rect(size, inset, shift=(0, 0)):
    x, y = shift
    return (inset + x, inset + y, size[0] - inset + x, size[1] - inset + y)


def metal(canvas, grain, box, face, rim, radius=2, sunk=False):
    """A bevel with overhead light. Sunk panels reverse the highlight."""
    mask = Image.new("L", canvas.size)
    ImageDraw.Draw(mask).rounded_rectangle(box, radius, fill=255)
    gray = grain.point(lambda p: max(0, min(255, p + face - 128)))
    surface = Image.merge("RGBA", (gray, gray, gray, mask))
    canvas.alpha_composite(surface)
    x0, y0, x1, y1 = box
    light, dark = (rim[1], rim[0]) if sunk else rim
    draw = ImageDraw.Draw(canvas)
    draw.line([(x0, y1-2), (x0, y0+1), (x0+2, y0), (x1-2, y0)], fill=(light,)*3)
    draw.line([(x0+2, y1), (x1-2, y1), (x1, y1-2), (x1, y0+2)], fill=(dark,)*3)


def shadow(canvas, box, strength):
    mask = Image.new("L", canvas.size)
    x0, y0, x1, y1 = box
    ImageDraw.Draw(mask).rounded_rectangle((x0+1, y0+2, x1+1, y1+2), 3, fill=strength)
    ink = Image.new("RGBA", canvas.size, (3, 3, 3))
    ink.putalpha(mask.filter(ImageFilter.GaussianBlur(1.0)))
    canvas.alpha_composite(ink)


def paint(name, size, seed):
    tile = Image.new("RGBA", size)
    grain = noise(size, random.Random(seed))
    if name == "panel":
        metal(tile, grain, rect(size, 1), 92, (143, 38), 3)
        metal(tile, grain, rect(size, 4), 68, (111, 32), 2, sunk=True)
        for x in (8, size[0]-9):
            for y in (8, size[1]-9):
                draw = ImageDraw.Draw(tile)
                draw.ellipse((x-2, y-2, x+2, y+2), fill=(42,)*3)
                draw.arc((x-2, y-2, x+2, y+2), 180, 300, fill=(116,)*3)
        return tile
    if name == "well":
        metal(tile, grain, rect(size, 1), 79, (121, 34), 2)
        metal(tile, grain, rect(size, 4), 16, (81, 8), 1, sunk=True)
        return tile

    metal(tile, grain, rect(size, 1), 44, (98, 30))
    pushed = name == "button_pressed"
    disabled = name == "button_disabled"
    cap = rect(size, 4, (1, 1) if pushed else (0, 0))
    if not pushed:
        shadow(tile, cap, 190 if not disabled else 110)
    faces = {"button": 78, "button_focus": 102, "button_pressed": 62, "button_disabled": 59}
    metal(tile, grain, cap, faces[name], (122, 34) if not disabled else (80, 38), sunk=pushed)
    if name in ("button_focus", "button_pressed"):
        x = cap[0] + 2
        ImageDraw.Draw(tile).line((x, cap[1]+3, x, cap[3]-3), fill=(240, 178, 80))
    return tile


def main():
    width = max(size[0] for _, size, _ in PARTS)
    height = sum(size[1] for _, size, _ in PARTS)
    sheet = Image.new("RGBA", (width, height))
    meta, y = {"parts": {}}, 0
    for i, (name, size, border) in enumerate(PARTS):
        sheet.paste(paint(name, size, i), (0, y))
        meta["parts"][name] = [0, y, *size, border]
        y += size[1]
    sheet.save(GAME / "sprites" / "ui.png")
    (GAME / "sprites" / "ui.json").write_text(json.dumps(meta, indent=1) + "\n")

    # Narrow grayscale ramp with one amber key. Index zero is transparent.
    grays = list(range(4, 161, 3))
    palette = [(255, 0, 255), (240, 178, 80)] + [(v, v, v) for v in grays]
    packed = Image.new("P", sheet.size)
    packed.putpalette([c for rgb in palette for c in rgb] + [0] * (3*(256-len(palette))))
    packed.putdata([0 if a < 128 else 1 if r != g else 2 + max(0, min(len(grays)-1, round((r-4)/3)))
                    for r, g, b, a in sheet.getdata()])
    packed.save(GAME / "assets" / "ui.pcx")
    print("wrote Rustfront's six console skins")


if __name__ == "__main__":
    main()
