#!/usr/bin/env python3
"""Build the Sidboy workbench using the SDK parameters, overlays and Q-Links."""
import argparse
import json
from pathlib import Path
from shutil import copyfile
import sys
from tempfile import TemporaryDirectory

from editor_layout import (
    AMOUNT_FRAMES, DIAL_FRAMES, DIAL_SIDES, EDITOR_PANELS,
    amount_box, dial_box, readout, segment_boxes, toggle_box,
)
from gen_art import (
    PLAY_ACCENT, PLAY_CONTROLS, PLAY_EDGE, PLAY_STATUS, PLAY_VALUE_INK,
    main as render_art, make_sounds_tile, make_trackedit_icon, play_mode_stem, play_segment_boxes, segment_stem,
)


VOICE_BANKS = (
    ("Triangle", "Saw", "Pulse", "Noise"),
    ("Attack", "Decay", "Sustain", "Release"),
    ("Pulse Width", "Transpose", "Fine"),
    ("Ring", "Sync"),
)

EDITOR_BANKS = {
    "EDIT": (
        ("Level", "Voice Mode", "SID", "Control Hz"),
        ("Cutoff", "Resonance"),
        ("Low Pass", "Band Pass", "High Pass"),
        ("Voice 1", "Voice 2", "Voice 3"),
    ),
    **{
        f"VOICE {voice}": tuple(tuple(f"{name} {voice}" for name in bank) for bank in VOICE_BANKS)
        for voice in (1, 2, 3)
    },
    "MOD": (
        ("Shape 1", "Rate 1", "Tempo 1"),
        ("Shape 2", "Rate 2", "Tempo 2"),
        ("Attack", "Decay", "Sustain", "Release"),
    ),
    "MATRIX": tuple((f"Source {route}", f"Depth {route}", f"Target {route}") for route in range(1, 5)),
    "PATTERN": (
        ("Pattern", "Division", "Octaves", "Gate"),
        ("Step Hz", "Step 2", "Step 3"),
    ),
}


def child(obj, key):
    return next(value for name, value in obj if name == key)


def set_value(obj, key, value):
    index = next(i for i, (name, _) in enumerate(obj) if name == key)
    obj[index] = (key, value)


def rect(box):
    return " ".join(str(value) for value in box)


def live_value(ui, name, box, size, align, remap=()):
    x, y, w, h = box
    if align == "left":
        box = (x + 6, y, max(12, w - 10), h)
    elif align == "right":
        box = (x + 4, y, max(12, w - 10), h)
    data = ui.label_data("Value", f"ff{PLAY_VALUE_INK[1:]}", size, f"{align} verticallyCentred")
    set_value(child(child(data, "textStyle"), "font"), "style", "SemiBold")
    return ui.entry(name, "Label", data, rect(box), "No", "Hide", "Always", remap=remap)


def focus_data(ui):
    return ui.obj(("version", 1), ("backgroundColour", "00000000"),
                  ("outlineColour", f"ff{PLAY_ACCENT[1:]}"), ("backgroundInset", 1.0),
                  ("outlineThickness", 3.0))


