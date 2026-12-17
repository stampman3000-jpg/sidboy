# Changelog

All notable changes to Sidboy are documented here.

## 1.1.0

- Build with MPC Plugin Builder SDK 1.2 and provide Mac desktop layouts and ad-hoc-signed Apple silicon and Intel bundles in the catalogue and combined SDK ZIPs.
- Ship the 32 original factory sounds as ordered XPL presets. The offline converter migrates legacy JSON expansion banks to XPL.
- `tools/bank_to_xpl` writes one JSON bank as `NNN-Pack-Preset.xpl` files in `Presets/`, numbered after Factory. `MPC Documents/Sidboy Banks` is not read. A catalogue upgrade replaces Factory `.xpl` files and keeps other presets in that folder.
- Preserve the parameter registry, startup sound and full-chunk project recall.
- Add a Track Edit browser icon and enlarge touchscreen controls and labels.

## 1.0.1

- **Expansion preset bank loader (`src/bank_loader.h`):** Self-contained POSIX `dirent`/`stat` JSON loader (zero external deps, GLIBC 2.27 safe, `-D_FILE_OFFSET_BITS=64`) scanning `<drive>/MPC Documents/Sidboy Banks/` (persists across plugin updates), `<plugin folder>/Content/banks/`, and `<plugin folder>/banks/` on plugin load, appending expansion presets after the 32 factory presets grouped by category (`Cat: Name`, <= 23 chars).
- **Post-chunk `effSetProgram` guard:** Ignores immediate `effSetProgram` calls for 500 ms after `effSetChunk` so MPC's Sounds browser does not stomp loaded user or expansion presets.
- **Bit-exact ARM32 CPU optimizations:** Replaced hot-path `fminf`/`fmaxf`, `ceil`, and `lroundf` PLT calls and per-tick `vdiv.f64`/`vdiv.f32` divides in `src/synth.c` and `src/chip.cpp` with inline NaN-safe clamp, integer-truncation ceiling, and cached parameter/tempo-derived rates and registers. Cuts 1 kHz stress median time by 7.7% (6581) and 13.7% (8580) under ARMv7 Docker with bit-identical output.
- **Sounds-tab tile & catalogue screenshot:** Ships `Plugin Skins/browser_images/soundsmode.png` for the MPC Sounds browser and adds the PLAY page catalogue screenshot.
- **Compatibility:** UID (`Sb01`), all 92 parameter indices/names/ranges, all 32 factory presets, and `1.0.0` saved project chunks are 100% bit-identical and compatible.

## 1.0.0

- Initial public release: single-chip reSID (6581 / 8580) 3-voice MPC VST2 instrument with Mono/Legato/Poly voice modes, multimode filter, 2 LFOs, software envelope, 4-slot modulation matrix, tempo-synced arpeggiator and Chip Chord mode, 16-control PLAY page, and 32 factory presets.
