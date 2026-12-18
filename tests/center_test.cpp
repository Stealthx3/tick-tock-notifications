// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The renderer's NotificationCenter with a manual clock: notifications in,
// beads, the recall list and the requests to the host out.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QSignalSpy>
#include <QTest>

#include "notificationcenter.h"
#include "placements.h"

using namespace Qt::StringLiterals;

class CenterTest : public QObject
{
    Q_OBJECT

    static QVariantMap note(uint id, const QString &app, const QString &title, const QVariantMap &more = {})
    {
        QVariantMap n{{u"id"_s, id}, {u"app"_s, app}, {u"appName"_s, app}, {u"title"_s, title}, {u"text"_s, u"Body"_s}};
        for (auto it = more.cbegin(); it != more.cend(); ++it) {
            n[it.key()] = it.value();
        }
        return n;
    }

    // Whether the notification pie's Open slice is live.
    static bool openEnabled(const QString &menu)
    {
        const QJsonArray items = QJsonDocument::fromJson(menu.toUtf8()).object().value(u"menu"_s).toObject().value(u"items"_s).toArray();
        for (const QJsonValue &v : items) {
            if (v.toObject().value(u"id"_s).toString() == u"open"_s) {
                return v.toObject().value(u"enabled"_s).toBool(true);
            }
        }
        return false;
    }

private Q_SLOTS:
    void arrivesFoldsDocksAndRecalls()
    {
        NotificationCenter c;
        c.useFallbackAnchor(1280, 800);
        c.setMotionScale(1);
        c.advance(0); // manual clock from here
        c.add(note(1, u"Chat"_s, u"Ann"_s));
        QCOMPARE(c.beads()->count(), 1);
        const QVariantMap row = c.beads()->get(0);
        QCOMPARE(row.value(u"title"_s).toString(), u"Ann"_s);
        QCOMPARE(row.value(u"time"_s).toString(), u"now"_s);
        QVERIFY(row.contains(u"appIcon"_s)); // empty: the bead shows the letter
        QCOMPARE(row.value(u"letter"_s).toString(), u"C"_s);
        c.add(note(2, u"Mail"_s, u"Bob"_s, {{u"appIcon"_s, u"mail-message"_s}}));
        QCOMPARE(c.beads()->get(0).value(u"appIcon"_s).toString(), u"mail-message"_s);
        c.remove(2);
        QCOMPARE(row.value(u"cx"_s).toReal(), c.recallRect().center().x()); // over the recall button
        QVERIFY(row.value(u"cy"_s).toReal() < c.footprint().y());
        QCOMPARE(c.waitingCount(), 0);

        QSignalSpy folded(&c, &NotificationCenter::folded);
        c.advance(4999);
        QCOMPARE(folded.count(), 0);
        c.advance(1);
        QCOMPARE(folded.count(), 1);
        QCOMPARE(c.phase(1), u"docked"_s);
        // Docking: the bead is on its way; it counts once it lands.
        QCOMPARE(c.beads()->count(), 1);
        QVERIFY(c.beads()->get(0).value(u"docking"_s).toBool());
        QCOMPARE(c.waitingCount(), 0);
        c.advance(960); // fold, dock and the fade on the button
        QCOMPARE(c.beads()->count(), 0);
        QCOMPARE(c.waitingCount(), 1);

        // Recall brings it back, without a timer.
        c.toggleRecall();
        QVERIFY(c.recallOpen());
        QCOMPARE(c.recall()->count(), 1);
        QCOMPARE(c.recall()->get(0).value(u"nid"_s).toUInt(), 1u);
        c.toggleRecall();
        QCOMPARE(c.recall()->count(), 0);
    }

    void hideDelayAndHold()
    {
        NotificationCenter c;
        c.setMotionScale(0);
        c.setHideDelay(3000);
        c.advance(0);
        c.add(note(1, u"Chat"_s, u"Ann"_s));
        c.hold(1, true);
        c.advance(10000);
        QCOMPARE(c.phase(1), u"showing"_s);
        c.hold(1, false);
        c.advance(3000);
        QCOMPARE(c.phase(1), u"docked"_s);
        QCOMPARE(c.waitingCount(), 1);
    }

    void groupsShareABead()
    {
        NotificationCenter c;
        c.advance(0);
        c.add(note(1, u"Chat"_s, u"Ann"_s));
        c.add(note(2, u"Chat"_s, u"Bob"_s));
        QCOMPARE(c.beads()->count(), 1);
        QCOMPARE(c.beads()->get(0).value(u"count"_s).toInt(), 2);
        QCOMPARE(c.beads()->get(0).value(u"title"_s).toString(), u"Chat · 2 new"_s);
    }

    void aCallHasABeadOfItsOwn()
    {
        // KDE Connect brings a phone's calls and its other notifications
        // under one app: the call keeps its own bead (ring, buttons), before
        // and after the others, and they keep sharing theirs.
        NotificationCenter c;
        c.advance(0);
        const QString kdc = u"org.kde.kdeconnect.daemon"_s;
        const QVariantList mute{QVariantMap{{u"key"_s, u"1"_s}, {u"label"_s, u"Mute Call"_s}, {u"role"_s, u"mute"_s}}};
        c.add(note(1, kdc, u"Chat"_s));
        c.add(note(2, kdc, u"Phone"_s, {{u"kind"_s, u"call"_s}, {u"persistent"_s, true}, {u"actions"_s, mute}}));
        c.add(note(3, kdc, u"Chat"_s));
        QCOMPARE(c.beads()->count(), 2);
        QVariantMap call, rest;
        for (int i = 0; i < c.beads()->count(); ++i) {
            const QVariantMap r = c.beads()->get(i);
            (r.value(u"kind"_s).toString() == u"call"_s ? call : rest) = r;
        }
        QCOMPARE(call.value(u"ids"_s).toList(), QVariantList{2u});
        QCOMPARE(rest.value(u"kind"_s).toString(), u"plain"_s);
        QCOMPARE(rest.value(u"count"_s).toInt(), 2);
        QVERIFY(call.value(u"key"_s) != rest.value(u"key"_s));
        // Its action keeps what it does, for the pill's button.
        QCOMPARE(c.quickReplies(2).value(0).toMap().value(u"role"_s).toString(), u"mute"_s);
        // The others run down and dock; the call stays.
        c.advance(60 * 1000);
        QCOMPARE(c.phase(1), u"docked"_s);
        QCOMPARE(c.phase(3), u"docked"_s);
        QCOMPARE(c.phase(2), u"showing"_s);
        QCOMPARE(c.beads()->count(), 1);
        QCOMPARE(c.beads()->get(0).value(u"kind"_s).toString(), u"call"_s);
    }

