// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The lifecycle's rules (artbook rules 6.2, 6.3, 6.5, 6.6, 6.8), with time
// passed in. Qt Test is only the harness: the core is standard C++.

#include <QTest>

#include <dndhours.h>
#include <lifecycle.h>
#include <motion.h>

using namespace ticktock::notifications;

class LifecycleTest : public QObject
{
    Q_OBJECT

    static Incoming plain(Id id, const char *app = "org.kde.kate")
    {
        return {id, app, Kind::Plain, false};
    }

private Q_SLOTS:
    // NT-03: only a running arc (or a bead over the cap) needs redrawing.
    void animatingOnlyWhileAnArcRuns()
    {
        Lifecycle l;
        QVERIFY(!l.animating());
        l.add(plain(1), 0);
        QVERIFY(l.animating());
        l.hold(1, true, 100);
        QVERIFY(!l.animating());
        l.hold(1, false, 200);
        QVERIFY(l.animating());
        l.snooze(1, 60 * 60 * 1000, 300);
        QVERIFY(!l.animating());
        QCOMPARE(l.snoozedUntil(1), Ms(60 * 60 * 1000));
        QVERIFY(l.nextDue(300).has_value()); // the snooze: a timer, not a redraw
    }

    void doNotDisturbHours()
    {
        const auto night = parseDndHours("22:00-07:00");
        QVERIFY(night.has_value());
        QVERIFY(night->contains(22 * 60));
        QVERIFY(night->contains(0));
        QVERIFY(night->contains(7 * 60 - 1));
        QVERIFY(!night->contains(7 * 60));
        QVERIFY(!night->contains(12 * 60));
        const auto day = parseDndHours(" 9:30 - 17:00 ");
        QVERIFY(day.has_value());
        QVERIFY(day->contains(9 * 60 + 30));
        QVERIFY(!day->contains(9 * 60 + 29));
        QVERIFY(!day->contains(17 * 60));
        for (const char *bad : {"", "22:00", "24:00-07:00", "22:60-07:00", "2200-0700", "08:00-08:00", "a-b"}) {
            QVERIFY2(!parseDndHours(bad).has_value(), bad);
        }
    }

    void animationSpeeds()
    {
        // ticktockrc [Animation] AllEffects; standard is today's look.
        QCOMPARE(*parseAnimationSpeed("off"), 0.0);
        QCOMPARE(*parseAnimationSpeed("faster"), 0.5);
        QCOMPARE(*parseAnimationSpeed("fast"), 2.0 / 3);
        QCOMPARE(*parseAnimationSpeed(" Standard "), 1.0);
        QCOMPARE(*parseAnimationSpeed("slow"), 2.0); // an old stored slow: half speed
        QCOMPARE(*parseAnimationSpeed("SLOWER"), 2.0);
        QVERIFY(!parseAnimationSpeed("").has_value());
        QVERIFY(!parseAnimationSpeed("ludicrous").has_value());
    }

