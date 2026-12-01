// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "appcolor.h"

#include <algorithm>
#include <array>

namespace ticktock::notifications
{

std::optional<Rgb> dominantColor(const std::uint32_t *argb, std::size_t count)
{
    struct Bin {
        std::uint64_t r = 0, g = 0, b = 0, n = 0;
    };
    std::array<Bin, 512> bins{}; // 3 bits per channel
    std::size_t opaque = 0;
    std::size_t colorful = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint32_t p = argb[i];
        const unsigned a = p >> 24;
        if (a < 128) {
            continue;
        }
        ++opaque;
        const unsigned r = (p >> 16) & 0xff, g = (p >> 8) & 0xff, b = p & 0xff;
        const unsigned hi = std::max({r, g, b}), lo = std::min({r, g, b});
        // Neutral: too dark, or too little saturation (greys and white).
        if (hi < 40 || (hi - lo) * 4 < hi) {
            continue;
        }
        ++colorful;
        Bin &bin = bins[((r >> 5) << 6) | ((g >> 5) << 3) | (b >> 5)];
        bin.r += r;
        bin.g += g;
        bin.b += b;
        ++bin.n;
    }
    if (colorful == 0 || colorful * 20 < opaque) {
        return std::nullopt;
    }
    const Bin &best = *std::max_element(bins.begin(), bins.end(), [](const Bin &x, const Bin &y) {
        return x.n < y.n;
    });
    return Rgb{std::uint8_t(best.r / best.n), std::uint8_t(best.g / best.n), std::uint8_t(best.b / best.n)};
}

} // namespace ticktock::notifications
