#!/usr/bin/env bash
# Build Sidboy with the MPC Plugin Builder SDK.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
MPC_SDK="$(cd "${MPC_SDK:?Set MPC_SDK to the Akai MPC Plugin Builder SDK checkout}" && pwd)"
export MPC_SDK
SDK_HOST="$MPC_SDK/tools/host-sim/host_sim.cpp"
PROJECT="$ROOT/plugins/sidboy"
STAGE="$PROJECT/build/Stampman3000 - VST - Sidboy"
SKINS="$STAGE/Plugin Skins"
ARM32_FLAGS="-march=armv7-a -mtune=cortex-a17 -mfpu=neon-vfpv4 -mfloat-abi=hard"
ARM64_FLAGS="-march=armv8-a -mtune=cortex-a55"
JOBS="${JOBS:-6}"
if [[ $# -gt 1 || ( $# -eq 1 && "$1" != --native-only ) ]]; then
    echo "Usage: $0 [--native-only]" >&2
    exit 2
fi

make -j "$JOBS" MPC_SDK="$MPC_SDK" plugin
"${CXX:-c++}" -std=c++17 -O2 "$SDK_HOST" -ldl -pthread -o build/native/host_sim
case "$(uname -s)" in
    Darwin) NATIVE=build/native/sidboy.dylib ;;
    *) NATIVE=build/native/sidboy.so ;;
esac
mkdir -p "$PROJECT/build/native"
cp "$NATIVE" "$PROJECT/build/native/"
build/native/host_sim "$NATIVE" describe >build/registry.json
build/native/host_sim "$NATIVE" dump >build/params.json
cp build/params.json "$PROJECT/build/params.json"
build/native/host_sim "$NATIVE" test --notes 48,55,60 --playing --block 256
python3 tests/test_converter.py
python3 tests/test_bank_to_xpl.py
if [[ "${1:-}" == --native-only ]]; then
    exit 0
fi
mkdir -p "$STAGE/VST" "$SKINS"
# Remove previous desktop staging before assembling standalone catalogue payloads.
rm -rf "$STAGE/VST/macOS-arm64" "$STAGE/VST/macOS-intel64"
python3 "$ROOT/tools/gen_skins.py" "$MPC_SDK" build/params.json "$PROJECT/ui.json" \
  "$SKINS" "$ROOT/build/kit"

python3 "$ROOT/tools/desktop.py" build/params.json build/registry.json "$SKINS"
PYTHONPATH="$MPC_SDK/tools" python3 - "$PROJECT" "$STAGE" <<'PYPRESETS'
import sys
from pathlib import Path

import presets

presets.SDK_TOOLS_DIR = str(Path("build/native").resolve())
raise SystemExit(presets.main(["build", sys.argv[1], "--out", sys.argv[2]]))
PYPRESETS

for arch in arm32 arm64; do
    if [[ $arch == arm32 ]]; then
        platform=linux/arm/v7
        image=arm32v7/gcc:11-bullseye
        flags="$ARM32_FLAGS"
    else
        platform=linux/arm64
        image=arm64v8/gcc:12-bookworm
        flags="$ARM64_FLAGS"
    fi
    buildarch="$arch"
    if [[ $arch == arm32 ]]; then buildarch=armv7; fi
    docker run --pull never --rm --network none --platform "$platform" --user "$(id -u):$(id -g)" \
      -v "$ROOT:/work" -v "$MPC_SDK:/sdk:ro" -w /work "$image" \
      make -j "$JOBS" "BUILD=build/$buildarch" "LIB=build/$buildarch/sidboy-$arch.so" \
      MPC_SDK=/sdk "TARGET_FLAGS=$flags" plugin
    cp "build/$buildarch/sidboy-$arch.so" "$STAGE/VST/"
done

