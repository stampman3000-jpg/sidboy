// SPDX-License-Identifier: GPL-3.0-only
#include "synth.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int note;
    bool gate;
    bool retrigger;
    uint32_t age;
} Voice;

typedef struct {
    double phase;
    float random;
} Lfo;

enum EnvelopeStage { ENV_IDLE, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

struct SidSynth {
    SidChip *chip;
    double rate;
    double bpm;
    double tick_remaining;
    double arp_remaining;
    double gate_remaining;
    float params[SB_PARAMS];
    float frequencies[132];
    float mod[SB_DESTS];
    float pitch_bend;
    Voice voices[3];
    Lfo lfos[2];
    float envelope;
    float release_level;
    enum EnvelopeStage env_stage;
    uint8_t held[128];
    int held_count;
    int key_order[128];
    uint32_t arp_step;
    int model;
    uint32_t serial;
    uint32_t random;
    uint8_t registers[25];
    uint32_t register_valid;
    bool dirty;
    bool arp_gate_open;
    // Cached parameter/tempo derived values (updated on param/tempo change only).
    double tick_period;
    double mod_dt;
    double lfo_inc[2];
    float env_dt;
    float env_attack_step;
    float env_decay_step;
    float env_release_step;
    float voice_base_pw[3];
    float voice_fine_offset[3];
    uint8_t voice_reg4_base[3];
    uint8_t voice_reg5[3];
    uint8_t voice_reg6[3];
    uint8_t filter_routes;
    uint8_t filter_reg18;
};

static const double beat_lengths[] = {4, 2, 1, .5, 1.0/3.0, .25, 1.0/6.0, .125};
enum { BEAT_COUNT = sizeof(beat_lengths) / sizeof(beat_lengths[0]) };

#define VOICE_RANGES(base) \
    [(base) + SB_TRI] = {0, 1}, \
    [(base) + SB_SAW] = {0, 1}, \
    [(base) + SB_PULSE] = {0, 1}, \
    [(base) + SB_NOISE] = {0, 1}, \
    [(base) + SB_WIDTH] = {1, 4094}, \
    [(base) + SB_ATTACK] = {0, 15}, \
    [(base) + SB_DECAY] = {0, 15}, \
    [(base) + SB_SUSTAIN] = {0, 15}, \
    [(base) + SB_RELEASE] = {0, 15}, \
    [(base) + SB_RING] = {0, 1}, \
    [(base) + SB_SYNC] = {0, 1}, \
    [(base) + SB_TUNE] = {-24, 24}, \
    [(base) + SB_FINE] = {-50, 50}

#define LFO_RANGES(base) \
    [base] = {0, 3}, \
    [(base) + 1] = {.01f, 24}, \
    [(base) + 2] = {0, BEAT_COUNT}

#define MOD_RANGES(base) \
    [base] = {SB_MOD_OFF, SB_MOD_ENV}, \
    [(base) + 1] = {SB_DEST_CUTOFF, SB_DESTS - 1}, \
    [(base) + 2] = {-1, 1}

const SidParamRange sid_param_ranges[SB_PARAMS] = {
    [SB_VOLUME] = {0, 1},
    [SB_MODEL] = {0, 1},
    [SB_MODE] = {SB_MONO, SB_POLY},
    [SB_TICK] = {50, 1000},
    [SB_CUTOFF] = {0, 2047},
    [SB_RESONANCE] = {0, 15},
    [SB_LOW] = {0, 1},
    [SB_BAND] = {0, 1},
    [SB_HIGH] = {0, 1},
    [SB_ROUTE1] = {0, 1},
    [SB_ROUTE2] = {0, 1},
    [SB_ROUTE3] = {0, 1},
    VOICE_RANGES(SB_VOICE1),
    VOICE_RANGES(SB_VOICE2),
    VOICE_RANGES(SB_VOICE3),
    LFO_RANGES(SB_LFO1),
    LFO_RANGES(SB_LFO2),
    [SB_ENV_A] = {1, 3000},
    [SB_ENV_D] = {1, 3000},
    [SB_ENV_S] = {0, 1},
    [SB_ENV_R] = {1, 5000},
    MOD_RANGES(SB_MOD1),
    MOD_RANGES(SB_MOD2),
    MOD_RANGES(SB_MOD3),
    MOD_RANGES(SB_MOD4),
    [SB_ARP] = {SB_DIRECT, SB_CHORD},
    [SB_DIV] = {0, BEAT_COUNT - 1},
    [SB_OCT] = {1, 4},
    [SB_GATE] = {.05f, .95f},
    [SB_CHIP_HZ] = {10, 160},
    [SB_STEP2] = {-12, 24},
    [SB_STEP3] = {-12, 24},
    [SB_PLAY_FILTER] = {SB_FILTER_PATCH, SB_FILTER_HP},
    [SB_PLAY_PW] = {-100, 100},
    [SB_PLAY_ATTACK] = {-15, 15},
    [SB_PLAY_DECAY] = {-15, 15},
    [SB_PLAY_SUSTAIN] = {-15, 15},
    [SB_PLAY_RELEASE] = {-15, 15},
    [SB_PLAY_GRIT] = {0, 1},
    [SB_PLAY_DETUNE] = {0, 50},
    [SB_PLAY_PWM] = {0, 1},
    [SB_PLAY_LFO_FILT] = {0, 1},
    [SB_PLAY_VIBRATO] = {0, 1},
    [SB_PLAY_FILT_ENV] = {-1, 1},
};

#undef VOICE_RANGES
#undef LFO_RANGES
#undef MOD_RANGES

static inline float clamp(float v, float lo, float hi)
{
    if (!(v > lo)) return lo;
    return v < hi ? v : hi;
}
static inline int choice(const SidSynth *s, int p) { return (int)s->params[p]; }
static inline int rounded(const SidSynth *s, int p) { return (int)lroundf(s->params[p]); }
static inline int clamp_nibble(int v) { return v < 0 ? 0 : v > 15 ? 15 : v; }

static void apply_grit(int voice, float grit, int *waveform, int *sync, int *ring);

static void update_cached_rates(SidSynth *s)
{
    s->tick_period = s->rate / s->params[SB_TICK];
    s->mod_dt = 1.0 / s->params[SB_TICK];
    s->env_dt = (float)(1000 * s->mod_dt);
    s->env_attack_step = s->env_dt / s->params[SB_ENV_A];
    s->env_decay_step = s->env_dt * (1 - s->params[SB_ENV_S]) / s->params[SB_ENV_D];
    s->env_release_step = s->env_dt * s->release_level / s->params[SB_ENV_R];
    for (int i = 0; i < 2; ++i) {
        const int p = SB_LFO1 + 3*i;
        const int sync = choice(s, p+2);
        const double hz = sync ? s->bpm / (60 * beat_lengths[sync-1]) : s->params[p+1];
        s->lfo_inc[i] = hz * s->mod_dt;
    }
}

static void update_cached_params(SidSynth *s)
{
    static const float detune_sign[3] = {0.0f, -1.0f, 1.0f};
    const float pw_offset = 20.47f * s->params[SB_PLAY_PW];
    const float detune = s->params[SB_PLAY_DETUNE];
    const float grit = s->params[SB_PLAY_GRIT];
    const int atk_off = rounded(s, SB_PLAY_ATTACK);
    const int dec_off = rounded(s, SB_PLAY_DECAY);
    const int sus_off = rounded(s, SB_PLAY_SUSTAIN);
    const int rel_off = rounded(s, SB_PLAY_RELEASE);
    for (int i = 0; i < 3; ++i) {
        const int p = SB_VOICE1 + 13*i;
        s->voice_base_pw[i] = s->params[p+SB_WIDTH] + pw_offset;
        s->voice_fine_offset[i] = .01f * (s->params[p+SB_FINE] + detune_sign[i]*detune);
        int waveform = choice(s, p+SB_TRI)*0x10 | choice(s, p+SB_SAW)*0x20 |
                       choice(s, p+SB_PULSE)*0x40 | choice(s, p+SB_NOISE)*0x80;
        int sync = choice(s, p+SB_SYNC);
        int ring = choice(s, p+SB_RING);
        apply_grit(i, grit, &waveform, &sync, &ring);
        s->voice_reg4_base[i] = (uint8_t)(waveform | 2*sync | 4*ring);
        const int atk = clamp_nibble(choice(s, p+SB_ATTACK) + atk_off);
        const int dec = clamp_nibble(choice(s, p+SB_DECAY) + dec_off);
        const int sus = clamp_nibble(choice(s, p+SB_SUSTAIN) + sus_off);
        const int rel = clamp_nibble(choice(s, p+SB_RELEASE) + rel_off);
        s->voice_reg5[i] = (uint8_t)(16*atk + dec);
        s->voice_reg6[i] = (uint8_t)(16*sus + rel);
    }
    s->filter_routes = (uint8_t)(choice(s,SB_ROUTE1) | 2*choice(s,SB_ROUTE2) | 4*choice(s,SB_ROUTE3));
    const int fmode = choice(s, SB_PLAY_FILTER);
    const int filter = fmode == SB_FILTER_LP ? 16
                     : fmode == SB_FILTER_BP ? 32
                     : fmode == SB_FILTER_HP ? 64
                     : (16*choice(s,SB_LOW) | 32*choice(s,SB_BAND) | 64*choice(s,SB_HIGH));
    s->filter_reg18 = (uint8_t)(filter | 15);
    update_cached_rates(s);
}

void sid_defaults(float p[SB_PARAMS])
{
    memset(p, 0, SB_PARAMS * sizeof(*p));
    p[SB_VOLUME] = .75f;
    p[SB_MODE] = SB_MONO;
    p[SB_TICK] = 250;
    p[SB_CUTOFF] = 1450;
    p[SB_RESONANCE] = 4;
    p[SB_LOW] = p[SB_ROUTE1] = p[SB_ROUTE2] = p[SB_ROUTE3] = 1;
    for (int v = 0; v < 3; ++v) {
        float *voice = p + SB_VOICE1 + 13*v;
        voice[SB_WIDTH] = 2048;
        voice[SB_ATTACK] = 0;
        voice[SB_DECAY] = 3;
        voice[SB_SUSTAIN] = 11;
        voice[SB_RELEASE] = 4;
    }
    p[SB_VOICE1 + SB_SAW] = 1;
    p[SB_VOICE2 + SB_PULSE] = 1;
    p[SB_VOICE2 + SB_FINE] = -5;
    p[SB_VOICE3 + SB_TRI] = 1;
    p[SB_VOICE3 + SB_TUNE] = -12;
    p[SB_LFO1 + 1] = .75f;
    p[SB_LFO2 + 1] = 3.0f;
    p[SB_ENV_A] = 45;
    p[SB_ENV_D] = 240;
    p[SB_ENV_S] = .38f;
    p[SB_ENV_R] = 460;
    p[SB_DIV] = 5;
    p[SB_OCT] = 1;
    p[SB_GATE] = .68f;
    p[SB_CHIP_HZ] = 60;
    p[SB_STEP2] = 4;
    p[SB_STEP3] = 7;
}

static uint32_t random_next(SidSynth *s)
{
    uint32_t x = s->random;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return s->random = x;
}

static float random_bipolar(SidSynth *s)
{
    return (float)(random_next(s) >> 8) * (2.0f / 16777215.0f) - 1;
}

SidSynth *sid_synth_create(double rate, SidBackend backend)
{
    SidSynth *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->chip = sid_chip_create(backend, rate);
    if (!s->chip) {
        free(s);
        return NULL;
    }
    s->rate = rate;
    s->bpm = 120;
    for (int i = 0; i < 132; ++i)
        s->frequencies[i] = (float)(440.0 * (16777216.0 / (double)SID_CLOCK_HZ) * exp2((i-69)/12.0));
    sid_defaults(s->params);
    update_cached_params(s);
    sid_synth_reset(s);
    return s;
}

void sid_synth_destroy(SidSynth *s)
{
    if (!s) return;
    sid_chip_destroy(s->chip);
    free(s);
}

void sid_synth_reset(SidSynth *s)
{
    sid_chip_reset(s->chip);
    for (int i = 0; i < 3; ++i) s->voices[i] = (Voice){.note = -1};
    memset(s->held, 0, sizeof(s->held));
    memset(s->mod, 0, sizeof(s->mod));
    s->serial = 0;
    s->held_count = 0;
    s->tick_remaining = 0;
    s->arp_remaining = 0;
    s->gate_remaining = 0;
    s->arp_step = 0;
    s->arp_gate_open = false;
    s->model = -1;
    s->envelope = s->release_level = s->pitch_bend = 0;
    s->env_stage = ENV_IDLE;
    s->random = 0x687312e9;
    for (int i = 0; i < 2; ++i) s->lfos[i] = (Lfo){.random = random_bipolar(s)};
    s->register_valid = 0;
    s->dirty = true;
}

static void write_register(SidSynth *s, int reg, uint8_t value)
{
    const uint32_t bit = 1u << reg;
    if ((s->register_valid & bit) && s->registers[reg] == value) return;
    s->registers[reg] = value;
    s->register_valid |= bit;
    sid_chip_write(s->chip, reg, value);
}

static void gate_voice(SidSynth *s, int v, int note, bool legato)
{
    Voice *voice = &s->voices[v];
    const bool active = voice->gate || voice->retrigger;
    voice->note = note;
    voice->age = ++s->serial;
    if (!active) voice->gate = true;
    else if (!legato) {
        voice->gate = false;
        voice->retrigger = true;
    }
    s->dirty = true;
}

static void release_voice(SidSynth *s, int v)
{
    if (s->voices[v].gate || s->voices[v].retrigger) s->dirty = true;
    s->voices[v].gate = false;
    s->voices[v].retrigger = false;
}

static void release_all(SidSynth *s)
{
    for (int v = 0; v < 3; ++v) release_voice(s, v);
}

static void envelope_start(SidSynth *s)
{
    s->env_stage = ENV_ATTACK;
    s->envelope = 0;
    s->dirty = true;
}

static void envelope_release(SidSynth *s)
{
    s->release_level = s->envelope;
    s->env_release_step = s->env_dt * s->release_level / s->params[SB_ENV_R];
    s->env_stage = ENV_RELEASE;
}

static int poly_voice(const SidSynth *s, int note)
{
    for (int i = 0; i < 3; ++i) {
        const Voice *v = &s->voices[i];
        if ((v->gate || v->retrigger) && v->note == note) return i;
    }
    int oldest = 0;
    for (int i = 1; i < 3; ++i) {
        const Voice *v = &s->voices[i];
        const Voice *best = &s->voices[oldest];
        const bool active = v->gate || v->retrigger;
        const bool best_active = best->gate || best->retrigger;
        if (active != best_active ? !active : v->age < best->age) oldest = i;
    }
    return oldest;
}

static void mono_note(SidSynth *s, int note, bool legato)
{
    for (int i = 0; i < 3; ++i) gate_voice(s, i, note, legato);
}

static void restart_pattern(SidSynth *s)
{
    s->arp_step = 0;
    s->arp_remaining = 0;
    s->gate_remaining = 0;
    s->arp_gate_open = false;
}

void sid_synth_params(SidSynth *s, const float p[SB_PARAMS])
{
    const int previous_mode = choice(s, SB_MODE);
    const int previous_arp = choice(s, SB_ARP);
    const float previous_tick = s->params[SB_TICK];
    for (int i = 0; i < SB_PARAMS; ++i) {
        const SidParamRange range = sid_param_ranges[i];
        s->params[i] = clamp(p[i], range.minimum, range.maximum);
    }

    const int mode = choice(s, SB_MODE);
    const int arp = choice(s, SB_ARP);
    if (mode != previous_mode || arp != previous_arp) {
        release_all(s);
        restart_pattern(s);
        if (arp == SB_DIRECT && s->held_count > 0) {
            if (mode == SB_POLY) {
                const int start = s->held_count > 3 ? s->held_count - 3 : 0;
                for (int i = start; i < s->held_count; ++i)
                    gate_voice(s, i - start, s->key_order[i], false);
            } else {
                mono_note(s, s->key_order[s->held_count-1], false);
            }
        }
    }
    if (s->params[SB_TICK] != previous_tick) s->tick_remaining = 0;
    update_cached_params(s);
    s->dirty = true;
}

void sid_synth_tempo(SidSynth *s, double bpm)
{
    if (!isfinite(bpm) || bpm < 20 || bpm > 400 || bpm == s->bpm) return;
    if (choice(s, SB_ARP) != SB_CHORD) {
        s->arp_remaining *= s->bpm / bpm;
        s->gate_remaining *= s->bpm / bpm;
    }
    s->bpm = bpm;
    update_cached_rates(s);
}

static void remove_note_from_order(SidSynth *s, int note)
{
    for (int i = 0; i < s->held_count; ++i) {
        if (s->key_order[i] != note) continue;
        --s->held_count;
        memmove(&s->key_order[i], &s->key_order[i+1], (s->held_count-i)*sizeof(int));
        return;
    }
}

static void note_on(SidSynth *s, int note)
{
    const bool first = s->held_count == 0;
    if (s->held[note]) remove_note_from_order(s, note);
    s->held[note] = 1;
    s->key_order[s->held_count++] = note;
    const int seq = choice(s, SB_ARP);
    const int mode = choice(s, SB_MODE);
    if (first || (seq == SB_DIRECT && mode != SB_LEGATO)) envelope_start(s);
    if (seq != SB_DIRECT) {
        if (first) restart_pattern(s);
    } else if (mode == SB_POLY) {
        gate_voice(s, poly_voice(s, note), note, false);
    } else {
        mono_note(s, note, mode == SB_LEGATO && !first);
    }
}

static void note_off(SidSynth *s, int note)
{
    if (!s->held[note]) return;
    const bool last = s->key_order[s->held_count-1] == note;
    const int mode = choice(s, SB_MODE);
    s->held[note] = 0;
    remove_note_from_order(s, note);
    if (s->held_count == 0) {
        release_all(s);
        envelope_release(s);
    } else if (choice(s, SB_ARP) == SB_DIRECT) {
        if (mode == SB_POLY) {
            for (int i = 0; i < 3; ++i)
                if (s->voices[i].note == note) release_voice(s, i);
        } else if (last) {
            mono_note(s, s->key_order[s->held_count-1], mode == SB_LEGATO);
        }
    }
}

void sid_synth_midi(SidSynth *s, uint8_t status, uint8_t a, uint8_t b)
{
    a &= 127;
    b &= 127;
    switch (status & 0xf0) {
        case 0x80: note_off(s, a); break;
        case 0x90:
            if (b) note_on(s, a);
            else note_off(s, a);
            break;
        case 0xb0:
            if (a == 120 || a == 123) {
                memset(s->held, 0, sizeof(s->held));
                s->held_count = 0;
                release_all(s);
                envelope_release(s);
            }
            break;
        case 0xe0:
            s->pitch_bend = ((a + 128*b) - 8192) * (2.0f/8192.0f);
            s->dirty = true;
            break;
    }
}

static void tick_envelope(SidSynth *s)
{
    switch (s->env_stage) {
        case ENV_IDLE: break;
        case ENV_ATTACK:
            s->envelope += s->env_attack_step;
            if (s->envelope >= 1) {
                s->envelope = 1;
                s->env_stage = ENV_DECAY;
            }
            break;
        case ENV_DECAY:
            s->envelope -= s->env_decay_step;
            if (s->envelope <= s->params[SB_ENV_S]) {
                s->envelope = s->params[SB_ENV_S];
                s->env_stage = ENV_SUSTAIN;
            }
            break;
        case ENV_SUSTAIN:
            s->envelope = s->params[SB_ENV_S];
            break;
        case ENV_RELEASE:
            s->envelope -= s->env_release_step;
            if (s->envelope <= 0) {
                s->envelope = 0;
                s->env_stage = ENV_IDLE;
            }
            break;
    }
}

static float tick_lfo(SidSynth *s, int i)
{
    Lfo *lfo = &s->lfos[i];
    const int p = SB_LFO1 + 3*i;
    lfo->phase += s->lfo_inc[i];
    if (lfo->phase >= 1) {
        lfo->phase -= (lfo->phase >= 2.0) ? floor(lfo->phase) : 1.0;
        lfo->random = random_bipolar(s);
    }
    const float phase = (float)lfo->phase;
    switch (choice(s, p)) {
        case 1: return 2*phase - 1;
        case 2: return phase < .5f ? 1 : -1;
        case 3: return lfo->random;
        default: return 1 - 4*fabsf(phase - .5f);
    }
}

static void mod_tick(SidSynth *s)
{
    tick_envelope(s);
    const float source[] = {0, tick_lfo(s, 0), tick_lfo(s, 1), s->envelope};
    float next_mod[SB_DESTS];
    memset(next_mod, 0, sizeof(next_mod));
    for (int p = SB_MOD1; p <= SB_MOD4; p += 3)
        next_mod[choice(s, p+1)] += source[choice(s, p)] * s->params[p+2];
    const float pwm = source[1] * (0.85f * s->params[SB_PLAY_PWM]);
    if (pwm != 0.0f) {
        next_mod[SB_DEST_PW1] += pwm;
        next_mod[SB_DEST_PW2] += pwm;
        next_mod[SB_DEST_PW3] += pwm;
    }
    const float lfo_filt = source[1] * (0.5f * s->params[SB_PLAY_LFO_FILT]);
    if (lfo_filt != 0.0f) next_mod[SB_DEST_CUTOFF] += lfo_filt;
    const float vib = source[2] * (s->params[SB_PLAY_VIBRATO] * (2.0f / 12.0f));
    if (vib != 0.0f) {
        next_mod[SB_DEST_PITCH1] += vib;
        next_mod[SB_DEST_PITCH2] += vib;
        next_mod[SB_DEST_PITCH3] += vib;
    }
    const float filt_env = source[3] * s->params[SB_PLAY_FILT_ENV];
    if (filt_env != 0.0f) next_mod[SB_DEST_CUTOFF] += filt_env;
    if (memcmp(s->mod, next_mod, sizeof(next_mod)) != 0) {
        memcpy(s->mod, next_mod, sizeof(next_mod));
        s->dirty = true;
    }
}

static int arpeggio_note(SidSynth *s, int seq)
{
    const int count = s->held_count;
    const int total = count * choice(s, SB_OCT);
    int index = s->arp_step++ % total;
    if (seq == SB_RANDOM) index = (int)(random_next(s) % (unsigned)total);
    if (seq == SB_DOWN) index = total - 1 - index;
    if (seq == SB_BOUNCE && total > 1) {
        const int length = 2*total - 2;
        index = (s->arp_step-1) % length;
        if (index >= total) index = length - index;
    }
    int ordinal = index % count;
    for (int note = 0; note < 128; ++note) {
        if (s->held[note] && ordinal-- == 0) return note + 12*(index/count);
    }
    return 0;
}

static void sequence_step(SidSynth *s, int seq)
{
    if (seq == SB_CHORD) {
        const int step = s->arp_step++ % 3;
        int note = s->key_order[s->held_count-1];
        if (step) note += choice(s, step == 1 ? SB_STEP2 : SB_STEP3);
        mono_note(s, note, true);
        s->arp_remaining += s->rate / s->params[SB_CHIP_HZ];
        return;
    }
    const int voice = s->arp_step % 3;
    const int note = arpeggio_note(s, seq);
    if (choice(s, SB_MODE) == SB_POLY) gate_voice(s, voice, note, false);
    else mono_note(s, note, false);
    envelope_start(s);
    const double period = s->rate * 60.0 / s->bpm * beat_lengths[choice(s, SB_DIV)];
    s->arp_remaining += period;
    s->gate_remaining = period * s->params[SB_GATE];
    s->arp_gate_open = true;
}

static void apply_grit(int voice, float grit, int *waveform, int *sync, int *ring)
{
    if (grit <= 0.0f || *waveform == 0 || *waveform == 0x80) return;
    const int w = *waveform;
    if (voice == 0) {
        *waveform |= (w & 0x20) ? ((w & 0x40) ? 0x10 : 0x40) : 0x20;
        if (grit >= 0.50f) { *ring = 1; *waveform |= 0x10; }
        if (grit >= 0.75f) *sync = 1;
    } else if (voice == 1) {
        if (grit >= 0.25f) {
            *waveform |= (w & 0x40) ? ((w & 0x20) ? 0x10 : 0x20) : 0x40;
            *sync = 1;
        }
        if (grit >= 0.75f) { *ring = 1; *waveform |= 0x10; }
    } else {
        if (grit >= 0.50f) *waveform |= (w & 0x20) ? 0x40 : 0x20;
        if (grit >= 0.75f) { *sync = 1; *ring = 1; *waveform |= 0x10; }
    }
}

static void apply_registers(SidSynth *s)
{
    const int model = choice(s, SB_MODEL);
    if (model != s->model) {
        sid_chip_model(s->chip, model);
        s->model = model;
    }
    for (int i = 0; i < 3; ++i) {
        const Voice *v = &s->voices[i];
        const int p = SB_VOICE1 + 13*i;
        const int addr = 7*i;
        const int pw = (int)clamp(s->voice_base_pw[i] + 2047*s->mod[SB_DEST_PW1+i], 0, 4095);
        const float pitch = clamp(v->note + s->params[p+SB_TUNE]
                                  + s->voice_fine_offset[i]
                                  + s->pitch_bend + 12*s->mod[SB_DEST_PITCH1+i], 0, 130);
        const int octave_note = (int)pitch;
        const float lo = s->frequencies[octave_note];
        const float hi = s->frequencies[octave_note+1];
        const unsigned freq = v->note < 0 ? 0 : (unsigned)clamp(lo+(hi-lo)*(pitch-octave_note), 0, 65535);
        write_register(s, addr, freq & 255);
        write_register(s, addr+1, freq >> 8);
        write_register(s, addr+2, pw & 255);
        write_register(s, addr+3, pw >> 8);
        write_register(s, addr+5, s->voice_reg5[i]);
        write_register(s, addr+6, s->voice_reg6[i]);
        write_register(s, addr+4, s->voice_reg4_base[i] | (v->gate ? 1 : 0));
    }
    const int cutoff = (int)clamp(s->params[SB_CUTOFF]+2047*s->mod[SB_DEST_CUTOFF], 0, 2047);
    const int resonance = (int)clamp(s->params[SB_RESONANCE]+15*s->mod[SB_DEST_RES], 0, 15);
    write_register(s, 0x15, cutoff & 7);
    write_register(s, 0x16, cutoff >> 3);
    write_register(s, 0x17, (uint8_t)(16*resonance | s->filter_routes));
    write_register(s, 0x18, s->filter_reg18);
    s->dirty = false;
}

static inline int frames_until(double remain)
{
    if (remain <= 0.0) return 1;
    const int whole = (int)remain;
    return (double)whole < remain ? whole + 1 : whole;
}

void sid_synth_render(SidSynth *s, float *left, float *right, int frames)
{
    const int seq = choice(s, SB_ARP);
    const bool running = seq != SB_DIRECT && s->held_count != 0;
    int16_t pcm[256];
    while (frames > 0) {
        if (running && s->arp_gate_open && s->gate_remaining <= 0) {
            release_all(s);
            s->arp_gate_open = false;
        }
        if (running && s->arp_remaining <= 0) sequence_step(s, seq);
        if (s->tick_remaining <= 0) {
            mod_tick(s);
            s->tick_remaining += s->tick_period;
        }
        const bool retrigger = s->voices[0].retrigger || s->voices[1].retrigger || s->voices[2].retrigger;
        int n = frames_until(s->tick_remaining);
        if (running) {
            const int arp = frames_until(s->arp_remaining);
            if (arp < n) n = arp;
            if (s->arp_gate_open) {
                const int gate = frames_until(s->gate_remaining);
                if (gate < n) n = gate;
            }
        }
        if (retrigger) n = 1;
        if (n > frames) n = frames;
        if (n > 256) n = 256;
        if (s->dirty) apply_registers(s);
        sid_chip_render(s->chip, pcm, n);
        const float gain = clamp(s->params[SB_VOLUME] + s->mod[SB_DEST_VOLUME], 0, 1)
                         * (.85f/32768.0f);
        if (left && right) {
            for (int i = 0; i < n; ++i) {
                const float sample = pcm[i]*gain;
                left[i] = sample;
                right[i] = sample;
            }
            left += n;
            right += n;
        } else if (left) {
            for (int i = 0; i < n; ++i) left[i] = pcm[i]*gain;
            left += n;
        } else if (right) {
            for (int i = 0; i < n; ++i) right[i] = pcm[i]*gain;
            right += n;
        }
        frames -= n;
        s->tick_remaining -= n;
        if (running) {
            s->arp_remaining -= n;
            if (s->arp_gate_open) s->gate_remaining -= n;
        }
        if (retrigger) {
            for (int i = 0; i < 3; ++i) {
                if (!s->voices[i].retrigger) continue;
                s->voices[i].gate = true;
                s->voices[i].retrigger = false;
            }
            s->dirty = true;
        }
    }
}
