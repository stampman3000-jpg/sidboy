// SPDX-License-Identifier: GPL-3.0-only
#include "chip.h"

#include "../vendor/resid/sid.h"
#include "residfp/residfp.h"

#include <algorithm>
#include <cmath>
#include <memory>

struct SidChip {
    std::unique_ptr<reSID::SID> classic;
    std::unique_ptr<reSIDfp::residfp> precise;
    double cycles_per_sample;
    bool fast_8580_pipeline = false;
    bool fast = false;
};

SidChip *sid_chip_create(SidBackend backend, double sample_rate)
{
    if (!std::isfinite(sample_rate) || sample_rate < 8000 || sample_rate > 192000)
        return nullptr;
    try {
        auto chip = std::make_unique<SidChip>();
        chip->cycles_per_sample = double(SID_CLOCK_HZ) / sample_rate;
        if (backend == SID_RESIDFP) {
            chip->precise = std::make_unique<reSIDfp::residfp>();
            chip->precise->setChipModel(reSIDfp::MOS6581);
            if (!chip->precise->setSamplingParameters(SID_CLOCK_HZ, reSIDfp::DECIMATE, sample_rate))
                return nullptr;
        } else {
            chip->classic = std::make_unique<reSID::SID>();
            chip->classic->set_chip_model(reSID::MOS6581);
            chip->fast = backend == SID_RESID_FAST;
            const auto mode = chip->fast ? reSID::SAMPLE_FAST : reSID::SAMPLE_INTERPOLATE;
            if (!chip->classic->set_sampling_parameters(SID_CLOCK_HZ, mode, sample_rate))
                return nullptr;
        }
        return chip.release();
    } catch (...) {
        return nullptr;
    }
}

void sid_chip_destroy(SidChip *chip) { delete chip; }

void sid_chip_reset(SidChip *chip)
{
    if (chip->classic) chip->classic->reset();
    else chip->precise->reset();
}

void sid_chip_model(SidChip *chip, int model_8580)
{
    if (chip->classic) {
        chip->fast_8580_pipeline = chip->fast && model_8580;
        chip->classic->set_chip_model(model_8580 ? reSID::MOS8580 : reSID::MOS6581);
    }
    else chip->precise->setChipModel(model_8580 ? reSIDfp::CSG8580 : reSIDfp::MOS6581);
}

void sid_chip_write(SidChip *chip, int reg, uint8_t value)
{
    if (chip->classic) {
        chip->classic->write(reg, value);
        // In fast 8580 mode each bus write must complete before the next one.
        if (chip->fast_8580_pipeline) chip->classic->clock(1);
    }
    else chip->precise->write(reg, value);
}

void sid_chip_render(SidChip *chip, int16_t *out, int frames)
{
    if (frames <= 0) return;
    if (chip->classic) {
        // The clock stops after frames samples and leaves unused cycles in budget.
        const double cycles = frames * chip->cycles_per_sample;
        const int whole = int(cycles);
        int budget = (double(whole) < cycles ? whole + 1 : whole) + 2;
        const int produced = chip->classic->clock(budget, out, frames);
        std::fill(out + produced, out + frames, int16_t{0});
    } else {
        chip->precise->clock(out, frames);
    }
}
