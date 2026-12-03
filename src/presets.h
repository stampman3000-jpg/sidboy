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
    const auto voiced = [&](const char* name, int waveform, const std::array<int, 4>& adsr,
                            std::initializer_list<std::pair<int, float>> edits) {
        auto preset = patch(name, {});
        for (int base : {A, B, C}) {
            auto* voice = preset.values.data() + base;
            for (int wave = SB_TRI; wave <= SB_NOISE; ++wave) voice[wave] = wave == waveform;
            for (int i = 0; i < 4; ++i) voice[SB_ATTACK+i] = adsr[i];
            voice[SB_TUNE] = voice[SB_FINE] = 0;
        }
        for (const auto& [param, value] : edits) preset.values[param] = value;
        return preset;
    };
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
            {SB_MOD2, SB_MOD_LFO2}, {SB_MOD2+2,.17f}}),

        voiced("Moon Loom", SB_TRI, {10, 9, 12, 10}, {
            {SB_MODEL, 1}, {SB_MODE, SB_POLY}, {SB_VOLUME, .86f}, {SB_CUTOFF, 1040}, {SB_RESONANCE, 3},
            {A+SB_FINE, -2}, {C+SB_FINE, 2},
            {SB_ENV_A, 730}, {SB_ENV_D, 1250}, {SB_ENV_S, .54f}, {SB_ENV_R, 1200},
            {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2, .18f},
            {SB_LFO1+1, .17f}, {SB_MOD2, SB_MOD_LFO1}, {SB_MOD2+1, SB_DEST_VOLUME}, {SB_MOD2+2, .04f}}),
        voiced("Satin Bloom", SB_PULSE, {9, 9, 11, 10}, {
            {SB_MODEL, 1}, {SB_MODE, SB_POLY}, {SB_VOLUME, .66f}, {SB_CUTOFF, 1020}, {SB_RESONANCE, 4},
            {A+SB_WIDTH, 1690}, {B+SB_WIDTH, 1980}, {C+SB_WIDTH, 2240},
            {SB_LFO1+1, .28f}, {SB_LFO2+1, .14f},
            {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+1, SB_DEST_PW1}, {SB_MOD1+2, .17f},
            {SB_MOD2, SB_MOD_LFO1}, {SB_MOD2+1, SB_DEST_PW2}, {SB_MOD2+2, -.20f},
            {SB_MOD3, SB_MOD_LFO1}, {SB_MOD3+1, SB_DEST_PW3}, {SB_MOD3+2, .16f},
            {SB_MOD4, SB_MOD_LFO2}, {SB_MOD4+2, .10f}}),
        voiced("Cloud Reed", SB_PULSE, {6, 8, 11, 8}, {
            {SB_MODE, SB_POLY}, {SB_VOLUME, .83f}, {SB_CUTOFF, 1290}, {SB_RESONANCE, 5}, {SB_BAND, 1},
            {A+SB_WIDTH, 920}, {B+SB_WIDTH, 1130}, {C+SB_WIDTH, 1020},
            {SB_LFO1+1, .31f}, {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+2, .10f},
            {SB_LFO2+1, 2.6f}, {SB_MOD2, SB_MOD_LFO2}, {SB_MOD2+1, SB_DEST_VOLUME}, {SB_MOD2+2, .05f}}),
        voiced("Opal Choir", SB_SAW, {9, 9, 11, 10}, {
            {SB_MODEL, 1}, {SB_MODE, SB_POLY}, {SB_VOLUME, .78f}, {SB_CUTOFF, 810}, {SB_RESONANCE, 5},
            {A+SB_FINE, -4}, {C+SB_FINE, 4},
            {SB_ENV_A, 360}, {SB_ENV_D, 980}, {SB_ENV_S, .53f}, {SB_ENV_R, 1080},
            {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2, .21f},
            {SB_LFO1+1, .18f}, {SB_MOD2, SB_MOD_LFO1}, {SB_MOD2+2, .06f}}),

        voiced("Petal Keys", SB_PULSE, {2, 6, 4, 7}, {
            {SB_MODEL, 1}, {SB_MODE, SB_POLY}, {SB_VOLUME, .84f}, {SB_CUTOFF, 1050}, {SB_RESONANCE, 4},
            {A+SB_WIDTH, 1310}, {B+SB_WIDTH, 1440}, {C+SB_WIDTH, 1380},
            {SB_ENV_A, 4}, {SB_ENV_D, 220}, {SB_ENV_S, .08f},
            {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2, .22f}}),
        voiced("Porcelain Bell", SB_TRI, {1, 7, 0, 8}, {
            {SB_MODEL, 1}, {SB_MODE, SB_MONO}, {SB_VOLUME, .91f}, {SB_CUTOFF, 1640}, {SB_RESONANCE, 3},
            {A+SB_RING, 1}, {B+SB_TUNE, 12}, {C+SB_TUNE, 19}, {C+SB_TRI, 0}}),
        voiced("Amber Dew", SB_SAW, {1, 8, 4, 6}, {
            {SB_MODE, SB_POLY}, {SB_VOLUME, .85f}, {SB_CUTOFF, 920}, {SB_RESONANCE, 7},
            {SB_ENV_A, 5}, {SB_ENV_D, 410}, {SB_ENV_S, .06f},
            {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2, .20f}}),
        voiced("Wren Harp", SB_TRI, {0, 7, 2, 8}, {
            {SB_MODEL, 1}, {SB_MODE, SB_POLY}, {SB_VOLUME, .90f}, {SB_CUTOFF, 1380},
            {SB_RESONANCE, 2}, {SB_BAND, 1},
            {SB_ENV_A, 2}, {SB_ENV_D, 170}, {SB_ENV_S, 0},
            {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2, .13f}}),

        voiced("Daybreak Lead", SB_TRI, {4, 6, 13, 7}, {
            {SB_MODEL, 1}, {SB_MODE, SB_LEGATO}, {SB_VOLUME, .78f}, {SB_CUTOFF, 1310}, {SB_RESONANCE, 3},
            {B+SB_TUNE, 12}, {C+SB_TUNE, -12}, {SB_LFO2+1, 5.1f},
            {SB_MOD1, SB_MOD_LFO2}, {SB_MOD1+1, SB_DEST_PITCH1}, {SB_MOD1+2, .012f},
            {SB_MOD2, SB_MOD_LFO2}, {SB_MOD2+1, SB_DEST_PITCH2}, {SB_MOD2+2, .009f},
            {SB_MOD3, SB_MOD_LFO2}, {SB_MOD3+1, SB_DEST_PITCH3}, {SB_MOD3+2, .012f}}),
        voiced("Ribbon Pulse", SB_PULSE, {4, 8, 11, 8}, {
            {SB_MODE, SB_LEGATO}, {SB_VOLUME, .76f}, {SB_CUTOFF, 1080}, {SB_RESONANCE, 6},
            {A+SB_WIDTH, 1170}, {B+SB_WIDTH, 1640}, {B+SB_FINE, 8},
            {C+SB_PULSE, 0}, {C+SB_TRI, 1}, {C+SB_TUNE, -12},
            {SB_LFO1+1, .54f}, {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+1, SB_DEST_PW1}, {SB_MOD1+2, .18f},
            {SB_MOD2, SB_MOD_LFO1}, {SB_MOD2+1, SB_DEST_PW2}, {SB_MOD2+2, -.11f}}),
        voiced("Velvet Fifth", SB_TRI, {6, 8, 12, 8}, {
            {SB_MODEL, 1}, {SB_MODE, SB_MONO}, {SB_VOLUME, .76f}, {SB_CUTOFF, 1000}, {SB_RESONANCE, 4},
            {B+SB_TRI, 0}, {B+SB_SAW, 1}, {B+SB_TUNE, 7}, {B+SB_FINE, 3}, {C+SB_TUNE, -12},
            {SB_LFO1+1, .38f}, {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+2, .09f}}),
        voiced("Honey Bass", SB_PULSE, {2, 7, 10, 6}, {
            {SB_MODE, SB_MONO}, {SB_VOLUME, .77f}, {SB_CUTOFF, 860}, {SB_RESONANCE, 6}, {A+SB_WIDTH, 1800},
            {B+SB_PULSE, 0}, {B+SB_TRI, 1}, {B+SB_TUNE, -12},
            {C+SB_PULSE, 0}, {C+SB_TRI, 1}, {C+SB_FINE, -7},
            {SB_ENV_A, 9}, {SB_ENV_D, 260}, {SB_ENV_S, .11f}, {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2, .16f}}),

        voiced("Lattice Rain", SB_TRI, {0, 5, 4, 6}, {
            {SB_MODEL, 1}, {SB_MODE, SB_MONO}, {SB_VOLUME, .83f}, {SB_CUTOFF, 1330}, {SB_RESONANCE, 3},
            {B+SB_TRI, 0}, {B+SB_PULSE, 1}, {B+SB_WIDTH, 1070}, {B+SB_TUNE, 12}, {C+SB_FINE, -6},
            {SB_ARP, SB_BOUNCE}, {SB_DIV, 5}, {SB_OCT, 2}, {SB_GATE, .57f},
            {SB_ENV_A, 4}, {SB_ENV_D, 97}, {SB_ENV_S, .04f}, {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2, .15f}}),
        voiced("Lantern Steps", SB_PULSE, {1, 5, 5, 7}, {
            {SB_MODE, SB_MONO}, {SB_VOLUME, .80f}, {SB_CUTOFF, 1050}, {SB_RESONANCE, 5},
            {A+SB_WIDTH, 1420}, {B+SB_PULSE, 0}, {B+SB_TRI, 1}, {B+SB_TUNE, 12},
            {C+SB_PULSE, 0}, {C+SB_TRI, 1},
            {SB_ARP, SB_UP}, {SB_DIV, 4}, {SB_OCT, 1}, {SB_GATE, .64f},
            {SB_LFO1+2, 1}, {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+2, .08f}}),
        voiced("Blue Major", SB_PULSE, {3, 8, 11, 8}, {
            {SB_MODEL, 1}, {SB_MODE, SB_MONO}, {SB_VOLUME, .67f}, {SB_CUTOFF, 1240}, {SB_RESONANCE, 4},
            {A+SB_WIDTH, 1520}, {B+SB_WIDTH, 2170}, {B+SB_FINE, 5},
            {C+SB_PULSE, 0}, {C+SB_TRI, 1},
            {SB_ARP, SB_CHORD}, {SB_STEP2, 4}, {SB_STEP3, 11}, {SB_CHIP_HZ, 58},
            {SB_LFO1+1, .33f}, {SB_MOD1, SB_MOD_LFO1}, {SB_MOD1+1, SB_DEST_PW2}, {SB_MOD1+2, .16f}}),
        voiced("Dusk Add Nine", SB_TRI, {5, 8, 12, 9}, {
            {SB_MODEL, 1}, {SB_MODE, SB_MONO}, {SB_VOLUME, .79f}, {SB_CUTOFF, 1060}, {SB_RESONANCE, 3},
            {B+SB_TRI, 0}, {B+SB_SAW, 1}, {B+SB_FINE, 3}, {C+SB_TUNE, -12},
            {SB_ARP, SB_CHORD}, {SB_STEP2, 3}, {SB_STEP3, 14}, {SB_CHIP_HZ, 42},
            {SB_ENV_A, 240}, {SB_ENV_D, 530}, {SB_ENV_S, .44f},
            {SB_MOD1, SB_MOD_ENV}, {SB_MOD1+2, .15f}})
    };
}

} // namespace sidboy