    void aGroupIsSummarized()
    {
        NotificationCenter c;
        c.advance(0);
        c.add(note(1, u"Mail"_s, u"Ben"_s));
        c.add(note(2, u"Mail"_s, u"Priya"_s));
        QCOMPARE(c.beads()->get(0).value(u"title"_s).toString(), u"Mail · 2 new"_s);
        QCOMPARE(c.beads()->get(0).value(u"text"_s).toString(), u"Priya and Ben"_s);
        c.add(note(3, u"Mail"_s, u"Ana"_s));
        c.add(note(4, u"Mail"_s, u"Sam"_s));
        QCOMPARE(c.beads()->get(0).value(u"text"_s).toString(), u"Sam, Ana and 2 others"_s);
    }

    void quickRepliesAndChoices()
    {
        NotificationCenter c;
        c.advance(0);
        const QVariantList actions{QVariantMap{{u"key"_s, u"yes"_s}, {u"label"_s, u"Yes"_s}},
                                   QVariantMap{{u"key"_s, u"no"_s}, {u"label"_s, u"No"_s}},
                                   QVariantMap{{u"key"_s, u"later"_s}, {u"label"_s, u"Later"_s}}};
        c.add(note(5, u"Chat"_s, u"Ann"_s, {{u"actions"_s, actions}, {u"hasReply"_s, true}, {u"hasDefault"_s, true}}));
        const QVariantList quick = c.quickReplies(5);
        QCOMPARE(quick.size(), 3); // at most three (rule 6.4), Reply first
        QCOMPARE(quick[0].toMap().value(u"key"_s).toString(), u"reply"_s);
        QCOMPARE(quick[2].toMap().value(u"key"_s).toString(), u"no"_s);

        QSignalSpy action(&c, &NotificationCenter::actionRequested);
        QSignalSpy close(&c, &NotificationCenter::closeRequested);
        QSignalSpy replyField(&c, &NotificationCenter::replyFieldRequested);
        c.choose(u"notification.action"_s, {{u"id"_s, u"5"_s}, {u"key"_s, u"later"_s}});
        QCOMPARE(action.last().at(1).toString(), u"later"_s);
        c.choose(u"notification.open"_s, {{u"id"_s, u"5"_s}});
        QCOMPARE(action.last().at(1).toString(), u"default"_s);
        c.choose(u"notification.reply"_s, {{u"id"_s, u"5"_s}});
        QCOMPARE(replyField.count(), 1);
        c.reply(5, u"on my way"_s);
        QCOMPARE(c.lastAction(), u"reply:5:on my way"_s);
        c.choose(u"notification.snooze"_s, {{u"id"_s, u"5"_s}, {u"choice"_s, u"10min"_s}});
        QCOMPARE(c.phase(5), u"snoozed"_s);
        c.advance(10 * 60 * 1000);
        QCOMPARE(c.phase(5), u"showing"_s);
        c.choose(u"notification.dismiss"_s, {{u"id"_s, u"5"_s}});
        QCOMPARE(close.count(), 1);
        QCOMPARE(c.phase(5), QString());
    }

    void appTimeoutAndOpenWithoutDefault()
    {
        NotificationCenter c;
        c.advance(0);
        const QVariantList actions{QVariantMap{{u"key"_s, u"yes"_s}, {u"label"_s, u"Yes"_s}}};
        c.add(note(1, u"Chat"_s, u"Ann"_s, {{u"actions"_s, actions}, {u"hasDefault"_s, true}, {u"expireTimeout"_s, 2000}}));
        c.add(note(2, u"Mail"_s, u"Bob"_s, {{u"actions"_s, actions}, {u"resident"_s, true}, {u"expireTimeout"_s, 2000}}));
        QSignalSpy expire(&c, &NotificationCenter::expireRequested);
        QSignalSpy launch(&c, &NotificationCenter::launchRequested);
        QSignalSpy action(&c, &NotificationCenter::actionRequested);
        c.advance(2000);
        // Expired: it waits in recall, actions dimmed; resident ones stay live.
        QCOMPARE(expire.count(), 1);
        QCOMPARE(expire.first().at(0).toUInt(), 1u);
        QCOMPARE(c.phase(1), u"docked"_s);
        QVERIFY(c.notification(1).value(u"expired"_s).toBool());
        QVERIFY(c.quickReplies(1).isEmpty());
        QVERIFY(!openEnabled(c.notificationMenu(1)));
        QCOMPARE(c.quickReplies(2).size(), 1);
        // Open on an expired one, or one with no default action, starts the app.
        c.setFields(1, {{u"launchable"_s, true}});
        QVERIFY(openEnabled(c.notificationMenu(1)));
        c.open(1);
        QCOMPARE(launch.count(), 1);
        QCOMPARE(action.count(), 0);
        QCOMPARE(c.lastAction(), u"launch:1"_s);
        // A replacement is live again.
        c.update(note(1, u"Chat"_s, u"Ann again"_s, {{u"expireTimeout"_s, 0}}));
        QVERIFY(!c.notification(1).value(u"expired"_s).toBool());
        c.open(1);
        QCOMPARE(action.last().at(1).toString(), u"default"_s);
    }

    void pillsGrowAwayFromTheEdge()
    {
        // The renderer's pillGrowth follows the core (listgeometry_test has
        // every placement): up on the bottom edge, down on the top edge, and
        // on a side edge away from the corner the clock sits in.
        NotificationCenter c;
        c.useFallbackAnchor(1280, 800); // bottom center
        QCOMPARE(c.pillGrowth(), -1);
        c.setEdge(u"top"_s);
        c.setClockRect({618, 6, 44, 44});
        c.setRecallRect({586, 12, 32, 32});
        c.setFootprint({586, 6, 76, 44});
        QCOMPARE(c.pillGrowth(), 1);
        c.setEdge(u"right"_s);
        c.setClockRect({1230, 750, 44, 44});
        c.setRecallRect({1236, 718, 32, 32});
        c.setFootprint({1230, 718, 44, 76});
        QCOMPARE(c.pillGrowth(), -1); // the bottom corner
        c.setClockRect({1230, 6, 44, 44});
        c.setRecallRect({1236, 50, 32, 32});
        c.setFootprint({1230, 6, 44, 76});
        QCOMPARE(c.pillGrowth(), 1); // the top corner
    }

