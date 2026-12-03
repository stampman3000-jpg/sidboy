#!/usr/bin/env python3
"""Render Sidboy's PLAY artwork and editor faceplates."""
from dataclasses import dataclass
from math import cos, radians, sin
from pathlib import Path
from random import Random
import re
import sys

from PIL import Image, ImageDraw, ImageFont


from editor_layout import (
    AMOUNT_FRAMES, AMOUNT_SIZE, DIAL_FRAMES, DIAL_SIDES, EDITOR_PANELS,
    SEGMENT_SIZE, TOGGLE_SIZE, dial_box, readout, title_point,
)


PLAY_EDGE = "#292a26"
PLAY_INK = "#212a28"
PLAY_ACCENT = "#933b29"
PLAY_MUTED = "#555448"


@dataclass(frozen=True)
class PlayControl:
    name: str
    title: str
    filmstrip: str
    center: tuple[int, int]
    radius: int
    frames: int
    limits: tuple[str, str]
    bounds: tuple[int, int, int, int]
    value_bounds: tuple[int, int, int, int]
    value_size: int
    value_align: str = "horizontallyCentred"

    @property
    def dial_size(self):
        return 2 * (self.radius + 4)


# Keep this in Q-Link order. Bounds include the dial and its readout.
PLAY_CONTROLS = (
    PlayControl("Cutoff", "CUTOFF", "play-dial.png",
                center=(253, 368), radius=110, frames=33, limits=("0", "2047"),
                bounds=(78, 176, 336, 406), value_bounds=(145, 488, 216, 65), value_size=49),
    PlayControl("Resonance", "RESONANCE", "play-resonance.png",
                center=(518, 371), radius=61, frames=16, limits=("0", "15"),
                bounds=(418, 226, 222, 324), value_bounds=(453, 456, 130, 57), value_size=43),
    PlayControl("Pulse Width 2", "PULSE WIDTH", "play-width.png",
                center=(1114, 260), radius=55, frames=33, limits=("1", "4094"),
                bounds=(695, 180, 534, 170), value_bounds=(825, 274, 190, 56), value_size=43,
                value_align="left"),
    PlayControl("Release 1", "RELEASE", "play-release.png",
                center=(1114, 449), radius=55, frames=16, limits=("0", "15"),
                bounds=(695, 369, 534, 170), value_bounds=(825, 463, 190, 56), value_size=43,
                value_align="left"),
)

# The labels on the faceplate sit above these live values.
PLAY_STATUS = (
    ("SID", "CHIP", (896, 66, 132, 36)),
    ("Voice Mode", "VOICING", (1070, 66, 146, 36)),
)


def font(size):
    return ImageFont.load_default(size=size)


def gradient(image, top, bottom):
    draw = ImageDraw.Draw(image)
    for y in range(image.height):
        mix = y / (image.height - 1)
        draw.line((0, y, image.width-1, y),
                  fill=tuple(round(a+(b-a)*mix) for a, b in zip(top, bottom)))


def chamfer(box, corner):
    left, top, right, bottom = box
    return [(left + corner, top), (right - corner, top), (right, top + corner),
            (right, bottom - corner), (right - corner, bottom), (left + corner, bottom),
            (left, bottom - corner), (left, top + corner)]


def radial(point, radius, angle):
    x, y = point
    angle = radians(angle)
    return (x + radius * cos(angle), y + radius * sin(angle))


def enamel_face():
    size = (1280, 628)
    image = Image.new("RGB", size, PLAY_EDGE)
    paint = Image.new("RGB", size)
    gradient(paint, (232, 224, 206), (211, 198, 171))
    grain = Random(5921)
    pixels = paint.load()
    for _ in range(13000):
        x, y = grain.randrange(35, 1246), grain.randrange(28, 598)
        fleck = grain.choice((-8, -5, 4, 7))
        pixels[x, y] = tuple(channel + fleck for channel in pixels[x, y])

    shell = chamfer((15, 14, 1264, 613), 15)
    ImageDraw.Draw(image).polygon(shell, fill="#9c917c", outline="#5e574b")
    mask = Image.new("L", size)
    ImageDraw.Draw(mask).polygon(chamfer((21, 19, 1258, 605), 13), fill=255)
    image.paste(paint, (0, 0), mask)
    draw = ImageDraw.Draw(image)
    rim = chamfer((23, 21, 1256, 604), 13)
    draw.line(rim + rim[:1], fill="#fbefda")
    draw.line((37, 599, 1243, 599), fill="#b8a98e")
    return image


