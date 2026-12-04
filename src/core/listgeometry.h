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
// - An expanding pill grows the way the list grows: away from the screen
//   edge (up on the bottom edge, down on the top edge) and, on a side edge,
//   away from the corner The Timepiece is aligned to (its clock sits at the
//   corner end, so the list grows away from it). It is never cut off.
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

/// Sizes from the artbook's notification plates (nt-recall: bead 74, pill
/// 420 x 64, rows 92 apart on a screen whose clock is 84), scaled to the
/// 44 px clock here. No written rule sets them (maintainer's walk rule: then
/// the plate counts).
struct ListMetrics {
    double bead = 40; ///< the bead's diameter
    double pillLength = 220; ///< along the pill, from the bead
    double pillThickness = 34;
    double gap = 8; ///< between The Timepiece and the first bead
    double row = 48; ///< from one row to the next
};

struct ListGeometry {
    Point first; ///< the center of the newest bead (slot 0)
    Point step; ///< from one slot's bead to the next older one
    /// The side the pill opens to, from its bead: (+1, 0) right, (-1, 0)
    /// left. Always across the column on the top and bottom edges, into the
    /// screen on a side edge.
    Point pillSide;
    /// Which way an expanding pill grows from its first line: +1 down, -1
    /// up. Away from the edge, the same way the list grows (maintainer's
    /// decision, 2026-11-30).
    double growY = 1;
    Point dock; ///< the recall button's center: where a bead docks
};

ListGeometry listGeometry(const Anchor &anchor, const ListMetrics &m = {});

/// The bead's center in slot `index` (0 is the newest).
Point beadCenter(const ListGeometry &g, int index);
/// The collapsed pill beside the bead in slot `index`.
Rect pillRect(const ListGeometry &g, int index, const ListMetrics &m = {});
/// The pill in slot `index` expanded to `height`: its bead's row stays put
/// and the rest grows by `growY`, away from the edge.
Rect expandedPillRect(const ListGeometry &g, int index, double height, const ListMetrics &m = {});

/// How many rows of the column fit on a screen `screenHeight` tall, counting
/// from the newest (slot 0): a row fits when its bead's center plus `beyond`
/// (toward the older end) is still on screen. At least 1. For the beads,
/// `beyond` is half a row; for recall, it also holds Clear all and Do not
/// disturb past the oldest row (maintainer's decision, 2026-12-01).
int rowsThatFit(const ListGeometry &g, double screenHeight, double beyond);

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
