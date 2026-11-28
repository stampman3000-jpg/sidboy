#!/usr/bin/env python3
"""Build the Sidboy Play panel and group the SDK-generated edit pages."""
import argparse
import json
from pathlib import Path
import sys

from gen_art import CENTERS, DIAL_Y, FRAMES, PANEL_ARGB, PLAY_CONTROLS, SIZE, main as render_art


def child(obj, key):
    return next(value for name, value in obj if name == key)


def set_value(obj, key, value):
    index = next(i for i, (name, _) in enumerate(obj) if name == key)
    obj[index] = (key, value)


def play_panel(ui, indices):
    knob_actions = [
        ui.action("Mouse Down", "Q-Link", "Data"),
        ui.action("Double Click", "Show Overlay", "Data", "knob overlay"),
        ui.action("Enter Pressed", "Show Overlay", "Data", "knob overlay"),
    ]
    focused = ui.obj(("version", 1), ("backgroundColour", "0db787fa"),
                     ("outlineColour", "ffb787fa"), ("backgroundInset", 3.0), ("outlineThickness", 2.0))
    knob = ui.component_definition(knob_actions, [
        ui.entry("focus", "Focus", focused, f"0 0 {SIZE} {SIZE}", "No", "Show", "WhenFocussed"),
        ui.entry("dial", "Knob", ui.knob_filmstrip_data("play-dial.png", FRAMES, "Vertical"),
                 f"0 0 {SIZE} {SIZE}", "No", "Show", "Always"),
    ], "00000000")
    definition = ui.obj(("key", "sidboyPlayKnob"), ("value", knob))

    def value(name, box, size, justification):
        return ui.entry(name, "Label", ui.label_data("Value", "ffe8d6ff", size, justification),
                        box, "No", "Hide", "Always", remap=(("Data", f"Parameter {indices[name]}"),))

    children = [value("SID", "895 77 135 38", 31, "left"),
                value("Voice Mode", "1059 77 160 38", 31, "left")]
    quick = []
    for x, (name, _) in zip(CENTERS, PLAY_CONTROLS, strict=True):
        index = indices[name]
        quick.append(index)
        children.append(value(name, f"{x-100} 196 200 46", 34,
                              "horizontallyCentred verticallyCentred"))
        children.append(ui.entry(name, "sidboyPlayKnob", ui.slider_data(),
                                 f"{x-SIZE//2} {DIAL_Y} {SIZE} {SIZE}",
                                 "Yes", "Hide", "Always", remap=(("Data", f"Parameter {index}"),)))
    play = ui.obj(("version", 1), ("tabName", "PLAY"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                  ("componentDefinition", ui.component_definition([], children, PANEL_ARGB, bg_image="play.png")),
                  ("qlinkBoundsData", [f"{CENTERS[0]-SIZE//2-10} {DIAL_Y-10} {CENTERS[-1]-CENTERS[0]+SIZE+20} {SIZE+20}"]))
    return definition, play, quick


def finish(ui, directory, indices):
    tui_path = directory / "TUI.json"
    qlinks_path = directory / "Q-Links.json"
    tui = json.loads(tui_path.read_text(), object_pairs_hook=ui.Obj)
    qlinks = json.loads(qlinks_path.read_text())
    page = child(tui, "pageData")
    tabs = child(page, "tabs")
    maps = qlinks["Screen Mode Q-Links"]["map"]

    placements = {
        "VOICE 1": (1, 0), "VOICE 2": (1, 1), "VOICE 3": (1, 2), "PATTERN": (2, 0),
        "EDIT": (3, 0), "MOD": (3, 1), "MATRIX": (3, 2),
    }
    bound = []
    for tab, mapping in zip(tabs, maps, strict=True):
        key, sub = placements[child(tab, "tabName")]
        set_value(tab, "fnKeyIndex", key)
        set_value(tab, "fnKeySubIndex", sub)
        mapping.update(Tab=key+1, SubTab=sub+1)
        bound.append(((key, sub), tab, mapping))
    bound.sort(key=lambda row: row[0])

    definition, play, quick = play_panel(ui, indices)
    child(child(page, "componentDefinitions"), "localComponentDefinitions").append(definition)
    tabs[:] = [play] + [tab for _, tab, _ in bound]
    maps[:] = [{
        "Tab": 1, "SubTab": 1, "Bank Direction": "RowTopDown",
        "Q-Links": {f"Q-Link {i}": quick[i-13] if i >= 13 else -1 for i in range(1, 17)},
    }] + [mapping for _, _, mapping in bound]
    track = qlinks["Program Mode Q-Links"]
    # Keep the Play controls in the first Program Mode bank. Preserve the other
    # assignments in order and remove the four moved parameters from those slots.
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
    indices = {p["name"]: p["index"] for p in params}
    render_art(args.output)
    ui.generate(str(args.params), str(args.layout), str(args.output), str(args.output),
                quiet=True, kit_cache=str(args.cache))
    finish(ui, args.output, indices)
    print("Generated Sidboy Play panel and four MPC function-key groups")


if __name__ == "__main__":
    main()