    // The animation speed is Plasma's (kdeglobals [KDE]
    // AnimationDurationFactor, the maintainer's decision of 2026-12-25);
    // ticktockrc [Animation] AllEffects only until tick-tock-themes copied it.
    void allEffectsFollowPlasma()
    {
        // Plasma's key wins when set, whatever AllEffects says.
        QCOMPARE(allEffectsFactor(0.5, false, "slower"), 0.5);
        QCOMPARE(allEffectsFactor(2.0, true, "off"), 2.0);
        QCOMPARE(allEffectsFactor(0.0, false, "standard"), 0.0); // 0 is instant
        QCOMPARE(allEffectsFactor(-1.0, false, "slower"), 0.0); // negative reads as 0
        // Absent: AllEffects while not moved, when it is a known step.
        QCOMPARE(allEffectsFactor(std::nullopt, false, "slower"), 2.0);
        QCOMPARE(allEffectsFactor(std::nullopt, false, "off"), 0.0);
        QCOMPARE(allEffectsFactor(std::nullopt, false, "fast"), 2.0 / 3);
        QCOMPARE(allEffectsFactor(std::nullopt, false, "ludicrous"), 1.0);
        QCOMPARE(allEffectsFactor(std::nullopt, false, ""), 1.0);
        // After MovedToPlasma it is ignored: Plasma's absent key is standard.
        QCOMPARE(allEffectsFactor(std::nullopt, true, "slower"), 1.0);
        QCOMPARE(allEffectsFactor(std::nullopt, true, "off"), 1.0);
        // A per-effect key still wins over the all-effects factor.
        QCOMPARE(effectFactor("fast", allEffectsFactor(0.5, false, "")), 2.0 / 3);
        QCOMPARE(effectFactor("off", allEffectsFactor(std::nullopt, true, "slower")), 0.0);
        QCOMPARE(effectFactor("", allEffectsFactor(0.5, false, "slower")), 0.5);
        QCOMPARE(effectFactor("ludicrous", 2.0), 2.0);
    }

    // The hide delay, Do not disturb and muted apps are Plasma's: its key
    // wins; the old one is read only while it is absent and not moved.
    void foldedSettingsReadRules()
    {
        // Plasma's key wins.
        QCOMPARE(foldedSetting<Ms>(7000, false, 10000, 5000), Ms(7000));
        QCOMPARE(foldedSetting<Ms>(7000, true, 10000, 5000), Ms(7000));
        QCOMPARE(foldedSetting<bool>(false, false, true, false), false);
        // Absent: the old key, while not moved.
        QCOMPARE(foldedSetting<Ms>(std::nullopt, false, 10000, 5000), Ms(10000));
        QCOMPARE(foldedSetting<bool>(std::nullopt, false, true, false), true);
        // Absent and no old key: Plasma's default.
        QCOMPARE(foldedSetting<Ms>(std::nullopt, false, std::nullopt, 5000), Ms(5000));
        // After MovedToPlasma the old key is ignored.
        QCOMPARE(foldedSetting<Ms>(std::nullopt, true, 10000, 5000), Ms(5000));
        QCOMPARE(foldedSetting<bool>(std::nullopt, true, true, false), false);
    }

    void hideDelayAsPlasmasPopupTimeout()
    {
        // The copy: seconds as ms; Until dismissed is Plasma's maximum, 2 min.
        QCOMPARE(plasmaPopupTimeout(10000), Ms(10000));
        QCOMPARE(plasmaPopupTimeout(untilDismissed), Ms(120000));
        QCOMPARE(plasmaPopupTimeout(*parseHideDelay("until-dismissed")), Ms(120000));
        // Read: the countdown as Plasma stores it, nothing clamped; 120 s is
        // 120 s, not Until dismissed.
        QCOMPARE(hideDelayFromPlasma(120000), Ms(120000));
        QCOMPARE(hideDelayFromPlasma(5000), Ms(5000));
        QCOMPARE(hideDelayFromPlasma(1000), Ms(1000));
        QCOMPARE(hideDelayFromPlasma(90000), Ms(90000));
        QCOMPARE(hideDelayFromPlasma(0), defaultHideDelay);
        QCOMPARE(hideDelayFromPlasma(-1), defaultHideDelay);
        // A copied old setting keeps its length (Until dismissed: 2 min).
        for (const Ms delay : {Ms(3000), Ms(7000), Ms(60000)}) {
            QCOMPARE(hideDelayFromPlasma(plasmaPopupTimeout(delay)), delay);
        }
        QCOMPARE(hideDelayFromPlasma(plasmaPopupTimeout(untilDismissed)), plasmaMaxPopupTimeout);
        // Lifecycle takes it as it is, with no countdown cap: a 2 min one
        // still runs at 1 min.
        Lifecycle l;
        l.setHideDelay(hideDelayFromPlasma(120000));
        l.add(plain(1), 0);
        QVERIFY(l.tick(60000).empty());
        QCOMPARE(l.fraction(1, 60000), 0.5);
        QCOMPARE(l.tick(120000).size(), std::size_t(1));
    }

