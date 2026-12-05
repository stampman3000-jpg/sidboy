#!/usr/bin/env bash
# Build and package with the official MPC SDK workflow used by OP3000.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
MPC_SDK="$(cd "${MPC_SDK:?Set MPC_SDK to the Akai MPC Plugin Builder SDK checkout}" && pwd)"
SDK_HOST="$MPC_SDK/tools/host-sim/host_sim.cpp"
PROJECT="$ROOT/plugins/sidboy"
STAGE="$PROJECT/build/Stampman3000 - VST - Sidboy"
SKINS="$STAGE/Plugin Skins"
ARM32_FLAGS="-march=armv7-a -mtune=cortex-a17 -mfpu=neon-vfpv4 -mfloat-abi=hard"
ARM64_FLAGS="-march=armv8-a -mtune=cortex-a55"
JOBS="${JOBS:-6}"

make -j "$JOBS" MPC_SDK="$MPC_SDK" plugin
"${CXX:-c++}" -std=c++17 -O2 "$SDK_HOST" -ldl -pthread -o build/native/host_sim
case "$(uname -s)" in
    Darwin) NATIVE=build/native/sidboy.dylib ;;
    *) NATIVE=build/native/sidboy.so ;;
esac
build/native/host_sim "$NATIVE" dump >build/params.json
build/native/host_sim "$NATIVE" test --notes 48,55,60 --playing --block 256
mkdir -p "$STAGE/VST" "$SKINS"
python3 "$ROOT/tools/gen_skins.py" "$MPC_SDK" build/params.json "$PROJECT/ui.json" \
  "$SKINS" "$ROOT/build/kit"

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
    docker run --rm --network none --platform "$platform" --user "$(id -u):$(id -g)" \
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
# <version> follows plugin.json (now 1.0.0 -> 1.0.0.0).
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
python3 "$MPC_SDK/tools/package.py" "$PROJECT" --out "$ROOT/dist"
