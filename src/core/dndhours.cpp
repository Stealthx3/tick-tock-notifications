// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dndhours.h"

#include <cctype>

namespace ticktock::notifications
{

namespace
{
// Exactly "HH:MM" (one or two hour digits), as minutes after midnight.
std::optional<int> parseTime(std::string_view t)
{
    const auto colon = t.find(':');
    if (colon == std::string_view::npos || colon < 1 || colon > 2 || t.size() != colon + 3) {
        return std::nullopt;
    }
    int h = 0;
    int m = 0;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (i == colon) {
            continue;
        }
        if (!std::isdigit(static_cast<unsigned char>(t[i]))) {
            return std::nullopt;
        }
        int &n = i < colon ? h : m;
        n = n * 10 + (t[i] - '0');
    }
    if (h > 23 || m > 59) {
        return std::nullopt;
    }
    return h * 60 + m;
}

std::string_view trimmed(std::string_view t)
{
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) {
        t.remove_prefix(1);
    }
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) {
        t.remove_suffix(1);
    }
    return t;
}
} // namespace

bool DndHours::contains(int minute) const
{
    return from < to ? minute >= from && minute < to : minute >= from || minute < to;
}

std::optional<DndHours> parseDndHours(std::string_view text)
{
    const auto dash = text.find('-');
    if (dash == std::string_view::npos) {
        return std::nullopt;
    }
    const auto from = parseTime(trimmed(text.substr(0, dash)));
    const auto to = parseTime(trimmed(text.substr(dash + 1)));
    if (!from || !to || *from == *to) {
        return std::nullopt;
    }
    return DndHours{*from, *to};
}

} // namespace ticktock::notifications
