// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The notification settings shared with Plasma (PlasmaNotificationSettings):
// the read rules, the one-time copy of ticktockrc's old keys and the writes,
// against real files through KConfig and libnotificationmanager's Settings,
// in a private XDG_CONFIG_HOME.

#include <QDir>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>
#include <notificationmanager/settings.h>

#include <lifecycle.h>
#include <plasmanotificationsettings.h>

#include <memory>

using namespace Qt::StringLiterals;
using namespace ticktock::notifications;
using ticktock::notifications::host::PlasmaNotificationSettings;

namespace
{
QTemporaryDir *s_home = nullptr;

QString path(const QString &file)
{
    return s_home->path() + u"/"_s + file;
}
void writeFile(const QString &file, const QByteArray &text)
{
    QFile f(path(file));
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(text);
}
/// What is on disk now, read past every cache.
KConfigGroup onDisk(const QString &file, const QStringList &groups)
{
    static std::unique_ptr<KConfig> config;
    config = std::make_unique<KConfig>(path(file), KConfig::SimpleConfig);
    KConfigGroup g = config->group(groups.first());
    for (qsizetype i = 1; i < groups.size(); ++i) {
        g = g.group(groups[i]);
    }
    return g;
}
} // namespace

class PlasmaSettingsTest : public QObject
{
    Q_OBJECT

    KSharedConfig::Ptr m_rc;
    std::unique_ptr<NotificationManager::Settings> m_plasma;
    std::unique_ptr<PlasmaNotificationSettings> m_shared;
    const QDateTime m_now = QDateTime(QDate(2026, 12, 25), QTime(10, 0));