    void aCallSharesNoBead()
    {
        // One app's call and its other notifications (KDE Connect's phone):
        // the call has a bead of its own and keeps no countdown, the others
        // share theirs and run down.
        Lifecycle l;
        l.add(plain(1, "phone"), 0);
        l.add({2, "phone", Kind::Call, false}, 10);
        l.add(plain(3, "phone"), 20);
        const auto beads = l.beads();
        QCOMPARE(beads.size(), std::size_t(2));
        QCOMPARE(beads[0], (std::vector<Id>{3, 1}));
        QCOMPARE(beads[1], (std::vector<Id>{2}));
        QCOMPARE(l.fraction(2, 20), 1.0);
        // Holding the call's bead holds only the call.
        l.hold(2, true, 20);
        QVERIFY(!l.isHeld(1));
        l.hold(2, false, 20);
        l.tick(60 * 1000);
        QCOMPARE(int(l.find(1)->phase), int(Phase::Docked));
        QCOMPARE(int(l.find(3)->phase), int(Phase::Docked));
        QCOMPARE(int(l.find(2)->phase), int(Phase::Showing));
    }

    void beadsAreCappedAndTheOldestFoldsEarly()
    {
        Lifecycle l;
        l.setMaxBeads(2);
        l.add({1, "phone", Kind::Call, false}, 0); // the oldest, but a call
        l.add(plain(2, "a"), 10);
        QVERIFY(!l.overCap());
        l.add(plain(3, "b"), 20);
        QVERIFY(l.overCap());
        QCOMPARE(*l.nextDue(20), Ms(20)); // at once
        // The call never folds early: the next oldest goes.
        auto events = l.tick(20);
        QCOMPARE(events.size(), std::size_t(1));
        QCOMPARE(int(events[0].type), int(Event::Folded));
        QCOMPARE(events[0].id, Id(2));
        QCOMPARE(l.beads().size(), std::size_t(2));
        QVERIFY(!l.overCap());
        // A held bead does not fold early either.
        l.hold(3, true, 30);
        l.add(plain(4, "c"), 40);
        QVERIFY(!l.overCap()); // nothing may fold: it stays over the cap
        QVERIFY(l.tick(40).empty());
        l.hold(3, false, 50);
        events = l.tick(50);
        QCOMPARE(events.size(), std::size_t(1));
        QCOMPARE(events[0].id, Id(3));
        // No cap: nothing folds early.
        l.setMaxBeads(0);
        l.add(plain(5, "d"), 60);
        l.add(plain(6, "e"), 61);
        QVERIFY(!l.overCap());
    }

    void arrivesRunsDownFoldsAndDocks()
    {
        Lifecycle l;
        QCOMPARE(l.hideDelay(), Ms(5000)); // the default guess
        QCOMPARE(int(l.add(plain(1), 0)), int(Phase::Showing));
        QCOMPARE(l.fraction(1, 0), 1.0);
        QCOMPARE(l.fraction(1, 2500), 0.5);
        QVERIFY(l.tick(4999).empty());
        QCOMPARE(*l.nextDue(4999), Ms(5000));
        const auto events = l.tick(5000);
        QCOMPARE(events.size(), std::size_t(1));
        QCOMPARE(int(events[0].type), int(Event::Folded));
        QCOMPARE(int(l.find(1)->phase), int(Phase::Docked));
        QCOMPARE(l.waitingCount(), std::size_t(1));
        QVERIFY(l.beads().empty());
        QCOMPARE(l.fraction(1, 5000), 0.0);
    }