def play_panel(ui, params):
    indices = {name: param["index"] for name, param in params.items()}
    focused = focus_data(ui)
    children = [live_value(ui, name, box, 26, "left", remap=(("Data", f"Parameter {indices[name]}"),))
                for name, _, box in PLAY_STATUS]
    definitions = []
    quick = []
    screen_qlinks = {f"Q-Link {i}": -1 for i in range(1, 17)}
    row_boxes = {row: [] for row in range(4)}

    for position, control in enumerate(PLAY_CONTROLS, 1):
        param = params[control.name]
        index = param["index"]
        quick.append(index)
        screen_qlinks[f"Q-Link {control.qlink}"] = index
        row_boxes[control.row].append(control.bounds)
        key = f"sidboyPlayQ{position}"

        x, y, width, height = control.bounds
        components = [
            ui.entry("focus", "Focus", focused, rect((0, 0, width, height)),
                     "No", "Show", "WhenFocussed"),
        ]
        if control.face == "radio":
            choices = param["choices"]
            for i, (seg, choice) in enumerate(zip(play_segment_boxes(control, len(choices)), choices, strict=True)):
                stem = play_mode_stem(choice)
                data = ui.button_data(f"{stem}-on.png", f"{stem}-off.png", i, len(choices))
                rel = (seg[0] - x, seg[1] - y, seg[2], seg[3])
                components.append(ui.entry(f"mode {i}", "Button", data, rect(rel), "No", "Show", "Always"))
            actions = ui.control_actions(control.overlay, double_click=False)
        else:
            cx, cy = control.center
            side = control.dial_size
            dial = (cx - x - side // 2, cy - y - side // 2, side, side)
            label_x, label_y, label_w, label_h = control.value_bounds
            label = (label_x - x, label_y - y, label_w, label_h)
            components.extend((
                ui.entry("dial", "Knob", ui.knob_filmstrip_data(control.filmstrip, control.frames, "Vertical"),
                         rect(dial), "No", "Show", "Always"),
                live_value(ui, "value", label, control.value_size, control.value_align),
            ))
            actions = ui.control_actions(control.overlay)

        definition = ui.component_definition(actions, components, "00000000")
        definitions.append(ui.obj(("key", key), ("value", definition)))
        children.append(ui.entry(control.name, key, ui.slider_data(), rect(control.bounds),
                                 "Yes", "Hide", "Always", remap=(("Data", f"Parameter {index}"),)))

    qlinks_rects = []
    gap = 6
    for row in range(4):
        boxes = row_boxes[row]
        if not boxes:
            continue
        left = min(b[0] for b in boxes)
        top = min(b[1] for b in boxes)
        right = max(b[0] + b[2] for b in boxes)
        bottom = max(b[1] + b[3] for b in boxes)
        qlinks_rects.append(rect((left - gap, top - gap, right - left + 2 * gap, bottom - top + 2 * gap)))

    play = ui.obj(("version", 1), ("tabName", "PLAY"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                  ("componentDefinition", ui.component_definition([], children, f"ff{PLAY_EDGE[1:]}",
                                                                  bg_image="play.png")),
                  ("qlinkBoundsData", qlinks_rects))
    return definitions, play, quick, screen_qlinks


def editor_components(ui, slot, template, widget, choices):
    box = slot.box

    def bounds(child_box):
        return rect((child_box.x - box.x, child_box.y - box.y, child_box.w, child_box.h))

    def button(name, child_box, image, number, count):
        data = ui.button_data(f"wb-{image}-on.png", f"wb-{image}-off.png", number, count)
        return ui.entry(name, "Button", data, bounds(child_box), "No", "Show", "Always")

    children = [ui.entry("focus", "Focus", focus_data(ui), rect((0, 0, box.w, box.h)),
                         "No", "Show", "WhenFocussed")]
    if slot.face == "toggle" and widget in ("toggle", "toggleMenu"):
        children.append(button("switch", toggle_box(slot), "toggle", 1, 1))
    elif slot.face == "radio" and widget.startswith("radio"):
        if not 2 <= len(choices) <= 4:
            raise ValueError(f"{slot.name} needs two to four radio choices")
        # Print each caption on its key so a separate label cannot cover the hit target.
        for i, (segment, choice) in enumerate(zip(segment_boxes(slot, len(choices)), choices, strict=True)):
            children.append(button(f"key {i}", segment, segment_stem(choice), i, len(choices)))
    elif slot.face in DIAL_SIDES or slot.face == "amount":
        if not widget.startswith("knob"):
            raise ValueError(f"{slot.name} needs a knob slot in ui.json")
        lateral = slot.face == "amount"
        control = amount_box(slot) if lateral else dial_box(slot)
        data = ui.knob_filmstrip_data(f"wb-{slot.face}.png", AMOUNT_FRAMES if lateral else DIAL_FRAMES,
                                     "Horizontal" if lateral else "Vertical")
        children.append(ui.entry("dial", "Knob", data, bounds(control), "No", "Show", "Always"))
        value, size, align = readout(slot)
        relative = (value.x - box.x, value.y - box.y, value.w, value.h)
        children.append(live_value(ui, "value", relative, size, align))
    else:
        raise ValueError(f"{slot.name} has no workbench layout for {widget}")

    return ui.component_definition(child(template, "actions"), children, "00000000")


def editor_bank_bounds(banks, slots):
    gap = 8
    result = []
    for bank in banks:
        boxes = [slots[name].box for name in bank]
        left, top = min(box.x for box in boxes), min(box.y for box in boxes)
        right, bottom = max(box.right for box in boxes), max(box.bottom for box in boxes)
        result.append(rect((left - gap, top - gap, right - left + 2 * gap, bottom - top + 2 * gap)))
    return result


def editor_panel(ui, tab, banks, templates, params, definitions):
    panel = EDITOR_PANELS[child(tab, "tabName")]
    slots = {slot.name: slot for slot in panel.slots}
    entries = child(child(tab, "componentDefinition"), "componentsData")
    controls = [entry for entry in entries if child(child(entry, "bounds"), "acceptsHWFocus") == "Yes"]
    if set(slots) != {child(child(entry, "componentData"), "name") for entry in controls}:
        raise ValueError(f"{panel.title} artwork and ui.json have different controls")

    for entry in controls:
        data = child(entry, "componentData")
        name, widget = child(data, "name"), child(data, "type")
        slot, param = slots[name], params[name]
        styles = (slot.face, slot.box.w, slot.box.h, bool(slot.label), widget, tuple(param["choices"]))
        if styles not in definitions:
            key = f"sidboyEditor{len(definitions) + 1}"
            definition = editor_components(ui, slot, templates[widget], widget, param["choices"])
            definitions[styles] = ui.obj(("key", key), ("value", definition))
        set_value(data, "type", child(definitions[styles], "key"))
        set_value(child(entry, "bounds"), "bounds", rect(slot.box))

    editor = ui.component_definition([], controls, f"ff{PLAY_EDGE[1:]}", bg_image=panel.image)
    set_value(tab, "componentDefinition", editor)
    limits = editor_bank_bounds(banks, slots) if panel.bank_outline else []
    set_value(tab, "qlinkBoundsData", limits)


def finish(ui, directory, params):
    tui_path = directory / "TUI.json"
    qlinks_path = directory / "Q-Links.json"
    tui = json.loads(tui_path.read_text(), object_pairs_hook=ui.Obj)
    qlinks = json.loads(qlinks_path.read_text())
    page = child(tui, "pageData")
    tabs = child(page, "tabs")
    maps = qlinks["Screen Mode Q-Links"]["map"]
    local_defs = child(child(page, "componentDefinitions"), "localComponentDefinitions")
    templates = {child(entry, "key"): child(entry, "value") for entry in local_defs}
    editor_defs = {}

    placements = {
        "VOICE 1": (1, 0), "VOICE 2": (1, 1), "VOICE 3": (1, 2), "PATTERN": (2, 0),
        "EDIT": (3, 0), "MOD": (3, 1), "MATRIX": (3, 2),
    }
    bound = []
    for tab in tabs:
        name = child(tab, "tabName")
        key, sub = placements[name]
        banks = EDITOR_BANKS[name]
        set_value(tab, "fnKeyIndex", key)
        set_value(tab, "fnKeySubIndex", sub)
        tab_qlinks = {f"Q-Link {i}": -1 for i in range(1, 17)}
        for row, bank in enumerate(banks):
            for col, parameter in enumerate(bank):
                tab_qlinks[f"Q-Link {ui.slot_qlink(row, col)}"] = params[parameter]["index"]
        mapping = {
            "Tab": key + 1, "SubTab": sub + 1, "Bank Direction": "RowTopDown",
            "Q-Links": tab_qlinks,
        }
        editor_panel(ui, tab, banks, templates, params, editor_defs)
        bound.append(((key, sub), tab, mapping))
    bound.sort(key=lambda row: row[0])

    definitions, play, quick, screen_qlinks = play_panel(ui, params)
    replacements = child(page, "replacementStrings")
    existing_reps = {child(entry, "key") for entry in replacements}
    for control in PLAY_CONTROLS:
        param = params[control.name]
        if param.get("kind") in ("choice", "bool") and param.get("choices"):
            handle = f"Parameter {param['index']}"
            if handle not in existing_reps:
                replacements.append(ui.obj(("key", handle), ("value", list(param["choices"]))))
                existing_reps.add(handle)
    overlays = {"knob overlay", "knob overlay bipolar", "menu overlay"}
    local_defs[:] = [entry for entry in local_defs if child(entry, "key") in overlays]
    local_defs.extend(editor_defs.values())
    local_defs.extend(definitions)
    tabs[:] = [play] + [tab for _, tab, _ in bound]
    maps[:] = [{
        "Tab": 1, "SubTab": 1, "Bank Direction": "RowTopDown",
        "Q-Links": screen_qlinks,
    }] + [mapping for _, _, mapping in bound]
    track = qlinks["Program Mode Q-Links"]
    # Keep the Play controls in Program Mode banks 1-4 in row order.
    other = [track[f"Q-Link {i}"] for i in range(1, 17) if track[f"Q-Link {i}"] not in quick]
    assignments = (quick + other)[:16]
    assignments += [-1] * (16 - len(assignments))
    qlinks["Program Mode Q-Links"] = {f"Q-Link {i}": p for i, p in enumerate(assignments, 1)}
    tui_path.write_text(ui.dump_json(tui) + "\n")
    qlinks_path.write_text(json.dumps(qlinks, indent=4) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdk", type=Path)
    parser.add_argument("params", type=Path)
    parser.add_argument("layout", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("cache", type=Path)
    args = parser.parse_args()
    sys.path.insert(0, str(args.sdk / "tools"))
    import gen_ui as ui

    params = json.loads(args.params.read_text())["params"]
    by_name = {param["name"]: param for param in params}
    radio_names = {slot.name for panel in EDITOR_PANELS.values() for slot in panel.slots
                   if slot.face == "radio"}
    radio_choices = sorted({choice for name in radio_names for choice in by_name[name]["choices"]})
    with TemporaryDirectory(prefix="sidboy-skin-") as staging:
        studio = Path(staging)
        art = studio / "art"
        sdk_output = studio / "sdk"
        render_art(art, radio_choices)
        ui.generate(str(args.params), str(args.layout), str(sdk_output), str(art),
                    quiet=True, kit_cache=str(args.cache))
        finish(ui, sdk_output, by_name)
        args.output.mkdir(parents=True, exist_ok=True)
        for image in art.glob("*.png"):
            copyfile(image, args.output / image.name)
        for name in ("Q-Links.json", "TUI.json"):
            copyfile(sdk_output / name, args.output / name)
    browser_images = args.output / "browser_images"
    browser_images.mkdir(parents=True, exist_ok=True)
    make_sounds_tile().save(browser_images / "soundsmode.png", optimize=True)
    make_trackedit_icon().save(browser_images / "trackedit.png", optimize=True)
    print("Generated all eight Sidboy workbench pages")


if __name__ == "__main__":
    main()
