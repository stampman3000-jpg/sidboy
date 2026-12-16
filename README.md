# Sidboy 1.1.0

Sidboy is an original GPL-3.0 MPC VST2 instrument built around one reSID chip.
UID `Sb01`. The 6581 and 8580 share three oscillators, a hardware-style ADSR
per oscillator and the SID's multimode filter. Mono stacks the three voices.
Legato keeps their gates open when the played note changes. Poly assigns up
to three held notes to the three voices.

## Install

1. Unzip the package and copy the whole `Stampman3000 - VST - Sidboy` folder
   into `VST2 Plugins` at the root of the SD card, USB stick, or internal drive.
2. On MPC OS 3.10.1 or later, turn on **Enable Enhancements** and **External
   Plugin Support** under **Preferences → Enhancements (Beta)**.
3. Create a Plugin program and select **Sidboy** under **External Plugins**.

For manual registration, back up `MPC.settings` first. On Gen 1, use
`pluginList-arm` and point the entry at `VST/sidboy-arm32.so` inside the
copied folder. On Gen 2, use `pluginList-arm-64bit` and point it at
`VST/sidboy-arm64.so`. The ARM64 build requires MPC OS 3.x. Restart the MPC
after a manual edit so it reads the new entry.

## Mac desktop (advanced)

Use MPC Desktop 3.10.2 or later and the combined SDK ZIP. Copy the plugin
folder to `MPC 3/VST2 Plugins` inside your Documents folder. The Apple silicon
and Intel bundles are unsigned. For plugins you trust, remove the quarantine
attribute in Terminal before opening MPC Desktop:

```sh
xattr -dr com.apple.quarantine "<your Documents folder>/MPC 3/VST2 Plugins/Stampman3000 - VST - Sidboy"
```

On Apple silicon, macOS also requires an ad-hoc signature to load the ARM64
bundle. Apply it to the trusted copy after removing quarantine:

```sh
codesign --force --sign - "<your Documents folder>/MPC 3/VST2 Plugins/Stampman3000 - VST - Sidboy/VST/macOS-arm64/Sidboy.vst"
```

## Convert existing JSON expansion banks

Keep a backup of your JSON sources. Set `MPC_SDK` to the Builder SDK 1.2
checkout, build the native plugin, then point the offline converter
at your banks root, a single pack folder, or a JSON file. For example:

```sh
bash tools/build_all.sh --native-only
python3 tools/convert_banks.py "/path/to/MPC Documents/Sidboy Banks" --out converted
python3 tools/convert_banks.py "/path/to/My Pack" --out converted-pack
```

Use `--banks-root` for a collection directory with a custom name. Copy the
generated `.xpl` files into the plugin folder's `Presets/` directory. Factory
presets occupy 001–032. Convert packs together or choose separate `--start`
values of 100 or higher when merging multiple exports.

Projects saved with a full state chunk still recall their sound. A project
saved with only an old program number cannot recall the removed VST program
list.

## Tested

- Sidboy 1.0.0 and 1.0.1 target Gen 1 MPC One (armv7) running MPC OS 3.10.1.12. See `tested.json`.
- Gen 2 (aarch64) is built and packaged but has **not** been run on hardware. Reports are welcome.
- Needs MPC OS 3.x. There is no OS 2.x build. The AArch64 binary needs glibc 2.36 or newer.


## Play and edit

- **PLAY** puts 16 immediate sound-shaping controls across four Q-Link rows
  (Tone: Cutoff, Resonance, Filter Mode, Pulse Width; Envelope: global Attack,
  Decay, Sustain, Release offsets; Character: Grit, Detune, PWM Depth, LFO to
  Filter; Movement: Vibrato, Arp Rate, Filter Env, Volume). Tap a control to
  focus it for the data wheel. Select factory patches with the MPC's preset
  picker.
- **EDIT** selects the chip, voice mode and control rate. Use 50 Hz for stepped
  modulation or up to 1 kHz for finer changes. Filter mode buttons combine, and
  the three voice buttons route the respective voices into the filter.
- **VOICE 1–3** share a function key. Enable waveform buttons independently
  to combine them. Ring applies to the triangle component. Ring and hard sync
  use the preceding SID oscillator, in the order 3 → 1 → 2 → 3.
- **MOD**, a subtab of Edit, has two LFOs and a software ADSR. LFOs run freely or follow host
  tempo. The software envelope can drive any destination on the matrix page.
- **MATRIX**, a subtab of Edit, routes four signed modulation amounts to cutoff, resonance,
  individual pulse widths and pitches, or level.