    void theAnchorMovesInOneStep()
    {
        // A move of The Timepiece arrives whole: one anchorChanged, and the
        // beads go straight to the new place (never a mix of old and new).
        NotificationCenter c;
        c.useFallbackAnchor(1280, 800);
        c.advance(0);
        c.add(note(1, u"Chat"_s, u"Ann"_s));
        QSignalSpy moved(&c, &NotificationCenter::anchorChanged);
        c.setAnchor(u"top"_s, {586, 6, 76, 44}, {618, 6, 44, 44}, {586, 12, 32, 32});
        QCOMPARE(moved.count(), 1);
        QCOMPARE(c.pillGrowth(), 1);
        QVERIFY(c.beads()->get(0).value(u"cy"_s).toReal() > 50); // under The Timepiece
        c.setAnchor(u"top"_s, {586, 6, 76, 44}, {618, 6, 44, 44}, {586, 12, 32, 32});
        QCOMPARE(moved.count(), 1); // the same place: nothing
    }

    void sizesFollowTheTimepiecesClock()
    {
        // Zoomed or resized, The Timepiece reports a new clock; the beads
        // follow at once.
        NotificationCenter c;
        c.setScreenSize({1920, 1080});
        c.useFallbackAnchor(1920, 1080);
        QCOMPARE(c.beadSize(), 65.0);
        QSignalSpy moved(&c, &NotificationCenter::anchorChanged);
        c.setAnchor(u"bottom"_s, {860, 990, 200, 84}, {918, 990, 84, 84}, {886, 1016, 32, 32});
        QCOMPARE(moved.count(), 1);
        QCOMPARE(c.beadSize(), 84.0);
        QCOMPARE(c.pillLength(), 420.0);
    }

    void recallZooms()
    {
        NotificationCenter c;
        c.setScreenSize({1920, 1080});
        c.useFallbackAnchor(1920, 1080);
        c.advance(0);
        c.add(note(1, u"Chat"_s, u"Ann"_s));
        c.setRecallZoom(2);
        QCOMPARE(c.beadSize(), 65.0); // only recall zooms
        c.setRecallOpen(true);
        QCOMPARE(c.beadSize(), 130.0);
        QCOMPARE(c.zoom(), 2.0);
        c.setRecallZoom(9); // clamped, live
        QCOMPARE(c.beadSize(), 195.0);
        QCOMPARE(c.phase(1), u"showing"_s); // no bead folded for it
        c.setRecallOpen(false);
        QCOMPARE(c.beadSize(), 65.0);
    }

    void menusFromTheCenter()
    {
        NotificationCenter c;
        c.advance(0);
        c.add(note(1, u"Chat"_s, u"Ann"_s));
        QVERIFY(c.notificationMenu(1).contains(u"\"label\":\"Ann\""_s));
        QVERIFY(c.historyMenu().contains(u"1 notification"_s));
    }

    void overflowCapsBeadsAndScrollsRecall()
    {
        NotificationCenter c;
        c.useFallbackAnchor(1280, 400);
        c.setScreenSize({1280, 400});
        c.setMotionScale(0);
        c.advance(0);
        // A 400 px screen takes the smallest clock (44): rows 62 apart.
        QCOMPARE(c.rowStep(), 62.0);
        QCOMPARE(c.beadSize(), 44.0);
        QCOMPARE(c.recallFit(), 4);
        for (uint id = 1; id <= 10; ++id) {
            c.add(note(id, u"App%1"_s.arg(id), u"t"_s));
        }
        int showing = 0;
        for (int i = 0; i < c.beads()->count(); ++i) {
            showing += c.beads()->get(i).value(u"docking"_s).toBool() ? 0 : 1;
        }
        QCOMPARE(showing, 5);
        QCOMPARE(c.phase(5), u"docked"_s); // the five oldest folded early
        QCOMPARE(c.phase(6), u"showing"_s);
        c.setRecallOpen(true);
        // One continuous list: four whole rows, and the fifth cut off and
        // faded at the band's far edge, where the list goes on.
        QCOMPARE(c.recall()->count(), 5);
        QCOMPARE(c.recallOlder(), 6);
        QCOMPARE(c.recall()->get(0).value(u"nid"_s).toUInt(), 10u);
        QCOMPARE(c.recall()->get(3).value(u"cut"_s).toReal(), 0.0);
        QVERIFY(c.recall()->get(4).value(u"cut"_s).toReal() > 0.3);
        // "N more" is past the far edge and on screen, the buttons before the
        // near one.
        QVERIFY(c.recallMoreAt().y() - 13 >= 0);
        QVERIFY(c.recallBand().top() > c.recallMoreAt().y());
        QVERIFY(c.recallBand().bottom() < c.recallControlsAt().y());
        const qreal newest = c.recall()->get(0).value(u"cy"_s).toReal();
        // Scrolled by pixels, not rows: the newest is cut at the near edge.
        c.setRecallOffset(30);
        QCOMPARE(c.recallOffset(), 30.0);
        QVERIFY(c.recall()->get(0).value(u"cut"_s).toReal() > 0.2);
        c.setRecallOffset(-50);
        QCOMPARE(c.recallOffset(), 0.0);
        c.scrollRecall(100); // clamped to the oldest
        QCOMPARE(c.recallScroll(), 6);
        QCOMPARE(c.recallOffset(), 6 * c.rowStep());
        QCOMPARE(c.recallOlder(), 0);
        QCOMPARE(c.recall()->count(), 4); // the oldest is whole: nothing cut
        QCOMPARE(c.recall()->get(0).value(u"nid"_s).toUInt(), 4u);
        QCOMPARE(c.recall()->get(0).value(u"cy"_s).toReal(), newest);
        c.scrollRecall(-1);
        QCOMPARE(c.recallScroll(), 5);
        c.setRecallOpen(false);
        c.setRecallOpen(true);
        QCOMPARE(c.recallScroll(), 0); // opens on the newest
    }

