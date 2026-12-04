// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "chip.h"

#ifdef __cplusplus
extern "C" {
#endif

enum SidParam {
    SB_VOLUME, SB_MODEL, SB_MODE, SB_TICK,
    SB_CUTOFF, SB_RESONANCE, SB_LOW, SB_BAND, SB_HIGH, SB_ROUTE1, SB_ROUTE2, SB_ROUTE3,
    SB_VOICE1, SB_VOICE2 = SB_VOICE1 + 13, SB_VOICE3 = SB_VOICE2 + 13,
    SB_LFO1 = SB_VOICE3 + 13, SB_LFO2 = SB_LFO1 + 3,
    SB_ENV_A = SB_LFO2 + 3, SB_ENV_D, SB_ENV_S, SB_ENV_R,
    SB_MOD1, SB_MOD2 = SB_MOD1 + 3, SB_MOD3 = SB_MOD2 + 3, SB_MOD4 = SB_MOD3 + 3,
    SB_ARP = SB_MOD4 + 3, SB_DIV, SB_OCT, SB_GATE, SB_CHIP_HZ, SB_STEP2, SB_STEP3,
    SB_PLAY_FILTER, SB_PLAY_PW,
    SB_PLAY_ATTACK, SB_PLAY_DECAY, SB_PLAY_SUSTAIN, SB_PLAY_RELEASE,
    SB_PLAY_GRIT, SB_PLAY_DETUNE, SB_PLAY_PWM, SB_PLAY_LFO_FILT,
    SB_PLAY_VIBRATO, SB_PLAY_FILT_ENV,
    SB_PARAMS
};

enum SidVoiceParam {
    SB_TRI, SB_SAW, SB_PULSE, SB_NOISE, SB_WIDTH, SB_ATTACK, SB_DECAY, SB_SUSTAIN,
    SB_RELEASE, SB_RING, SB_SYNC, SB_TUNE, SB_FINE
};

typedef enum { SB_MONO, SB_LEGATO, SB_POLY } SidVoiceMode;
typedef enum { SB_FILTER_PATCH, SB_FILTER_LP, SB_FILTER_BP, SB_FILTER_HP } SidFilterMode;
typedef enum { SB_DIRECT, SB_UP, SB_DOWN, SB_BOUNCE, SB_RANDOM, SB_CHORD } SidSequence;
typedef enum { SB_MOD_OFF, SB_MOD_LFO1, SB_MOD_LFO2, SB_MOD_ENV } SidModSource;
typedef enum {
    SB_DEST_CUTOFF, SB_DEST_RES, SB_DEST_PW1, SB_DEST_PW2, SB_DEST_PW3,
    SB_DEST_PITCH1, SB_DEST_PITCH2, SB_DEST_PITCH3, SB_DEST_VOLUME, SB_DESTS
} SidModDest;

typedef struct {
    float minimum;
    float maximum;
} SidParamRange;

extern const SidParamRange sid_param_ranges[SB_PARAMS];

typedef struct SidSynth SidSynth;

void sid_defaults(float out[SB_PARAMS]);
SidSynth *sid_synth_create(double rate, SidBackend backend);
void sid_synth_destroy(SidSynth *synth);
void sid_synth_reset(SidSynth *synth);
void sid_synth_params(SidSynth *synth, const float params[SB_PARAMS]);
void sid_synth_tempo(SidSynth *synth, double bpm);
void sid_synth_midi(SidSynth *synth, uint8_t status, uint8_t data1, uint8_t data2);
void sid_synth_render(SidSynth *synth, float *left, float *right, int frames);

#ifdef __cplusplus
}
#endif