def engrave_scale(draw, control):
    ticks = 17 if control.name == "Pulse Width 2" else control.frames
    major_spacing = 5 if ticks == 16 else (ticks - 1) // 4
    for step in range(ticks):
        angle = 135 + 270 * step / (ticks - 1)
        major = step % major_spacing == 0
        inner = control.radius + (4 if major else 7)
        outer = control.radius + 13
        draw.line((radial(control.center, inner, angle), radial(control.center, outer, angle)),
                  fill="#383a35" if major else "#766d5c", width=2 if major else 1)

    low, high = control.limits
    for value, angle, anchor in ((low, 135, "rm"), (high, 45, "lm")):
        x, y = radial(control.center, control.radius + 28, angle)
        draw.text((x, y + 7), value, fill=PLAY_MUTED, font=font(18), anchor=anchor)


def stamp_wave(draw, y, wave):
    draw.rounded_rectangle((719, y - 42, 802, y + 32), 7,
                           fill="#c5b89c", outline="#9b8d74")
    draw.line((728, y + 30, 794, y + 30), fill="#eae0cb")
    for i, path in enumerate(wave):
        points = [(731 + x, y - 26 + dy) for x, dy in path]
        draw.line([(x, dy + 1) for x, dy in points], fill="#eee1c2", width=3, joint="curve")
        draw.line(points, fill=PLAY_ACCENT if i == 1 else "#534c3b", width=3, joint="curve")


def play_plate(destination):
    image = enamel_face()
    draw = ImageDraw.Draw(image)
    draw.text((56, 67), "SIDBOY", fill=PLAY_INK, font=font(61), anchor="lm", stroke_width=1)
    draw.line((334, 53, 334, 86), fill="#a79a80", width=2)
    draw.text((352, 72), "PLAY", fill=PLAY_ACCENT, font=font(22), anchor="lm", stroke_width=1)
    for _, title, (x, y, _, _) in PLAY_STATUS:
        draw.text((x, y - 14), title, fill=PLAY_MUTED, font=font(18), anchor="lm", stroke_width=1)
    draw.line((54, 115, 1227, 115), fill="#6d7365", width=2)
    draw.line((54, 118, 1227, 118), fill="#f2e8d4")

    draw.text((58, 151), "FILTER", fill=PLAY_ACCENT, font=font(20), anchor="lm", stroke_width=1)
    draw.line((153, 151, 637, 151), fill="#a69c84")
    draw.text((698, 151), "VOICE TRIMS", fill=PLAY_ACCENT, font=font(20), anchor="lm", stroke_width=1)
    draw.line((850, 151, 1226, 151), fill="#a69c84")
    draw.line((668, 150, 668, 568), fill="#a29780")
    draw.line((670, 150, 670, 568), fill="#eee4ce")
    draw.line((698, 364, 1226, 364), fill="#a29780", width=2)
    draw.line((698, 366, 1226, 366), fill="#efdfc4")

    cutoff, resonance, width, release = PLAY_CONTROLS
    for control, title_y, q_y, q, title_size in (
        (cutoff, 200, 566, "Q1", 32),
        (resonance, 257, 529, "Q2", 28),
    ):
        x = control.center[0]
        draw.text((x, title_y), control.title, fill=PLAY_INK, font=font(title_size),
                  anchor="mm", stroke_width=1)
        draw.text((x, q_y), q, fill=PLAY_ACCENT, font=font(19), anchor="mm", stroke_width=1)

    pulse = (((0, 29), (8, 29), (8, 8), (22, 8)), ((22, 8), (39, 8)),
             ((39, 8), (39, 29), (59, 29)))
    envelope = (((0, 34), (9, 4), (23, 15), (38, 15)),
                ((38, 15), (45, 20), (53, 30), (59, 34)))
    for control, voice, wave, q in ((width, "VOICE 2", pulse, "Q3"),
                                     (release, "VOICE 1", envelope, "Q4")):
        y = control.center[1]
        x = control.value_bounds[0]
        stamp_wave(draw, y, wave)
        draw.text((x, y - 41), voice, fill=PLAY_MUTED, font=font(18), anchor="lm", stroke_width=1)
        draw.text((x, y - 4), control.title, fill=PLAY_INK, font=font(28),
                  anchor="lm", stroke_width=1)
        draw.text((760, y + 57), q, fill=PLAY_ACCENT, font=font(19), anchor="mm", stroke_width=1)

    for control in PLAY_CONTROLS:
        engrave_scale(draw, control)
    image.save(destination)


