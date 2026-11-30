// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Where beads and pills stand: the recall list follows the clock (rule 6.6,
// plates pp. 136 and 137), and new notifications arrive in the same column,
// so a fold docks with a short move onto the recall button.
//
// - On the top or bottom edge, centered or aligned: the beads stand in a
//   column over the recall button (under it on the top edge), newest nearest
//   the button, and the pills run away from the clock.
// - On a side edge: The Timepiece stands upright; the beads line up along
//   that edge right beside it, the newest level with the recall button, and
//   the list grows away from the clock. The pills open into the screen.
//
// GUESS: arrivals use the recall list's column (no document says where a
// notification arrives; the lifecycle strip, p. 132, shows it docking with a
// short move).

#pragma once

namespace ticktock::notifications
{

struct Point {
    double x = 0;
    double y = 0;
};

struct Rect {
    double x = 0;
    double y = 0;
    double w = 0;
    double h = 0;
    double cx() const { return x + w / 2; }
    double cy() const { return y + h / 2; }
    double right() const { return x + w; }
    double bottom() const { return y + h; }
};

enum class Edge { Top, Right, Bottom, Left };

/// Where The Timepiece is, as it reports it (tick-tock-timepiece's D-Bus
/// object): its edge, its footprint, and its clock and recall button.
struct Anchor {
    Edge edge = Edge::Bottom;
    Rect footprint;
    Rect clock;
    Rect recall;
};

/// PLACEHOLDER sizes: no document sets them (tick-tock-themes owns the look).
struct ListMetrics {
    double bead = 40; ///< the bead's diameter
    double pillLength = 300; ///< along the pill, from the bead
    double pillThickness = 40;
    double gap = 8; ///< between The Timepiece and the first bead, and between rows
};

struct ListGeometry {
    Point first; ///< the center of the newest bead (slot 0)
    Point step; ///< from one slot's bead to the next older one
    /// The side the pill opens to, from its bead: (+1, 0) right, (-1, 0)
    /// left. Always across the column on the top and bottom edges, into the
    /// screen on a side edge.
    Point pillSide;
    Point dock; ///< the recall button's center: where a bead docks
};

ListGeometry listGeometry(const Anchor &anchor, const ListMetrics &m = {});

/// The bead's center in slot `index` (0 is the newest).
Point beadCenter(const ListGeometry &g, int index);
/// The collapsed pill beside the bead in slot `index`.
Rect pillRect(const ListGeometry &g, int index, const ListMetrics &m = {});

/// The fallback when The Timepiece does not report itself: bottom center of
/// `screen`, with The Timepiece's placeholder sizes (clock 44, buttons 32,
/// edge margin 6) and the recall button just left of the clock.
Anchor fallbackAnchor(double screenWidth, double screenHeight);

const char *edgeName(Edge edge);
/// "top", "right", "bottom", "left"; anything else reads as bottom.
Edge edgeFromName(const char *name);
/// The fan's first angle for a pie opening off The Timepiece's edge, the
/// slices sweeping clockwise into the screen (as the Timepiece's fans do).
double spanStartFor(Edge edge);

} // namespace ticktock::notifications
