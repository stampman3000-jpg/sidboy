"""Include the SDK Mac bundles in a portable Open MPC catalogue archive."""

import hashlib
import json
from pathlib import Path
import plistlib
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

MAC_KEYS = ("macOS-arm64", "macOS-intel64")


def desktop_files(folder, manifest):
    for key in MAC_KEYS:
        relative = Path(manifest[key])
        if relative.parent != Path("VST") / key or relative.suffix != ".vst":
            raise ValueError(f"Unexpected {key} path: {relative}")
        bundle = folder / relative
        if any((folder / component).is_symlink() for component in (relative, *relative.parents)):
            raise ValueError(f"Symlink in {key} path: {relative}")
        with (bundle / "Contents/Info.plist").open("rb") as plist:
            executable = plistlib.load(plist)["CFBundleExecutable"]
        if not executable or Path(executable).name != executable or executable in {".", ".."}:
            raise ValueError(f"Invalid executable name in {bundle}")
        if not (bundle / "Contents/MacOS" / executable).is_file():
            raise ValueError(f"Incomplete Mac bundle: {bundle}")
        for path in sorted(bundle.rglob("*")):
            if path.is_symlink() or path.name == ".DS_Store":
                raise ValueError(f"Unexpected Mac bundle entry: {path}")
            if path.is_file():
                yield path.relative_to(folder).as_posix()


def include_desktop(archive, folder, manifest):
    files = tuple(desktop_files(folder, manifest))
    with tempfile.TemporaryDirectory(dir=archive.parent) as temp:
        candidate = Path(temp) / archive.name
        with ZipFile(archive) as source, ZipFile(candidate, "w", ZIP_DEFLATED) as output:
            top = source.infolist()[0].filename.partition("/")[0] + "/"
            prefix = f"{top}portable/{folder.name}/"
            descriptor = prefix + "plugin.json"
            checksums = top + "SHA256SUMS"
            plugin = json.loads(source.read(descriptor))
            plugin.update({key: manifest[key] for key in MAC_KEYS})
            hashes = {}
            for info in source.infolist():
                if info.is_dir() or info.filename == checksums:
                    continue
                data = source.read(info)
                if info.filename == descriptor:
                    data = (json.dumps(plugin, indent=2) + "\n").encode()
                output.writestr(info, data)
                hashes[info.filename] = hashlib.sha256(data).hexdigest()
            for relative in files:
                path = folder / relative
                member = prefix + relative
                if member in hashes:
                    raise ValueError(f"Duplicate desktop entry: {member}")
                output.write(path, member)
                hashes[member] = hashlib.sha256(path.read_bytes()).hexdigest()
            output.writestr(checksums, "".join(f"{digest}  {name[len(top):]}\n"
                                             for name, digest in sorted(hashes.items())))
        candidate.replace(archive)



if __name__ == "__main__":
    archive, folder = map(Path, sys.argv[1:])
    include_desktop(archive, folder, json.loads((folder / "plugin.json").read_text()))