    // On all ten placements, with no, few and many rows: the buttons' row is
    // the same, nearest the recall button, and no row ever reaches it, while
    // rows come and go and the list scrolls (maintainer, 2026-12-16).
    void theButtonsStandStill()
    {
        const double W = 1280, H = 800;
        for (const PlacedAnchor &p : tenPlacements(W, H)) {
            const QString name = QString::fromStdString(p.name);
            const auto rect = [](const ticktock::notifications::Rect &r) { return QRectF(r.x, r.y, r.w, r.h); };
            NotificationCenter c;
            c.setMotionScale(0);
            c.advance(0);
            c.setScreenSize({W, H});
            c.setAnchor(QString::fromLatin1(ticktock::notifications::edgeName(p.anchor.edge)), rect(p.anchor.footprint), rect(p.anchor.clock), rect(p.anchor.recall));
            c.setRecallOpen(true);
            const QPointF at = c.recallControlsAt();
            const double sign = c.pillGrowth(), half = 18 * c.uiScale();
            const auto holds = [&](const char *when) {
                const QString where = name + u' ' + QString::fromLatin1(when);
                QVERIFY2(c.recallControlsAt() == at, qPrintable(where));
                const QRectF band = c.recallBand();
                const double nearEdge = sign > 0 ? band.top() : band.bottom();
                // The band, which every row is cut to, begins past them.
                QVERIFY2(sign * (nearEdge - at.y()) > half, qPrintable(where));
                // Nearer the recall button than the newest whole row.
                for (int i = 0; i < c.recall()->count(); ++i) {
                    const QVariantMap r = c.recall()->get(i);
                    if (r.value(u"cut"_s).toReal() == 0) {
                        QVERIFY2(std::abs(r.value(u"cy"_s).toReal() - p.anchor.recall.cy()) > std::abs(at.y() - p.anchor.recall.cy()), qPrintable(where));
                    }
                }
            };
            QCOMPARE(c.recall()->count(), 0);
            holds("empty");
            for (uint id = 1; id <= 3; ++id) {
                c.add(note(id, u"App%1"_s.arg(id), u"t"_s));
            }
            holds("few");
            for (uint id = 4; id <= 40; ++id) {
                c.add(note(id, u"App%1"_s.arg(id), u"t"_s));
            }
            holds("many");
            QVERIFY(c.recallOlder() > 0);
            // The count at the far end, where the list goes on, on screen.
            const QPointF more = c.recallMoreAt();
            QVERIFY2(sign * (more.y() - (sign > 0 ? c.recallBand().bottom() : c.recallBand().top())) > 0, qPrintable(name));
            QVERIFY2(more.y() - half >= 0 && more.y() + half <= H, qPrintable(name));
            c.setRecallOffset(c.rowStep() / 2);
            holds("half a row on");
            c.scrollRecall(1000);
            holds("at the oldest");
            for (uint id = 40; id > 2; --id) {
                c.dismiss(id);
            }
            holds("dismissed down to two");
            c.dismiss(1);
            c.dismiss(2);
            holds("empty again");
        }
    }

    // The wide digital clock is a capsule, lying or standing: the beads and
    // pills are as beside a round clock of its thickness, and they start
    // beside its footprint, also when it is a bead.
    void besideACapsuleClock()
    {
        NotificationCenter c;
        c.setMotionScale(0);
        c.advance(0);
        c.setScreenSize({1280, 800});
        c.add(note(1, u"App"_s, u"t"_s));
        const auto sizes = [&] { return QList<qreal>{c.beadSize(), c.pillLength(), c.pillThickness(), c.rowStep(), c.uiScale()}; };
        c.setAnchor(u"bottom"_s, {498, 746, 284, 48}, {616, 746, 48, 48}, {581, 753, 35, 35});
        const QList<qreal> round = sizes();
        // Lying on the bottom edge.
        c.setAnchor(u"bottom"_s, {467, 746, 346, 48}, {616, 746, 110, 48}, {581, 753, 35, 35});
        QCOMPARE(sizes(), round);
        // Standing on the right edge, clock at the bottom.
        c.setAnchor(u"right"_s, {1226, 470, 48, 324}, {1226, 684, 48, 110}, {1233, 649, 35, 35});
        QCOMPARE(sizes(), round);
        QCOMPARE(c.pillGrowth(), -1);
        const QVariantMap b = c.beads()->get(0);
        QCOMPARE(b.value(u"cy"_s).toReal(), 666.5); // level with the recall button
        QVERIFY(b.value(u"cx"_s).toReal() + c.beadSize() / 2 < 1226);
        // Folded to its own capsule there: docking on its middle.
        c.setAnchor(u"right"_s, {1226, 684, 48, 110}, {1226, 684, 48, 110}, {1226, 684, 48, 110});
        QCOMPARE(sizes(), round);
        QCOMPARE(c.pillGrowth(), -1);
        QCOMPARE(c.dockPoint(), QPointF(1250, 739));
        // And on the bottom edge, as a bead lying in the corner.
        c.setAnchor(u"bottom"_s, {1164, 746, 110, 48}, {1164, 746, 110, 48}, {1164, 746, 110, 48});
        QCOMPARE(sizes(), round);
        QCOMPARE(c.dockPoint(), QPointF(1219, 770));
        QCOMPARE(c.pillSide(), -1); // room for a pill on that side only
    }

    void clearedRowsLeaveForTheButton()
    {
        NotificationCenter c;
        c.useFallbackAnchor(1280, 800);
        c.setScreenSize({1280, 800});
        c.advance(0);
        c.setRecallZoom(1.5);
        for (uint id = 1; id <= 3; ++id) {
            c.add(note(id, u"App%1"_s.arg(id), u"t"_s));
        }
        c.setRecallOpen(true);
        const qreal size = c.beadSize();
        const QPointF at = c.recallControlsAt();
        QSignalSpy removed(c.recall(), &QAbstractItemModel::rowsRemoved);
        QSignalSpy closed(&c, &NotificationCenter::closeRequested);
        c.clearRecall(60);
        // Everything is cleared and recall is closed: nobody waits.
        QCOMPARE(closed.count(), 3);
        QCOMPARE(c.waitingCount(), 0);
        QVERIFY(!c.recallOpen());
        // The rows are still there to be drawn, the same ones, as large as
        // they were; the oldest goes first, the newest last.
        QVERIFY(c.clearing());
        QCOMPARE(c.recall()->count(), 3);
        QCOMPARE(removed.count(), 0);
        QCOMPARE(c.beadSize(), size);
        QCOMPARE(c.recallControlsAt(), at);
        QCOMPARE(c.recall()->get(0).value(u"nid"_s).toUInt(), 3u);
        QCOMPARE(c.recall()->get(0).value(u"leaving"_s).toInt(), 2);
        QCOMPARE(c.recall()->get(2).value(u"leaving"_s).toInt(), 0);
        QTRY_VERIFY(!c.clearing());
        QCOMPARE(c.recall()->count(), 0);
        QVERIFY(c.beadSize() < size); // recall's zoom went with it

        // The layer says when they have left; after that nothing changes.
        c.add(note(5, u"App"_s, u"t"_s));
        c.setRecallOpen(true);
        c.clearRecall(60000);
        QVERIFY(c.clearing());
        c.leavingDone();
        QVERIFY(!c.clearing());
        QCOMPARE(c.recall()->count(), 0);

        // Opened again at once: the new list, not the leaving one.
        c.add(note(7, u"App"_s, u"t"_s));
        c.setRecallOpen(true);
        c.clearRecall(5000);
        c.add(note(8, u"App"_s, u"t"_s));
        c.setRecallOpen(true);
        QVERIFY(!c.clearing());
        QCOMPARE(c.recall()->count(), 1);
        QCOMPARE(c.recall()->get(0).value(u"leaving"_s).toInt(), -1);
        // Reduced motion: at once.
        c.clearRecall(0);
        QVERIFY(!c.clearing());
        QCOMPARE(c.recall()->count(), 0);
    }

