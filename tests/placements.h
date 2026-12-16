// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The ten placements of rule 4.8 on a `W` x `H` screen, as The Timepiece lays
// itself out: aligned, the clock at the corner end and the recall button next
// to it; centered, the recall button just before the clock.

#pragma once

#include <listgeometry.h>

#include <algorithm>
#include <string>
#include <vector>

struct PlacedAnchor {
    std::string name;
    ticktock::notifications::Anchor anchor;
};

inline std::vector<PlacedAnchor> tenPlacements(double W, double H)
{
    using ticktock::notifications::Anchor;
    using ticktock::notifications::Edge;
    const double c = 44, b = 32, m = 6, bo = (c - b) / 2;
    const double bottom = H - m - c, right = W - m - c;
    std::vector<PlacedAnchor> out;
    const auto add = [&](const char *name, Edge edge, double cx, double cy, double rx, double ry) {
        Anchor a;
        a.edge = edge;
        a.clock = {cx, cy, c, c};
        a.recall = {rx, ry, b, b};
        const double x0 = std::min(cx, rx), y0 = std::min(cy, ry);
        a.footprint = {x0, y0, std::max(cx + c, rx + b) - x0, std::max(cy + c, ry + b) - y0};
        out.push_back({name, a});
    };
    add("bottom-center", Edge::Bottom, W / 2 - c / 2, bottom, W / 2 - c / 2 - b, bottom + bo);
    add("bottom-left", Edge::Bottom, m, bottom, m + c, bottom + bo);
    add("bottom-right", Edge::Bottom, right, bottom, right - b, bottom + bo);
    add("top-center", Edge::Top, W / 2 - c / 2, m, W / 2 - c / 2 - b, m + bo);
    add("top-left", Edge::Top, m, m, m + c, m + bo);
    add("top-right", Edge::Top, right, m, right - b, m + bo);
    add("left-top", Edge::Left, m, m, m + bo, m + c);
    add("left-bottom", Edge::Left, m, bottom, m + bo, bottom - b);
    add("right-top", Edge::Right, right, m, right + bo, m + c);
    add("right-bottom", Edge::Right, right, bottom, right + bo, bottom - b);
    return out;
}
