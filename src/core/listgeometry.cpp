// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "listgeometry.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ticktock::notifications
{

ListMetrics listMetrics(double clockDiameter)
{
    ListMetrics m;
    if (clockDiameter <= 0) {
        return m;
    }
    // Far past any zoom of The Timepiece: only against a nonsense report.
    m.scale = std::clamp(clockDiameter / 84, 0.25, 4.0);
    for (double *v : {&m.bead, &m.pillLength, &m.pillThickness, &m.gap, &m.row}) {
        *v = std::round(*v * m.scale);
    }
    m.pillLength = std::max(m.pillLength, 260.0);
    m.pillThickness = std::max(m.pillThickness, 54.0);
    m.row = std::max({m.row, m.pillThickness + 8, m.bead + 8});
    return m;
}

ListMetrics zoomed(ListMetrics m, double zoom, double longest)
{
    m.scale *= zoom;
    for (double *v : {&m.bead, &m.pillLength, &m.pillThickness, &m.gap, &m.row}) {
        *v = std::round(*v * zoom);
    }
    m.pillLength = std::min(m.pillLength, longest);
    return m;
}

double clockForScreen(double width, double height)
{
    return std::clamp(0.06 * std::min(width, height), 44.0, 80.0);
}

double clockThickness(const Rect &clock)
{
    return std::min(clock.w, clock.h);
}

ListGeometry listGeometry(const Anchor &a, const ListMetrics &m, double screenWidth, double screenHeight)
{
    ListGeometry g;
    g.dock = {a.recall.cx(), a.recall.cy()};
    const double row = m.row;
    switch (a.edge) {
    case Edge::Bottom:
    case Edge::Top: {
        const bool bottom = a.edge == Edge::Bottom;
        // The column stands over the recall button (under it on the top edge),
        // clear of The Timepiece's whole footprint.
        const double from = bottom ? a.footprint.y : a.footprint.bottom();
        const double sign = bottom ? -1 : 1;
        g.first = {a.recall.cx(), from + sign * (m.gap + m.bead / 2)};
        g.step = {0, sign * row};
        // The pills run away from the clock (plate p. 136).
        g.pillSide = {a.clock.cx() > a.recall.cx() ? -1.0 : 1.0, 0};
        if (screenWidth > 0) {
            // An expanded pill is 1.3 times as long (BeadPill.qml), with a
            // small gap from its bead.
            const double reach = m.bead / 2 + 6 * m.scale + m.pillLength * 1.3;
            const bool leftFits = g.first.x - reach >= 0;
            const bool rightFits = g.first.x + reach <= screenWidth;
            if (g.pillSide.x < 0 && !leftFits && rightFits) {
                g.pillSide.x = 1;
            } else if (g.pillSide.x > 0 && !rightFits && leftFits) {
                g.pillSide.x = -1;
            }
        }
        break;
    }
    case Edge::Right:
    case Edge::Left: {
        const bool right = a.edge == Edge::Right;
        // Right beside The Timepiece, the newest level with the recall button
        // (plate p. 137); the list grows away from the clock.
        const double x = right ? a.footprint.x - m.gap - m.bead / 2 : a.footprint.right() + m.gap + m.bead / 2;
        g.first = {x, a.recall.cy()};
        const double apart = a.clock.cy() - a.recall.cy();
        const bool up = std::abs(apart) > 0.5 ? apart > 0 : screenHeight > 0 && a.clock.cy() > screenHeight / 2;
        g.step = {0, up ? -row : row};
        g.pillSide = {right ? -1.0 : 1.0, 0}; // into the screen
        break;
    }
    }
    g.growY = g.step.y < 0 ? -1 : 1;
    return g;
}

RecallGeometry recallGeometry(const Anchor &a, const ListMetrics &m, double screenWidth, double screenHeight, double controls)
{
    RecallGeometry r;
    r.list = listGeometry(a, m, screenWidth, screenHeight);
    const double sign = r.list.growY;
    const double half = std::max(m.bead, m.pillThickness) / 2;
    if (a.edge == Edge::Bottom || a.edge == Edge::Top) {
        const double from = a.edge == Edge::Bottom ? a.footprint.y : a.footprint.bottom();
        r.controls = {r.list.first.x, from + sign * (m.gap + controls / 2)};
    } else {
        r.controls = {r.list.first.x, a.recall.cy()};
    }
    r.nearEdge = r.controls.y + sign * (controls / 2 + m.gap);
    r.list.first.y = r.nearEdge + sign * half;
    return r;
}

Point beadCenter(const ListGeometry &g, int index)
{
    return {g.first.x + g.step.x * index, g.first.y + g.step.y * index};
}

int rowsThatFit(const ListGeometry &g, double screenHeight, double beyond)
{
    const double row = std::abs(g.step.y);
    if (row <= 0 || screenHeight <= 0) {
        return 1;
    }
    // Room from the newest bead's center to the far edge, less what must show
    // past the last row.
    const double room = (g.step.y < 0 ? g.first.y : screenHeight - g.first.y) - beyond;
    if (room < 0) {
        return 1;
    }
    return std::max(1, int(std::floor(room / row)) + 1);
}

Rect pillRect(const ListGeometry &g, int index, const ListMetrics &m)
{
    const Point c = beadCenter(g, index);
    const double y = c.y - m.pillThickness / 2;
    if (g.pillSide.x < 0) {
        return {c.x - m.bead / 2 - m.pillLength, y, m.pillLength, m.pillThickness};
    }
    return {c.x + m.bead / 2, y, m.pillLength, m.pillThickness};
}

Rect expandedPillRect(const ListGeometry &g, int index, double height, const ListMetrics &m)
{
    Rect r = pillRect(g, index, m);
    if (height > r.h) {
        if (g.growY < 0) {
            r.y -= height - r.h;
        }
        r.h = height;
    }
    return r;
}

Anchor fallbackAnchor(double w, double h)
{
    // tick-tock-timepiece's placeholder sizes (Timepiece.qml).
    const double clock = 44, button = 32, margin = 6;
    Anchor a;
    a.edge = Edge::Bottom;
    a.clock = {w / 2 - clock / 2, h - margin - clock, clock, clock};
    a.recall = {a.clock.x - button, a.clock.cy() - button / 2, button, button};
    a.footprint = {a.recall.x, a.clock.y, button * 2 + clock, clock};
    return a;
}

const char *edgeName(Edge edge)
{
    switch (edge) {
    case Edge::Top:
        return "top";
    case Edge::Right:
        return "right";
    case Edge::Bottom:
        return "bottom";
    case Edge::Left:
        return "left";
    }
    return "bottom";
}

Edge edgeFromName(const char *name)
{
    if (!name) {
        return Edge::Bottom;
    }
    if (std::strcmp(name, "top") == 0) {
        return Edge::Top;
    }
    if (std::strcmp(name, "right") == 0) {
        return Edge::Right;
    }
    if (std::strcmp(name, "left") == 0) {
        return Edge::Left;
    }
    return Edge::Bottom;
}

double spanStartFor(Edge edge)
{
    // Angles clockwise from 12 o'clock; the half circle sweeps clockwise
    // from here, facing away from the edge.
    switch (edge) {
    case Edge::Bottom:
        return 270; // from 9 o'clock over the top to 3 o'clock
    case Edge::Top:
        return 90; // from 3 o'clock under to 9 o'clock
    case Edge::Left:
        return 0; // from 12 over the right to 6
    case Edge::Right:
        return 180; // from 6 over the left to 12
    }
    return 270;
}

} // namespace ticktock::notifications