- **PATTERN** sets a tempo-synced note order, octave span and gate length. Up,
  Down and Up-Down (Bounce) step through the held notes in pitch order across
  the selected octaves. Random picks from that same set. The first note you
  hold after releasing all notes restarts the pattern. In Poly, successive
  tempo-synced steps cycle through the three voices. Chip Chord takes its root
  from the most recently pressed note that is still held. It holds the gate
  while cycling the root and two semitone offsets at the rate set by Step Hz.

The oscillator and filter topology follows the SID. Some waveform combinations
are naturally quiet or silent. Register-level 6581 filter behavior and combined
waveforms differ from the 8580.

### Factory presets

Kiln Lead · Soft Relay · Tar Bass · Clockwork Fifth · Cinder Steps · Thin Glass ·
Dust Needle · Violet Sync · Bend Alloy · Pollen Pad · Down the Coil · False Contact ·
Paper Current · Open Circuit · Glaze Strike · Last Orbit

The next 16 add slower pads, soft keys, melodic leads and tuned patterns.

- Moon Loom · Satin Bloom · Cloud Reed · Opal Choir
- Petal Keys · Porcelain Bell · Amber Dew · Wren Harp
- Daybreak Lead · Ribbon Pulse · Velvet Fifth · Honey Bass
- Lattice Rain · Lantern Steps · Blue Major · Dusk Add Nine

## Build locally

Install Docker, a C/C++ compiler with C++20 support, Python 3.10+ and Pillow.
Set `MPC_SDK` to a checkout of the [Akai MPC Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk).
Use tag `v1.2` at revision `0e1866d2bb7d7527b4a1bde532aa754516bd0544`.

```sh
make test
MPC_SDK=/path/to/mpc-plugin-builder-sdk make test-plugin
MPC_SDK=/path/to/mpc-plugin-builder-sdk OPEN_MPC=/path/to/open-mpc bash tools/build_all.sh
```

The script builds and exercises a native VST with the SDK host simulator,
draws the original screen plates, assembles the TUI and Q-Link maps, and
stages the Factory XPLs and Mac layouts, and packages a combined SDK ZIP in
`dist/`. With `OPEN_MPC` set it also builds the standalone catalogue archives. GCC 11 on Debian Bullseye is
used for ARMv7 with `-O3 -march=armv7-a -mtune=cortex-a17 -mfpu=neon-vfpv4 -mfloat-abi=hard`.
GCC 12 on Debian Bookworm is used for AArch64 with
`-O3 -march=armv8-a -mtune=cortex-a55`. Both link libstdc++ and libgcc statically.
The AArch64 binary targets the SDK validator's supported glibc 2.36 baseline.

## CPU comparison

The shipped engine uses reSID's fast sampler on both chip models. The
standalone benchmark also builds interpolated reSID and decimating reSIDfp to
compare the same register patch and output rate. Results are local ARMv7
Docker guest timings at 44.1 kHz, 256 frames. With all three 6581 voices
sounding, median/p99 were 0.105/0.135 ms for fast reSID, 0.799/0.859 ms for
interpolated reSID and 2.051/2.704 ms for reSIDfp. The assembled ARMv7 VST's
median/p99 was 0.105/0.149 ms with three 6581 voices at 50 Hz and
0.121/0.166 ms at 1 kHz with four modulation slots and a cutoff sweep
(down from 0.131/0.169 ms in 1.0.0).
The equivalent 8580 stress case measured 0.082/0.107 ms (down from
0.095/0.132 ms in 1.0.0).
The MPC One budget of 25% of a core still requires a device measurement.

`make bench` builds the standalone comparator. Run
`build/native/bench_chip fast 3`, then repeat with `interp` and `fp`. The second
argument is the sounding voice count. An optional third argument of `8580`
selects that model. `make test-plugin` exercises the startup patch, checks state recall and times
the complete VST in the current build environment.

## Licence

Sidboy is free software under GPL-3.0-only. See [LICENSE](LICENSE). The bundled
reSID and reSIDfp libraries are GPL-2.0-or-later, which is compatible. Their
copyright notices stay in `vendor/`, and each release zip carries the licence
texts in its `licenses/` folder. See [NOTICE.md](NOTICE.md) for licences and
source provenance.

Releases are built from the source in this repository with the flags above, so
anything you download can be rebuilt from it.

☕ If this saves you time, you can [buy me a coffee](https://paypal.me/johnnybarter1).
