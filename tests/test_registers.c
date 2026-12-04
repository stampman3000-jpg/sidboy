// SPDX-License-Identifier: GPL-3.0-only
#include "synth.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The fake chip observes the C engine's register timing with no analog tail.
struct SidChip {
    uint8_t reg[25];
    int model;
    int frames;
    int rising[3];
};

static SidChip chip;
SidChip *sid_chip_create(SidBackend backend, double rate) { (void)backend; (void)rate; return &chip; }
void sid_chip_destroy(SidChip *c) { (void)c; }
void sid_chip_reset(SidChip *c) { memset(c, 0, sizeof(*c)); }
void sid_chip_model(SidChip *c, int model) { c->model = model; }
void sid_chip_write(SidChip *c, int reg, uint8_t value)
{
    if (reg < 21 && reg % 7 == 4 && (value & 1) && !(c->reg[reg] & 1))
        ++c->rising[reg/7];
    c->reg[reg] = value;
}
void sid_chip_render(SidChip *c, int16_t *pcm, int frames)
{
    c->frames += frames;
    memset(pcm, 0, frames*sizeof(*pcm));
}

static void check(int condition, const char *failure)
{
    if (condition) return;
    fprintf(stderr, "%s\n", failure);
    exit(1);
}

static int gate(int voice) { return chip.reg[7*voice + 4] & 1; }
static int cutoff(void) { return (chip.reg[0x16] << 3) | chip.reg[0x15]; }
static int frequency(int voice) { return chip.reg[voice*7] | (chip.reg[voice*7+1] << 8); }
static int expected_pitch(int note)
{
    return (int)(440.0 * exp2((note-69)/12.0) * 16777216.0 / (double)SID_CLOCK_HZ);
}

static void expect_note(int voice, int note)
{
    check(abs(frequency(voice)-expected_pitch(note)) < 2, "incorrect pitch register");
}

