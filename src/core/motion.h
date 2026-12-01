// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The shell's animation speed (ticktockrc [Animation] AllEffects, shell
// settings list; tick-tock-themes docs/settings-conventions.md). Standard is
// today's look: the half-speed timings decided on 29 November, which this
// project's durations already are. The others scale from there. The hide
// countdown is a duration, not an animation: the speed never scales it.

#pragma once

#include <optional>
#include <string_view>

namespace ticktock::notifications
{

/// "off" 0 (instant), "faster" 0.5, "fast" 0.75, "standard" 1, "slow" 1.5,
/// "slower" 2: how much longer than standard each effect runs. Any case,
/// spaces around ignored. std::nullopt when unreadable (the caller keeps
/// standard).
std::optional<double> parseAnimationSpeed(std::string_view text);

} // namespace ticktock::notifications
