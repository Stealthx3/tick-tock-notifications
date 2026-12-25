// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "motion.h"

#include <cctype>
#include <string>

namespace ticktock::notifications
{

std::optional<double> parseAnimationSpeed(std::string_view text)
{
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
        text.remove_prefix(1);
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
        text.remove_suffix(1);
    }
    std::string word;
    for (char c : text) {
        word += char(std::tolower(static_cast<unsigned char>(c)));
    }
    if (word == "off") {
        return 0.0;
    }
    if (word == "faster") {
        return 0.5;
    }
    if (word == "fast") {
        return 2.0 / 3; // 1.5x the speed
    }
    if (word == "standard") {
        return 1.0;
    }
    // "slow" is no longer offered: an old stored one is half speed.
    if (word == "slower" || word == "slow") {
        return 2.0;
    }
    return std::nullopt;
}

double allEffectsFactor(std::optional<double> plasmaFactor, bool moved, std::string_view allEffects)
{
    if (plasmaFactor) {
        return *plasmaFactor < 0 ? 0.0 : *plasmaFactor;
    }
    if (!moved) {
        if (const auto step = parseAnimationSpeed(allEffects)) {
            return *step;
        }
    }
    return 1.0;
}

double effectFactor(std::string_view own, double allEffects)
{
    return parseAnimationSpeed(own).value_or(allEffects);
}

} // namespace ticktock::notifications