cp "$PROJECT/plugin.json" LICENSE NOTICE.md README.md "$STAGE/"
mkdir -p "$STAGE/licenses"
cp "$MPC_SDK/LICENSE" "$STAGE/licenses/Akai-MIT.txt"
cp vendor/resid/COPYING "$STAGE/licenses/reSID-GPL.txt"
cp vendor/residfp/COPYING "$STAGE/licenses/reSIDfp-GPL.txt"
# <version> follows plugin.json with an additional revision component.
# <uiversion> must stay 0.1.0.0: that is the MPC scripted UI schema, and a higher
# value makes the plugin refuse to load.
python3 - "$STAGE" <<'PY'
import json
import sys
from pathlib import Path

folder = Path(sys.argv[1])
version = json.loads((folder / "plugin.json").read_text())["version"]
(folder / "version.xml").write_text(
    '<?xml version="1.0" encoding="utf-8"?>\n'
    '<plugincontent version="1.0">\n'
    f'    <version>{version}.0</version>\n'
    '    <uiversion>0.1.0.0</uiversion>\n'
    '</plugincontent>\n'
)
PY
python3 "$MPC_SDK/tools/validate.py" "$STAGE" --params build/params.json --strict
mkdir -p "$ROOT/dist"
archives="$(mktemp -d "$ROOT/dist/.sidboy-archives.XXXXXX")"
trap 'rm -rf "$archives"' EXIT
VERSION="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["version"])' "$PROJECT/plugin.json")"
if [[ -n ${OPEN_MPC:-} ]]; then
    python3 "$OPEN_MPC/tools/sdk_release.py" "$STAGE" --version "$VERSION" \
        --id sidboy --repo stampman3000-jpg/sidboy --license GPL-3.0-only --out "$archives"
fi

if [[ "$(uname -s)" == Darwin ]]; then
    for target in macOS-arm64 macOS-intel64; do
        cpu=arm64
        if [[ "$target" == macOS-intel64 ]]; then cpu=x86_64; fi
        binary="$STAGE/VST/$target/Sidboy.vst/Contents/MacOS/Sidboy"
        mkdir -p "$(dirname "$binary")"
        make -j "$JOBS" "BUILD=build/$target" "LIB=build/$target/Sidboy" SHARED=-bundle \
            "TARGET_FLAGS=-arch $cpu -mmacosx-version-min=11.0" MPC_SDK="$MPC_SDK" plugin
        cp "build/$target/Sidboy" "$binary"
    done
    python3 - "$STAGE" <<'PYMAC'
import json
import plistlib
import sys
from pathlib import Path

stage = Path(sys.argv[1])
manifest = stage / "plugin.json"
data = json.loads(manifest.read_text())
for target in ("macOS-arm64", "macOS-intel64"):
    bundle = Path("VST") / target / "Sidboy.vst"
    with (stage / bundle / "Contents/Info.plist").open("wb") as output:
        plistlib.dump({
            "CFBundleExecutable": "Sidboy", "CFBundleIdentifier": "com.stampman3000.sidboy",
            "CFBundleName": "Sidboy", "CFBundlePackageType": "BNDL",
            "CFBundleShortVersionString": data["version"], "CFBundleVersion": data["version"],
        }, output)
    data[target] = bundle.as_posix()
manifest.write_text(json.dumps(data, indent=2) + "\n")
PYMAC
    for target in macOS-arm64 macOS-intel64; do
        bundle="$STAGE/VST/$target/Sidboy.vst"
        codesign --force --sign - "$bundle"
        codesign --verify --strict "$bundle"
    done
fi
python3 "$MPC_SDK/tools/validate.py" "$PROJECT" --params build/params.json --strict
python3 "$MPC_SDK/tools/package.py" "$PROJECT" --out "$archives" --allow-unsigned-desktop
if [[ -n ${OPEN_MPC:-} ]]; then
    for arch in armv7 aarch64; do
        archive="$archives/Sidboy-$VERSION-mpc-$arch.zip"
        if [[ "$(uname -s)" == Darwin ]]; then
            python3 "$ROOT/tools/catalog_desktop.py" "$archive" "$STAGE"
        fi
        python3 "$OPEN_MPC/tools/catalog_check.py" "$archive" --catalog --require-portable
    done
fi
mv "$archives"/*.zip "$ROOT/dist/"
