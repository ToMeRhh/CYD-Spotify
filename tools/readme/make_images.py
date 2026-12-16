#!/usr/bin/env python3
"""Turns the simulator screenshots into the README images in docs/img/.

    tools/sim/sim.sh shots && python3 tools/readme/make_images.py

Each 320x240 screen is doubled (nearest neighbour, so pixels stay crisp) and
given rounded corners. Needs Pillow.
"""
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "tools/sim/out"
OUT = ROOT / "docs/img"
SHOTS = ["now", "menu", "library", "devices", "settings", "setup"]
SCALE, RADIUS = 2, 18


def rounded(im: Image.Image, r: int) -> Image.Image:
    mask = Image.new("L", (im.width * 4, im.height * 4), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, mask.width - 1, mask.height - 1), r * 4, fill=255)
    out = im.convert("RGBA")
    out.putalpha(mask.resize(im.size, Image.LANCZOS))
    return out


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for name in SHOTS:
        im = Image.open(SRC / f"shot_{name}.png").convert("RGB")
        im = im.resize((im.width * SCALE, im.height * SCALE), Image.NEAREST)
        rounded(im, RADIUS).save(OUT / f"screen-{name}.png", optimize=True)
        print(f"docs/img/screen-{name}.png")


if __name__ == "__main__":
    main()
