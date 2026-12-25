// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The shell's animation speed: Plasma's global one (kdeglobals [KDE]
// AnimationDurationFactor, shared with the plain Plasma session: the
// maintainer's decision, 2026-12-25), or before tick-tock-themes copied it
// there, ticktockrc [Animation] AllEffects (shell settings list;
// tick-tock-themes docs/settings-conventions.md). Standard is
// today's look: the half-speed timings decided on 29 November, which this
// project's durations already are. The others scale from there. The hide
// countdown is a duration, not an animation: the speed never scales it.

#pragma once

#include <optional>
#include <string_view>

namespace ticktock::notifications
{

/// "off" 0 (instant), "faster" 0.5, "fast" 2/3, "standard" 1, "slower" 2:
/// how much longer than standard each effect runs. "slow" is no longer
/// offered: an old stored one is half speed, 2. Any case,
/// spaces around ignored. std::nullopt when unreadable (the caller keeps
/// standard).
std::optional<double> parseAnimationSpeed(std::string_view text);

/// The all-effects factor: Plasma's AnimationDurationFactor when kdeglobals
/// [KDE] has it (`plasmaFactor`; negative reads as 0, instant); else, while
/// ticktockrc [Animation] MovedToPlasma is not true (`moved`), the old
/// AllEffects step when it is a known one; else 1. Only tick-tock-themes
/// copies AllEffects to Plasma and sets MovedToPlasma; this component never
/// writes either.
double allEffectsFactor(std::optional<double> plasmaFactor, bool moved, std::string_view allEffects);

/// A per-effect key ([Notifications] NotificationSpeed, RecallSpeed): its
/// step when it holds a known one; else the all-effects factor.
double effectFactor(std::string_view own, double allEffects);

} // namespace ticktock::notifications