    // Motion study "A notification arrives while the list is open": it in the open list pushes
    // the rows one place, and what it pushes past the far edge is drawn until
    // it has got there. Nothing else counts as a push.
    void aNewcomerPushesTheOpenList()
    {
        NotificationCenter c;
        c.useFallbackAnchor(1280, 400);
        c.setScreenSize({1280, 400});
        c.advance(0);
        for (uint id = 1; id <= 10; ++id) {
            c.add(note(id, u"App%1"_s.arg(id), u"t"_s));
        }
        const auto pushed = [&c](int row) {
            return c.recall()->get(row).value(u"pushed"_s).toPointF();
        };
        // No animation: five rows before and after, and no push.
        c.setRecallOpen(true);
        c.add(note(11, u"New"_s, u"t"_s));
        QVERIFY(!c.recallSliding());
        QCOMPARE(c.recall()->count(), 5);
        QCOMPARE(pushed(1), QPointF());
        QVERIFY(!c.recall()->get(0).value(u"fresh"_s).toBool());
        c.setRecallOpen(false);

        c.setRecallSlideMs(100);
        c.setRecallOpen(true);
        for (int i = 0; i < 5; ++i) {
            QVERIFY(!c.recall()->get(i).value(u"fresh"_s).toBool()); // opening is not arriving
            QCOMPARE(pushed(i), QPointF());
        }
        bool told = false;
        connect(&c, &NotificationCenter::recallSlidingChanged, this, [&] {
            // Before the rows move, so their dimming is animated too.
            told = told || (c.recallSliding() && c.recall()->get(0).value(u"nid"_s).toUInt() == 11u);
        });
        c.add(note(12, u"Newer"_s, u"t"_s));
        QVERIFY(told);
        QVERIFY(c.recallSliding());
        QVERIFY(c.recall()->get(0).value(u"fresh"_s).toBool());
        QCOMPARE(c.recall()->get(1).value(u"nid"_s).toUInt(), 11u);
        QVERIFY(!c.recall()->get(1).value(u"fresh"_s).toBool());
        for (int i = 1; i < 6; ++i) {
            QCOMPARE(pushed(i), QPointF(c.pushSerial(), -c.rowStep())); // up, on the bottom edge
        }
        // The sixth has left the band, and goes once the slide is over.
        QCOMPARE(c.recall()->count(), 6);
        QCOMPARE(c.recall()->get(5).value(u"cut"_s).toReal(), 1.0);
        // A second one meanwhile: two rows past the edge.
        const int first = c.pushSerial();
        c.add(note(13, u"Newest"_s, u"t"_s));
        QCOMPARE(c.pushSerial(), first + 1);
        QCOMPARE(c.recall()->count(), 7);
        QTRY_VERIFY(!c.recallSliding());
        QCOMPARE(c.recall()->count(), 5);

        // The scroll, the zoom, The Timepiece and an update of the newest
        // push nothing. (A row that goes closes its gap: aDismissalClosesTheGap.)
        c.remove(13);
        c.remove(9);
        QTRY_VERIFY(!c.recallSliding());
        const int serial = c.pushSerial();
        const QPointF was = pushed(2);
        c.scrollRecall(1);
        c.scrollRecall(-1);
        c.setRecallZoom(1.5);
        c.setRecallZoom(1);
        c.setAnchor(u"top"_s, QRectF(500, 0, 280, 44), QRectF(618, 0, 44, 44), QRectF(580, 6, 32, 32));
        c.useFallbackAnchor(1280, 400);
        QCOMPARE(pushed(2), was);
        c.update(note(12, u"Newer"_s, u"again"_s));
        QCOMPARE(c.pushSerial(), serial);
        QVERIFY(!c.recallSliding());

        // Replaced by its app, one goes to the newest place past the others.
        QCOMPARE(c.recall()->get(2).value(u"nid"_s).toUInt(), 10u);
        c.update(note(10, u"App10"_s, u"again"_s));
        QCOMPARE(c.recall()->get(0).value(u"nid"_s).toUInt(), 10u);
        QVERIFY(!c.recall()->get(0).value(u"fresh"_s).toBool());
        QCOMPARE(pushed(0), QPointF(serial + 1, 2 * c.rowStep()));
        QCOMPARE(pushed(1), QPointF(serial + 1, -c.rowStep()));
        QCOMPARE(pushed(2), QPointF(serial + 1, -c.rowStep()));
        QCOMPARE(pushed(3).x() == serial + 1, false);
        // Cleared meanwhile: only the rows in sight leave.
        c.clearRecall(5000);
        QVERIFY(!c.recallSliding());
        for (const QVariantMap &r : c.recall()->rows()) {
            QVERIFY(r.value(u"cut"_s).toReal() < 1);
        }
    }

