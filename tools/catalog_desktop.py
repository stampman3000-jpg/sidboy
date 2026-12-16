#!/usr/bin/env python3
"""Add the staged Mac bundles to a catalogue ZIP if Open MPC accepts them."""

import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile


def include_desktop(archive, stage, checker):
    desktop = json.loads((stage / "plugin.json").read_text())
    with ZipFile(archive) as source:
        entries = {info.filename: source.read(info) for info in source.infolist() if not info.is_dir()}
    top = next(iter(entries)).partition("/")[0] + "/"
    portable = top + "portable/" + stage.name + "/"
    manifest = portable + "plugin.json"
    standalone = json.loads(entries[manifest])
    for key in ("macOS-arm64", "macOS-intel64"):
        relative = desktop[key]
        standalone[key] = relative
        bundle = stage / relative
        for path in sorted(bundle.rglob("*")):
            if path.is_file():
                entries[portable + path.relative_to(stage).as_posix()] = path.read_bytes()
    entries[manifest] = (json.dumps(standalone, indent=2) + "\n").encode()
    sums = top + "SHA256SUMS"
    entries[sums] = "".join(f"{hashlib.sha256(data).hexdigest()}  {name[len(top):]}\n"
                           for name, data in sorted(entries.items()) if name != sums).encode()

    with tempfile.TemporaryDirectory(dir=archive.parent) as temp:
        candidate = Path(temp) / archive.name
        with ZipFile(candidate, "w", ZIP_DEFLATED) as output, ZipFile(archive) as source:
            for info in source.infolist():
                if not info.is_dir():
                    output.writestr(info, entries.pop(info.filename))
            for name, data in sorted(entries.items()):
                output.writestr(name, data)
        checked = subprocess.run([sys.executable, checker, candidate, "--catalog", "--require-portable"])
        if checked.returncode:
            print(f"{archive.name}: desktop payload ships in the combined SDK ZIP")
        else:
            candidate.replace(archive)


if __name__ == "__main__":
    include_desktop(*map(Path, sys.argv[1:]))
