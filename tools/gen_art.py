#!/usr/bin/env python3
"""Render the ink-green Sidboy plates behind the SDK's amber controls."""
from pathlib import Path
import sys

from PIL import Image, ImageDraw, ImageFont


def plate(title, groups, destination):
    image = Image.new("RGB", (1280, 628), "#101714")
    draw = ImageDraw.Draw(image)
    for y in range(628):
        tint = 1.0 - y / 960.0
        draw.line((0, y, 1280, y), fill=tuple(int(c*tint) for c in (37, 47, 41)))
    draw.rectangle((0, 0, 1279, 34), fill="#111a16")
    draw.line((0, 34, 1280, 34), fill="#66745f")
    draw.line((0, 35, 1280, 35), fill="#292c20")
    font = ImageFont.load_default(size=20)
    draw.text((24, 16), "SIDBOY", "#f1c880", font=font, anchor="lm")
    draw.text((1254, 16), title, "#d2d9c4", font=font, anchor="rm")
    for x in (320, 640, 960):
        draw.line((x, 55, x, 606), fill="#3b4b3f")
    for y, xs in groups:
        for x in xs:
            draw.line((x+23, y, x+301, y), fill="#526750")
    image.save(destination)


def main(destination):
    destination.mkdir(parents=True, exist_ok=True)
    definitions = {
        "tone": ("TONE", [(171, range(0, 1280, 320)), (321, range(0, 1280, 320))]),
        "v1": ("VOICE 1", [(171, range(0, 1280, 320)), (321, range(0, 1280, 320))]),
        "v2": ("VOICE 2", [(171, range(0, 1280, 320)), (321, range(0, 1280, 320))]),
        "v3": ("VOICE 3", [(171, range(0, 1280, 320)), (321, range(0, 1280, 320))]),
        "mod": ("MODULATION", [(321, range(0, 1280, 320))]),
        "matrix": ("MOD MATRIX", []),
        "arp": ("ARPEGGIATOR", [(321, range(0, 1280, 320))]),
    }
    for key, (title, lines) in definitions.items():
        plate(title, lines, destination / f"{key}.png")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