def dial_strip(radius, frames, destination):
    # Each frame is native size for its Knob child, with a transparent edge.
    scale = 2
    size = 2 * (radius + 4)
    side = size * scale
    center = side // 2
    base = Image.new("RGBA", (side, side))
    draw = ImageDraw.Draw(base)

    def box(r, drop=0):
        r *= scale
        dy = drop * scale
        return (center - r, center - r + dy, center + r, center + r + dy)

    def point(r, angle):
        return radial((center, center), r * scale, angle)

    draw.ellipse(box(radius + 1, drop=2), fill="#251e18")
    draw.ellipse(box(radius), fill="#251e18", outline="#716453", width=scale)
    rim = radius - 4
    facets = 48 if radius > 70 else 36
    draw.polygon([point(rim, index * 360 / facets) for index in range(facets)], fill="#333a39")
    for index in range(facets):
        angle = index * 360 / facets
        draw.line((point(rim * .82, angle), point(rim - 1, angle)), fill="#797b6f", width=3)

    cap_radius = rim * .80
    cap = Image.new("RGB", base.size)
    gradient(cap, (84, 97, 94), (31, 43, 42))
    mask = Image.new("L", base.size)
    ImageDraw.Draw(mask).ellipse(box(cap_radius), fill=255)
    base.paste(cap, (0, 0), mask)
    draw.ellipse(box(cap_radius), outline="#1e2a28", width=3)
    draw.arc(box(cap_radius - 2), 202, 322, fill="#77837a", width=2)

    strip = Image.new("RGBA", (size, size * frames))
    for i in range(frames):
        angle = 135 + 270 * i / (frames - 1)
        frame = base.copy()
        draw = ImageDraw.Draw(frame)
        pointer = (point(cap_radius * .55, angle), point(cap_radius * .91, angle))
        draw.line(pointer, fill="#251e18", width=max(8, round(radius * .14)))
        draw.line(pointer, fill="#f5e5bc", width=max(5, round(radius * .085)))
        strip.paste(frame.resize((size, size), Image.Resampling.LANCZOS), (0, i * size))
    strip.save(destination)


GLYPHS = {
    "tri": ((0, .85), (.25, .15), (.50, .85), (.75, .15), (1, .85)),
    "saw": ((0, .82), (.46, .15), (.46, .82), (.96, .15), (.96, .82)),
    "pulse": ((0, .78), (.15, .78), (.15, .18), (.64, .18), (.64, .78), (1, .78)),
    "noise": ((0, .65), (.12, .27), (.22, .77), (.4, .15), (.52, .54), (.63, .32),
              (.75, .81), (.88, .25), (1, .64)),
    "envelope": ((0, .91), (.17, .10), (.36, .46), (.64, .46), (.79, .65), (1, .91)),
    "low": ((0, .21), (.45, .21), (.67, .38), (1, .84)),
    "band": ((0, .84), (.27, .43), (.46, .21), (.54, .21), (.73, .43), (1, .84)),
    "high": ((0, .84), (.33, .38), (.55, .21), (1, .21)),
}

RULE = "#a89b80"
WELL = "#d6caaf"
HIGHLIGHT = "#f0e6d0"


def emblem(draw, name, x, y, width, height):
    points = [(x + u * width, y + v * height) for u, v in GLYPHS[name]]
    draw.line([(px, py + 1) for px, py in points], fill=HIGHLIGHT, width=3, joint="curve")
    draw.line(points, fill=PLAY_MUTED, width=2, joint="curve")