    void hideDelayFromSettingsAndPerApp()
    {
        Lifecycle l;
        l.setHideDelay(3000);
        l.setAppHideDelay("org.kde.konsole", 30000);
        l.add(plain(1), 0);
        l.add(plain(2, "org.kde.konsole"), 0);
        l.tick(3000);
        QCOMPARE(int(l.find(1)->phase), int(Phase::Docked));
        QCOMPARE(int(l.find(2)->phase), int(Phase::Showing));
        l.setAppHideDelay("org.kde.konsole", std::nullopt);
        QCOMPARE(l.delayFor("org.kde.konsole"), Ms(3000));
        QCOMPARE(l.tick(30000).size(), std::size_t(1)); // 2 keeps the delay it arrived with
        // Until dismissed: no countdown, a full ring.
        l.setHideDelay(untilDismissed);
        l.add(plain(3, "org.kde.dolphin"), 0);
        QVERIFY(l.tick(3600 * 1000).empty());
        QCOMPARE(l.fraction(3, 99999), 1.0);
    }

    void hideDelayRangeAndParsing()
    {
        // For every app: Plasma's popup timeout as it is (its page offers
        // 1 s to 2 min), nothing clamped.
        Lifecycle l;
        l.setHideDelay(1000);
        QCOMPARE(l.hideDelay(), Ms(1000));
        l.setHideDelay(120000);
        QCOMPARE(l.hideDelay(), Ms(120000));
        l.setHideDelay(0);
        QCOMPARE(l.hideDelay(), defaultHideDelay);
        l.setHideDelay(-5);
        QCOMPARE(l.hideDelay(), untilDismissed);
        // Per app: 3 s to 1 min, or Until dismissed (shell settings list;
        // plan 5.7).
        l.setAppHideDelay("a", 0);
        QCOMPARE(l.delayFor("a"), minHideDelay);
        l.setAppHideDelay("a", 120000);
        QCOMPARE(l.delayFor("a"), maxHideDelay);

        QCOMPARE(parseHideDelay("5"), std::optional<Ms>(5000));
        QCOMPARE(parseHideDelay(" 10s "), std::optional<Ms>(10000));
        QCOMPARE(parseHideDelay("2.5"), std::optional<Ms>(3000)); // clamped up
        QCOMPARE(parseHideDelay("7.5S"), std::optional<Ms>(7500));
        QCOMPARE(parseHideDelay("90"), std::optional<Ms>(60000)); // clamped down
        QCOMPARE(parseHideDelay("Until-Dismissed"), std::optional<Ms>(untilDismissed));
        QCOMPARE(parseHideDelay("never"), std::optional<Ms>(untilDismissed));
        QVERIFY(!parseHideDelay(""));
        QVERIFY(!parseHideDelay("s"));
        QVERIFY(!parseHideDelay("."));
        QVERIFY(!parseHideDelay("-5"));
        QVERIFY(!parseHideDelay("five"));
        QVERIFY(!parseHideDelay("1.2.3"));
        QVERIFY(!parseHideDelay("1e3"));
        QVERIFY(!parseHideDelay("99999999999999"));
    }

    void hoverAimAndPiePause()
    {
        Lifecycle l;
        l.add(plain(1), 0);
        l.hold(1, true, 1000); // hover
        l.hold(1, true, 1500); // and its pie opens
        QCOMPARE(l.fraction(1, 9000), 0.8);
        QVERIFY(l.tick(9000).empty());
        QVERIFY(!l.nextDue(9000));
        l.hold(1, false, 9000);
        QVERIFY(l.isHeld(1)); // still held by the other
        l.hold(1, false, 10000);
        QVERIFY(!l.isHeld(1));
        QCOMPARE(l.fraction(1, 10000), 0.8);
        QVERIFY(l.tick(13999).empty());
        QCOMPARE(l.tick(14000).size(), std::size_t(1));
    }

