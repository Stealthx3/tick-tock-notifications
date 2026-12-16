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
    /// Round, or a capsule (the wide digital clock: lying on the top and
    /// bottom edges, standing on a side edge). Its thickness sets the sizes.
    Rect clock;
    /// Its recall button; folded to a bead it has none, and this is the clock.
    Rect recall;
};

/// The clock's diameter, or a capsule's thickness.
double clockThickness(const Rect &clock);

/// Sizes beside a clock 84 px across, in the proportions of the plate
/// "Desktop: every part in its place" (bird's-eye 1/6): the bead as wide as
/// the clock, the pill five clocks long. They follow The Timepiece's clock,
/// and so its screen rule, zoom and Tray size. Logical pixels.
struct ListMetrics {
    double bead = 84; ///< the bead's diameter
    double pillLength = 420; ///< along the pill, from the bead
    double pillThickness = 76; ///< title, time and two lines of body
    double gap = 10; ///< between The Timepiece and the first bead
    double row = 96; ///< from one row to the next
    double scale = 1; ///< the clock's diameter over 84
};

/// The sizes beside a clock `clockDiameter` across: in proportion, except
/// that the pill and rows stay large enough for its text (GUESS: at least
/// 260 long and 54 thick). Not positive: as beside 84.
ListMetrics listMetrics(double clockDiameter);

/// `m` grown or shrunk by `zoom` (recall's), the pill no longer than
/// `longest`.
ListMetrics zoomed(ListMetrics m, double zoom, double longest);

/// tick-tock-timepiece's clockForScreen (timepiece#89), for when The
/// Timepiece does not report: 6 % of the shorter side, 44 to 80.
double clockForScreen(double width, double height);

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

/// `screenWidth` (0: unknown) keeps the pills on screen: on the top and
/// bottom edges they run away from the clock unless that side has no room
/// for an expanded pill, and then toward it (LW-10). `screenHeight` (0:
/// unknown) says which way the list grows on a side edge where The Timepiece
/// is a bead, its recall button gathered into the clock: toward the farther
/// end.
ListGeometry listGeometry(const Anchor &anchor, const ListMetrics &m = {}, double screenWidth = 0, double screenHeight = 0);

/// Recall's list: the same column, with one row for Clear all and Do not
/// disturb between it and the recall button (maintainer, 2026-12-16: "always
/// the row closest to the notification recall button").
struct RecallGeometry {
    ListGeometry list; ///< the rows, the newest past the buttons
    Point controls; ///< the buttons' row: its center line, at the beads' x
    double nearEdge = 0; ///< where the rows begin: none is drawn nearer
};
/// `controls`: how tall the buttons are. On the top and bottom edges their
/// row is next to The Timepiece, on a side edge level with the recall button.
RecallGeometry recallGeometry(const Anchor &anchor, const ListMetrics &m, double screenWidth, double screenHeight, double controls);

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
/// `beyond` is half a row; for recall, it also holds the "N more" count past
/// the oldest row.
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
