// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Do not disturb hours (shell settings list; rule 4.15), ticktockrc
// [Notifications] DoNotDisturbHours: "HH:MM-HH:MM", every day; empty is off;
// a span may cross midnight ("22:00-07:00"). Integration decision,
// 2026-12-04.

#pragma once

#include <optional>
#include <string_view>

namespace ticktock::notifications
{

struct DndHours {
    int from = 0; ///< minutes after midnight, inside the span
    int to = 0; ///< minutes after midnight, the first one outside it

    /// Whether `minute` (after midnight) is within the hours.
    bool contains(int minute) const;
    bool operator==(const DndHours &) const = default;
};

/// std::nullopt when empty (off) or unreadable, and when both ends are the
/// same (an empty span; interpretation).
std::optional<DndHours> parseDndHours(std::string_view text);

} // namespace ticktock::notifications