    void oneAppSharesABead()
    {
        Lifecycle l;
        l.add(plain(1, "chat"), 0);
        l.add(plain(2, "mail"), 1000);
        l.add(plain(3, "chat"), 2000);
        const auto beads = l.beads();
        QCOMPARE(beads.size(), std::size_t(2));
        QCOMPARE(beads[0], (std::vector<Id>{3, 1})); // newest bead first, newest pill first
        QCOMPARE(beads[1], (std::vector<Id>{2}));
        // The older one shares the newest's arc: both fold together.
        l.tick(6000);
        QCOMPARE(int(l.find(1)->phase), int(Phase::Showing));
        QCOMPARE(int(l.find(2)->phase), int(Phase::Docked));
        l.tick(7000);
        QCOMPARE(int(l.find(1)->phase), int(Phase::Docked));
        QCOMPARE(int(l.find(3)->phase), int(Phase::Docked));
        // Holding the bead holds every pill in it.
        l.add(plain(4, "chat"), 8000);
        l.add(plain(5, "chat"), 8000);
        l.hold(5, true, 8000);
        QVERIFY(l.isHeld(4));
        QVERIFY(l.tick(20000).empty());
    }

    void callsHaveNoCountdown()
    {
        Lifecycle l;
        l.add({7, "phone", Kind::Call, false}, 0);
        QVERIFY(l.tick(600000).empty());
        QCOMPARE(l.fraction(7, 600000), 1.0);
        l.remove(7); // answered, declined or ended
        QVERIFY(!l.find(7));
    }

    void persistentStaysUntilDismissed()
    {
        Lifecycle l;
        l.add({1, "a", Kind::Plain, true}, 0);
        QVERIFY(l.tick(100000).empty());
    }

    void appTimeoutExpiresAndCapsTheArc()
    {
        Lifecycle l;
        // A 2 s app timeout under the 5 s hide delay: the arc runs 2 s.
        l.add({1, "a", Kind::Plain, false, 2000}, 0);
        QCOMPARE(l.find(1)->delay, Ms(2000));
        QCOMPARE(*l.nextDue(0), Ms(2000));
        auto events = l.tick(2000);
        QCOMPARE(events.size(), std::size_t(2));
        QCOMPARE(int(events[0].type), int(Event::Expired));
        QCOMPARE(int(events[1].type), int(Event::Folded));
        QVERIFY(l.find(1)->expired);
        QCOMPARE(l.waitingCount(), std::size_t(1)); // it stays in recall
        QVERIFY(l.tick(9000).empty()); // expires once

        // A 20 s app timeout over the 5 s hide delay: the arc keeps 5 s, and
        // the timeout runs on while it is held, docked or in recall.
        l.add({2, "b", Kind::Plain, false, 20000}, 10000);
        QCOMPARE(l.find(2)->delay, Ms(5000));
        l.hold(2, true, 10000);
        QVERIFY(l.tick(29999).empty());
        events = l.tick(30000);
        QCOMPARE(events.size(), std::size_t(1));
        QCOMPARE(int(events[0].type), int(Event::Expired));
        QCOMPARE(int(l.find(2)->phase), int(Phase::Showing)); // still held
        l.hold(2, false, 30000);

        // A replacement starts the timeout again; persistent ones keep no arc.
        l.replace({2, "b", Kind::Plain, false, 20000}, 40000);
        QVERIFY(!l.find(2)->expired);
        l.add({3, "c", Kind::Plain, true, 1000}, 40000);
        QCOMPARE(l.find(3)->delay, untilDismissed);
        events = l.tick(41000);
        QCOMPARE(events.size(), std::size_t(1));
        QCOMPARE(events[0].id, Id(3));
    }

    void downloadKeepsTheCountdownAndFills()
    {
        Lifecycle l;
        l.add({9, "org.kde.dolphin", Kind::Download, false}, 0);
        l.setProgress(9, 0.4, true);
        QCOMPARE(l.find(9)->progress, 0.4);
        QCOMPARE(l.tick(5000).size(), std::size_t(1)); // folds like any other (rule 6.8)
        l.setProgress(9, 1.0, false); // and keeps filling while docked
        QCOMPARE(l.find(9)->progress, 1.0);
        QCOMPARE(int(l.find(9)->phase), int(Phase::Docked));
    }

