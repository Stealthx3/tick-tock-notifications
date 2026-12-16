// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The recall list follows the clock (rule 6.6, plates pp. 136 and 137).

#include <QTest>

#include <algorithm>

#include <listgeometry.h>

#include "placements.h"

using namespace ticktock::notifications;

class ListGeometryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void rowsThatFitTheScreen()
    {
        // Bottom center of 1280 x 800: the newest bead at y 722, rows 48 apart
        // going up. Half a row past the last one: 15 rows.
        const ListGeometry g = listGeometry(fallbackAnchor(1280, 800), {40, 220, 34, 8, 48, 1});
        QCOMPARE(g.first.y, 722.0);
        QCOMPARE(rowsThatFit(g, 800, 20), 15);
        // More room needed past the last row: fewer rows.
        QCOMPARE(rowsThatFit(g, 800, 65), 14);
        // The top edge, mirrored: the list grows down toward y 800.
        ListGeometry top = g;
        top.first.y = 800 - 722;
        top.step.y = 48;
        QCOMPARE(rowsThatFit(top, 800, 20), 15);
        // Never fewer than one.
        QCOMPARE(rowsThatFit(g, 800, 5000), 1);
    }

    void sizesFollowTheClock()
    {
        // The plate's proportions beside an 84 px clock; the bead as wide as
        // the clock, with floors for the pill's text.
        QCOMPARE(listMetrics(84).pillLength, 420.0);
        QCOMPARE(listMetrics(84).bead, 84.0);
        QCOMPARE(listMetrics(65).bead, 65.0);
        QCOMPARE(listMetrics(65).pillLength, 325.0);
        QCOMPARE(listMetrics(168).pillThickness, 152.0); // The Timepiece zoomed
        QCOMPARE(listMetrics(44).pillLength, 260.0);
        QCOMPARE(listMetrics(44).pillThickness, 54.0);
        QCOMPARE(listMetrics(44).row, 62.0);
        QCOMPARE(listMetrics(0).scale, 1.0);
        // timepiece#89's clockForScreen.
        QCOMPARE(clockForScreen(1920, 1080), 64.8);
        QCOMPARE(clockForScreen(1366, 768), 46.08);
        QCOMPARE(clockForScreen(768, 1366), 46.08);
        QCOMPARE(clockForScreen(640, 480), 44.0);
        QCOMPARE(clockForScreen(3840, 2160), 80.0);
    }

    void centeredOnTheBottom()
    {
        // Plate p. 136: the clock just right of the button; the beads stand
        // in a column over the button and the pills open to the left.
        const Anchor a = fallbackAnchor(1280, 800);
        QCOMPARE(a.clock.cx(), 640.0);
        QVERIFY(a.recall.cx() < a.clock.cx());
        const ListMetrics m;
        const ListGeometry g = listGeometry(a, m);
        QCOMPARE(g.first.x, a.recall.cx());
        QCOMPARE(g.first.y, a.footprint.y - m.gap - m.bead / 2);
        QCOMPARE(g.step.y, -m.row); // older ones climb
        QCOMPARE(g.pillSide.x, -1.0); // away from the clock
        QCOMPARE(beadCenter(g, 2).y, g.first.y - 2 * m.row);
        const Rect p = pillRect(g, 0, m);
        QCOMPARE(p.right(), g.first.x - m.bead / 2);
        QCOMPARE(g.dock.x, a.recall.cx());
        QCOMPARE(g.dock.y, a.recall.cy());
    }

    void alignedAtTheBottomLeft()
    {
        // Clock at the corner end, recall right of it: the pills run right.
        Anchor a;
        a.edge = Edge::Bottom;
        a.clock = {6, 750, 44, 44};
        a.recall = {50, 756, 32, 32};
        a.footprint = {6, 750, 200, 44};
        const ListGeometry g = listGeometry(a);
        QCOMPARE(g.pillSide.x, 1.0);
        QVERIFY(g.first.y < 750);
    }

    // LW-10: an open Timepiece in the bottom-left corner, its recall button
    // left of the clock: away from the clock would put the pills off the
    // screen, so they run toward it, and stay on screen.
    void pillsStayOnScreenInACorner()
    {
        Anchor a;
        a.edge = Edge::Bottom;
        a.recall = {40, 726, 34, 34};
        a.clock = {80, 716, 48, 48};
        a.footprint = {6, 716, 300, 48};
        const ListMetrics m = listMetrics(48);
        QCOMPARE(listGeometry(a, m).pillSide.x, -1.0); // screen unknown: as before
        const ListGeometry g = listGeometry(a, m, 1366);
        QCOMPARE(g.pillSide.x, 1.0);
        const Rect r = expandedPillRect(g, 0, m.pillThickness, m);
        QVERIFY(r.x >= 0);
        QVERIFY(r.right() <= 1366);
    }

    void onTheTopEdgeTheListGrowsDown()
    {
        Anchor a;
        a.edge = Edge::Top;
        a.clock = {618, 6, 44, 44};
        a.recall = {586, 12, 32, 32};
        a.footprint = {500, 6, 300, 44};
        const ListGeometry g = listGeometry(a);
        QVERIFY(g.first.y > a.footprint.bottom());
        QVERIFY(g.step.y > 0);
        QCOMPARE(g.pillSide.x, -1.0);
    }

    void onTheRightEdgeClockAtTheBottom()
    {
        // Plate p. 137: beads right beside The Timepiece, the newest level
        // with the recall button; the list climbs; pills open into the screen.
        Anchor a;
        a.edge = Edge::Right;
        a.clock = {1230, 750, 44, 44};
        a.recall = {1236, 718, 32, 32};
        a.footprint = {1230, 500, 44, 294};
        const ListMetrics m;
        const ListGeometry g = listGeometry(a, m);
        QCOMPARE(g.first.x, 1230 - m.gap - m.bead / 2);
        QCOMPARE(g.first.y, a.recall.cy());
        QVERIFY(g.step.y < 0);
        QCOMPARE(g.pillSide.x, -1.0);
        QVERIFY(pillRect(g, 0, m).right() <= a.footprint.x);
    }

    void onTheLeftEdgeClockAtTheTopMirrors()
    {
        Anchor a;
        a.edge = Edge::Left;
        a.clock = {6, 6, 44, 44};
        a.recall = {12, 50, 32, 32};
        a.footprint = {6, 6, 44, 294};
        const ListGeometry g = listGeometry(a);
        QVERIFY(g.first.x > a.footprint.right());
        QVERIFY(g.step.y > 0); // growing down
        QCOMPARE(g.pillSide.x, 1.0);
    }

    // The expanding pill grows away from the edge, at every placement The
    // Timepiece has (rule 4.8: centered or aligned on the top and bottom
    // edges, at either end of a side edge), so it is never cut off
    // (maintainer's decision, 2026-11-30). The anchors follow The
    // Timepiece's layout: aligned, [clock][recall] from the corner end;
    // centered, the recall button just before the clock.
    void expandsAwayFromTheEdge_data()
    {
        QTest::addColumn<int>("edge");
        QTest::addColumn<double>("clockX");
        QTest::addColumn<double>("clockY");
        QTest::addColumn<double>("recallX");
        QTest::addColumn<double>("recallY");
        QTest::addColumn<double>("growY");
        const double W = 1280, H = 800, c = 44, b = 32, mg = 6, bo = (c - b) / 2;
        // Top and bottom: recall beside the clock, centered on its row.
        const double bottomClock = H - mg - c, topClock = mg;
        QTest::newRow("bottom-center") << int(Edge::Bottom) << W / 2 - c / 2 << bottomClock << W / 2 - c / 2 - b << bottomClock + bo << -1.0;
        QTest::newRow("bottom-left") << int(Edge::Bottom) << mg << bottomClock << mg + c << bottomClock + bo << -1.0;
        QTest::newRow("bottom-right") << int(Edge::Bottom) << W - mg - c << bottomClock << W - mg - c - b << bottomClock + bo << -1.0;
        QTest::newRow("top-center") << int(Edge::Top) << W / 2 - c / 2 << topClock << W / 2 - c / 2 - b << topClock + bo << 1.0;
        QTest::newRow("top-left") << int(Edge::Top) << mg << topClock << mg + c << topClock + bo << 1.0;
        QTest::newRow("top-right") << int(Edge::Top) << W - mg - c << topClock << W - mg - c - b << topClock + bo << 1.0;
        // Side edges: upright, the clock at the corner end, recall next to it.
        const double leftClock = mg, rightClock = W - mg - c;
        QTest::newRow("left-top") << int(Edge::Left) << leftClock << mg << leftClock + bo << mg + c << 1.0;
        QTest::newRow("left-bottom") << int(Edge::Left) << leftClock << H - mg - c << leftClock + bo << H - mg - c - b << -1.0;
        QTest::newRow("right-top") << int(Edge::Right) << rightClock << mg << rightClock + bo << mg + c << 1.0;
        QTest::newRow("right-bottom") << int(Edge::Right) << rightClock << H - mg - c << rightClock + bo << H - mg - c - b << -1.0;
    }

    void expandsAwayFromTheEdge()
    {
        QFETCH(int, edge);
        QFETCH(double, clockX);
        QFETCH(double, clockY);
        QFETCH(double, recallX);
        QFETCH(double, recallY);
        QFETCH(double, growY);
        const double W = 1280, H = 800;
        Anchor a;
        a.edge = Edge(edge);
        a.clock = {clockX, clockY, 44, 44};
        a.recall = {recallX, recallY, 32, 32};
        const double x0 = std::min(a.clock.x, a.recall.x), y0 = std::min(a.clock.y, a.recall.y);
        a.footprint = {x0, y0, std::max(a.clock.right(), a.recall.right()) - x0, std::max(a.clock.bottom(), a.recall.bottom()) - y0};
        const ListMetrics m = listMetrics(clockForScreen(W, H));
        const ListGeometry g = listGeometry(a, m);
        QCOMPARE(g.growY, growY);
        // Fully expanded (a long message, a preview and replies, about the
        // pill's most), the newest pill and a few older ones stay on screen.
        const double tall = 260;
        for (int slot = 0; slot < 4; ++slot) {
            const Rect r = expandedPillRect(g, slot, tall, m);
            const Rect row = pillRect(g, slot, m);
            QVERIFY2(r.y >= 0 && r.bottom() <= H, qPrintable(QStringLiteral("slot %1: %2..%3").arg(slot).arg(r.y).arg(r.bottom())));
            QVERIFY(r.x >= 0 && r.right() <= W);
            // The bead's row stays put; the rest grows away from the edge.
            QCOMPARE(growY > 0 ? r.y : r.bottom(), growY > 0 ? row.y : row.bottom());
            // And it never covers The Timepiece.
            QVERIFY(r.bottom() <= a.footprint.y || r.y >= a.footprint.bottom() || r.right() <= a.footprint.x || r.x >= a.footprint.right());
        }
    }

    // Clear all and Do not disturb: the row nearest the recall button, then
    // the newest, whichever way the list grows (maintainer, 2026-12-16).
    void theButtonsComeFirstInRecall()
    {
        const double W = 1280, H = 800, tall = 25;
        const ListMetrics m = listMetrics(clockForScreen(W, H));
        for (const PlacedAnchor &p : tenPlacements(W, H)) {
            const char *name = p.name.c_str();
            const ListGeometry beads = listGeometry(p.anchor, m, W);
            const RecallGeometry r = recallGeometry(p.anchor, m, W, H, tall);
            const double sign = beads.growY;
            QCOMPARE(r.list.growY, sign);
            QCOMPARE(r.list.step.y, beads.step.y);
            QCOMPARE(r.list.first.x, beads.first.x);
            QCOMPARE(r.controls.x, beads.first.x);
            // From the button outward: the buttons, then the rows, each clear
            // of the one before.
            QVERIFY2(sign * (r.nearEdge - (r.controls.y + sign * tall / 2)) >= m.gap - 0.01, name);
            QVERIFY2(sign * (r.list.first.y - sign * std::max(m.bead, m.pillThickness) / 2 - r.nearEdge) >= -0.01, name);
            QVERIFY2(r.controls.y - tall / 2 >= 0 && r.controls.y + tall / 2 <= H, name);
            if (p.anchor.edge == Edge::Top || p.anchor.edge == Edge::Bottom) {
                // Next to The Timepiece, and not on it.
                const double from = p.anchor.edge == Edge::Bottom ? p.anchor.footprint.y : p.anchor.footprint.bottom();
                QCOMPARE(sign * (r.controls.y - sign * tall / 2 - from), m.gap);
            } else {
                QCOMPARE(r.controls.y, p.anchor.recall.cy()); // beside the button itself
            }
        }
    }

    // Folded to a bead, The Timepiece's recall button is the clock itself:
    // on a side edge the list grows toward the farther end of the screen.
    void fromABeadOnASideEdgeTheListGrowsIntoTheScreen()
    {
        const double W = 1280, H = 800;
        const ListMetrics m = listMetrics(48);
        for (const Edge edge : {Edge::Left, Edge::Right}) {
            for (const bool bottom : {false, true}) {
                // Round, and standing (the wide digital clock).
                for (const double tall : {48.0, 110.0}) {
                    Anchor a;
                    a.edge = edge;
                    a.clock = {edge == Edge::Left ? 6 : W - 54, bottom ? H - 6 - tall : 6, 48, tall};
                    a.recall = a.footprint = a.clock;
                    const ListGeometry g = listGeometry(a, m, W, H);
                    QCOMPARE(g.growY, bottom ? -1.0 : 1.0);
                    QVERIFY(rowsThatFit(g, H, m.bead / 2) > 8);
                    const RecallGeometry r = recallGeometry(a, m, W, H, 25);
                    QCOMPARE(r.controls.y, a.clock.cy());
                    QCOMPARE(r.list.growY, g.growY);
                }
            }
        }
    }

    void fansFaceIntoTheScreen()
    {
        QCOMPARE(spanStartFor(Edge::Bottom), 270.0);
        QCOMPARE(spanStartFor(Edge::Top), 90.0);
        QCOMPARE(int(edgeFromName("left")), int(Edge::Left));
        QCOMPARE(int(edgeFromName("nonsense")), int(Edge::Bottom));
        QCOMPARE(QString::fromLatin1(edgeName(Edge::Right)), QStringLiteral("right"));
    }
};

QTEST_GUILESS_MAIN(ListGeometryTest)
#include "listgeometry_test.moc"