    // A row that leaves the open list (dismissed, closed by its app,
    // snoozed) fades out where it was while the others close its gap by
    // sliding, as the list makes room for a newcomer (maintainer,
    // 2026-12-17). On the bottom edge the older rows are above it and come
    // down one place.
    void aDismissalClosesTheGap()
    {
        const auto at = [](NotificationCenter &c, uint id) {
            for (const QVariantMap &r : c.recall()->rows()) {
                if (r.value(u"nid"_s).toUInt() == id) {
                    return r;
                }
            }
            return QVariantMap();
        };
        const auto pushed = [&at](NotificationCenter &c, uint id) {
            return at(c, id).value(u"pushed"_s).toPointF();
        };
        const auto gone = [](NotificationCenter &c) {
            QList<uint> out;
            for (const QVariantMap &r : c.recall()->rows()) {
                if (r.value(u"gone"_s).toBool()) {
                    out << r.value(u"nid"_s).toUInt();
                }
            }
            return out;
        };
        NotificationCenter c;
        c.useFallbackAnchor(1280, 400);
        c.setScreenSize({1280, 400});
        c.advance(0);
        for (uint id = 1; id <= 10; ++id) {
            c.add(note(id, u"App%1"_s.arg(id), u"t"_s));
        }
        c.setRecallSlideMs(100);
        c.setRecallOpen(true);
        const qreal step = c.rowStep();
        const QRectF band = c.recallBand();
        QSignalSpy closed(&c, &NotificationCenter::closeRequested);
        bool told = false;
        connect(&c, &NotificationCenter::recallSlidingChanged, this, [&] {
            // Before the rows move, so their dimming is animated too.
            told = told || (c.recallSliding() && !at(c, 9).isEmpty());
        });
        // The second row goes: the newest stays, the older ones come down,
        // and the next older one comes in at the far edge. It fades where it
        // was drawn, taking nothing.
        int serial = c.pushSerial();
        const qreal nineAt = at(c, 9).value(u"cy"_s).toReal();
        QVERIFY(!at(c, 9).value(u"gone"_s).toBool());
        c.dismiss(9);
        QCOMPARE(closed.count(), 1);
        QVERIFY(told);
        QVERIFY(c.recallSliding());
        QCOMPARE(c.pushSerial(), serial + 1);
        QCOMPARE(pushed(c, 10), QPointF());
        for (uint id : {8u, 7u, 6u, 5u}) {
            QCOMPARE(pushed(c, id), QPointF(serial + 1, step));
        }
        QCOMPARE(gone(c), QList<uint>{9u});
        QCOMPARE(at(c, 9).value(u"cy"_s).toReal(), nineAt);
        QCOMPARE(c.recall()->count(), 6); // five, and the one fading
        QCOMPARE(c.recallBand(), band);
        // Another one quickly: from where they are, one place more.
        c.dismiss(8);
        QCOMPARE(c.pushSerial(), serial + 2);
        QCOMPARE(pushed(c, 7), QPointF(serial + 2, step));
        QCOMPARE(pushed(c, 10), QPointF());
        QCOMPARE(gone(c), (QList<uint>{9u, 8u}));
        QVERIFY(c.recallSliding());
        QTRY_VERIFY(!c.recallSliding());
        QCOMPARE(gone(c), QList<uint>());
        QCOMPARE(c.recall()->count(), 5);
        QCOMPARE(c.recallBand(), band);

        // Its app closing one, and a snooze: the same way.
        serial = c.pushSerial();
        c.remove(7);
        QCOMPARE(c.pushSerial(), serial + 1);
        QCOMPARE(pushed(c, 6), QPointF(serial + 1, step));
        QCOMPARE(gone(c), QList<uint>{7u});
        QTRY_VERIFY(!c.recallSliding());
        c.snooze(6, u"10min"_s);
        QCOMPARE(c.pushSerial(), serial + 2);
        QCOMPARE(pushed(c, 5), QPointF(serial + 2, step));
        QCOMPARE(gone(c), QList<uint>{6u});
        QTRY_VERIFY(!c.recallSliding());
        // No motion: at once, as before, with nothing left to fade.
        serial = c.pushSerial();
        c.setRecallSlideMs(0);
        c.dismiss(5);
        QCOMPARE(c.pushSerial(), serial);
        QVERIFY(!c.recallSliding());
        QCOMPARE(gone(c), QList<uint>());
        c.setRecallSlideMs(100);

        // Scrolled to the oldest, the oldest goes: the list can't go past its
        // end, so the newer rows go up one place, and one comes in at the
        // near edge.
        QCOMPARE(c.recall()->get(0).value(u"nid"_s).toUInt(), 10u); // 10, 4, 3, 2, 1
        for (uint id = 11; id <= 14; ++id) {
            c.add(note(id, u"App%1"_s.arg(id), u"t"_s));
        }
        QTRY_VERIFY(!c.recallSliding());
        c.scrollRecall(100);
        const int scrolled = c.recallScroll();
        QVERIFY(scrolled > 0);
        QCOMPARE(at(c, 1).value(u"cut"_s).toReal(), 0.0);
        const qreal newestY = c.recall()->get(0).value(u"cy"_s).toReal();
        serial = c.pushSerial();
        c.dismiss(1);
        QCOMPARE(c.recallScroll(), scrolled - 1);
        QCOMPARE(c.pushSerial(), serial + 1);
        for (uint id : {2u, 3u, 4u}) {
            QCOMPARE(pushed(c, id), QPointF(serial + 1, -step));
        }
        QCOMPARE(c.recall()->get(0).value(u"cy"_s).toReal(), newestY);
        QCOMPARE(pushed(c, c.recall()->get(0).value(u"nid"_s).toUInt()), QPointF(serial + 1, -step));
        QTRY_VERIFY(!c.recallSliding());
        c.setRecallOpen(false);

        // The band gets shorter when the rows are in: five rows, the fifth
        // cut off; one goes and four fit whole.
        NotificationCenter d;
        d.useFallbackAnchor(1280, 400);
        d.setScreenSize({1280, 400});
        d.advance(0);
        for (uint id = 1; id <= 5; ++id) {
            d.add(note(id, u"App%1"_s.arg(id), u"t"_s));
        }
        d.setRecallSlideMs(100);
        d.setRecallOpen(true);
        const QRectF five = d.recallBand();
        QVERIFY(at(d, 1).value(u"cut"_s).toReal() > 0.3);
        d.dismiss(4);
        QCOMPARE(pushed(d, 1), QPointF(d.pushSerial(), step));
        QCOMPARE(at(d, 1).value(u"cut"_s).toReal(), 0.0);
        QCOMPARE(d.recallBand(), five);
        QTRY_VERIFY(!d.recallSliding());
        QVERIFY(d.recallBand().height() < five.height());
        QVERIFY(d.recallBand().bottom() == five.bottom()); // the near edge stays

        // The last row: nothing is left to move; it fades.
        NotificationCenter e;
        e.useFallbackAnchor(1280, 400);
        e.setScreenSize({1280, 400});
        e.advance(0);
        e.add(note(1, u"Only"_s, u"t"_s));
        e.setRecallSlideMs(100);
        e.setRecallOpen(true);
        serial = e.pushSerial();
        e.dismiss(1);
        QCOMPARE(e.pushSerial(), serial);
        QCOMPARE(gone(e), QList<uint>{1u});
        QTRY_VERIFY(!e.recallSliding());
        QCOMPARE(e.recall()->count(), 0);

        // Clear all from D-Bus: every row at once, none fades one at a time.
        NotificationCenter f;
        f.useFallbackAnchor(1280, 400);
        f.setScreenSize({1280, 400});
        f.advance(0);
        f.add(note(1, u"One"_s, u"t"_s));
        f.add(note(2, u"Two"_s, u"t"_s));
        f.setRecallSlideMs(100);
        f.setRecallOpen(true);
        f.clearAll();
        QCOMPARE(f.recall()->count(), 0);
        QVERIFY(!f.recallSliding());
    }

