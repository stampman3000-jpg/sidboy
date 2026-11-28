#!/usr/bin/env python3
"""Render Sidboy's black faceplates and Play knob strip."""
from math import cos, radians, sin
from pathlib import Path
import sys

from PIL import Image, ImageDraw, ImageFont


SIZE = 224
FRAMES = 33
CENTERS = (208, 496, 784, 1072)
DIAL_Y = 276
PANEL = "#0b0a0d"
PANEL_ARGB = "ff0b0a0d"
LILAC = "#d8bdff"
ACCENT = "#b787fa"
FAINT = "#a195af"
PLAY_CONTROLS = (
    ("Cutoff", "CUTOFF"),
    ("Resonance", "RESONANCE"),
    ("Pulse Width 2", "PULSE WIDTH · V2"),
    ("Release 1", "RELEASE · V1"),
)


def font(size):
    return ImageFont.load_default(size=size)


def gradient(image, top, bottom):
    draw = ImageDraw.Draw(image)
    for y in range(image.height):
        mix = y / (image.height - 1)
        draw.line((0, y, image.width-1, y),
                  fill=tuple(round(a+(b-a)*mix) for a, b in zip(top, bottom)))


def faceplate():
    image = Image.new("RGB", (1280, 628), "#080709")
    inset = Image.new("RGB", (1232, 580))
    gradient(inset, (28, 25, 32), (11, 10, 13))
    mask = Image.new("L", inset.size)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, 1231, 579), 22, fill=255)
    image.paste(inset, (24, 24), mask)
    d = ImageDraw.Draw(image)
    d.rounded_rectangle((24, 24, 1255, 603), 22, outline="#39313f")
    d.rounded_rectangle((29, 29, 1250, 598), 19, outline="#141017")
    return image


def play_plate(destination):
    image = faceplate()
    d = ImageDraw.Draw(image)
    d.text((65, 91), "SIDBOY", fill="#f2ebfb", font=font(62), anchor="lm", stroke_width=1)
    d.rounded_rectangle((66, 119, 298, 123), radius=2, fill=ACCENT)
    d.text((895, 65), "CHIP", fill=FAINT, font=font(16), anchor="lm")
    d.text((1059, 65), "VOICING", fill=FAINT, font=font(16), anchor="lm")

    # One readout spans all four knobs, with the segments aligned to their centres.
    d.rounded_rectangle((60, 151, 1219, 254), 12, fill="#070609", outline="#453450", width=2)
    d.rounded_rectangle((67, 158, 1212, 247), 8, fill="#171022", outline="#2f223b")
    for left in (352, 640, 928):
        d.line((left, 172, left, 233), fill="#38294a")
    for x, (_, title) in zip(CENTERS, PLAY_CONTROLS, strict=True):
        d.text((x, 182), title, fill="#aa8fcb", font=font(18), anchor="mm")
    d.line((76, 545, 1203, 545), fill="#362a42")
    d.line((76, 547, 1203, 547), fill="#110e17")
    image.save(destination)


def radial(center, radius, angle):
    angle = radians(angle)
    return (center + radius*cos(angle), center + radius*sin(angle))


def dial_strip(destination):
    # Supersampling keeps the ring and indicator crisp on the MPC display.
    scale = 2
    side = SIZE * scale
    center = side // 2

    def box(r):
        r *= scale
        return (center-r, center-r, center+r, center+r)

    def point(r, a):
        return radial(center, r*scale, a)

    base = Image.new("RGBA", (side, side))
    d = ImageDraw.Draw(base)
    d.ellipse(box(91), fill="#0a080c", outline="#4d3d59", width=2*scale)
    d.ellipse(box(84), fill="#26202c", outline="#111014", width=4*scale)
    d.arc(box(82), 200, 335, fill="#6b567a", width=2*scale)
    for index in range(48):
        a = index * 7.5
        d.line((point(71, a), point(80, a)), fill="#492f56" if index % 2 else "#1a121f", width=2*scale)

    cap = Image.new("RGB", base.size)
    gradient(cap, (48, 39, 58), (14, 11, 18))
    mask = Image.new("L", base.size)
    ImageDraw.Draw(mask).ellipse(box(70), fill=255)
    base.paste(cap, (0, 0), mask)
    d.ellipse(box(70), outline="#54435f", width=2*scale)
    d.arc(box(66), 207, 330, fill="#423449", width=scale)
    d.arc(box(100), 135, 405, fill="#34263e", width=3*scale)
    for i in range(19):
        angle = 135 + i*15
        length = 7 if i in (0, 9, 18) else 4
        d.line((point(106-length, angle), point(108, angle)), fill="#695676", width=scale)

    strip = Image.new("RGBA", (SIZE, SIZE*FRAMES))
    for i in range(FRAMES):
        fraction = i/(FRAMES-1)
        angle = 135 + 270*fraction
        frame = base.copy()
        d = ImageDraw.Draw(frame)
        if i:
            d.arc(box(100), 135, angle, fill=ACCENT, width=3*scale)
        d.line((point(44, angle), point(63, angle)), fill="#583c76", width=6*scale)
        d.line((point(44, angle), point(63, angle)), fill=LILAC, width=3*scale)
        strip.paste(frame.resize((SIZE, SIZE), Image.Resampling.LANCZOS), (0, i*SIZE))
    strip.save(destination)


def editor_plate(title, groups, destination):
    image = Image.new("RGB", (1280, 628))
    gradient(image, (27, 23, 32), (10, 9, 13))
    d = ImageDraw.Draw(image)
    d.rectangle((0, 0, 1279, 34), fill=PANEL)
    d.line((0, 34, 1280, 34), fill="#4a365b")
    d.text((24, 16), "SIDBOY", fill=LILAC, font=font(20), anchor="lm")
    d.text((1254, 16), title, fill="#d9ceeb", font=font(20), anchor="rm")
    for x in (320, 640, 960):
        d.line((x, 55, x, 606), fill="#35283e")
    for y in groups:
        for x in range(0, 1280, 320):
            d.line((x+23, y, x+301, y), fill="#443150")
    image.save(destination)


def main(destination):
    destination.mkdir(parents=True, exist_ok=True)
    play_plate(destination / "play.png")
    dial_strip(destination / "play-dial.png")
    definitions = {
        "tone": ("TONE", (171, 321)),
        "v1": ("VOICE 1", (171, 321)),
        "v2": ("VOICE 2", (171, 321)),
        "v3": ("VOICE 3", (171, 321)),
        "mod": ("MODULATION", (321,)),
        "matrix": ("MOD MATRIX", ()),
        "arp": ("PATTERN", (321,)),
    }
    for key, (title, lines) in definitions.items():
        editor_plate(title, lines, destination / f"{key}.png")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
