"""Front-panel geometry shared by the workbench plates and their TUI bindings."""
from dataclasses import dataclass
from typing import NamedTuple


class Box(NamedTuple):
    x: int
    y: int
    w: int
    h: int

    @property
    def right(self):
        return self.x + self.w

    @property
    def bottom(self):
        return self.y + self.h

    @property
    def center(self):
        return (self.x + self.w // 2, self.y + self.h // 2)


@dataclass(frozen=True)
class Slot:
    name: str
    label: str
    box: Box
    face: str = "dial"
    glyph: str = ""
    signed: bool = False


class Section(NamedTuple):
    title: str
    x: int
    y: int
    end: int
    glyph: str = ""


@dataclass(frozen=True)
class Panel:
    title: str
    image: str
    sections: tuple[Section, ...]
    slots: tuple[Slot, ...]
    link_source: int | None = None
    bank_outline: bool = True


COLUMNS = (49, 349, 649, 949)
COL_WIDTH = 282
DIAL_FRAMES = 33
DIAL_SIDES = {"dial": 66, "stack": 86, "hero": 118, "menu": 52}
TOGGLE_SIZE = (68, 38)
SEGMENT_SIZE = (78, 38)
SEGMENT_GAP = 6
AMOUNT_SIZE = (157, 42)
AMOUNT_FRAMES = 33


def centred(box, width, height):
    x, y = box.center
    return Box(x - width // 2, y - height // 2, width, height)


def dial_box(slot):
    box = slot.box
    size = DIAL_SIDES[slot.face]
    if slot.face == "menu":
        return Box(box.right - size - 10, box.center[1] - size // 2, size, size)
    if slot.face == "dial":
        return Box(box.x + 9, box.center[1] - size // 2, size, size)
    dial = centred(box, size, size)
    return Box(dial.x, dial.y + 3, dial.w, dial.h) if slot.face == "stack" else dial


def toggle_box(slot):
    width, height = TOGGLE_SIZE
    return Box(slot.box.right - width - 11, slot.box.center[1] - height // 2, width, height)


def segment_boxes(slot, count):
    width, height = SEGMENT_SIZE
    group = centred(slot.box, count * (width + SEGMENT_GAP) - SEGMENT_GAP, height)
    y = slot.box.bottom - height - 9 if slot.label else group.y
    return [Box(group.x + (width + SEGMENT_GAP) * i, y, width, height)
            for i in range(count)]


def amount_box(slot):
    width, height = AMOUNT_SIZE
    return Box(slot.box.x + 10, slot.box.center[1] - height // 2, width, height)


def title_point(slot):
    box = slot.box
    if slot.face == "hero":
        return (box.center[0], box.y + 51, "mm", 28)
    if slot.face == "stack":
        return (box.center[0], box.y + 15, "mm", 23)
    if slot.face == "radio":
        return (box.x + 11, box.y + 16, "lm", 20)
    if slot.face == "toggle":
        return (box.x + (69 if slot.glyph else 11), box.center[1], "lm", 22)
    inset = 85 if slot.face == "dial" else 13
    return (box.x + inset, box.center[1] - 20, "lm", 20)


def readout(slot):
    box = slot.box
    if slot.face == "hero":
        return Box(box.x + 10, box.center[1] + 80, box.w - 20, 55), 42, "horizontallyCentred"
    if slot.face == "stack":
        return Box(box.x + 6, box.bottom - 34, box.w - 12, 32), 29, "horizontallyCentred"
    if slot.face == "menu":
        y = box.center[1] + (1 if slot.label else -21)
        return Box(box.x + 12, y, box.w - 86, 39), 29, "left"
    if slot.face == "amount":
        return Box(box.x + AMOUNT_SIZE[0] + 19, box.center[1] - 19,
                   box.w - AMOUNT_SIZE[0] - 27, 38), 27, "right"
    return Box(box.x + 85, box.center[1] - 2, box.w - 95, 35), 28, "left"


def row(y, h, fields, face="dial"):
    """A row following the four existing hardware banks."""
    return tuple(Slot(name, label, Box(x, y, COL_WIDTH, h), face)
                 for x, (name, label) in zip(COLUMNS[:len(fields)], fields, strict=True))


def voice_panel(voice):
    def name(parameter):
        return f"{parameter} {voice}"

    waves = tuple(Slot(name(label.title()), label, Box(x, 140, COL_WIDTH, 64), "toggle", glyph)
                  for x, (label, glyph) in zip(COLUMNS, (
                      ("TRIANGLE", "tri"), ("SAW", "saw"), ("PULSE", "pulse"), ("NOISE", "noise"),
                  ), strict=True))
    envelope = row(244, 149, [(name(stage), stage.upper())
                              for stage in ("Attack", "Decay", "Sustain", "Release")], "stack")
    tuning = (
        Slot(name("Pulse Width"), "PULSE WIDTH", Box(49, 427, 282, 72)),
        Slot(name("Transpose"), "TRANSPOSE", Box(349, 427, 282, 72), signed=True),
        Slot(name("Fine"), "FINE TUNE", Box(649, 427, 282, 72), signed=True),
    )
    link = row(539, 49, ((name("Ring"), "RING MOD"), (name("Sync"), "HARD SYNC")), "toggle")
    source = 3 if voice == 1 else voice - 1
    return Panel(f"VOICE {voice}", f"v{voice}.png", (
        Section("WAVEFORMS", 49, 120, 1231),
        Section("ADSR ENVELOPE", 49, 225, 1231, "envelope"),
        Section("TUNING & PULSE", 49, 409, 931),
        Section("OSCILLATOR LINK", 49, 523, 631),
    ), (*waves, *envelope, *tuning, *link), link_source=source)


EDIT = Panel("EDIT", "tone.png", (
    Section("INSTRUMENT", 49, 121, 1231),
    Section("MULTIMODE FILTER", 49, 237, 1231),
    Section("VOICE ROUTING TO FILTER", 49, 456, 931),
), (
    Slot("Level", "LEVEL", Box(49, 140, 282, 77)),
    Slot("Voice Mode", "VOICING", Box(349, 140, 282, 77), "radio"),
    Slot("SID", "CHIP", Box(649, 140, 282, 77), "radio"),
    Slot("Control Hz", "CONTROL RATE (Hz)", Box(949, 140, 282, 77)),
    *row(257, 170, (("Cutoff", "CUTOFF"), ("Resonance", "RESONANCE")), "stack"),
    Slot("Low Pass", "LOW PASS", Box(649, 275, 282, 62), "toggle", "low"),
    Slot("Band Pass", "BAND PASS", Box(949, 275, 282, 62), "toggle", "band"),
    Slot("High Pass", "HIGH PASS", Box(949, 358, 282, 62), "toggle", "high"),
    *row(480, 75, (("Voice 1", "VOICE 1"), ("Voice 2", "VOICE 2"), ("Voice 3", "VOICE 3")), "toggle"),
))


def lfo(number, x):
    return (
        Slot(f"Shape {number}", "SHAPE", Box(x, 149, 572, 86), "radio"),
        Slot(f"Rate {number}", "FREE RATE (Hz)", Box(x, 250, 274, 105)),
        Slot(f"Tempo {number}", "SYNC DIVISION", Box(x + 298, 250, 274, 105), "menu"),
    )


# The two oscillator sections and the envelope span interleaved hardware banks.
# Use the individual focus ring where a bank rectangle would cut other controls.
MOD = Panel("MODULATION", "mod.png", (
    Section("LFO 1", 49, 121, 621),
    Section("LFO 2", 659, 121, 1231),
    Section("SOFTWARE ENVELOPE", 49, 400, 1231, "envelope"),
), (*lfo(1, 49), *lfo(2, 659),
    *row(423, 155, (("Attack", "ATTACK (ms)"), ("Decay", "DECAY (ms)"),
                    ("Sustain", "SUSTAIN"), ("Release", "RELEASE (ms)")), "stack"),
    ), bank_outline=False)


def matrix_lane(route, y):
    return (
        Slot(f"Source {route}", "", Box(86, y, 365, 90), "radio"),
        Slot(f"Depth {route}", "", Box(501, y, 277, 90), "amount"),
        Slot(f"Target {route}", "", Box(829, y, 402, 90), "menu"),
    )


MATRIX = Panel("MATRIX", "matrix.png", (
    Section("SOURCE", 86, 121, 451),
    Section("AMOUNT", 501, 121, 778),
    Section("DESTINATION", 829, 121, 1231),
), tuple(slot for route in range(1, 5) for slot in matrix_lane(route, 145 + (route - 1) * 107)))


# Mode spans both rows, so highlight the focused control individually.
PATTERN = Panel("PATTERN", "arp.png", (
    Section("TEMPO-SYNCED", 349, 121, 1231),
    Section("CHIP CHORD  /  INDEPENDENT CLOCK", 349, 349, 1231),
), (
    Slot("Pattern", "MODE", Box(49, 137, 274, 426), "hero"),
    Slot("Division", "DIVISION", Box(349, 142, 282, 169), "stack"),
    Slot("Octaves", "OCTAVES", Box(649, 142, 282, 169), "stack"),
    Slot("Gate", "GATE", Box(949, 142, 282, 169), "stack"),
    Slot("Step Hz", "STEP RATE (Hz)", Box(349, 372, 282, 180), "stack"),
    Slot("Step 2", "STEP 2 OFFSET", Box(649, 372, 282, 180), "stack", signed=True),
    Slot("Step 3", "STEP 3 OFFSET", Box(949, 372, 282, 180), "stack", signed=True),
), bank_outline=False)


EDITOR_PANELS = {
    "EDIT": EDIT,
    **{f"VOICE {voice}": voice_panel(voice) for voice in (1, 2, 3)},
    "MOD": MOD,
    "MATRIX": MATRIX,
    "PATTERN": PATTERN,
}