    // Motion study "A notification changes its text": said for a
    // replacement with other words, not for a job's changing text, the same
    // words again or another notification.
    void aReplacementIsRewritten()
    {
        NotificationCenter c;
        c.advance(0);
        QSignalSpy rewritten(&c, &NotificationCenter::rewritten);
        c.add(note(1, u"Mail"_s, u"10 of 40"_s));
        c.add(note(2, u"Chat"_s, u"Ann"_s));
        QCOMPARE(rewritten.count(), 0);
        c.advance(1000);
        const qreal arc = c.fraction(1, 0);
        QVERIFY(arc < 0.9);
        c.update(note(1, u"Mail"_s, u"30 of 40"_s));
        QCOMPARE(rewritten.count(), 1);
        QCOMPARE(rewritten.at(0).at(1).toReal(), arc); // it fills from there
        QCOMPARE(c.fraction(1, 0), 1.0);
        QString key;
        for (const QVariantMap &r : c.beads()->rows()) {
            if (r.value(u"nid"_s).toUInt() == 1) {
                key = r.value(u"key"_s).toString();
            }
        }
        QCOMPARE(rewritten.at(0).at(0).toString(), key);
        c.update(note(1, u"Mail"_s, u"30 of 40"_s));
        QCOMPARE(rewritten.count(), 1);
        c.setFields(1, {{u"text"_s, u"file 7"_s}});
        QCOMPARE(rewritten.count(), 1);
        // In the open list its row says it (its bead is there too, not seen).
        c.setRecallOpen(true);
        c.update(note(1, u"Mail"_s, u"40 of 40"_s));
        QStringList keys;
        for (const auto &args : rewritten) {
            keys << args.at(0).toString();
        }
        QVERIFY(keys.contains(u"r1"_s));
    }

    void muteAndDoNotDisturb()
    {
        NotificationCenter c;
        c.advance(0);
        QSignalSpy arrived(&c, &NotificationCenter::arrived);
        c.add(note(1, u"Noisy"_s, u"a"_s));
        QCOMPARE(arrived.count(), 1); // showing: its sound
        QSignalSpy mute(&c, &NotificationCenter::muteChanged);
        c.choose(u"notification.mute"_s, {{u"id"_s, u"1"_s}});
        QCOMPARE(mute.count(), 1);
        c.add(note(2, u"Noisy"_s, u"b"_s));
        QCOMPARE(c.phase(2), u"docked"_s);
        c.setDoNotDisturb(true);
        c.add(note(3, u"Other"_s, u"c"_s));
        QCOMPARE(c.phase(3), u"docked"_s);
        QCOMPARE(arrived.count(), 1); // muted and Do not disturb: silent
        // Never to expire is not critical: quiet too (Plasma's "Widget
        // Removed" stayed on screen in Do not disturb, with no countdown).
        c.add(note(6, u"Plasma"_s, u"Widget Removed"_s, {{u"persistent"_s, true}}));
        QCOMPARE(c.phase(6), u"docked"_s);
        c.add(note(7, u"Alarm"_s, u"Critical"_s, {{u"persistent"_s, true}, {u"critical"_s, true}}));
        QCOMPARE(c.phase(7), u"showing"_s);
        QCOMPARE(arrived.count(), 2);
        c.setDoNotDisturb(false);
        c.add(note(4, u"Other"_s, u"d"_s));
        QCOMPARE(arrived.count(), 3);
        c.update(note(4, u"Other"_s, u"d replaced"_s)); // showing: no second chime (NT-05)
        QCOMPARE(arrived.count(), 3);
        c.add(note(5, u"Quiet"_s, u"e"_s, {{u"silent"_s, true}}));
        QVERIFY(c.silent(5)); // suppress-sound: the layer plays nothing
        QVERIFY(!c.silent(4));
        c.clearAll();
        QCOMPARE(c.describe(), QString());
    }

    void downloadsFill()
    {
        NotificationCenter c;
        c.advance(0);
        c.add(note(9, u"Dolphin"_s, u"Copying"_s, {{u"kind"_s, u"download"_s}}));
        c.setProgress(9, 0.5, true);
        QCOMPARE(c.beads()->get(0).value(u"progress"_s).toReal(), 0.5);
        QCOMPARE(c.beads()->get(0).value(u"kind"_s).toString(), u"download"_s);
        // Its direction and a pause, as the host learns them; one that says
        // nothing of the direction keeps what is known.
        QVERIFY(!c.beads()->get(0).value(u"upload"_s).toBool());
        c.setFields(9, {{u"upload"_s, true}, {u"paused"_s, false}});
        c.setFields(9, {{u"paused"_s, true}});
        QVERIFY(c.beads()->get(0).value(u"upload"_s).toBool());
        QVERIFY(c.beads()->get(0).value(u"paused"_s).toBool());
        QCOMPARE(c.beads()->get(0).value(u"progress"_s).toReal(), 0.5);
    }

    // NT-13: replaced just after it folds, it is not also flying to the button.
    void replaceDuringTheDockFlight()
    {
        NotificationCenter c;
        c.advance(0);
        c.add(note(1, u"Chat"_s, u"Ann"_s));
        c.advance(5000); // folded: docking now
        QCOMPARE(c.phase(1), u"docked"_s);
        c.update(note(1, u"Chat"_s, u"Ann again"_s));
        QCOMPARE(c.phase(1), u"showing"_s);
        for (const QVariantMap &r : c.beads()->rows()) {
            QVERIFY2(!r.value(u"docking"_s).toBool(), "a docking row is left for a showing one");
        }
        QCOMPARE(c.property("waitingCount").toInt(), 0);
    }

    // NT-05: an update to one already showing does not arrive (no chime);
    // a replacement that brings one back from recall does.
    void updateWhileShowingDoesNotArriveAgain()
    {
        NotificationCenter c;
        c.advance(0);
        QSignalSpy arrived(&c, &NotificationCenter::arrived);
        c.add(note(1, u"Player"_s, u"Song 1"_s));
        QCOMPARE(arrived.count(), 1);
        c.update(note(1, u"Player"_s, u"Song 2"_s));
        c.update(note(1, u"Player"_s, u"Song 3"_s));
        QCOMPARE(arrived.count(), 1);
        QCOMPARE(c.notification(1).value(u"title"_s).toString(), u"Song 3"_s);
        c.advance(10000); // folded into recall
        QCOMPARE(c.phase(1), u"docked"_s);
        c.update(note(1, u"Player"_s, u"Song 4"_s));
        QCOMPARE(c.phase(1), u"showing"_s);
        QCOMPARE(arrived.count(), 2);
    }