    void recallListNewestFirstWithoutATimer()
    {
        Lifecycle l;
        l.add(plain(1, "a"), 0);
        l.add(plain(2, "b"), 100);
        l.tick(5200); // both docked
        l.add(plain(3, "c"), 6000); // showing
        QCOMPARE(l.waiting(), (std::vector<Id>{2, 1}));
        QCOMPARE(l.recallList(), (std::vector<Id>{3, 2, 1}));
        l.setRecallOpen(true, 7000);
        QVERIFY(l.tick(60000).empty()); // no timer while recall is open
        l.setRecallOpen(false, 60000);
        QCOMPARE(l.fraction(3, 60000), 0.8);
        QCOMPARE(l.tick(64000).size(), std::size_t(1));
    }

    void replacedArrivesAgain()
    {
        Lifecycle l;
        l.add(plain(1), 0);
        l.tick(5000);
        QCOMPARE(l.waitingCount(), std::size_t(1));
        l.replace(plain(1), 6000);
        QCOMPARE(int(l.find(1)->phase), int(Phase::Showing));
        QCOMPARE(l.fraction(1, 6000), 1.0);
        QCOMPARE(l.waitingCount(), std::size_t(0));
    }

    void snoozeArrivesAgain()
    {
        Lifecycle l;
        l.add(plain(1), 0);
        l.snooze(1, 600000, 1000);
        QVERIFY(l.beads().empty());
        QVERIFY(l.recallList().empty());
        QCOMPARE(*l.nextDue(1000), Ms(600000));
        const auto ev = l.tick(600000);
        QCOMPARE(ev.size(), std::size_t(1));
        QCOMPARE(int(ev[0].type), int(Event::Woke));
        QCOMPARE(int(l.find(1)->phase), int(Phase::Showing));
        QCOMPARE(l.fraction(1, 600000), 1.0);
    }

    void doNotDisturbAndMute()
    {
        Lifecycle l;
        l.setDoNotDisturb(true);
        QCOMPARE(int(l.add(plain(1), 0)), int(Phase::Docked));
        QCOMPARE(int(l.add({2, "phone", Kind::Call, false}, 0)), int(Phase::Showing));
        QCOMPARE(int(l.add({3, "x", Kind::Plain, true, 0, true}, 0)), int(Phase::Showing)); // critical
        // Only asking never to expire (timeout 0, as Plasma's "Widget
        // Removed"): quiet, not a pill with no countdown.
        QCOMPARE(int(l.add({5, "plasmashell", Kind::Plain, true}, 0)), int(Phase::Docked));
        l.replace({5, "plasmashell", Kind::Plain, true}, 10);
        QCOMPARE(int(l.find(5)->phase), int(Phase::Docked));
        l.setDoNotDisturb(false);
        l.setMuted("noisy", true);
        QCOMPARE(int(l.add(plain(4, "noisy"), 0)), int(Phase::Docked));
        QCOMPARE(l.waitingCount(), std::size_t(3));
    }

    void historyByApp()
    {
        Lifecycle l;
        l.add(plain(1, "a"), 0);
        l.add(plain(2, "b"), 1);
        l.add(plain(3, "a"), 2);
        const auto apps = l.byApp();
        QCOMPARE(apps.size(), std::size_t(2));
        QCOMPARE(apps[0].first, std::string("a"));
        QCOMPARE(apps[0].second, (std::vector<Id>{3, 1}));
        QCOMPARE(apps[1].second, (std::vector<Id>{2}));
    }
};

QTEST_GUILESS_MAIN(LifecycleTest)
#include "lifecycle_test.moc"