int main(void)
{
    float params[SB_PARAMS];
    sid_defaults(params);
    SidSynth *synth = sid_synth_create(8000, SID_RESID_FAST);
    check(synth != NULL, "engine creation");
    params[SB_MODEL] = 1;
    params[SB_MODE] = SB_POLY;
    params[SB_VOICE1 + SB_TRI] = params[SB_VOICE1 + SB_PULSE] = 1;
    params[SB_VOICE1 + SB_SYNC] = params[SB_VOICE1 + SB_RING] = 1;
    params[SB_LOW] = params[SB_HIGH] = 1;
    params[SB_ROUTE2] = 0;
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_midi(synth, 0x90, 64, 100);
    sid_synth_midi(synth, 0x90, 67, 100);
    sid_synth_render(synth, NULL, NULL, 1);
    check(gate(0) && gate(1) && gate(2), "poly did not gate all voices");
    check(chip.model && chip.reg[4] == 0x77, "8580 or combined waveform/ring/sync missing");
    check(chip.reg[0x17] == 0x45 && chip.reg[0x18] == 0x5f, "filter mode or routing missing");
    expect_note(0, 60);
    sid_synth_midi(synth, 0x80, 64, 0);
    sid_synth_render(synth, NULL, NULL, 1);
    check(gate(0) && !gate(1) && gate(2), "poly note off affected another voice");

    sid_synth_reset(synth);
    sid_defaults(params);
    params[SB_MODE] = SB_LEGATO;
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_render(synth, NULL, NULL, 1);
    sid_synth_midi(synth, 0x90, 64, 100);
    sid_synth_render(synth, NULL, NULL, 1);
    expect_note(0, 64);
    check(chip.rising[0] == 1, "legato retriggered");
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_render(synth, NULL, NULL, 1);
    expect_note(0, 60);
    sid_synth_midi(synth, 0x80, 60, 0);
    sid_synth_render(synth, NULL, NULL, 1);
    expect_note(0, 64);
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_midi(synth, 0x90, 64, 100);
    sid_synth_render(synth, NULL, NULL, 1);
    sid_synth_midi(synth, 0x80, 64, 0);
    sid_synth_render(synth, NULL, NULL, 1);
    expect_note(0, 60);
    check(chip.rising[0] == 1, "legato fallback retriggered");

    sid_synth_reset(synth);
    params[SB_ARP] = SB_BOUNCE;
    params[SB_OCT] = 2;
    params[SB_DIV] = 5;
    sid_synth_tempo(synth, 60);
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 67, 100);
    sid_synth_midi(synth, 0x90, 60, 100);
    const int sequence[] = {60, 67, 72, 79, 72, 67, 60};
    for (unsigned i = 0; i < sizeof(sequence)/sizeof(sequence[0]); ++i) {
        sid_synth_render(synth, NULL, NULL, 1);
        expect_note(0, sequence[i]);
        check(gate(0), "synced arp did not start at the expected sample");
        sid_synth_render(synth, NULL, NULL, 1999);
        check(!gate(0), "arp gate didn't close");
    }

    sid_synth_reset(synth);
    params[SB_ARP] = SB_CHORD;
    params[SB_CHIP_HZ] = 80;
    params[SB_STEP2] = 3;
    params[SB_STEP3] = 7;
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 60, 100);
    for (int step = 0; step < 3; ++step) {
        sid_synth_render(synth, NULL, NULL, 100);
        expect_note(0, step == 0 ? 60 : step == 1 ? 63 : 67);
    }
    check(chip.rising[0] == 1, "chip chord retriggered between intervals");

    sid_synth_reset(synth);
    sid_defaults(params);
    params[SB_TICK] = 50;
    params[SB_ENV_A] = 40;
    params[SB_MOD1] = SB_MOD_ENV;
    params[SB_MOD1+2] = .25f;
    params[SB_MOD2] = SB_MOD_LFO1;
    params[SB_MOD2+1] = SB_DEST_PW1;
    params[SB_MOD2+2] = .5f;
    sid_synth_params(synth, params);
    sid_synth_render(synth, NULL, NULL, 160);
    check(cutoff() == 1450, "idle envelope changed cutoff");
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_render(synth, NULL, NULL, 160);
    const int first_cutoff = cutoff();
    const int first_width = chip.reg[2] | (chip.reg[3] << 8);
    sid_synth_render(synth, NULL, NULL, 160);
    check(first_cutoff > 1450 && cutoff() > first_cutoff, "software envelope did not advance at control rate");
    check((chip.reg[2] | (chip.reg[3] << 8)) != first_width, "LFO didn't reach pulse width");
    sid_synth_midi(synth, 0xb0, 123, 0);
    sid_synth_render(synth, NULL, NULL, 1);
    check(!gate(0) && !gate(1) && !gate(2), "all notes off left a gate open");

    sid_synth_reset(synth);
    sid_defaults(params);
    params[SB_MODE] = SB_POLY;
    params[SB_ARP] = SB_UP;
    params[SB_VOICE2 + SB_FINE] = 0;
    params[SB_VOICE3 + SB_TUNE] = 0;
    sid_synth_tempo(synth, 60);
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 67, 100);
    sid_synth_midi(synth, 0x90, 60, 100);
    for (int step = 0; step < 4; ++step) {
        const int voice = step % 3;
        sid_synth_render(synth, NULL, NULL, 1);
        for (int v = 0; v < 3; ++v)
            check(gate(v) == (v == voice), "poly pattern gated the wrong voice");
        expect_note(voice, step % 2 == 0 ? 60 : 67);
        sid_synth_render(synth, NULL, NULL, 1999);
    }
    sid_synth_midi(synth, 0xb0, 123, 0);
    sid_synth_midi(synth, 0x90, 64, 100);
    sid_synth_render(synth, NULL, NULL, 1);
    check(gate(0) && !gate(1) && !gate(2), "poly pattern did not restart on voice one");
    expect_note(0, 64);

    sid_synth_reset(synth);
    sid_defaults(params);
    params[SB_ARP] = SB_UP;
    params[SB_OCT] = 0;
    params[SB_TICK] = 0;
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_render(synth, NULL, NULL, 2001);
    check(chip.rising[0] == 2, "zero octaves or control rate stopped the pattern");
    expect_note(0, 60);

    sid_synth_midi(synth, 0xb0, 123, 0);
    params[SB_ARP] = SB_CHORD;
    params[SB_CHIP_HZ] = 0;
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_render(synth, NULL, NULL, 800);
    expect_note(0, 60);
    sid_synth_render(synth, NULL, NULL, 1);
    expect_note(0, 64);

    // Play page neutral defaults and global macro / offset checks
    sid_synth_reset(synth);
    sid_defaults(params);
    for (int p = SB_PLAY_FILTER; p < SB_PARAMS; ++p)
        check(params[p] == 0.0f, "new Play parameter default is not neutral zero");

    // Baseline patch with distinct per-voice ADSR, PW, filter combo (LP+HP), noise V2, muted carrier V3
    params[SB_LOW] = params[SB_HIGH] = 1;
    params[SB_BAND] = 0;
    params[SB_VOICE1 + SB_SAW] = 1;
    params[SB_VOICE1 + SB_WIDTH] = 1500;
    params[SB_VOICE1 + SB_ATTACK] = 2; params[SB_VOICE1 + SB_DECAY] = 4;
    params[SB_VOICE1 + SB_SUSTAIN] = 10; params[SB_VOICE1 + SB_RELEASE] = 5;
    params[SB_VOICE2 + SB_PULSE] = 0; params[SB_VOICE2 + SB_NOISE] = 1;
    params[SB_VOICE2 + SB_WIDTH] = 2200;
    params[SB_VOICE2 + SB_ATTACK] = 14; params[SB_VOICE2 + SB_DECAY] = 1;
    params[SB_VOICE2 + SB_SUSTAIN] = 3; params[SB_VOICE2 + SB_RELEASE] = 13;
    params[SB_VOICE2 + SB_FINE] = 0;
    params[SB_VOICE3 + SB_TRI] = 0; // muted carrier
    params[SB_VOICE3 + SB_TUNE] = 0;
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_render(synth, NULL, NULL, 1);
    uint8_t baseline[25];
    memcpy(baseline, chip.reg, sizeof(baseline));
    check(baseline[0x18] == 0x5f, "Patch filter mode did not preserve LP+HP");
    check(baseline[5] == 0x24 && baseline[6] == 0xa5, "V1 baseline ADSR mismatch");
    check(baseline[12] == 0xe1 && baseline[13] == 0x3d, "V2 baseline ADSR mismatch");

    // Filter Mode override: LP, BP, HP, and back to Patch
    params[SB_PLAY_FILTER] = SB_FILTER_LP; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check(chip.reg[0x18] == 0x1f, "Filter Mode LP failed");
    params[SB_PLAY_FILTER] = SB_FILTER_BP; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check(chip.reg[0x18] == 0x2f, "Filter Mode BP failed");
    params[SB_PLAY_FILTER] = SB_FILTER_HP; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check(chip.reg[0x18] == 0x4f, "Filter Mode HP failed");
    params[SB_PLAY_FILTER] = SB_FILTER_PATCH; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check(chip.reg[0x18] == baseline[0x18], "Filter Mode Patch did not restore patch filter");

    // Global PW offset shifts all voices and restores cleanly at 0
    params[SB_PLAY_PW] = 25; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check((chip.reg[2] | (chip.reg[3] << 8)) > 1500, "PW offset did not raise V1 PW");
    check((chip.reg[9] | (chip.reg[10] << 8)) > 2200, "PW offset did not raise V2 PW");
    params[SB_PLAY_PW] = 0; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check((chip.reg[2] | (chip.reg[3] << 8)) == 1500, "PW offset 0 did not restore V1 PW");

    // Global ADSR offsets apply per-voice with clamping without overwriting per-voice values
    params[SB_PLAY_ATTACK] = 3; params[SB_PLAY_DECAY] = -2;
    params[SB_PLAY_SUSTAIN] = -4; params[SB_PLAY_RELEASE] = 4;
    sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check(chip.reg[5] == 0x52 && chip.reg[6] == 0x69, "Global ADSR offset failed on V1");
    check(chip.reg[12] == 0xf0 && chip.reg[13] == 0x0f, "Global ADSR clamping failed on V2");
    params[SB_PLAY_ATTACK] = params[SB_PLAY_DECAY] = params[SB_PLAY_SUSTAIN] = params[SB_PLAY_RELEASE] = 0;
    sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check(chip.reg[5] == baseline[5] && chip.reg[6] == baseline[6], "Global ADSR 0 did not restore V1");
    check(chip.reg[12] == baseline[12] && chip.reg[13] == baseline[13], "Global ADSR 0 did not restore V2");

    // Grit macro: progressive wave blend, sync & ring on pitched voices; noise & muted voices untouched
    params[SB_PLAY_GRIT] = 0.85f; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check((chip.reg[4] & 0x76) == 0x76, "High Grit did not engage blend + ring + sync on V1");
    check((chip.reg[11] & 0xf0) == 0x80, "Grit corrupted pure noise V2 waveform");
    check((chip.reg[18] & 0xf0) == 0x00, "Grit unmuted silent carrier V3");
    params[SB_PLAY_GRIT] = 0.0f; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check(chip.reg[4] == baseline[4] && chip.reg[11] == baseline[11] && chip.reg[18] == baseline[18],
          "Grit 0 did not restore saved voice control registers");

    // Detune spread: V1 anchored, V2 down, V3 up
    const int base_f0 = frequency(0), base_f1 = frequency(1), base_f2 = frequency(2);
    params[SB_PLAY_DETUNE] = 30; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check(frequency(0) == base_f0, "Detune shifted V1 anchor pitch");
    check(frequency(1) < base_f1 && frequency(2) > base_f2, "Detune did not spread V2 down and V3 up");
    params[SB_PLAY_DETUNE] = 0; sid_synth_params(synth, params); sid_synth_render(synth, NULL, NULL, 1);
    check(frequency(1) == base_f1 && frequency(2) == base_f2, "Detune 0 did not restore pitch");

    // Play mod macros: PWM Depth, LFO->Filter, Vibrato, Filter Env
    sid_synth_reset(synth);
    sid_defaults(params);
    params[SB_TICK] = 50;
    params[SB_LFO1 + 1] = 4.0f;
    params[SB_LFO2 + 1] = 5.0f;
    params[SB_PLAY_PWM] = 0.5f;
    params[SB_PLAY_LFO_FILT] = 0.5f;
    params[SB_PLAY_VIBRATO] = 0.5f;
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_render(synth, NULL, NULL, 160);
    const int pw_a = chip.reg[2] | (chip.reg[3] << 8);
    const int cut_a = cutoff();
    const int freq_a = frequency(0);
    sid_synth_render(synth, NULL, NULL, 480);
    check((chip.reg[2] | (chip.reg[3] << 8)) != pw_a, "Play PWM Depth did not modulate PW");
    check(cutoff() != cut_a, "Play LFO->Filter did not modulate cutoff");
    check(frequency(0) != freq_a, "Play Vibrato did not modulate pitch");

    sid_synth_reset(synth);
    sid_defaults(params);
    params[SB_TICK] = 50;
    params[SB_ENV_A] = 40;
    params[SB_PLAY_FILT_ENV] = -0.3f;
    sid_synth_params(synth, params);
    sid_synth_midi(synth, 0x90, 60, 100);
    sid_synth_render(synth, NULL, NULL, 320);
    check(cutoff() < 1450, "Negative Play Filter Env did not pull cutoff down");

    sid_synth_destroy(synth);
    puts("Register checks passed for voices, waveforms, filter, patterns, chip chord, matrix, Play macros and parameter limits");
}
