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
    row: int
    col: int
    face: str = "knob"        # "knob" | "radio"
    overlay: str = "knob overlay"
    signed: bool = False
    filmstrip: str = "play-dial.png"
    radius: int = 30
    frames: int = 33
    value_size: int = 27
    value_align: str = "left"

    @property
    def qlink(self):
        return 13 + self.col - 4 * self.row

    @property
    def bounds(self):
        return (PLAY_COL_X[self.col], PLAY_ROW_Y[self.row], PLAY_CELL_W, PLAY_CELL_H)

    @property
    def center(self):
        x, y, _, _ = self.bounds
        return (x + 48, y + 60)

    @property
    def dial_size(self):
        return 2 * (self.radius + 4)

    @property
    def value_bounds(self):
        x, y, _, _ = self.bounds
        return (x + 96, y + 52, 168, 38)


PLAY_ROWS = ("TONE", "ENV", "CHAR", "MOVE")
PLAY_ROW_Y = (106, 232, 358, 484)
PLAY_COL_X = (92, 384, 676, 968)
PLAY_CELL_W = 276
PLAY_CELL_H = 110
PLAY_SEG_SIZE = (60, 38)
PLAY_SEG_GAP = 4
PLAY_FILTER_CHOICES = ("Patch", "LP", "BP", "HP")

# Reading order (Row 0..3, Col 0..3). Screen Mode uses RowTopDown:
# Row 0 = Q13..Q16, Row 1 = Q9..Q12, Row 2 = Q5..Q8, Row 3 = Q1..Q4.
PLAY_CONTROLS = (
    # Row 1: Tone (Q13-Q16)
    PlayControl("Cutoff", "CUTOFF", 0, 0),
    PlayControl("Resonance", "RESONANCE", 0, 1),
    PlayControl("Filter Mode", "FILTER MODE", 0, 2, face="radio", overlay="knob overlay"),
    PlayControl("PW Offset", "PULSE WIDTH", 0, 3, overlay="knob overlay bipolar", signed=True),
    # Row 2: Envelope (Q9-Q12)
    PlayControl("Env Attack", "ATTACK", 1, 0, overlay="knob overlay bipolar", signed=True),
    PlayControl("Env Decay", "DECAY", 1, 1, overlay="knob overlay bipolar", signed=True),
    PlayControl("Env Sustain", "SUSTAIN", 1, 2, overlay="knob overlay bipolar", signed=True),
    PlayControl("Env Release", "RELEASE", 1, 3, overlay="knob overlay bipolar", signed=True),
    # Row 3: Character (Q5-Q8)
    PlayControl("Grit", "GRIT", 2, 0),
    PlayControl("Detune", "DETUNE", 2, 1),
    PlayControl("PWM Depth", "PWM DEPTH", 2, 2),
    PlayControl("LFO Filter", "LFO -> FILT", 2, 3),
    # Row 4: Movement (Q1-Q4)
    PlayControl("Vibrato", "VIBRATO", 3, 0),
    PlayControl("Division", "ARP RATE", 3, 1, overlay="menu overlay"),
    PlayControl("Filter Env", "FILT ENV", 3, 2, overlay="knob overlay bipolar", signed=True),
    PlayControl("Level", "VOLUME", 3, 3),
)

