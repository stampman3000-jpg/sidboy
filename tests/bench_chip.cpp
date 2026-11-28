// SPDX-License-Identifier: GPL-3.0-only
#include "chip.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>

int main(int argc, char **argv)
{
    constexpr int frames = 256;
    constexpr int rate = 44100;
    constexpr int measured = 160;
    const int voices = argc > 2 ? std::atoi(argv[2]) : 3;
    const bool model8580 = argc > 3 && std::atoi(argv[3]) == 8580;
    const char *name = argc > 1 ? argv[1] : "fast";
    const SidBackend backend = !std::strcmp(name, "fp") ? SID_RESIDFP :
        !std::strcmp(name, "interp") ? SID_RESID_INTERPOLATE : SID_RESID_FAST;
    SidChip *chip = sid_chip_create(backend, rate);
    if (!chip || voices < 0 || voices > 3) return 1;
    sid_chip_model(chip, model8580);
    for (int v = 0; v < voices; ++v) {
        const int base = v * 7;
        const int frequency = int(std::round((220.0 + 55.0*v) * 16777216.0 / double(SID_CLOCK_HZ)));
        sid_chip_write(chip, base, frequency & 255);
        sid_chip_write(chip, base + 1, frequency >> 8);
        sid_chip_write(chip, base + 2, 0);
        sid_chip_write(chip, base + 3, 8);
        sid_chip_write(chip, base + 5, 0x02);
        sid_chip_write(chip, base + 6, 0xc4);
        sid_chip_write(chip, base + 4, v == 1 ? 0x41 : 0x21);
    }
    sid_chip_write(chip, 0x15, 0);
    sid_chip_write(chip, 0x16, 184);
    sid_chip_write(chip, 0x17, 0x57);
    sid_chip_write(chip, 0x18, 0x1f);
    std::array<int16_t, frames> pcm;
    for (int i = 0; i < 64; ++i) sid_chip_render(chip, pcm.data(), frames);
    std::array<double, measured> times{};
    int64_t signal = 0;
    for (int i = 0; i < measured; ++i) {
        const auto then = std::chrono::steady_clock::now();
        sid_chip_render(chip, pcm.data(), frames);
        times[i] = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - then).count();
        for (int s = 1; s < frames; ++s) signal += std::abs(pcm[s] - pcm[s-1]);
    }
    sid_chip_destroy(chip);
    std::sort(times.begin(), times.end());
    std::printf("%s %d voices %d median %.4f ms p99 %.4f ms max %.4f ms signal %lld\n",
                name, voices, model8580 ? 8580 : 6581, times[measured/2],
                times[measured*99/100], times.back(), static_cast<long long>(signal));
    return voices && signal < 100000 ? 1 : 0;
}