    // NT-29: "and 1 other" is never written; three are named.
    void groupLineNamesThree()
    {
        NotificationCenter c;
        c.advance(0);
        c.add(note(1, u"Mail"_s, u"Ben"_s, {{u"expireTimeout"_s, 0}}));
        c.add(note(2, u"Mail"_s, u"Priya"_s, {{u"expireTimeout"_s, 0}}));
        c.add(note(3, u"Mail"_s, u"Sam"_s, {{u"expireTimeout"_s, 0}}));
        QString text;
        for (const QVariantMap &r : c.beads()->rows()) {
            text = r.value(u"text"_s).toString();
        }
        QCOMPARE(text, u"Sam, Priya and Ben"_s);
        c.add(note(4, u"Mail"_s, u"Ann"_s, {{u"expireTimeout"_s, 0}}));
        for (const QVariantMap &r : c.beads()->rows()) {
            text = r.value(u"text"_s).toString();
        }
        QCOMPARE(text, u"Ann, Sam and 2 others"_s);
    }

    // NT-30: a reminder shows a time of day, not "now".
    void reminderShowsATime()
    {
        NotificationCenter c;
        c.advance(0);
        c.add(note(1, u"org.kde.kalendarac"_s, u"Ferry"_s, {{u"kind"_s, u"reminder"_s}}));
        QString time;
        for (const QVariantMap &r : c.beads()->rows()) {
            time = r.value(u"time"_s).toString();
        }
        QVERIFY(!time.isEmpty());
        QVERIFY(time != u"now"_s);
    }

    // NT-02: restored ids meet neither the server's nor the download jobs'.
    void restoredIdsMeetNoJobs()
    {
        NotificationCenter first;
        first.advance(0);
        first.add(note(1, u"Chat"_s, u"Ann"_s, {{u"expireTimeout"_s, 0}}));
        first.add(note(2, u"Mail"_s, u"Bob"_s, {{u"expireTimeout"_s, 0}}));
        first.advance(10000);
        const QByteArray json = first.recallSnapshotJson();

        NotificationCenter c;
        c.advance(0);
        c.restoreRecallJson(json);
        const uint jobId = 0x40000001u; // the first download's id (notificationsource.cpp)
        c.add(note(jobId, u"org.kde.dolphin"_s, u"Copying"_s, {{u"kind"_s, u"download"_s}}));
        const QString d = c.describe();
        QVERIFY2(d.contains(u"%1:Chat:docked"_s.arg(0x60000000u)), qPrintable(d));
        QVERIFY2(d.contains(u"%1:Mail:docked"_s.arg(0x60000001u)), qPrintable(d));
        QVERIFY2(d.contains(u"%1:org.kde.dolphin:showing"_s.arg(jobId)), qPrintable(d));
    }

    // NT-03: the 50 ms redraw runs only while an arc runs down; a snooze
    // waits on a single timer.
    void tickerOnlyWhileAnArcRuns()
    {
        NotificationCenter c; // the real clock: schedule() runs
        c.add(note(1, u"Chat"_s, u"Ann"_s));
        QVERIFY(c.ticking());
        c.snooze(1, u"1hour"_s);
        QCOMPARE(c.phase(1), u"snoozed"_s);
        QVERIFY(!c.ticking());
    }

    // Something else that draws steadily steps the arcs: the center's own
    // timer rests, a step makes no row again, and a fold comes in time even
    // if no step does.
    void arcsSteppedFromOutside()
    {
        NotificationCenter c;
        c.setMotionScale(0);
        c.setHideDelay(3000); // the shortest
        c.setSteppedOutside(true);
        c.add(note(1, u"Chat"_s, u"Ann"_s));
        QVERIFY(!c.ticking());
        QSignalSpy clock(&c, &NotificationCenter::clockChanged);
        QSignalSpy changed(&c, &NotificationCenter::changed);
        QTest::qWait(20);
        QCOMPARE(clock.count(), 0);
        c.frame();
        QCOMPARE(clock.count(), 1);
        QCOMPARE(changed.count(), 0);
        QVERIFY(c.fraction(1, 0) < 1);
        QTRY_COMPARE_WITH_TIMEOUT(c.phase(1), u"docked"_s, 5000);
        // Nothing runs down: a step has nothing to draw.
        clock.clear();
        c.frame();
        QCOMPARE(clock.count(), 0);
        // The water stops: the arcs get their own timer back.
        c.add(note(2, u"Chat"_s, u"Ben"_s));
        QVERIFY(!c.ticking());
        c.setSteppedOutside(false);
        QVERIFY(c.ticking());
        QTRY_COMPARE_WITH_TIMEOUT(c.phase(2), u"docked"_s, 5000);
        QVERIFY(!c.ticking());
    }

    // NT-04: a snooze ends on the wall clock, even when the monotonic clock
    // stood still (a suspend).
    void snoozeFollowsTheWallClock()
    {
        NotificationCenter c;
        c.advance(0);
        const QDateTime night(QDate(2026, 12, 7), QTime(23, 0));
        c.setWallClock(night.toMSecsSinceEpoch());
        c.add(note(1, u"Chat"_s, u"Ann"_s, {{u"expireTimeout"_s, 0}}));
        c.snooze(1, u"tomorrow"_s);
        QCOMPARE(c.phase(1), u"snoozed"_s);
        // Ten hours asleep: no monotonic time passed.
        c.setWallClock(QDateTime(QDate(2026, 12, 8), QTime(9, 0, 1)).toMSecsSinceEpoch());
        c.rebaseSnoozes();
        c.advance(0);
        QCOMPARE(c.phase(1), u"showing"_s);
    }

    // NT-12: a snoozed one is kept across a crash, still snoozed.
    void snoozedKeptAcrossARestart()
    {
        const qint64 wall = QDateTime(QDate(2026, 12, 7), QTime(12, 0)).toMSecsSinceEpoch();
        NotificationCenter first;
        first.advance(0);
        first.setWallClock(wall);
        first.add(note(1, u"Chat"_s, u"Ann"_s, {{u"expireTimeout"_s, 0}}));
        first.snooze(1, u"1hour"_s);
        const QByteArray json = first.recallSnapshotJson();

        NotificationCenter c;
        c.advance(0);
        c.setWallClock(wall + 60 * 1000);
        c.restoreRecallJson(json);
        QCOMPARE(c.phase(0x60000000u), u"snoozed"_s);
        c.advance(59 * 60 * 1000);
        QCOMPARE(c.phase(0x60000000u), u"showing"_s);
    }
};

QTEST_GUILESS_MAIN(CenterTest)
#include "center_test.moc"
