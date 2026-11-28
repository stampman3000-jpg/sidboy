#!/usr/bin/env python3
"""Group three voice pages under one MPC function key, as in OP3000."""
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(sys.argv[1]) / "tools"))
from gen_ui import Obj, dump_json


def child(obj, key):
    return next(value for name, value in obj if name == key)


def set_value(obj, key, value):
    index = next(i for i, (name, _) in enumerate(obj) if name == key)
    obj[index] = (key, value)


def group(directory):
    tui_path = directory / "TUI.json"
    qlinks_path = directory / "Q-Links.json"
    tui = json.loads(tui_path.read_text(), object_pairs_hook=Obj)
    qlinks = json.loads(qlinks_path.read_text())
    tabs = child(child(tui, "pageData"), "tabs")
    maps = qlinks["Screen Mode Q-Links"]["map"]
    placements = {
        "TONE": (0, 0), "VOICE 1": (1, 0), "VOICE 2": (1, 1), "VOICE 3": (1, 2),
        "MOD": (2, 0), "MATRIX": (3, 0), "ARP": (4, 0),
    }
    for tab, mapping in zip(tabs, maps, strict=True):
        key, sub = placements[child(tab, "tabName")]
        set_value(tab, "fnKeyIndex", key)
        set_value(tab, "fnKeySubIndex", sub)
        mapping.update(Tab=key + 1, SubTab=sub + 1)
    tui_path.write_text(dump_json(tui) + "\n")
    qlinks_path.write_text(json.dumps(qlinks, indent=4) + "\n")


if __name__ == "__main__":
    group(Path(sys.argv[2]))
