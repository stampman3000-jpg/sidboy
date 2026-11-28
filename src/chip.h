// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SID_CLOCK_HZ = 985248 };
typedef enum { SID_RESID_FAST, SID_RESID_INTERPOLATE, SID_RESIDFP } SidBackend;
typedef struct SidChip SidChip;

SidChip *sid_chip_create(SidBackend backend, double sample_rate);
void sid_chip_destroy(SidChip *chip);
void sid_chip_reset(SidChip *chip);
void sid_chip_model(SidChip *chip, int model_8580);
void sid_chip_write(SidChip *chip, int reg, uint8_t value);
void sid_chip_render(SidChip *chip, int16_t *out, int frames);

#ifdef __cplusplus
}
#endif