def section_rule(draw, section):
    text = font(21)
    draw.text((section.x, section.y), section.title, fill=PLAY_ACCENT, font=text, anchor="lm")
    start = section.x + round(draw.textlength(section.title, font=text)) + 20
    if section.glyph:
        emblem(draw, section.glyph, start, section.y - 12, 67, 23)
        start += 84
    draw.line((start, section.y + 1, section.end, section.y + 1), fill=RULE)
    draw.line((start, section.y + 2, section.end, section.y + 2), fill=HIGHLIGHT)


def editor_scale(draw, slot):
    knob = dial_box(slot)
    center = knob.center
    radius = knob.w // 2 - 4
    for i in range(13):
        angle = 135 + i * 22.5
        strong = i in (0, 6, 12)
        draw.line((radial(center, radius + (4 if strong else 6), angle),
                   radial(center, radius + 10, angle)),
                  fill=PLAY_MUTED if strong else RULE, width=2 if strong else 1)
    if slot.signed:
        for sign, angle, anchor in (("-", 135, "rm"), ("+", 45, "lm")):
            x, y = radial(center, radius + 15, angle)
            draw.text((x, y), sign, fill=PLAY_MUTED, font=font(17), anchor=anchor)


def paint_slot(draw, slot):
    box = slot.box
    if slot.face == "menu":
        value, _, _ = readout(slot)
        y = value.y
        draw.rounded_rectangle((value.x - 5, y, value.right + 2, y + value.h),
                               4, fill="#e6dbc3", outline=RULE)
    if slot.face == "hero":
        draw.rounded_rectangle((box.x, box.y, box.right - 1, box.bottom - 1),
                               6, fill=WELL, outline=RULE, width=2)
        draw.line((box.x + 8, box.y + 4, box.right - 8, box.y + 4), fill=HIGHLIGHT)
    if slot.glyph:
        x, y = box.x + 10, box.center[1] - 18
        draw.rounded_rectangle((x, y, x + 48, y + 36), 5, fill=WELL, outline=RULE)
        emblem(draw, slot.glyph, x + 7, y + 6, 34, 24)
    if slot.label:
        x, y, anchor, size = title_point(slot)
        draw.text((x, y), slot.label, fill=PLAY_INK, font=font(size), anchor=anchor,
                  stroke_width=1 if size >= 22 else 0)
    if slot.face in ("dial", "stack", "hero"):
        editor_scale(draw, slot)


def matrix_traces(draw, panel):
    for route, (source, amount, target) in enumerate(zip(panel.slots[::3], panel.slots[1::3],
                                                          panel.slots[2::3], strict=True), 1):
        lane = source.box
        y = lane.center[1]
        draw.rounded_rectangle((47, lane.y + 2, 1232, lane.bottom - 2),
                               4, fill="#d9cdb3", outline="#b7a98e")
        draw.text((67, y), str(route), fill=PLAY_ACCENT, font=font(23), anchor="mm")
        for start, end in ((lane.right, amount.box.x), (amount.box.right, target.box.x)):
            draw.line((start + 6, y + 1, end - 7, y + 1), fill=HIGHLIGHT, width=3)
            draw.line((start + 6, y, end - 9, y), fill="#926951", width=2)
            draw.polygon(((end - 15, y - 5), (end - 7, y), (end - 15, y + 5)), fill="#926951")


def editor_plate(panel, destination):
    image = enamel_face()
    draw = ImageDraw.Draw(image)
    draw.text((54, 59), "SIDBOY", fill=PLAY_INK, font=font(29), anchor="lm", stroke_width=1)
    draw.line((193, 36, 193, 81), fill=RULE, width=2)
    draw.text((219, 59), panel.title, fill=PLAY_INK, font=font(51), anchor="lm", stroke_width=1)
    draw.line((49, 97, 1231, 97), fill="#6d7365", width=2)
    draw.line((49, 100, 1231, 100), fill=HIGHLIGHT)

    if panel.title == "MATRIX":
        matrix_traces(draw, panel)
    elif panel.title == "MODULATION":
        draw.line((639, 120, 639, 365), fill=RULE)
        draw.line((641, 120, 641, 365), fill=HIGHLIGHT)
    elif panel.title == "PATTERN":
        draw.line((335, 120, 335, 563), fill=RULE)
        draw.line((337, 120, 337, 563), fill=HIGHLIGHT)
    if panel.link_source:
        draw.text((661, 523), f"FROM VOICE {panel.link_source}", fill=PLAY_MUTED,
                  font=font(20), anchor="lm")
        draw.line((829, 524, 1231, 524), fill=RULE)
    for section in panel.sections:
        section_rule(draw, section)
    for slot in panel.slots:
        paint_slot(draw, slot)
    image.save(destination)


