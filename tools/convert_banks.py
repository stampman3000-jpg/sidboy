#!/usr/bin/env python3
"""Convert explicit legacy Sidboy JSON bank files or bank roots to portable XPLs."""

import argparse
import base64
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unicodedata

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "plugins/sidboy"


def clean_name(raw, fallback):
    name = unicodedata.normalize("NFC", raw)
    name = re.sub(r'[-/\\:*?"<>|\x00-\x1f]', " ", name)
    # Keep parts at most 60 bytes so three of them fit in one portable filename.
    name = " ".join(name.split()).encode("utf-8")[:60].decode("utf-8", "ignore")
    return name.strip(" .") or fallback


def read_banks(sources, work, sdk, registry):
    params = registry["params"]
    dump = json.loads(sdk.run_host_sim([registry["_library"], "dump"]))["params"]
    specs = []
    for param, vst in zip(params, dump, strict=True):
        if param["index"] != vst["index"] or param["name"] != vst["name"]:
            raise ValueError("the native parameter registry and VST parameter list disagree")
        specs.append(f"{param['id']} {param['min']} {param['max']} {param['default']} {int(vst['automatable'])}")
    reader = work / "read_legacy_banks"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", ROOT / "tools/read_legacy_banks.cpp",
                    "-o", reader], check=True)
    result = subprocess.run([reader, *sources], input="\n".join(specs) + "\n",
                            stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace",
                            check=True)
    return json.loads(result.stdout)


def _close(got, expected):
    got, expected = float(got), float(expected)
    return abs(got - expected) <= 1e-3 * max(1.0, abs(got), abs(expected))


def check_preset_values(path, expected, params, sdk):
    values, _ = sdk.parse_chunk(sdk.fxb_unwrap(sdk.read_xpl(path)["state"])[3])
    ids = [p["id"] for p in params]
    if list(values) != ids:
        raise ValueError(f"{path.name} does not store Sidboy's parameter list")
    for pid, exp in zip(ids, expected):
        if not _close(values[pid], exp):
            raise ValueError(f"{path.name} {pid}: file has {values[pid]}, loader has {exp}")


def export_banks(sources, output, first_number, sdk, flat_pack=None):
    if output.exists() or output.is_symlink():
        raise ValueError(f"choose a new export directory: {output}")
    output.parent.mkdir(parents=True, exist_ok=True)
    manifest = sdk.load_manifest(PROJECT)
    registry = sdk.describe(str(PROJECT), manifest)
    uid = sdk.plugin_uid(manifest)
    vst = registry["vst"]
    if uid != vst["uniqueID"] or registry["programs"]:
        raise ValueError("build the SDK 1.2 Sidboy native library before converting")

    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        work = Path(temp)
        sounds = read_banks(sources, work, sdk, registry)
        if not sounds:
            raise ValueError("the supplied files and bank roots contained no legacy presets")
        if first_number is None:
            first_number = 100
            while first_number + len(sounds) - 1 >= first_number * 10:
                first_number *= 10
        last_number = first_number + len(sounds) - 1
        if not 100 <= first_number <= last_number <= 99999 or len(str(first_number)) != len(str(last_number)):
            raise ValueError("choose a start number of at least 100 with room for the whole bank at the same digit width")

        entries = []
        pack_folder = clean_name(flat_pack, "Pack") if flat_pack else ""
        if pack_folder.lower() == "factory":
            raise ValueError("pack name cannot be Factory")
        for number, sound in enumerate(sounds, first_number):
            if pack_folder:
                entry = {"number": number, "folder": pack_folder,
                         "name": clean_name(sound["name"], "Preset")}
            else:
                pack = clean_name(sound["group"], "Pack")
                category = clean_name(sound["folder"], "") if sound["folder"] != "User" else ""
                entry = {"number": number, "folder": category or pack,
                         "name": clean_name(sound["name"], "Preset")}
                if category:
                    entry["group"] = pack
            entries.append(entry)
        # Reuse the SDK's filename rules and duplicate checks. Pass the legacy
        # raw values straight to its host below so fractional discrete inputs
        # retain the old normalized values as well as the same audible values.
        resolved = sdk.resolve({"presets": entries}, registry, sdk.Report())
        commands = ["BUILD " + " ".join(str(value) for value in sound["values"]) for sound in sounds]
        states = sdk.run_host_sim([registry["_library"], "state"], "\n".join(commands) + "\n").splitlines()
        fingerprint = sdk.fingerprint(manifest, registry)
        stage = work / "export"
        stage.mkdir()
        for entry, line in zip(resolved, states, strict=True):
            kind, data = line.split(" ", 1)
            if kind != "CHUNK":
                raise ValueError("the SDK host did not return a preset chunk")
            chunk = base64.b64decode(data, validate=True)
            values, _ = sdk.parse_chunk(chunk)
            if list(values) != [p["id"] for p in registry["params"]]:
                raise ValueError("the SDK host returned an incomplete Sidboy chunk")
            state = sdk.fxb_wrap(chunk, uid, vst["version"], vst["numPrograms"])
            path = stage / (entry["stem"] + ".xpl")
            with path.open("x", encoding="utf-8", newline="\n") as file:
                file.write(sdk.xpl_text(manifest, uid, fingerprint, entry["name"], state))
        if pack_folder:
            ids = registry["params"]
            for entry, sound in zip(resolved, sounds, strict=True):
                check_preset_values(stage / (entry["stem"] + ".xpl"), sound["values"], ids, sdk)

        # Reserve the destination before publishing the complete staged export.
        output.mkdir()
        try:
            stage.replace(output)
        except OSError:
            output.rmdir()
            raise
    return len(resolved)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sources", nargs="+", type=Path, help="JSON packs, single presets or legacy bank roots")
    parser.add_argument("--banks-root", action="store_true",
                        help="treat every supplied directory as a collection of packs")
    parser.add_argument("--out", required=True, type=Path, help="new directory for the converted XPL files")
    parser.add_argument("--start", type=int, help="first preset number (default 100, or wider for a large bank)")
    args = parser.parse_args()

    sdk_root = os.environ.get("MPC_SDK")
    if not sdk_root or not (Path(sdk_root) / "tools/presets.py").is_file():
        parser.error("set MPC_SDK to the MPC Plugin Builder SDK 1.2 checkout")
    for path in args.sources:
        if not path.is_dir() and not (path.is_file() and path.suffix.lower() == ".json"):
            parser.error(f"expected a JSON preset or bank directory: {path}")

    sys.path.insert(0, str(Path(sdk_root) / "tools"))
    import presets as sdk

    sdk.SDK_TOOLS_DIR = str(ROOT / "build/native")

    sources = list(dict.fromkeys(path.resolve() for path in args.sources))
    packs = []
    for path in sources:
        if path.is_dir() and (args.banks_root or path.name.casefold() in {"sidboy banks", "banks"}):
            packs.extend(child for child in sorted(path.iterdir())
                         if not child.name.startswith(".") and
                         (child.is_dir() or child.suffix.lower() == ".json"))
        else:
            packs.append(path)
    sources = list(dict.fromkeys(packs))
    try:
        count = export_banks(sources, args.out, args.start, sdk)
    except (ValueError, OSError, subprocess.SubprocessError, sdk.PresetError) as error:
        parser.exit(1, f"Sidboy bank conversion failed: {error}\n")
    print(f"Exported {count} Sidboy presets to {args.out}")


if __name__ == "__main__":
    main()
