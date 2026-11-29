// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The recall list follows the clock (rule 6.6, plates pp. 136 and 137).

#include <QTest>

#include <listgeometry.h>

using namespace ticktock::notifications;

class ListGeometryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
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
        QCOMPARE(g.step.y, -(m.pillThickness + m.gap)); // older ones climb
        QCOMPARE(g.pillSide.x, -1.0); // away from the clock
        QCOMPARE(beadCenter(g, 2).y, g.first.y - 2 * (m.pillThickness + m.gap));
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