def segment_stem(choice):
    return "segment-" + re.sub(r"[^a-z0-9]+", "-", choice.lower()).strip("-")


def workbench_button(destination, on, choice=None):
    toggle = choice is None
    size = TOGGLE_SIZE if toggle else SEGMENT_SIZE
    image = Image.new("RGBA", size)
    draw = ImageDraw.Draw(image)
    width, height = size
    # The selected key sits lower in the same stamped recess.
    shell = (0, 0, width - 1, height - 1)
    draw.rounded_rectangle(shell, 5, fill="#514637", outline="#786c56")
    top = 4 if on else 2
    if toggle:
        fill = "#364440" if on else "#d3c4a5"
    else:
        fill = "#7d402b" if on else "#575249"
    draw.rounded_rectangle((3, top, width - 4, height - (3 if on else 6)),
                           3, fill=fill, outline="#292b26" if on else "#8a7a5f")
    if on:
        draw.line((7, 5, width - 8, 5), fill="#dfb893", width=2)
    else:
        draw.line((7, 4, width - 8, 4), fill="#e3d7bd" if toggle else "#a7987e")
    if toggle:
        label, colour = ("ON", "#fbf2df") if on else ("OFF", PLAY_INK)
        size, stem = 17, "toggle"
    else:
        label, colour = choice, "#fbf0db"
        size, stem = 21, segment_stem(choice)
    draw.text((width // 2, height // 2), label, fill=colour, font=font(size), anchor="mm")
    image.save(destination / f"wb-{stem}-{'on' if on else 'off'}.png")


def amount_strip(destination):
    width, height = AMOUNT_SIZE
    strip = Image.new("RGBA", (width, height * AMOUNT_FRAMES))
    left, right = 13, width - 14
    zero = (left + right) // 2
    for i in range(AMOUNT_FRAMES):
        image = Image.new("RGBA", AMOUNT_SIZE)
        draw = ImageDraw.Draw(image)
        draw.rounded_rectangle((1, 12, width - 2, 30), 4, fill="#b7a78a", outline="#786e58")
        draw.line((left, 21, right, 21), fill="#4b4538", width=3)
        for tick in range(9):
            x = round(left + (right - left) * tick / 8)
            draw.line((x, 25, x, 30 if tick == 4 else 27), fill=PLAY_MUTED)
        x = round(left + (right - left) * i / (AMOUNT_FRAMES - 1))
        draw.line((zero, 21, x, 21), fill="#9c4c32", width=3)
        draw.rectangle((x - 3, 15, x + 3, 26), fill="#303b38", outline="#222c2a")
        draw.line((x, 17, x, 24), fill="#f0d6ab")
        draw.text((left, 4), "-", fill=PLAY_MUTED, font=font(15), anchor="mm")
        draw.text((right, 4), "+", fill=PLAY_MUTED, font=font(15), anchor="mm")
        strip.paste(image, (0, i * height))
    strip.save(destination / "wb-amount.png")


def main(destination, radio_choices=()):
    destination.mkdir(parents=True, exist_ok=True)
    play_plate(destination / "play.png")
    for control in PLAY_CONTROLS:
        dial_strip(control.radius, control.frames, destination / control.filmstrip)

    for panel in EDITOR_PANELS.values():
        editor_plate(panel, destination / panel.image)
    for face, side in DIAL_SIDES.items():
        dial_strip(side // 2 - 4, DIAL_FRAMES, destination / f"wb-{face}.png")
    for on in (False, True):
        workbench_button(destination, on)
        for choice in radio_choices:
            workbench_button(destination, on, choice)
    amount_strip(destination)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
