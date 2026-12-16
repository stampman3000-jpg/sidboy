#!/usr/bin/env python3
"""Render Sidboy's PLAY artwork and editor faceplates in textured powder-coat hardware style."""
from dataclasses import dataclass
from math import atan2, cos, radians, sin
from pathlib import Path
from random import Random
import re
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

from editor_layout import (
    AMOUNT_FRAMES, AMOUNT_SIZE, DIAL_FRAMES, DIAL_SIDES, EDITOR_PANELS,
    SEGMENT_SIZE, TOGGLE_SIZE, dial_box, readout, title_point,
)


PLAY_EDGE = "#181714"
PLAY_INK = "#1e2321"
PLAY_VALUE_INK = "#f3b364"
PLAY_ACCENT = "#933b29"
PLAY_MUTED = "#555044"

INK_DARK_RGBA = (28, 33, 31, 255)
INK_ACCENT_RGBA = (146, 51, 32, 255)
INK_MUTED_RGBA = (80, 75, 63, 255)
INK_OPACITY = 0.87
GRAIN_BITE = 0.24

# Stamped bay multiplicative shading (preserves 100% of powder-coat relief inside bays)
CELL_DARKEN = 0.955
RAIL_DARKEN = 0.915
HERO_DARKEN = 0.93
RECESS_HI = (244, 236, 218, 170)
RECESS_LO = (112, 102, 84, 185)
RECESS_SHADOW = 92

# Recessed smoked-glass display windows for live MPC Titillium values
WIN_LIP_DARK = (72, 65, 53, 228)
WIN_LIP_HI = (242, 233, 215, 175)
WIN_BG = (22, 27, 26, 252)
WIN_EDGE = (12, 15, 14, 255)
LED_RGB = (232, 86, 42)


@dataclass(frozen=True)
class PlayControl:
    name: str
    title: str
    row: int
    col: int
    face: str = "knob"        # "knob" | "radio"
    overlay: str = "knob overlay"
    signed: bool = False
    radius: int = 30
    frames: int = 33
    value_size: int = 25
    value_align: str = "left"

    @property
    def filmstrip(self):
        return "play-dial-bi.png" if self.signed else "play-dial-uni.png"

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
        # 86x86 centered on knob center gives room for both cast shadow and top-left status LED.
        return 86

    @property
    def value_bounds(self):
        x, y, _, _ = self.bounds
        return (x + 96, y + 54, 166, 36)


PLAY_ROWS = ("TONE", "ENV", "CHAR", "MOVE")
PLAY_ROW_Y = (106, 232, 358, 484)
PLAY_COL_X = (92, 384, 676, 968)
PLAY_CELL_W = 276
PLAY_CELL_H = 110
PLAY_SEG_SIZE = (60, 48)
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


_FONT_CACHE = {}
_CHASSIS_CACHE = None


def clamp_byte(v):
    return 0 if v < 0 else 255 if v > 255 else int(v)


def font(size):
    cached = _FONT_CACHE.get(size)
    if cached is not None:
        return cached
    for candidate in (
        "/System/Library/Fonts/Supplemental/DIN Alternate Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
    ):
        if Path(candidate).is_file():
            try:
                loaded = ImageFont.truetype(candidate, size)
                _FONT_CACHE[size] = loaded
                return loaded
            except OSError:
                pass
    loaded = ImageFont.load_default(size=size)
    _FONT_CACHE[size] = loaded
    return loaded


def radial(point, radius, angle):
    x, y = point
    angle = radians(angle)
    return (x + radius * cos(angle), y + radius * sin(angle))


