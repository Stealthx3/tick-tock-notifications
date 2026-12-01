// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The app's color (rule 6.1: the bead is the app's icon on the app's color):
// the dominant color of the app's icon (maintainer's decision, 2026-12-01).
// The renderer samples each app's icon once and caches the result; with no
// icon, or none with color in it, the bead keeps the hue hashed from the
// app's key. A theme may override it per app later.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace ticktock::notifications
{

struct Rgb {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

/// The dominant color among `count` pixels, each 0xAARRGGBB (straight, not
/// premultiplied alpha). Transparent pixels (alpha under half) and neutral
/// ones (grey, near black or white) do not count. The colorful pixels are
/// grouped into coarse color bins; the fullest bin's average wins.
/// std::nullopt when under 5 % of the opaque pixels have color: a
/// monochrome or symbolic icon keeps the fallback (interpretation).
std::optional<Rgb> dominantColor(const std::uint32_t *argb, std::size_t count);

} // namespace ticktock::notifications