    /// Fresh objects over the files as they are now, as the host makes them
    /// at its start.
    void start(const QByteArray &ticktockrc, const QByteArray &plasmanotifyrc = {})
    {
        m_shared.reset();
        m_plasma.reset();
        m_rc.reset();
        writeFile(u"ticktockrc"_s, ticktockrc);
        writeFile(u"plasmanotifyrc"_s, plasmanotifyrc);
        KSharedConfig::openConfig(u"plasmanotifyrc"_s)->reparseConfiguration();
        m_rc = KSharedConfig::openConfig(u"ticktockrc"_s);
        m_rc->reparseConfiguration();
        m_plasma = std::make_unique<NotificationManager::Settings>();
        m_plasma->load();
        m_shared = std::make_unique<PlasmaNotificationSettings>(m_rc, m_plasma.get());
    }
    /// Someone else wrote ticktockrc (Tick-Tock's settings page): reread.
    void rewriteTicktockrc(const QByteArray &text)
    {
        writeFile(u"ticktockrc"_s, text);
        m_rc->reparseConfiguration();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation), s_home->path());
    }

    // ---- The hide delay ------------------------------------------------------

    void hideDelayPlasmasKeyWins()
    {
        start("[Notifications]\nHideDelay=10\n", "[Notifications]\nPopupTimeout=7000\n");
        QCOMPARE(m_shared->hideDelay(), qint64(7000));
        // Plasma's maximum is Until dismissed.
        start("[Notifications]\nHideDelay=10\n", "[Notifications]\nPopupTimeout=120000\n");
        QCOMPARE(m_shared->hideDelay(), qint64(untilDismissed));
    }

    void hideDelayOldKeyWhilePlasmasAbsentAndNotMoved()
    {
        start("[Notifications]\nHideDelay=10\n");
        QCOMPARE(m_shared->hideDelay(), qint64(10000));
        start("[Notifications]\nHideDelay=until-dismissed\n");
        QCOMPARE(m_shared->hideDelay(), qint64(untilDismissed));
        // Unreadable, or none: Plasma's default.
        start("[Notifications]\nHideDelay=soon\n");
        QCOMPARE(m_shared->hideDelay(), qint64(5000));
        start("");
        QCOMPARE(m_shared->hideDelay(), qint64(5000));
    }

    void hideDelayOldKeyIgnoredAfterMoved()
    {
        start("[Notifications]\nHideDelay=10\nMovedToPlasma=true\n");
        QVERIFY(m_shared->moved());
        QCOMPARE(m_shared->hideDelay(), qint64(5000));
    }

    // ---- Do not disturb --------------------------------------------------------

    void doNotDisturbReadRules()
    {
        const QByteArray future = "[DoNotDisturb]\nUntil=2027,1,1,10,0,0\n";
        const QByteArray past = "[DoNotDisturb]\nUntil=2026,12,1,10,0,0\n";
        // Plasma's key wins: on while it is in the future...
        start("", future);
        QVERIFY(m_shared->doNotDisturb(m_now));
        QVERIFY(!m_shared->doNotDisturb(QDateTime(QDate(2027, 1, 2), QTime(0, 0))));
        // ... and off in the past, even with the old switch on.
        start("[Notifications]\nDoNotDisturb=true\n", past);
        QVERIFY(!m_shared->doNotDisturb(m_now));
        // Absent: the old switch, while not moved.
        start("[Notifications]\nDoNotDisturb=true\n");
        QVERIFY(m_shared->doNotDisturb(m_now));
        start("[Notifications]\nDoNotDisturb=false\n");
        QVERIFY(!m_shared->doNotDisturb(m_now));
        // Ignored after MovedToPlasma.
        start("[Notifications]\nDoNotDisturb=true\nMovedToPlasma=true\n");
        QVERIFY(!m_shared->doNotDisturb(m_now));
    }

    void untilTurnedOffIsAYearAhead()
    {
        // As Plasma's applet: d.setFullYear(d.getFullYear() + 1).
        QCOMPARE(PlasmaNotificationSettings::untilTurnedOff(m_now), QDateTime(QDate(2027, 12, 25), QTime(10, 0)));
    }

    void flipWritesPlasmasDoNotDisturb()
    {
        start("[Notifications]\nMovedToPlasma=true\n");
        m_shared->setDoNotDisturb(true, m_now);
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"DoNotDisturb"_s}).readEntry("Until", QDateTime()), PlasmaNotificationSettings::untilTurnedOff(m_now));
        QCOMPARE(m_plasma->notificationsInhibitedUntil(), PlasmaNotificationSettings::untilTurnedOff(m_now));
        QVERIFY(m_shared->doNotDisturb(m_now));
        // The old key follows, for Tick-Tock's settings page.
        QCOMPARE(onDisk(u"ticktockrc"_s, {u"Notifications"_s}).readEntry("DoNotDisturb", false), true);
        // Off: no date, as Plasma's applet turns it off.
        m_shared->setDoNotDisturb(false, m_now);
        QVERIFY(!onDisk(u"plasmanotifyrc"_s, {u"DoNotDisturb"_s}).hasKey("Until"));
        QVERIFY(!m_plasma->notificationsInhibitedUntil().isValid());
        QVERIFY(!m_shared->doNotDisturb(m_now));
        QVERIFY(onDisk(u"ticktockrc"_s, {u"Notifications"_s}).hasKey("DoNotDisturb"));
        QCOMPARE(onDisk(u"ticktockrc"_s, {u"Notifications"_s}).readEntry("DoNotDisturb", true), false);
        // Before the copy too: the old switch on and Plasma's off read off.
        start("[Notifications]\nDoNotDisturb=true\n");
        m_shared->setDoNotDisturb(false, m_now);
        QVERIFY(!m_shared->doNotDisturb(m_now));
    }

    // ---- Muted apps --------------------------------------------------------------

    void mutedAppsReadRules()
    {
        // Plasma's per-app ShowPopups wins.
        start("[Notifications][Applications][org.kde.kate]\nMute=true\n\n[Notifications][Applications][org.kde.konsole]\nMute=false\n",
              "[Applications][org.kde.kate]\nShowPopups=true\n\n[Applications][org.kde.konsole]\nShowPopups=false\n");
        QCOMPARE(m_shared->mutedApps(), QStringList{u"org.kde.konsole"_s});
        // Absent: the old Mute, while not moved.
        start("[Notifications][Applications][org.kde.kate]\nMute=true\n");
        QCOMPARE(m_shared->mutedApps(), QStringList{u"org.kde.kate"_s});
        // Ignored after MovedToPlasma.
        start("[Notifications]\nMovedToPlasma=true\n\n[Notifications][Applications][org.kde.kate]\nMute=true\n");
        QCOMPARE(m_shared->mutedApps(), QStringList{});
    }

    void muteWritesPlasmasShowPopups()
    {
        start("[Notifications]\nMovedToPlasma=true\n");
        m_shared->setMuted(u"org.kde.kate"_s, true);
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"Applications"_s, u"org.kde.kate"_s}).readEntry("ShowPopups", true), false);
        QCOMPARE(onDisk(u"ticktockrc"_s, {u"Notifications"_s, u"Applications"_s, u"org.kde.kate"_s}).readEntry("Mute", false), true);
        QCOMPARE(m_shared->mutedApps(), QStringList{u"org.kde.kate"_s});
        m_shared->setMuted(u"org.kde.kate"_s, false);
        QCOMPARE(m_shared->mutedApps(), QStringList{});
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"Applications"_s, u"org.kde.kate"_s}).readEntry("ShowPopups", true), true);
    }

    // ---- The one-time copy ----------------------------------------------------------

    void copyRunsOnceAndNeverDeletes()
    {
        const QByteArray old =
            "[Notifications]\nHideDelay=10\nDoNotDisturb=true\nDoNotDisturbHours=22:00-07:00\n\n"
            "[Notifications][Applications][Quiet]\nMute=true\nHideDelay=30\n\n"
            "[Notifications][Applications][Loud]\nMute=false\n";
        start(old);
        QVERIFY(!m_shared->moved());
        QVERIFY(m_shared->copyOnce(m_now));
        // Plasma's keys hold the old settings.
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"Notifications"_s}).readEntry("PopupTimeout", 0), 10000);
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"DoNotDisturb"_s}).readEntry("Until", QDateTime()), PlasmaNotificationSettings::untilTurnedOff(m_now));
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"Applications"_s, u"Quiet"_s}).readEntry("ShowPopups", true), false);
        QVERIFY(!onDisk(u"plasmanotifyrc"_s, {u"Applications"_s, u"Loud"_s}).hasKey("ShowPopups"));
        // Marked, and every old key is still there.
        const KConfigGroup mine = onDisk(u"ticktockrc"_s, {u"Notifications"_s});
        QCOMPARE(mine.readEntry("MovedToPlasma", false), true);
        QCOMPARE(mine.readEntry("HideDelay", QString()), u"10"_s);
        QCOMPARE(mine.readEntry("DoNotDisturb", false), true);
        QCOMPARE(mine.readEntry("DoNotDisturbHours", QString()), u"22:00-07:00"_s);
        QCOMPARE(onDisk(u"ticktockrc"_s, {u"Notifications"_s, u"Applications"_s, u"Quiet"_s}).readEntry("Mute", false), true);
        QCOMPARE(onDisk(u"ticktockrc"_s, {u"Notifications"_s, u"Applications"_s, u"Quiet"_s}).readEntry("HideDelay", QString()), u"30"_s);
        // What is read is the same as before the copy.
        QCOMPARE(m_shared->hideDelay(), qint64(10000));
        QVERIFY(m_shared->doNotDisturb(m_now));
        QCOMPARE(m_shared->mutedApps(), QStringList{u"Quiet"_s});
        // Once: a second run copies nothing, also after the old keys change.
        QVERIFY(!m_shared->copyOnce(m_now));
        m_rc->group(u"Notifications"_s).writeEntry("HideDelay", u"20"_s);
        m_rc->sync();
        QVERIFY(!m_shared->copyOnce(m_now));
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"Notifications"_s}).readEntry("PopupTimeout", 0), 10000);
        // A new start finds it marked.
        start(QByteArray(old).replace("HideDelay=10", "HideDelay=10\nMovedToPlasma=true"),
              "[Notifications]\nPopupTimeout=10000\n");
        QVERIFY(!m_shared->copyOnce(m_now));
    }

    void untilDismissedCopiesAsPlasmasMaximum()
    {
        start("[Notifications]\nHideDelay=until-dismissed\n");
        QVERIFY(m_shared->copyOnce(m_now));
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"Notifications"_s}).readEntry("PopupTimeout", 0), 120000);
        QCOMPARE(m_shared->hideDelay(), qint64(untilDismissed));
    }

    void copyKeepsWhatPlasmaHas()
    {
        start("[Notifications]\nHideDelay=10\nDoNotDisturb=true\n\n[Notifications][Applications][Quiet]\nMute=true\n",
              "[Notifications]\nPopupTimeout=8000\n\n[DoNotDisturb]\nUntil=2026,12,25,11,0,0\n\n[Applications][Quiet]\nShowPopups=true\n");
        QVERIFY(m_shared->copyOnce(m_now));
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"Notifications"_s}).readEntry("PopupTimeout", 0), 8000);
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"DoNotDisturb"_s}).readEntry("Until", QDateTime()), QDateTime(QDate(2026, 12, 25), QTime(11, 0)));
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"Applications"_s, u"Quiet"_s}).readEntry("ShowPopups", false), true);
        QVERIFY(m_shared->moved());
        // A Do not disturb of Plasma's that already ended is no setting: the
        // old switch's on is copied.
        start("[Notifications]\nDoNotDisturb=true\n", "[DoNotDisturb]\nUntil=2026,12,1,10,0,0\n");
        QVERIFY(m_shared->copyOnce(m_now));
        QVERIFY(m_shared->doNotDisturb(m_now));
    }

    void copyWithNothingOldOnlyMarks()
    {
        start("");
        QVERIFY(m_shared->copyOnce(m_now));
        QVERIFY(m_shared->moved());
        QVERIFY(!onDisk(u"plasmanotifyrc"_s, {u"Notifications"_s}).hasKey("PopupTimeout"));
        QVERIFY(!onDisk(u"plasmanotifyrc"_s, {u"DoNotDisturb"_s}).hasKey("Until"));
        QCOMPARE(m_shared->hideDelay(), qint64(5000));
        QVERIFY(!m_shared->doNotDisturb(m_now));
    }

    // ---- Tick-Tock's settings page, until it writes Plasma's keys ---------------------

    void oldEditsPassedOnAfterTheCopy()
    {
        start("[Notifications]\nHideDelay=10\nMovedToPlasma=true\n", "[Notifications]\nPopupTimeout=10000\n");
        QVERIFY(!m_shared->passOnOldEdits(m_now)); // notes the old keys as they are
        QVERIFY(!m_shared->passOnOldEdits(m_now)); // nothing changed
        rewriteTicktockrc("[Notifications]\nHideDelay=20\nDoNotDisturb=true\nMovedToPlasma=true\n\n[Notifications][Applications][Quiet]\nMute=true\n");
        QVERIFY(m_shared->passOnOldEdits(m_now));
        QCOMPARE(m_shared->hideDelay(), qint64(20000));
        QCOMPARE(onDisk(u"plasmanotifyrc"_s, {u"Notifications"_s}).readEntry("PopupTimeout", 0), 20000);
        QVERIFY(m_shared->doNotDisturb(m_now));
        QCOMPARE(m_shared->mutedApps(), QStringList{u"Quiet"_s});
        // The page's defaults remove its keys: 5 s, off, unmuted.
        rewriteTicktockrc("[Notifications]\nMovedToPlasma=true\n");
        QVERIFY(m_shared->passOnOldEdits(m_now));
        QCOMPARE(m_shared->hideDelay(), qint64(5000));
        QVERIFY(!m_shared->doNotDisturb(m_now));
        QCOMPARE(m_shared->mutedApps(), QStringList{});
        // This component's own writes of the old keys are not passed back.
        m_shared->setDoNotDisturb(true, m_now);
        m_rc->reparseConfiguration();
        QVERIFY(!m_shared->passOnOldEdits(m_now));
    }

    void oldEditsNotPassedOnBeforeTheCopy()
    {
        start("[Notifications]\nHideDelay=10\n");
        QVERIFY(!m_shared->passOnOldEdits(m_now));
        rewriteTicktockrc("[Notifications]\nHideDelay=20\n");
        QVERIFY(!m_shared->passOnOldEdits(m_now));
        QVERIFY(!onDisk(u"plasmanotifyrc"_s, {u"Notifications"_s}).hasKey("PopupTimeout"));
        QCOMPARE(m_shared->hideDelay(), qint64(20000)); // read as it is
    }
};

int main(int argc, char **argv)
{
    // A private config home, before anything reads one.
    QTemporaryDir home;
    s_home = &home;
    qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
    // And no system-wide defaults (/etc/xdg) for these files.
    QDir(home.path()).mkpath(u"xdg"_s);
    qputenv("XDG_CONFIG_DIRS", (home.path() + u"/xdg"_s).toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    PlasmaSettingsTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "plasmasettings_test.moc"
