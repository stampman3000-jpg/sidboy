#!/usr/bin/env python3
"""Stage Sidboy's MPC desktop layouts beside the touch skins."""

import json
import os
from pathlib import Path
import sys

from gen_skins import EDITOR_BANKS
from gen_art import PLAY_CONTROLS

sys.path.insert(0, str(Path(os.environ["MPC_SDK"]) / "tools"))
from gui_builder import Layout


def draw(params, registry, output, panel):
    layout = Layout(str(params), accent="ffb96635", text="ffe1d5b9",
                    dim="ffded0b6", background="ff292a26", panel="ff34342c",
                    rule="ff82735d", kit={"theme": "amber", "accent": "ffb96635"})
    for entry, spec in zip(layout.params, registry["params"], strict=True):
        entry.update({key: spec[key] for key in ("kind", "choices", "min", "max")})
    indices = {item["name"]: i for i, item in enumerate(layout.params)}
    play = tuple(control.name for control in PLAY_CONTROLS)
    pages = {"PLAY": play}
    if not panel:
        pages.update({name: sum(groups, ()) for name, groups in EDITOR_BANKS.items()})
    width, height = 1620, 718
    children = []
    if not panel:
        children += layout.tabs("page", list(pages), 24, 12, w=190)
    for tab, (name, controls) in enumerate(pages.items()):
        cells = []
        columns = 6 if name == "MATRIX" else 8
        inset = (8 - columns) * 99
        for pos, param in enumerate(controls):
            idx = indices[param]
            row, col = divmod(pos, columns)
            x, y = inset + col * 198, row * 262
            if layout.params[idx]["choices"]:
                cells += layout.combo_cell(idx, x, y, w=190)
            else:
                kind = "knob_bi" if layout.params[idx]["min"] < 0 else "knob_uni"
                cells += layout.knob_cell(idx, x, y, kind, w=190)
        children += layout.group(cells, 18, 90, width - 36, height - 90, name=name,
                                 when=None if panel else layout.on_tab("page", tab))
    name = "GUI-ProgramEdit.json" if panel else "GUI-Popout.json"
    layout.save(str(output / name), "Sidboy", children, width, height)


if __name__ == "__main__":
    params, registry, output = map(Path, sys.argv[1:])
    data = json.loads(registry.read_text())
    draw(params, data, output, False)
    draw(params, data, output, True)