def _make_heightmap(size, seed=411):
    """Multi-octave fine industrial powder-coat heightfield (0..255)."""
    w, h = size
    rng = Random(seed)

    def octave(divisor, blur_r):
        sw, sh = max(4, w // divisor), max(4, h // divisor)
        raw = bytes(rng.getrandbits(8) for _ in range(sw * sh))
        im = Image.frombytes("L", (sw, sh), raw).resize((w, h), Image.Resampling.BICUBIC)
        return im.filter(ImageFilter.GaussianBlur(radius=blur_r)) if blur_r > 0 else im

    coarse = octave(24, 2.2).tobytes()
    medium = octave(2, 0.65).tobytes()
    fine = Image.frombytes(
        "L", (w, h), bytes(rng.getrandbits(8) for _ in range(w * h))
    ).filter(ImageFilter.GaussianBlur(radius=0.35)).tobytes()

    w_c, w_m, w_f = 0.28, 0.44, 0.52
    norm = w_c + w_m + w_f
    out = bytearray(w * h)
    for i in range(w * h):
        out[i] = clamp_byte((coarse[i] * w_c + medium[i] * w_m + fine[i] * w_f) / norm)
    return Image.frombytes("L", (w, h), bytes(out))


def _shade_powdercoat(size, heightmap, seed=488):
    """Bump-map heightfield with top-left key light and gentle studio falloff."""
    w, h = size
    hb = heightmap.tobytes()
    rng = Random(seed)
    top = (220, 211, 192)
    bot = (194, 182, 157)
    bump_strength = 0.58
    spec_strength = 0.44

    rgb = bytearray(w * h * 3)
    shade = bytearray(w * h)
    for y in range(h):
        t = y / (h - 1)
        rb = top[0] + (bot[0] - top[0]) * t
        gb = top[1] + (bot[1] - top[1]) * t
        bb = top[2] + (bot[2] - top[2]) * t
        row = y * w
        row_up = (y - 1 if y > 0 else 0) * w
        row_dn = (y + 1 if y < h - 1 else h - 1) * w
        for x in range(w):
            idx = row + x
            xl = x - 1 if x > 0 else 0
            xr = x + 1 if x < w - 1 else w - 1
            dx = (hb[row + xr] - hb[row + xl]) * 0.5
            dy = (hb[row_dn + x] - hb[row_up + x]) * 0.5
            ndotl = -(dx * 0.72 + dy * 0.72) * bump_strength
            spec = (ndotl - 6.5) * spec_strength if ndotl > 6.5 else 0.0
            studio = (0.45 - x / w) * 11.0 + (0.42 - t) * 9.0
            micro = (rng.getrandbits(4) - 7.5) * 0.42
            delta = ndotl + spec + studio + micro
            o = idx * 3
            rgb[o] = clamp_byte(rb + delta)
            rgb[o + 1] = clamp_byte(gb + delta * 0.96)
            rgb[o + 2] = clamp_byte(bb + delta * 0.89)
            shade[idx] = clamp_byte(128 + ndotl * 2.2 + spec * 1.4)
    return Image.frombytes("RGB", size, bytes(rgb)), Image.frombytes("L", size, bytes(shade))


def _draw_screw(draw, cx, cy, r=5):
    draw.ellipse((cx - r - 2, cy - r - 2, cx + r + 2, cy + r + 2), fill="#2b2721")
    draw.ellipse((cx - r, cy - r, cx + r, cy + r), fill="#787062", outline="#bfb5a2", width=1)
    draw.arc((cx - r + 1, cy - r + 1, cx + r - 1, cy + r - 1), 190, 320, fill="#cfc5b2", width=1)
    draw.line((cx - r + 3, cy - r + 3, cx + r - 3, cy + r - 3), fill="#28241e", width=2)


def powdercoat_chassis():
    """Return cached (base_plate, heightmap, shade_map) with dark hardware bezel and corner screws."""
    global _CHASSIS_CACHE
    if _CHASSIS_CACHE is not None:
        base, hmap, smap = _CHASSIS_CACHE
        return base.copy(), hmap, smap

    size = (1280, 628)
    w, h = size
    hmap = _make_heightmap(size)
    plate, smap = _shade_powdercoat(size, hmap)

    canvas = Image.new("RGB", size, PLAY_EDGE)
    draw = ImageDraw.Draw(canvas)
    draw.rounded_rectangle((3, 3, w - 4, h - 4), 14, fill="#25231f", outline="#11100e", width=2)
    draw.rounded_rectangle((11, 10, w - 12, h - 11), 11, fill="#191815", outline="#504a40", width=1)

    mask = Image.new("L", size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((16, 15, w - 17, h - 16), 9, fill=255)
    canvas.paste(plate, (0, 0), mask)

    # Soft bezel lip ambient occlusion onto the powder-coat edge
    ao = Image.new("RGBA", size, (0, 0, 0, 0))
    ad = ImageDraw.Draw(ao)
    ad.rounded_rectangle((16, 15, w - 17, h - 16), 9, outline=(18, 15, 11, 150), width=4)
    ad.line((25, 17, w - 26, 17), fill=(15, 12, 9, 130), width=3)
    ad.line((18, 25, 18, h - 26), fill=(15, 12, 9, 110), width=2)
    ao = ao.filter(ImageFilter.GaussianBlur(radius=2.0))
    canvas = Image.alpha_composite(canvas.convert("RGBA"), ao).convert("RGB")

    draw = ImageDraw.Draw(canvas)
    draw.rounded_rectangle((16, 15, w - 17, h - 16), 9, outline="#5a5143", width=1)
    draw.line((26, h - 16, w - 27, h - 16), fill="#eae0cb", width=1)
    for sx, sy in ((30, 29), (w - 31, 29), (30, h - 30), (w - 31, h - 30)):
        _draw_screw(draw, sx, sy)

    _CHASSIS_CACHE = (canvas, hmap, smap)
    return canvas.copy(), hmap, smap


def apply_recessed_bays(base_img, rects_with_darken):
    """Apply multiplicative stamped recesses in one pass so powder-coat texture survives inside."""
    w, h = base_img.size
    out = base_img
    overlay = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)

    # Group masks by darken factor for fast compositing
    by_factor = {}
    for rect, radius, darken in rects_with_darken:
        by_factor.setdefault(darken, []).append((rect, radius))
        x0, y0, x1, y1 = rect
        od.rounded_rectangle((x0 + 1, y0 + 1, x1 - 1, y1 - 1), radius,
                             outline=(28, 24, 18, RECESS_SHADOW), width=2)
        od.line((x0 + radius, y0 + 2, x1 - radius, y0 + 2),
                fill=(25, 21, 16, RECESS_SHADOW), width=2)
        od.line((x0 + radius, y1, x1 - radius, y1), fill=RECESS_HI, width=1)
        od.line((x1, y0 + radius, x1, y1 - radius), fill=RECESS_HI, width=1)
        od.rounded_rectangle(rect, radius, outline=RECESS_LO, width=1)

    for darken, items in by_factor.items():
        mask = Image.new("L", (w, h), 0)
        md = ImageDraw.Draw(mask)
        for rect, radius in items:
            md.rounded_rectangle(rect, radius, fill=255)
        tinted = out.point(lambda c, d=darken: clamp_byte(c * d))
        out = Image.composite(tinted, out, mask)

    return Image.alpha_composite(out.convert("RGBA"), overlay).convert("RGB")


def composite_silkscreen(base_img, heightmap, shade_map, ink_rgba):
    """Blend silkscreen ink onto the textured powder-coat so lettering conforms to the relief."""
    w, h = base_img.size
    soft_ink = ink_rgba.filter(ImageFilter.GaussianBlur(radius=0.32))
    sharp_a = ink_rgba.getchannel("A")
    merged_a = ImageChops.lighter(soft_ink.getchannel("A").point(lambda v: int(v * 0.72)), sharp_a)

    # Microscopic emboss catchlight + micro-shadow for physical screen-print thickness
    emboss = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    emboss.paste((18, 16, 13, 255), (1, 1), merged_a.point(lambda v: int(v * 0.18)))
    emboss.paste((248, 240, 224, 255), (0, 0), merged_a.point(lambda v: int(v * 0.14)))
    out = Image.alpha_composite(base_img.convert("RGBA"), emboss).convert("RGB")

    base_b = out.tobytes()
    ink_rgb = ink_rgba.convert("RGB").tobytes()
    ink_ab = merged_a.tobytes()
    hb = heightmap.tobytes()
    sb = shade_map.tobytes()
    res = bytearray(base_b)

    for i in range(w * h):
        a = ink_ab[i]
        if a == 0:
            continue
        relief = (sb[i] - 128) * 0.36
        valley = max(0.0, (118 - hb[i]) / 118.0) * GRAIN_BITE
        eff_a = (a / 255.0) * INK_OPACITY * (1.0 - valley)
        if eff_a <= 0.0:
            continue
        inv = 1.0 - eff_a
        o = i * 3
        ir = clamp_byte(ink_rgb[o] + relief)
        ig = clamp_byte(ink_rgb[o + 1] + relief * 0.96)
        ib = clamp_byte(ink_rgb[o + 2] + relief * 0.90)
        res[o] = clamp_byte(base_b[o] * inv + ir * eff_a)
        res[o + 1] = clamp_byte(base_b[o + 1] * inv + ig * eff_a)
        res[o + 2] = clamp_byte(base_b[o + 2] * inv + ib * eff_a)

    return Image.frombytes("RGB", (w, h), bytes(res))


def apply_display_windows(canvas, boxes):
    """Draw recessed smoked-glass display windows for live MPC amber value readouts."""
    w, h = canvas.size
    base = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    fx = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    bd = ImageDraw.Draw(base)
    fd = ImageDraw.Draw(fx)
    for x, y, bw, bh in boxes:
        bd.rounded_rectangle((x - 2, y - 2, x + bw + 1, y + bh + 1), 5, fill=WIN_LIP_DARK)
        bd.line((x + 2, y + bh + 1, x + bw - 2, y + bh + 1), fill=WIN_LIP_HI, width=1)
        bd.line((x + bw + 1, y + 2, x + bw + 1, y + bh - 2), fill=WIN_LIP_HI, width=1)
        bd.rounded_rectangle((x, y, x + bw - 1, y + bh - 1), 4, fill=WIN_BG, outline=WIN_EDGE)
        fd.rounded_rectangle((x + 2, y + 2, x + bw - 3, y + bh // 2 - 2), 2, fill=(255, 250, 238, 13))
        fd.line((x + 3, y + 1, x + bw - 4, y + 1), fill=(0, 0, 0, 150), width=2)
        fd.line((x + 3, y + 3, x + bw - 4, y + 3), fill=(0, 0, 0, 65), width=1)
    out = Image.alpha_composite(canvas.convert("RGBA"), base)
    return Image.alpha_composite(out, fx).convert("RGB")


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
                  fill=INK_DARK_RGBA if major else INK_MUTED_RGBA, width=2 if major else 1)
    if control.signed:
        for sign, angle, anchor in (("-", 135, "rm"), ("+", 45, "lm")):
            sx, sy = radial(control.center, control.radius + 14, angle)
            draw.text((sx, sy + 2), sign, fill=INK_MUTED_RGBA, font=font(13), anchor=anchor)


def play_plate(destination):
    image, hmap, smap = powdercoat_chassis()
    recesses = [((34, ry, 82, ry + PLAY_CELL_H - 1), 6, RAIL_DARKEN) for ry in PLAY_ROW_Y]
    recesses.extend(
        ((c.bounds[0], c.bounds[1], c.bounds[0] + c.bounds[2] - 1, c.bounds[1] + c.bounds[3] - 1), 6, CELL_DARKEN)
        for c in PLAY_CONTROLS
    )
    image = apply_recessed_bays(image, recesses)

    ink = Image.new("RGBA", image.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(ink)
    draw.text((54, 56), "SIDBOY", fill=INK_DARK_RGBA, font=font(42), anchor="lm")
    draw.line((226, 36, 226, 76), fill=INK_MUTED_RGBA, width=2)
    draw.text((244, 57), "PLAY", fill=INK_ACCENT_RGBA, font=font(22), anchor="lm")
    for _, title, (x, y, _, _) in PLAY_STATUS:
        draw.text((x - 2, y - 12), title, fill=INK_MUTED_RGBA, font=font(22), anchor="lm")
    draw.line((46, 94, 1234, 94), fill=INK_DARK_RGBA, width=2)

    for row_index, label in enumerate(PLAY_ROWS):
        ry = PLAY_ROW_Y[row_index]
        draw.text((58, ry + PLAY_CELL_H // 2), label, fill=INK_ACCENT_RGBA, font=font(22), anchor="mm")

    windows = [(x - 2, y, w + 2, h) for _, _, (x, y, w, h) in PLAY_STATUS]
    for control in PLAY_CONTROLS:
        x, y, w, h = control.bounds
        draw.text((x + w - 10, y + 17), f"Q{control.qlink}", fill=INK_ACCENT_RGBA, font=font(22), anchor="rm")
        if control.face == "radio":
            draw.text((x + 12, y + 23), control.title, fill=INK_DARK_RGBA, font=font(22), anchor="lm")
        else:
            draw.text((x + 96, y + 27), control.title, fill=INK_DARK_RGBA, font=font(22), anchor="lm")
            engrave_scale(draw, control)
            vx, vy, vw, vh = control.value_bounds
            windows.append((vx - 2, vy, vw, vh))

    image = composite_silkscreen(image, hmap, smap, ink)
    image = apply_display_windows(image, windows)
    image.save(destination, optimize=True)


def _draw_led_on_frame(frame, cx, cy, radius, lit):
    overlay = Image.new("RGBA", frame.size, (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    od.ellipse((cx - radius - 3, cy - radius - 3, cx + radius + 3, cy + radius + 3),
               fill=(36, 33, 28, 238), outline=(145, 136, 120, 185), width=2)
    if lit:
        for mult, alpha in ((2.4, 34), (1.75, 72), (1.28, 128)):
            rr = radius * mult
            od.ellipse((cx - rr, cy - rr, cx + rr, cy + rr),
                       fill=(LED_RGB[0], LED_RGB[1], LED_RGB[2], alpha))
        od.ellipse((cx - radius, cy - radius, cx + radius, cy + radius),
                   fill=(LED_RGB[0], LED_RGB[1], LED_RGB[2], 255))
        sr = max(2, radius * 0.38)
        od.ellipse((cx - radius * 0.42 - sr * 0.4, cy - radius * 0.42 - sr * 0.4,
                    cx - radius * 0.42 + sr * 0.8, cy - radius * 0.42 + sr * 0.8),
                   fill=(255, 248, 232, 230))
    else:
        dim = tuple(max(22, int(c * 0.24)) for c in LED_RGB)
        od.ellipse((cx - radius, cy - radius, cx + radius, cy + radius),
                   fill=(dim[0], dim[1], dim[2], 255))
        od.arc((cx - radius + 2, cy - radius + 2, cx + radius - 2, cy + radius - 2),
               200, 315, fill=(225, 220, 210, 105), width=2)
    return Image.alpha_composite(frame, overlay)


def dial_strip(radius, frames, destination, frame_size=None, led_mode=None):
    """Render a vertical machined-Bakelite knob filmstrip with fixed top-left directional lighting."""
    scale = 2
    size = frame_size if frame_size is not None else 2 * (radius + 4)
    side = size * scale
    center = side // 2
    rim = radius - 3
    cap_radius = rim * 0.76

    def box(r, dx=0.0, dy=0.0):
        rr = r * scale
        return (center - rr + dx * scale, center - rr + dy * scale,
                center + rr + dx * scale, center + rr + dy * scale)

    def point(r, angle):
        return radial((center, center), r * scale, angle)

    # Pre-render static shadow + skirt body + directional top-left-lit metallic cap once!
    static_base = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    shadow = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).ellipse(box(radius + 1.0, dx=2.6, dy=3.4), fill=(24, 20, 15, 145))
    shadow = shadow.filter(ImageFilter.GaussianBlur(radius=3.2))
    static_base = Image.alpha_composite(static_base, shadow)

    sdraw = ImageDraw.Draw(static_base)
    sdraw.ellipse(box(radius), fill="#222421", outline="#161715", width=scale)
    sdraw.arc(box(radius - 1), 195, 315, fill="#737167", width=scale)
    sdraw.arc(box(radius - 1), 15, 135, fill="#111210", width=scale)

    # Pre-render the fixed directional-lit cap overlay (pasted on top of rotating flutes each frame)
    cap_layer = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    cpx = cap_layer.load()
    hi_c, lo_c = (95, 106, 102), (31, 41, 39)
    r_px = cap_radius * scale
    for yy in range(int(center - r_px) - 1, int(center + r_px) + 2):
        for xx in range(int(center - r_px) - 1, int(center + r_px) + 2):
            dx = (xx - center) / r_px
            dy = (yy - center) / r_px
            if dx * dx + dy * dy <= 1.0:
                lit = max(0.0, min(1.0, 0.5 - 0.48 * (dx * 0.72 + dy * 0.72)))
                aniso = 0.05 * cos(2 * (atan2(dy, dx) + 0.55))
                m = max(0.0, min(1.0, lit + aniso))
                cpx[xx, yy] = (
                    clamp_byte(lo_c[0] + (hi_c[0] - lo_c[0]) * m),
                    clamp_byte(lo_c[1] + (hi_c[1] - lo_c[1]) * m),
                    clamp_byte(lo_c[2] + (hi_c[2] - lo_c[2]) * m),
                    255,
                )
    cdraw = ImageDraw.Draw(cap_layer)
    cdraw.ellipse(box(cap_radius), outline="#1a2220", width=2)
    cdraw.arc(box(cap_radius - 1.5), 195, 315, fill="#96a39b", width=2)

    facets = 32 if radius > 42 else 24
    neutral_frame = (frames - 1) // 2 if led_mode == "bipolar" else 0
    led_pos = (10 * scale, 10 * scale) if led_mode else None

    strip = Image.new("RGBA", (size, size * frames))
    for i in range(frames):
        angle = 135 + 270 * i / (frames - 1)
        frame = static_base.copy()
        draw = ImageDraw.Draw(frame)
        # Rotating skirt flutes shaded by fixed top-left key light
        for idx in range(facets):
            a = (idx * 360.0 / facets) + angle
            ra = radians(a)
            lit = -(cos(ra) * 0.7 + sin(ra) * 0.7)
            lum = clamp_byte(86 + lit * 44)
            draw.line((point(rim * 0.76, a), point(rim - 0.5, a)),
                      fill=(lum, lum - 2, lum - 6, 255), width=3 if radius >= 28 else 2)
        frame = Image.alpha_composite(frame, cap_layer)
        draw = ImageDraw.Draw(frame)
        pointer = (point(cap_radius * 0.28, angle), point(cap_radius * 0.92, angle))
        draw.line(pointer, fill=(16, 15, 13, 215), width=max(7, round(radius * 0.24)))
        draw.line(pointer, fill="#f6e7c2", width=max(4, round(radius * 0.14)))
        if led_pos is not None:
            frame = _draw_led_on_frame(frame, led_pos[0], led_pos[1], 3.5 * scale, lit=(i != neutral_frame))
        strip.paste(frame.resize((size, size), Image.Resampling.LANCZOS), (0, i * size))
    strip.save(destination, optimize=True)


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


def emblem(draw, name, x, y, width, height):
    points = [(x + u * width, y + v * height) for u, v in GLYPHS[name]]
    draw.line(points, fill=INK_DARK_RGBA, width=2, joint="curve")


def section_rule(draw, section):
    text = font(22)
    draw.text((section.x, section.y), section.title, fill=INK_ACCENT_RGBA, font=text, anchor="lm")
    start = section.x + round(draw.textlength(section.title, font=text)) + 18
    if section.glyph:
        emblem(draw, section.glyph, start, section.y - 11, 64, 22)
        start += 80
    draw.line((start, section.y + 1, section.end, section.y + 1), fill=INK_MUTED_RGBA, width=2)


def editor_scale(draw, slot):
    knob = dial_box(slot)
    center = knob.center
    radius = knob.w // 2 - 4
    compact = slot.face == "dial" and slot.box.h <= 80
    for i in range(13):
        angle = 135 + i * 22.5
        strong = i in (0, 6, 12)
        if compact:
            inner = radius + (2 if strong else 3)
            outer = radius + 6
        else:
            inner = radius + (4 if strong else 6)
            outer = radius + 10
        draw.line((radial(center, inner, angle),
                   radial(center, outer, angle)),
                  fill=INK_DARK_RGBA if strong else INK_MUTED_RGBA, width=2 if strong else 1)
    if slot.signed:
        for sign, angle, anchor in (("-", 135, "rm"), ("+", 45, "lm")):
            x, y = radial(center, radius + (10 if compact else 15), angle)
            draw.text((x, y), sign, fill=INK_MUTED_RGBA, font=font(13 if compact else 15), anchor=anchor)


def _editor_window_box(slot):
    value, _, _ = readout(slot)
    if slot.face == "hero":
        return (value.x + 8, value.y + 2, value.w - 16, value.h - 4)
    if slot.face == "stack":
        return (value.x + 12, value.y, value.w - 24, value.h - 2)
    if slot.face == "menu":
        return (value.x - 2, value.y, value.w + 4, value.h)
    if slot.face == "amount":
        return (value.x - 2, value.y + 1, value.w + 2, value.h - 2)
    return (value.x - 2, value.y, value.w + 2, value.h - 1)


def editor_plate(panel, destination):
    image, hmap, smap = powdercoat_chassis()
    recesses = []
    if panel.title == "MATRIX":
        for source in panel.slots[::3]:
            lane = source.box
            recesses.append(((47, lane.y + 2, 1232, lane.bottom - 2), 6, CELL_DARKEN))
    else:
        for slot in panel.slots:
            b = slot.box
            darken = HERO_DARKEN if slot.face == "hero" else CELL_DARKEN
            recesses.append(((b.x, b.y, b.right - 1, b.bottom - 1), 6, darken))
            if slot.glyph:
                gx, gy = b.x + 10, b.center[1] - 18
                recesses.append(((gx, gy, gx + 48, gy + 36), 5, RAIL_DARKEN))
    image = apply_recessed_bays(image, recesses)

    ink = Image.new("RGBA", image.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(ink)
    draw.text((54, 57), "SIDBOY", fill=INK_DARK_RGBA, font=font(28), anchor="lm")
    draw.line((182, 36, 182, 78), fill=INK_MUTED_RGBA, width=2)
    draw.text((206, 57), panel.title, fill=INK_DARK_RGBA, font=font(44), anchor="lm")
    draw.line((49, 96, 1231, 96), fill=INK_DARK_RGBA, width=2)

    if panel.title == "MATRIX":
        for route, (source, amount, target) in enumerate(zip(panel.slots[::3], panel.slots[1::3],
                                                             panel.slots[2::3], strict=True), 1):
            lane = source.box
            y = lane.center[1]
            draw.text((67, y), str(route), fill=INK_ACCENT_RGBA, font=font(22), anchor="mm")
            for start, end in ((lane.right, amount.box.x), (amount.box.right, target.box.x)):
                draw.line((start + 6, y, end - 9, y), fill=INK_ACCENT_RGBA, width=2)
                draw.polygon(((end - 15, y - 5), (end - 7, y), (end - 15, y + 5)), fill=INK_ACCENT_RGBA)
    elif panel.title == "MODULATION":
        draw.line((639, 120, 639, 365), fill=INK_MUTED_RGBA, width=2)
    elif panel.title == "PATTERN":
        draw.line((335, 120, 335, 563), fill=INK_MUTED_RGBA, width=2)
    if panel.link_source:
        draw.text((661, 523), f"FROM VOICE {panel.link_source}", fill=INK_MUTED_RGBA,
                  font=font(22), anchor="lm")
        draw.line((829, 524, 1231, 524), fill=INK_MUTED_RGBA, width=2)

    for section in panel.sections:
        section_rule(draw, section)

    windows = []
    for slot in panel.slots:
        box = slot.box
        if slot.glyph:
            gx, gy = box.x + 10, box.center[1] - 18
            emblem(draw, slot.glyph, gx + 7, gy + 6, 34, 24)
        if slot.label:
            x, y, anchor, size = title_point(slot)
            if slot.face == "stack" and slot.box.h <= 155:
                y += 3
            draw.text((x, y), slot.label, fill=INK_DARK_RGBA, font=font(max(22, size)), anchor=anchor)
        if slot.face in ("dial", "stack", "hero"):
            editor_scale(draw, slot)
        if slot.face in DIAL_SIDES or slot.face == "amount":
            windows.append(_editor_window_box(slot))

    image = composite_silkscreen(image, hmap, smap, ink)
    image = apply_display_windows(image, windows)
    image.save(destination, optimize=True)


def segment_stem(choice):
    return "segment-" + re.sub(r"[^a-z0-9]+", "-", choice.lower()).strip("-")


def _draw_hardware_key(size, on, label, font_size, is_toggle=False):
    width, height = size
    image = Image.new("RGBA", size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((0, 0, width - 1, height - 1), 5, fill="#383128", outline="#6c6150")
    top = 3 if on else 2
    bot = height - (2 if on else 4)
    if is_toggle:
        fill = "#2d433c" if on else "#4e4940"
        edge = "#172520" if on else "#2d2a25"
        hi = "#6ea391" if on else "#877e6e"
        led = "#f59d3d" if on else "#2c2822"
        txt_col = "#fcf2e0" if on else "#dcd3c0"
    else:
        fill = "#843b25" if on else "#4c473e"
        edge = "#3b1b11" if on else "#2d2a25"
        hi = "#e0a076" if on else "#867d6d"
        led = "#f5853b" if on else "#302b24"
        txt_col = "#fcf2e0" if on else "#e0d6c2"

    draw.rounded_rectangle((2, top, width - 3, bot), 4, fill=fill, outline=edge)
    draw.line((6, top + 1, width - 7, top + 1), fill=hi)
    bar_half = min(13, max(9, width // 6))
    draw.rounded_rectangle((width // 2 - bar_half, top + 4, width // 2 + bar_half, top + 7), 2, fill=led)
    draw.text((width // 2, (top + bot) // 2 + 4), label, fill=txt_col, font=font(font_size), anchor="mm")
    return image


def workbench_button(destination, on, choice=None):
    toggle = choice is None
    if toggle:
        label, size, stem, fsize = ("ON" if on else "OFF"), TOGGLE_SIZE, "toggle", 22
    else:
        label, size, stem, fsize = choice, SEGMENT_SIZE, segment_stem(choice), 22
    image = _draw_hardware_key(size, on, label, fsize, is_toggle=toggle)
    image.save(destination / f"wb-{stem}-{'on' if on else 'off'}.png", optimize=True)


def play_mode_button(destination, on, choice):
    fsize = 22
    image = _draw_hardware_key(PLAY_SEG_SIZE, on, choice, fsize, is_toggle=False)
    image.save(destination / f"{play_mode_stem(choice)}-{'on' if on else 'off'}.png", optimize=True)


def amount_strip(destination):
    width, height = AMOUNT_SIZE
    strip = Image.new("RGBA", (width, height * AMOUNT_FRAMES))
    left, right = 13, width - 14
    zero = (left + right) // 2
    for i in range(AMOUNT_FRAMES):
        image = Image.new("RGBA", AMOUNT_SIZE, (0, 0, 0, 0))
        draw = ImageDraw.Draw(image)
        # Recessed slider slot
        draw.rounded_rectangle((1, 12, width - 2, 31), 4, fill="#222624", outline="#5f5749")
        draw.line((4, 13, width - 5, 13), fill="#111312", width=2)
        draw.line((left, 21, right, 21), fill="#3d4340", width=3)
        for tick in range(9):
            x = round(left + (right - left) * tick / 8)
            draw.line((x, 26, x, 30 if tick == 4 else 28), fill="#8e8677")
        x = round(left + (right - left) * i / (AMOUNT_FRAMES - 1))
        draw.line((zero, 21, x, 21), fill="#e5883b", width=3)
        draw.rounded_rectangle((x - 4, 14, x + 4, 28), 2, fill="#58615d", outline="#191e1c")
        draw.line((x, 16, x, 26), fill="#f6e7c2", width=2)
        draw.text((left, 5), "-", fill=INK_MUTED_RGBA, font=font(14), anchor="mm")
        draw.text((right, 5), "+", fill=INK_MUTED_RGBA, font=font(14), anchor="mm")
        strip.paste(image, (0, i * height))
    strip.save(destination / "wb-amount.png", optimize=True)


def make_sounds_tile():
    """Draw the cream workbench and the three oscillators for Sounds."""
    w, h, scale = 270, 110, 2
    img = Image.new("RGB", (w * scale, h * scale), "#e1d5b9")
    dr = ImageDraw.Draw(img)
    dr.rectangle([0, 0, w * scale - 1, h * scale - 1], outline="#8b7362", width=scale)
    dr.line([(23 * scale, 23 * scale), (85 * scale, 23 * scale)], fill=PLAY_ACCENT, width=2 * scale)
    dr.text((20 * scale, 52 * scale), "Sidboy", fill=PLAY_INK, font=font(40 * scale), anchor="lm")
    dr.text((22 * scale, 82 * scale), "3-VOICE SYNTH", fill=PLAY_MUTED, font=font(12 * scale), anchor="lm")
    dr.rounded_rectangle([171 * scale, 22 * scale, 251 * scale, 88 * scale], radius=6 * scale,
                         fill="#242725", outline="#8b7362", width=scale)
    for row, shape in enumerate((
        [(0, 1), (14, 0), (28, 1), (42, 0), (56, 1)],
        [(0, 1), (25, 0), (25, 1), (51, 0), (51, 1), (56, 0.8)],
        [(0, 1), (9, 1), (9, 0), (21, 0), (21, 1), (37, 1), (37, 0), (49, 0), (49, 1), (56, 1)],
    )):
        points = [((182 + x) * scale, round((34 + row * 17 + y * 8) * scale)) for x, y in shape]
        dr.line(points, fill=PLAY_VALUE_INK, width=2 * scale, joint="curve")
    return img.resize((w, h), Image.Resampling.LANCZOS)


def make_trackedit_icon():
    """Draw the round workbench icon at 4× for antialiased edges."""
    image = Image.new("RGBA", (256, 256))
    draw = ImageDraw.Draw(image)
    draw.ellipse((4, 4, 251, 251), fill="#933b29", outline="#e1d5b9", width=8)
    draw.polygon([(63, 106), (132, 106), (132, 71), (194, 128),
                  (132, 185), (132, 150), (63, 150)], fill="white")
    return image.resize((64, 64), Image.Resampling.LANCZOS)


def main(destination, radio_choices=()):
    destination.mkdir(parents=True, exist_ok=True)
    play_plate(destination / "play.png")
    dial_strip(30, 33, destination / "play-dial-uni.png", frame_size=86, led_mode="unipolar")
    dial_strip(30, 33, destination / "play-dial-bi.png", frame_size=86, led_mode="bipolar")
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
