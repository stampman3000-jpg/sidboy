// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "synth.h"

#include <array>
#include <initializer_list>
#include <utility>

namespace sidboy {

using Patch = std::array<float, SB_PARAMS>;
struct FactoryPreset {
    const char* name;
    Patch values;
};

inline auto factory_presets()
{
    const auto patch = [](const char* name, std::initializer_list<std::pair<int, float>> edits) {
        FactoryPreset preset {name, {}};
        sid_defaults(preset.values.data());
        for (const auto& [param, value] : edits) preset.values[param] = value;
        return preset;
    };
    constexpr int A = SB_VOICE1, B = SB_VOICE2, C = SB_VOICE3;
    return std::array{
        patch("Kiln Lead", {{SB_MODE, SB_LEGATO}, {SB_MOD1, SB_MOD_LFO1},
            {SB_MOD1+1, SB_DEST_PW2}, {SB_MOD1+2, .25f}}),
        patch("Soft Relay", {{SB_MODE, SB_POLY}, {SB_MODEL, 1}, {SB_CUTOFF, 1150},
            {A+SB_SAW, 0}, {A+SB_TRI, 1}, {B+SB_PULSE, 0}, {B+SB_TRI, 1}, {C+SB_TUNE, 0},
            {A+SB_ATTACK, 4}, {B+SB_ATTACK, 4}, {C+SB_ATTACK, 4},
            {A+SB_RELEASE, 8}, {B+SB_RELEASE, 8}, {C+SB_RELEASE, 8}}),
        patch("Tar Bass", {{SB_CUTOFF, 820}, {SB_RESONANCE, 11}, {A+SB_TUNE, -12},
            {A+SB_SUSTAIN, 9}, {B+SB_WIDTH, 1340}, {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2,.31f},
            {SB_ENV_A, 8}, {SB_ENV_D, 280}, {SB_ENV_S, 0}}),
        patch("Clockwork Fifth", {{SB_ARP, SB_UP}, {SB_OCT, 2}, {SB_DIV, 5},
            {B+SB_TUNE, 7}, {C+SB_TUNE, 0}, {SB_GATE,.42f}, {SB_CUTOFF, 1610}}),
        patch("Cinder Steps", {{SB_ARP, SB_CHORD}, {SB_STEP2, 3}, {SB_STEP3, 10},
            {SB_CHIP_HZ, 74}, {A+SB_SAW, 0}, {A+SB_PULSE, 1}, {A+SB_WIDTH, 890},
            {B+SB_WIDTH, 1470}, {C+SB_TUNE, 0}}),
        patch("Thin Glass", {{SB_MODEL, 1}, {SB_MODE, SB_POLY}, {SB_CUTOFF, 1750},
            {A+SB_SAW, 0}, {A+SB_PULSE, 1}, {A+SB_WIDTH, 620}, {B+SB_WIDTH, 840},
            {C+SB_TRI, 0}, {C+SB_PULSE, 1}, {C+SB_WIDTH, 995}, {C+SB_TUNE, 0},
            {A+SB_SUSTAIN, 4}, {B+SB_SUSTAIN, 4}, {C+SB_SUSTAIN, 4}}),
        patch("Dust Needle", {{SB_LOW, 0}, {SB_BAND, 1}, {SB_CUTOFF, 990}, {SB_RESONANCE, 7},
            {A+SB_SAW, 0}, {A+SB_NOISE, 1}, {B+SB_PULSE, 0}, {B+SB_SAW, 1},
            {C+SB_TRI, 0}, {SB_LFO2, 3}, {SB_LFO2+1, 17}, {SB_MOD1, SB_MOD_LFO2}, {SB_MOD1+2, .38f}}),
        patch("Violet Sync", {{SB_MODE, SB_LEGATO}, {A+SB_SYNC, 1}, {B+SB_SYNC, 1}, {C+SB_TUNE, 0},
            {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+1, SB_DEST_PITCH3}, {SB_MOD1+2, .63f},
            {SB_ENV_D, 390}, {SB_ENV_S, .1f}}),
        patch("Bend Alloy", {{A+SB_SAW, 0}, {A+SB_TRI, 1}, {A+SB_RING, 1},
            {B+SB_PULSE, 0}, {C+SB_TUNE, 13}, {C+SB_TRI, 0},
            {SB_MOD1, SB_MOD_LFO2}, {SB_MOD1+1, SB_DEST_PITCH3}, {SB_MOD1+2, .08f},
            {SB_ROUTE1, 0}}),
        patch("Pollen Pad", {{SB_MODE, SB_POLY}, {SB_CUTOFF, 1300}, {SB_RESONANCE, 2},
            {A+SB_ATTACK, 7}, {B+SB_ATTACK, 7}, {C+SB_ATTACK, 7},
            {A+SB_RELEASE, 9}, {B+SB_RELEASE, 9}, {C+SB_RELEASE, 9}, {C+SB_TUNE, 0},
            {SB_LFO1+1,.27f}, {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+2,.23f}}),
        patch("Down the Coil", {{SB_ARP, SB_DOWN}, {SB_DIV, 4}, {SB_OCT, 3},
            {SB_GATE,.48f}, {SB_LOW, 0}, {SB_HIGH, 1}, {SB_CUTOFF, 780},
            {B+SB_WIDTH, 2820}, {C+SB_TUNE, 0}}),
        patch("False Contact", {{SB_ARP, SB_RANDOM}, {SB_DIV, 6}, {SB_OCT, 2}, {SB_GATE,.45f},
            {SB_CUTOFF, 1030}, {SB_LFO1, 3}, {SB_LFO1+2, 7}, {SB_MOD1, SB_MOD_LFO1},
            {SB_MOD1+2,.36f}, {SB_MOD2, SB_MOD_LFO2}, {SB_MOD2+1, SB_DEST_PW2}, {SB_MOD2+2,.35f}}),
        patch("Paper Current", {{SB_MODEL, 1}, {SB_ARP, SB_BOUNCE}, {SB_DIV, 5}, {SB_OCT, 2},
            {SB_CUTOFF, 1540}, {A+SB_TRI, 1}, {A+SB_SAW, 0}, {A+SB_PULSE, 1},
            {C+SB_TUNE, 0}, {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+1, SB_DEST_PW1}, {SB_MOD1+2, .22f}}),
        patch("Open Circuit", {{SB_ROUTE1, 0}, {SB_ROUTE2, 0}, {SB_ROUTE3, 0},
            {A+SB_SAW, 0}, {A+SB_PULSE, 1}, {B+SB_WIDTH, 3000}, {C+SB_TUNE, 0},
            {SB_LFO1, 2}, {SB_LFO1+2, 4}, {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+1, SB_DEST_VOLUME}, {SB_MOD1+2,.29f}}),
        patch("Glaze Strike", {{SB_CUTOFF, 1200}, {SB_BAND, 1}, {SB_RESONANCE, 13},
            {A+SB_SUSTAIN, 0}, {B+SB_SUSTAIN, 0}, {C+SB_SUSTAIN, 0},
            {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2,.39f}, {SB_ENV_A, 4}, {SB_ENV_D, 170}, {SB_ENV_S, 0}}),
        patch("Last Orbit", {{SB_MODEL, 1}, {SB_ARP, SB_CHORD}, {SB_STEP2, 5}, {SB_STEP3, 12},
            {SB_CHIP_HZ, 96}, {C+SB_TUNE, 0}, {B+SB_TUNE, -12},
            {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+1, SB_DEST_PW2}, {SB_MOD1+2,.38f},
            {SB_MOD2, SB_MOD_LFO2}, {SB_MOD2+2,.17f}})
    };
}

} // namespace sidboy