# The labels on the faceplate sit above these live values.
PLAY_STATUS = (
    ("SID", "CHIP", (896, 52, 132, 34)),
    ("Voice Mode", "VOICING", (1070, 52, 146, 34)),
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


def play_segment_boxes(control, count):
    x, y, width, _ = control.bounds
    seg_w, seg_h = PLAY_SEG_SIZE
    total = count * seg_w + (count - 1) * PLAY_SEG_GAP
    start_x = x + (width - total) // 2
    top_y = y + 56
    return [(start_x + i * (seg_w + PLAY_SEG_GAP), top_y, seg_w, seg_h) for i in range(count)]


def play_mode_stem(choice):
    return "play-mode-" + re.sub(r"[^a-z0-9]+", "-", choice.lower()).strip("-")


def engrave_scale(draw, control):
    for step in range(13):
        angle = 135 + step * 22.5
        major = step in (0, 6, 12)
        inner = control.radius + (4 if major else 6)
        outer = control.radius + 9
        draw.line((radial(control.center, inner, angle), radial(control.center, outer, angle)),
                  fill=PLAY_MUTED if major else RULE, width=2 if major else 1)
    if control.signed:
        for sign, angle, anchor in (("-", 135, "rm"), ("+", 45, "lm")):
            sx, sy = radial(control.center, control.radius + 13, angle)
            draw.text((sx, sy + 2), sign, fill=PLAY_MUTED, font=font(14), anchor=anchor)


def play_plate(destination):
    image = enamel_face()
    draw = ImageDraw.Draw(image)
    draw.text((48, 57), "SIDBOY", fill=PLAY_INK, font=font(44), anchor="lm", stroke_width=1)
    draw.line((248, 36, 248, 78), fill="#a79a80", width=2)
    draw.text((266, 60), "PLAY", fill=PLAY_ACCENT, font=font(22), anchor="lm", stroke_width=1)
    for _, title, (x, y, _, _) in PLAY_STATUS:
        draw.text((x, y - 14), title, fill=PLAY_MUTED, font=font(15), anchor="lm")
    draw.line((46, 95, 1234, 95), fill="#6d7365", width=2)
    draw.line((46, 98, 1234, 98), fill="#f2e8d4")

    for row_index, label in enumerate(PLAY_ROWS):
        ry = PLAY_ROW_Y[row_index]
        draw.rounded_rectangle((34, ry, 82, ry + PLAY_CELL_H - 1), 6, fill="#d4c7ac", outline="#a89b80")
        draw.line((40, ry + 2, 76, ry + 2), fill=HIGHLIGHT)
        draw.text((58, ry + PLAY_CELL_H // 2), label, fill=PLAY_ACCENT, font=font(14), anchor="mm")

    for control in PLAY_CONTROLS:
        x, y, w, h = control.bounds
        draw.rounded_rectangle((x, y, x + w - 1, y + h - 1), 6, fill="#ded3ba", outline="#b3a58a")
        draw.line((x + 8, y + 2, x + w - 8, y + 2), fill="#f2e8d4")
        draw.text((x + w - 10, y + 18), f"Q{control.qlink}", fill=PLAY_ACCENT, font=font(14), anchor="rm")
        if control.face == "radio":
            draw.text((x + 12, y + 24), control.title, fill=PLAY_INK, font=font(19), anchor="lm")
        else:
            draw.text((x + 96, y + 32), control.title, fill=PLAY_INK, font=font(19), anchor="lm")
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


def play_mode_button(destination, on, choice):
    width, height = PLAY_SEG_SIZE
    image = Image.new("RGBA", PLAY_SEG_SIZE)
    draw = ImageDraw.Draw(image)
    shell = (0, 0, width - 1, height - 1)
    draw.rounded_rectangle(shell, 5, fill="#514637", outline="#786c56")
    top = 4 if on else 2
    fill = "#7d402b" if on else "#575249"
    draw.rounded_rectangle((3, top, width - 4, height - (3 if on else 6)),
                           3, fill=fill, outline="#292b26" if on else "#8a7a5f")
    if on:
        draw.line((6, 5, width - 7, 5), fill="#dfb893", width=2)
    else:
        draw.line((6, 4, width - 7, 4), fill="#a7987e")
    size = 16 if len(choice) > 2 else 18
    draw.text((width // 2, height // 2), choice, fill="#fbf0db", font=font(size), anchor="mm")
    image.save(destination / f"{play_mode_stem(choice)}-{'on' if on else 'off'}.png")


def main(destination, radio_choices=()):
    destination.mkdir(parents=True, exist_ok=True)
    play_plate(destination / "play.png")
    rendered_strips = set()
    for control in PLAY_CONTROLS:
        if control.face != "radio" and control.filmstrip not in rendered_strips:
            dial_strip(control.radius, control.frames, destination / control.filmstrip)
            rendered_strips.add(control.filmstrip)
    for on in (False, True):
        for choice in PLAY_FILTER_CHOICES:
            play_mode_button(destination, on, choice)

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
