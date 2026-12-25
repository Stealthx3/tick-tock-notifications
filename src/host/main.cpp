// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// tick-tock-notifications: the notification server and its beads and pills
// on a layer-shell surface (milestone M4).
//
// - The server is libnotificationmanager's (NotificationSource): apps send
//   notifications unchanged, over org.freedesktop.Notifications and
//   org.kde.JobViewServer.
// - The surface covers the screen on the top layer with no exclusive zone,
//   and takes the pointer only on the beads and pills; the whole screen while
//   a pie or recall is open (minus The Timepiece, so its recall button still
//   closes recall). With nothing to show it is unmapped.
// - Settings come from the shell's one settings file, ticktockrc, group
//   [Notifications] (KConfigXT, decision 18), and are reread when it changes:
//   the per-app hide delays and the Do not disturb hours. An older
//   tick-tock-notificationsrc is copied in once. The hide delay for every
//   app, Do not disturb and muted apps are Plasma's (plasmanotifyrc, through
//   libnotificationmanager; the maintainer's decision, 2026-12-25), and so
//   is the animation speed (kdeglobals); ticktockrc's old keys are copied
//   there once (PlasmaNotificationSettings).
// - Where The Timepiece is comes from its D-Bus object, org.ticktock.Timepiece.
// - A D-Bus object, org.ticktock.Notifications at /Notifications, is what The
//   Timepiece's recall button reads (Waiting, WaitingChanged) and calls
//   (ToggleRecall, OpenHistory), and what the end-to-end tests read.
//
// PLACEHOLDERS: the primary screen only; the settings file and its keys are
// this project's until the settings storage is chosen (plan section 10).

#include "notificationsource.h"

#include <lifecycle.h>

#include <QClipboard>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QDebug>
#include <QEasingCurve>
#include <QElapsedTimer>
#include <QFile>
#include <QCoreApplication>
#include <QDir>
#include <QSaveFile>
#include <QtMath>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegion>
#include <QScreen>
#ifdef TICKTOCK_NOTIFICATIONS_HAS_KCRASH
#include <KCrash>
#include <crashguard.h>
#endif

#include <QStandardPaths>
#include <QThread>
#ifdef Q_OS_LINUX
#include <sys/prctl.h>
#endif
#include <QTime>
#include <QTimer>
#include <QVariantAnimation>

#include <optional>
#include <string_view>
#include <tuple>
#include <utility>

#include <KConfigGroup>
#include <notificationmanager/server.h>
#include <KConfigWatcher>
#include <KSharedConfig>
#include <LayerShellQt/Window>

#include "notificationssettings.h"
#include "plasmanotificationsettings.h"
#include "screenpower.h"
#include <dndhours.h>
#include <motion.h>

#ifdef TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE
#include <qpa/qplatformnativeinterface.h>
#include <wayland-client-protocol.h>
#endif

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcHost, "org.ticktock.notifications.host", QtInfoMsg)

namespace
{
QString rectString(const QRectF &r)
{
    return u"%1,%2,%3,%4"_s.arg(qRound(r.x())).arg(qRound(r.y())).arg(qRound(r.width())).arg(qRound(r.height()));
}
QRectF parseRect(const QString &s)
{
    const QStringList p = s.split(u',');
    if (p.size() != 4) {
        return {};
    }
    return {p[0].toDouble(), p[1].toDouble(), p[2].toDouble(), p[3].toDouble()};
}
// "5", "5s", "until-dismissed": the core reads it and keeps it within 3 s to
// 1 min (shell settings list); unreadable gives std::nullopt.
std::optional<qint64> readDelay(const QString &value, const QString &where)
{
    const QByteArray text = value.toUtf8();
    const auto ms = ticktock::notifications::parseHideDelay(std::string_view(text.constData(), size_t(text.size())));
    if (!ms && !text.trimmed().isEmpty()) {
        qCWarning(lcHost) << "settings: unreadable HideDelay" << text << "in" << where << "; ignored";
    }
    return ms;
}

// Before decision 18 the settings had a file of their own. Copied into
// ticktockrc [Notifications] once, when that group is still empty; the old
// file is left as it is.
void migrateOldSettings(const KSharedConfig::Ptr &config)
{
    KConfigGroup mine = config->group(u"Notifications"_s);
    if (mine.exists()) {
        return;
    }
    const QString file = QStandardPaths::locate(QStandardPaths::GenericConfigLocation, u"tick-tock-notificationsrc"_s);
    if (file.isEmpty()) {
        return;
    }
    const KSharedConfig::Ptr old = KSharedConfig::openConfig(file, KConfig::SimpleConfig);
    const KConfigGroup general = old->group(u"General"_s);
    for (const char *key : {"HideDelay", "DoNotDisturb"}) {
        if (general.hasKey(key)) {
            mine.writeEntry(key, general.readEntry(key, QString()));
        }
    }
    const KConfigGroup apps = old->group(u"Applications"_s);
    KConfigGroup newApps = mine.group(u"Applications"_s);
    for (const QString &app : apps.groupList()) {
        KConfigGroup to = newApps.group(app);
        apps.group(app).copyTo(&to);
    }
    if (!mine.exists()) {
        mine.writeEntry("DoNotDisturb", false); // marks it done
    }
    config->sync();
    qCInfo(lcHost) << "settings: copied" << file << "into ticktockrc [Notifications]";
}
} // namespace

/// Starts its timer when it is not already running: a throttle. Restarting
/// a single-shot timer on every change is a debounce, which a center that
/// changes 20 times a second (an arc running) would put off for ever (NT-03).
class Throttle : public QObject
{
    Q_OBJECT
public:
    explicit Throttle(int ms)
    {
        timer.setSingleShot(true);
        timer.setInterval(ms);
    }
    QTimer timer;
public Q_SLOTS:
    void poke()
    {
        if (!timer.isActive()) {
            timer.start();
        }
    }
};

class NotificationsHost : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Notifications")
    Q_PROPERTY(int Waiting READ waiting)
    Q_PROPERTY(bool RecallOpen READ recallOpen)
    Q_PROPERTY(bool DoNotDisturb READ doNotDisturb)
    Q_PROPERTY(int HideDelay READ hideDelay)
    /// The effects' speed in use: 1 standard, 0 off (tests).
    Q_PROPERTY(double MotionScale READ motionScale)
    Q_PROPERTY(double NotificationScale READ notificationScale)
    Q_PROPERTY(double RecallScale READ recallScale)
    Q_PROPERTY(QString State READ state)
    Q_PROPERTY(QString Beads READ beadsText)
    Q_PROPERTY(QString RecallList READ recallText)
    /// Recall's rows past the far end, still to scroll in (tests).
    Q_PROPERTY(int RecallOlder READ recallOlder)
    /// Recall's scroll, in pixels toward the older end (tests).
    Q_PROPERTY(double RecallOffset READ recallOffset)
    Q_PROPERTY(QString LastAction READ lastAction)
    Q_PROPERTY(bool PieOpen READ pieOpen)
    Q_PROPERTY(QString OpenPie READ openPie)
    Q_PROPERTY(QString Slices READ slices)
    /// The open pie's remembered-zoom key and its zoom (tests).
    Q_PROPERTY(QString PieZoomKey READ pieZoomKey)
    Q_PROPERTY(double PieZoom READ pieZoom)
    Q_PROPERTY(QString InputRegion READ inputRegion)
    Q_PROPERTY(bool Mapped READ mapped)
    /// Each screen's power as KWin said it, "Virtual-0=on Virtual-1=off" (tests).
    Q_PROPERTY(QString ScreenPower READ screenPower)
    /// The surface's layer-shell layer, "top" or "overlay" (tests).
    Q_PROPERTY(QString Layer READ layerName)
    /// The expanded pill's drawn rectangle, "x,y,w,h", or "" (tests).
    Q_PROPERTY(QString ExpandedPill READ expandedPill)
    Q_PROPERTY(QString Anchor READ anchorText)
    /// The output the surface is on (decision 19: The Timepiece's).
    Q_PROPERTY(QString Screen READ screenName)
    /// The last notification sound played or muted (tests): "event audible".
    Q_PROPERTY(QString LastSound READ lastSound)
    /// The surface asks for the keyboard (tests): a pie, a reply field or
    /// recall is open.
    Q_PROPERTY(bool WantsKeyboard READ wantsKeyboard)
    /// Tests: whether the surface has keyboard focus now (a key sent before
    /// the compositor gives it is lost).
    Q_PROPERTY(bool HasKeyboard READ hasKeyboard)
    /// The surface's device pixel ratio and output now (tests): "1.25 DP-2".
    /// On a fractional output it is the fraction (wp_fractional_scale_v1),
    /// not the whole buffer scale KWin also announces.
    Q_PROPERTY(QString Scale READ scaleText)

public:
    /// `fixedMotion`: the --motion option, which wins over the settings
    /// (tests run with 0).
    NotificationsHost(QQuickWindow *window, std::optional<double> fixedMotion)
        : m_window(window)
        , m_center(window->property("center").value<QObject *>())
        , m_layer(window->property("layer").value<QQuickItem *>())
        , m_pie(m_layer->property("pie").value<QObject *>())
    {
        m_fixedMotion = fixedMotion;
        connect(m_layer, SIGNAL(regionChanged()), this, SLOT(scheduleRegion()));
        connect(m_layer, SIGNAL(wantsKeyboardChanged()), this, SLOT(applyKeyboard()));
        connect(m_center, SIGNAL(changed()), this, SLOT(onChanged()));
        connect(m_layer, SIGNAL(pillExpandedChanged()), this, SLOT(applyLayer()));
        connect(m_layer, SIGNAL(callOverFullscreenChanged()), this, SLOT(applyLayer()));
        // A pie closing on its own (Esc, or dismissed because another pie
        // opened anywhere in the session: one pie at a time) hides the
        // surface when nothing else is on it.
        connect(m_pie, SIGNAL(changed()), this, SLOT(onPieChanged()));
        connect(m_layer, SIGNAL(pieClosingChanged()), this, SLOT(onChanged()));
        connect(m_center, SIGNAL(copyRequested(QString)), this, SLOT(onCopy(QString)));
        connect(m_center, SIGNAL(muteChanged(QString, bool)), this, SLOT(onMute(QString, bool)));
        connect(m_center, SIGNAL(doNotDisturbChanged(bool)), this, SLOT(onDoNotDisturb(bool)));
        connect(&NotificationManager::Server::self(), &NotificationManager::Server::inhibitedByApplicationChanged, this, [this] {
            applyDoNotDisturb();
        });
        // An output coming or going: back onto the one The Timepiece named,
        // or the primary screen.
        // The scale the surface draws at, logged as it changes (a whole
        // buffer scale on a fractional output draws blurred or jagged text).
        m_window->installEventFilter(this);
        m_madeOn = m_window->screen();
        connect(qApp, &QGuiApplication::screenAdded, this, [this] {
            m_reshows = 0;
            followScreen(m_wantScreen);
        });
        // The output the surface was made for going away (a monitor that
        // sleeps or wakes, a resume: DP outputs can vanish and come back in a
        // second): Qt moves the window to another screen, but its layer
        // surface stays made for the old output, and KWin closes it. It is
        // made again on a screen that is still here, on the next turn, when
        // Qt has let go of the removed one.
        connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *gone) {
            m_reshows = 0;
            const bool ours = gone == m_madeOn || !m_madeOn;
            QTimer::singleShot(0, this, [this, ours] { followScreen(m_wantScreen, ours); });
        });
        // A surface closed by KWin (its output gone, or the compositor's own
        // reasons): shown again while something is on it. Never at once and
        // never without end: a session with no output at all would close
        // it again each time.
        m_reshow.setSingleShot(true);
        m_reshow.setInterval(250);
        connect(&m_reshow, &QTimer::timeout, this, [this] {
            if (m_window->isVisible() || !wanted()) {
                return;
            }
            if (++m_reshows > kMaxReshows) {
                qCWarning(lcHost) << "screen: the surface keeps being closed; shown again with the next change of screens";
                return;
            }
            qCInfo(lcHost) << "screen: the surface was closed; made again";
            followScreen(m_wantScreen, true);
        });
        connect(m_window, &QWindow::activeChanged, this, [this] {
            m_hadKeyboard = m_hadKeyboard || m_window->isActive();
        });
        connect(m_window, &QWindow::visibleChanged, this, [this](bool visible) {
            if (!visible && wanted()) {
                m_reshow.start();
            }
        });
        // The hours begin and end on their own; polled, so a changed clock or
        // a resume from sleep is caught too.
        m_hoursTimer.setInterval(5000);
        connect(&m_hoursTimer, &QTimer::timeout, this, [this] {
            freshenSettings();
            applyDoNotDisturb();
        });
        m_hoursTimer.start();
        m_regionTimer.setSingleShot(true);
        m_regionTimer.setInterval(0);
        connect(&m_regionTimer, &QTimer::timeout, this, &NotificationsHost::applyRegion);

        // Settings, reread when the file changes.
        m_config = m_settings.sharedConfig();
        migrateOldSettings(m_config);
        // Plasma's notification settings: ticktockrc's old keys copied there
        // once (written with KConfig::Notify, so Plasma and the rest of the
        // shell hear it).
        m_shared.emplace(m_config);
        if (m_shared->copyOnce(QDateTime::currentDateTime())) {
            qCInfo(lcHost) << "settings: the hide delay, Do not disturb and muted apps copied to Plasma's (plasmanotifyrc)";
        }
        // Tests only (TICKTOCK_NOTIFICATIONS_TEST_NO_WATCH): no watch at all,
        // as if every notification of a change were lost (e2e unheard).
        const bool watch = !qEnvironmentVariableIsSet("TICKTOCK_NOTIFICATIONS_TEST_NO_WATCH");
        if (watch) {
            m_watcher = KConfigWatcher::create(m_config);
            connect(m_watcher.data(), &KConfigWatcher::configChanged, this, &NotificationsHost::ReloadSettings);
            // Plasma's notification settings, live.
            m_plasmaWatcher = KConfigWatcher::create(ticktock::notifications::host::PlasmaNotificationSettings::plasmaConfig());
            connect(m_plasmaWatcher.data(), &KConfigWatcher::configChanged, this, [this] {
                m_shared->reload();
                ReloadSettings();
            });
            // Plasma's animation speed, live.
            m_kdeWatcher = KConfigWatcher::create(m_kdeglobals);
            connect(m_kdeWatcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
                if (group.name() == u"KDE"_s) {
                    m_kdeglobals->reparseConfiguration();
                    ReloadSettings();
                }
            });
        }
        const QString file = settingsFile();
        if (watch) {
            m_files.addPath(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
        }
        if (watch && QFile::exists(file)) {
            m_files.addPath(file);
        }
        // A save that replaces the file (KConfig's own does) leaves the watch
        // on the old one: watched again on every change, and reread when the
        // file at that name is not the one last read.
        const auto rewatch = [this, file, watch] {
            m_files.removePath(file);
            if (watch && QFile::exists(file)) {
                m_files.addPath(file);
            }
        };
        connect(&m_files, &QFileSystemWatcher::fileChanged, this, [this, rewatch] {
            rewatch();
            ReloadSettings();
        });
        connect(&m_files, &QFileSystemWatcher::directoryChanged, this, [this, rewatch, file] {
            rewatch();
            if (QFileInfo(file).lastModified() != m_read) {
                ReloadSettings();
            }
        });
        ReloadSettings();
        // kwriteconfig6 --notify can exit before KConfig's signal leaves for
        // the bus, and then no process hears it (tick-tock-table#117); a file
        // watch can miss a save too. So the file is looked at again where its
        // settings decide something: as a notification arrives (Do not
        // disturb, mute, hide delay), when recall opens, and with the hours
        // poll. Connected before NotificationSource is made, so this runs
        // before the arrival is handled.
        connect(&NotificationManager::Server::self(), &NotificationManager::Server::notificationAdded, this, [this] {
            freshenSettings();
        });
        connect(&NotificationManager::Server::self(), &NotificationManager::Server::notificationReplaced, this, [this] {
            freshenSettings();
        });

        // Where The Timepiece is.
        // Asked without blocking, one question at a time: a Timepiece that
        // stalls must never stall the notifications.
        m_followDone.setSingleShot(true);
        m_moveClock.setStartValue(0.0);
        m_moveClock.setEndValue(1.0);
        m_moveClock.setDuration(60000);
        connect(&m_followDone, &QTimer::timeout, this, [this] {
            m_layer->setProperty("followMs", 0);
            logMove();
        });
        // It announces its place and its moves (tick-tock-timepiece#158,
        // #160), so one reading is enough and the pills start with it. An
        // older one is read twice a second, as is the bus while none answers.
        QDBusConnection::sessionBus().connect(u"org.ticktock.Timepiece"_s, u"/Timepiece"_s, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s, this,
                                              SLOT(onTimepieceChanged(QString, QVariantMap, QStringList)));
        QDBusConnection::sessionBus().connect(u"org.ticktock.Timepiece"_s, u"/Timepiece"_s, u"org.ticktock.Timepiece"_s, u"ScreenChanged"_s, this,
                                              SLOT(onTimepieceScreen(QString)));
        auto *owner = new QDBusServiceWatcher(u"org.ticktock.Timepiece"_s, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(owner, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
            // Gone, or another one: what the last one said no longer counts.
            m_timepiece.clear();
            applyShown();
            m_timepiecePoll.start();
            readTimepiece();
        });
        connect(m_center, SIGNAL(changed()), this, SLOT(placeAfterRecall()));
        QDBusConnection::sessionBus().connect(u"org.freedesktop.ScreenSaver"_s, u"/ScreenSaver"_s, u"org.freedesktop.ScreenSaver"_s, u"ActiveChanged"_s, this,
                                              SLOT(onLocked(bool)));
        // The screens turned off without the lock screen (power saving with
        // locking off): down while its screen is off, as under the lock.
        m_power = new ScreenPower(this);
        connect(m_power, &ScreenPower::changed, this, [this] {
            applyShown();
            onChanged(); // hidden while its screen is off, shown again after
        });
        // Started (or restarted after a crash) under the lock screen: asked
        // once, without waiting; the signal wins if it comes first.
        {
            auto ask = QDBusMessage::createMethodCall(u"org.freedesktop.ScreenSaver"_s, u"/ScreenSaver"_s, u"org.freedesktop.ScreenSaver"_s, u"GetActive"_s);
            auto *answer = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(ask), this);
            connect(answer, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
                QDBusPendingReply<bool> reply = *w;
                if (!m_lockHeard && reply.isValid() && reply.value()) {
                    onLocked(true);
                }
                w->deleteLater();
            });
        }
        m_timepiecePoll.setInterval(500);
        connect(&m_timepiecePoll, &QTimer::timeout, this, &NotificationsHost::readTimepiece);
        m_timepiecePoll.start();
        readTimepiece();
        onChanged();
    }

    int waiting() const { return m_center->property("waitingCount").toInt(); }
    bool recallOpen() const { return m_center->property("recallOpen").toBool(); }
    bool doNotDisturb() const { return m_center->property("doNotDisturb").toBool(); }
    int hideDelay() const { return m_center->property("hideDelay").toInt(); }
    QString state() const
    {
        QString s;
        QMetaObject::invokeMethod(m_center, "describe", Q_RETURN_ARG(QString, s));
        return s;
    }
    QString lastAction() const { return m_center->property("lastAction").toString(); }
    bool pieOpen() const { return m_pie->property("open").toBool(); }
    QString openPie() const { return m_layer->property("openPie").toString(); }
    QString pieZoomKey() const { return m_pie->property("activeZoomKey").toString(); }
    double pieZoom() const { return m_pie->property("zoom").toDouble(); }
    QString slices() const
    {
        const QVariantList levels = m_pie->property("levels").toList();
        QStringList labels;
        if (!levels.isEmpty()) {
            for (const QVariant &s : levels.last().toMap().value(u"slices"_s).toList()) {
                const QVariantMap m = s.toMap();
                labels << m.value(u"label"_s).toString() + (m.value(u"enabled"_s, true).toBool() ? QString() : u"(dim)"_s);
            }
        }
        return labels.join(u'|');
    }
    QString inputRegion() const { return m_regionText; }
    bool mapped() const { return m_window->isVisible(); }
    QString screenPower() const { return m_power->describe(); }
    QString layerName() const { return m_overlay ? u"overlay"_s : u"top"_s; }
    QString expandedPill() const
    {
        return m_layer->property("pillExpanded").toBool() ? rectString(layerRect("expandedShown")) : QString();
    }
    QString anchorText() const
    {
        return u"%1 recall=%2 clock=%3 footprint=%4 dock=%5,%6"_s.arg(m_center->property("edge").toString(),
                                                                      rectString(m_center->property("recallRect").toRectF()),
                                                                      rectString(m_center->property("clockRect").toRectF()),
                                                                      rectString(m_center->property("footprint").toRectF()))
            .arg(qRound(m_center->property("dockPoint").toPointF().x()))
            .arg(qRound(m_center->property("dockPoint").toPointF().y()));
    }
    /// "key:ids:cx,cy:docking:count" per bead row; ids joined by "+".
    QString beadsText() const { return rowsText("beads"); }
    QString recallText() const { return rowsText("recall"); }
    QString lastSound() const { return m_layer->property("lastSound").toString(); }
    bool wantsKeyboard() const { return m_layer->property("wantsKeyboard").toBool(); }
    bool hasKeyboard() const { return m_window->isActive(); }
    QString scaleText() const
    {
        return u"%1 %2"_s.arg(m_window->devicePixelRatio()).arg(m_window->screen() ? m_window->screen()->name() : QString());
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_window && (event->type() == QEvent::DevicePixelRatioChange || event->type() == QEvent::Expose)) {
            if (m_window->isExposed()) {
                m_reshows = 0;
            }
            const QString now = scaleText();
            if (now != m_scaleLine && m_window->isExposed()) {
                m_scaleLine = now;
                qCInfo(lcHost).noquote() << "screen: drawing at" << m_window->devicePixelRatio() << "on" << (m_window->screen() ? m_window->screen()->name() : QString())
                                         << "(screen scale" << (m_window->screen() ? m_window->screen()->devicePixelRatio() : 0) << ")";
            }
            applyShown();
        }
        return QObject::eventFilter(watched, event);
    }
    QString screenName() const { return m_window->screen() ? m_window->screen()->name() : QString(); }
    double motionScale() const { return m_layer->property("motionScale").toDouble(); }
    double notificationScale() const { return m_layer->property("notificationScale").toDouble(); }
    double recallScale() const { return m_layer->property("recallScale").toDouble(); }
    int recallOlder() const { return m_center->property("recallOlder").toInt(); }
    double recallOffset() const { return m_center->property("recallOffset").toDouble(); }

public Q_SLOTS:
    /// For tests only (TICKTOCK_NOTIFICATIONS_TEST_CRASH set): a real fault,
    /// as a crash is; a signal sent with kill is not, and the crash handler
    /// returns from that where no DrKonqi starts.
    void CrashForTests()
    {
        if (qEnvironmentVariableIsSet("TICKTOCK_NOTIFICATIONS_TEST_CRASH")) {
#ifdef Q_OS_LINUX
            // No core dump: systemd-coredump would hand it to DrKonqi's
            // launcher in the logged-in session, outside the test's own bus,
            // and post "closed unexpectedly" there. KCrash's restart does
            // not need the dump.
            prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
#endif
            volatile int *nothing = nullptr;
            *nothing = 1;
        }
    }
    /// The recall button's click (rule 6.6).
    void ToggleRecall()
    {
        freshenSettings();
        QMetaObject::invokeMethod(m_center, "toggleRecall");
    }
    /// Scrolls recall by `rows`, positive toward the older end (the wheel).
    void ScrollRecall(int rows)
    {
        QMetaObject::invokeMethod(m_center, "scrollRecall", Q_ARG(int, rows));
    }
    /// Tests: as if The Timepiece reported this screen (the nested session's
    /// Timepiece stays on the primary one).
    void FollowScreen(const QString &name)
    {
        followScreen(name);
    }
    /// Recall's scroll in whole rows (tests).
    int RecallScrollRows() const
    {
        return m_center->property("recallScroll").toInt();
    }
    /// The recall button's right-click: the history pie (rule 6.7).
    bool OpenHistory()
    {
        // The pie opening shows the window, with the keyboard from the start
        // (onPieChanged, show()).
        QVariant ok;
        QMetaObject::invokeMethod(m_layer, "openHistory", Q_RETURN_ARG(QVariant, ok));
        return ok.toBool();
    }
    void ClearAll()
    {
        QMetaObject::invokeMethod(m_center, "clearAll");
    }
    void SetDoNotDisturb(bool on)
    {
        m_center->setProperty("doNotDisturb", on);
    }
    /// Saves what the surface draws to a PNG file (tests, plate comparison).
    /// Only in a test run (TICKTOCK_NOTIFICATIONS_COMMIT_STATE=1): otherwise
    /// any client on the session bus could write a file anywhere the user
    /// can (NT-10).
    bool Snapshot(const QString &path)
    {
        return m_commitState && m_window->isVisible() && m_window->grabWindow().save(path);
    }
    /// Tests: as if the notification pie's Dismiss were pulled for `id`, so
    /// several can follow each other faster than a pull. Only in a test run,
    /// as Snapshot.
    bool DismissForTests(uint id)
    {
        if (!m_commitState) {
            return false;
        }
        const QVariantMap args{{u"id"_s, id}};
        QMetaObject::invokeMethod(m_center, "choose", Q_ARG(QString, u"notification.dismiss"_s), Q_ARG(QVariantMap, args));
        return true;
    }
    /// Tests: as if the notification pie's Snooze were chosen for `id`
    /// ("10min", "1hour", "tonight", "tomorrow"). Only in a test run.
    bool SnoozeForTests(uint id, const QString &choice)
    {
        if (!m_commitState) {
            return false;
        }
        const QVariantMap args{{u"id"_s, id}, {u"choice"_s, choice}};
        QMetaObject::invokeMethod(m_center, "choose", Q_ARG(QString, u"notification.snooze"_s), Q_ARG(QVariantMap, args));
        return true;
    }
    /// Tests: the center of the first visible item with this objectName
    /// ("x,y" on the screen), or "" when there is none.
    QString ItemCenter(const QString &objectName)
    {
        const QQuickItem *item = findVisible(m_window->contentItem(), objectName);
        if (!item) {
            return {};
        }
        const QPointF c = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
        return u"%1,%2"_s.arg(qRound(c.x())).arg(qRound(c.y()));
    }
    /// Tests: the scene rectangle of the first visible item with this
    /// objectName ("x,y,w,h"), or "" when there is none.
    QString ItemRect(const QString &objectName)
    {
        const QQuickItem *item = findVisible(m_window->contentItem(), objectName);
        if (!item) {
            return {};
        }
        const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        return u"%1,%2,%3,%4"_s.arg(qRound(r.x())).arg(qRound(r.y())).arg(qRound(r.width())).arg(qRound(r.height()));
    }
    /// Tests: the states of a recall button, by its objectName
    /// (NotificationLayer.qml's recallButtonState).
    QString RecallButton(const QString &objectName)
    {
        QVariant state;
        QMetaObject::invokeMethod(m_layer, "recallButtonState", Q_RETURN_ARG(QVariant, state), Q_ARG(QVariant, objectName));
        return state.toString();
    }
    /// Tests: the frames drawn since the last call, then each transfer's
    /// glass that can be seen (NotificationLayer.qml's glassStates).
    QString Glasses()
    {
        if (!m_countsFrames) {
            m_countsFrames = true;
            connect(m_window, &QQuickWindow::afterAnimating, this, [this] {
                ++m_frames;
            });
        }
        QVariant states;
        QMetaObject::invokeMethod(m_layer, "glassStates", Q_RETURN_ARG(QVariant, states));
        return u"%1 %2"_s.arg(std::exchange(m_frames, 0)).arg(states.toString()).trimmed();
    }
    /// Tests: the rows as they are drawn now (NotificationLayer.qml's
    /// rowsDrawn).
    QString RowsDrawn()
    {
        QVariant rows;
        QMetaObject::invokeMethod(m_layer, "rowsDrawn", Q_RETURN_ARG(QVariant, rows));
        return rows.toString();
    }
    /// Tests: the middle of the open pie's slice with this label, in the
    /// newest level ("x,y" on the screen), or "" when there is none. Where a
    /// slice sits is the pie engine's; a test aims at it by name.
    QString SliceCenter(const QString &label)
    {
        const QVariantList levels = m_pie->property("levels").toList();
        if (levels.isEmpty()) {
            return {};
        }
        const QVariantMap level = levels.last().toMap();
        for (const QVariant &s : level.value(u"slices"_s).toList()) {
            const QVariantMap m = s.toMap();
            if (m.value(u"label"_s).toString() != label) {
                continue;
            }
            QPointF p;
            if (m.contains(u"iconX"_s)) {
                // Where the engine draws the slice's icon, whatever its form.
                p = QPointF(m.value(u"iconX"_s).toDouble(), m.value(u"iconY"_s).toDouble());
            } else {
                // Older engines: the middle of the band, at the slice's
                // angle (degrees clockwise from straight up).
                const double band = (level.value(u"innerRadius"_s).toDouble() + level.value(u"radius"_s).toDouble()) / 2;
                const double a = qDegreesToRadians(m.value(u"center"_s).toDouble() - 90);
                p = QPointF(level.value(u"x"_s).toDouble() + band * std::cos(a), level.value(u"y"_s).toDouble() + band * std::sin(a));
            }
            const QPointF c = m_layer->mapToScene(p);
            return u"%1,%2"_s.arg(qRound(c.x())).arg(qRound(c.y()));
        }
        return {};
    }
    void ReloadSettings()
    {
        const QFileInfo file(settingsFile());
        m_read = file.lastModified();
        m_readSize = file.size();
        m_settings.load(); // rereads the file
        const QFileInfo plasmaFile(plasmaSettingsFile());
        m_plasmaRead = plasmaFile.lastModified();
        m_plasmaReadSize = plasmaFile.size();
        // Plasma's popup timeout as it is (5 s by default), or before the
        // copy the old HideDelay where Plasma has none.
        m_center->setProperty("hideDelay", int(m_shared->hideDelay()));
        // Do not disturb is on when its switch is, or within its hours.
        const QByteArray hoursText = m_settings.doNotDisturbHours().toUtf8();
        const auto hours = ticktock::notifications::parseDndHours(std::string_view(hoursText.constData(), size_t(hoursText.size())));
        if (!hours && !hoursText.trimmed().isEmpty()) {
            qCWarning(lcHost) << "settings: unreadable DoNotDisturbHours" << hoursText << "; off";
        }
        if (hours != m_hours) {
            m_hours = hours;
            m_hoursOffUntil = QDateTime();
        }
        applyDoNotDisturb();
        QVariantMap appDelays;
        const KConfigGroup apps = m_config->group(u"Notifications"_s).group(u"Applications"_s);
        for (const QString &app : apps.groupList()) {
            const KConfigGroup g = apps.group(app);
            // An unreadable override is no override: the app keeps the
            // general delay.
            if (const auto ms = readDelay(g.readEntry("HideDelay", QString()), app)) {
                appDelays[app] = int(*ms);
            }
        }
        // Muted: Plasma shows the app no popups.
        const QStringList muted = m_shared->mutedApps();
        m_center->setProperty("appHideDelays", appDelays);
        m_center->setProperty("mutedApps", muted);
        // The person's arrangement of the notification pie, written by System
        // Settings (docs/pie-layouts.md): read, never written.
        m_center->setProperty("notificationLayout", m_config->group(u"Layouts"_s).readEntry("notification", QStringList()));
        // The animation speeds: read, never written. The all-effects factor
        // is Plasma's (kdeglobals [KDE] AnimationDurationFactor), or before
        // tick-tock-themes copied it there ([Animation] MovedToPlasma), the
        // old [Animation] AllEffects; [Notifications] NotificationSpeed and
        // RecallSpeed are this component's own and follow it when absent.
        // Standard is today's look. --motion wins over all of them.
        const auto speed = [](const QString &value, const char *key, double fallback) {
            const QByteArray text = value.toUtf8();
            const std::string_view own(text.constData(), size_t(text.size()));
            if (!text.trimmed().isEmpty() && !ticktock::notifications::parseAnimationSpeed(own)) {
                qCWarning(lcHost) << "settings: unreadable" << key << text << "; ignored";
            }
            return ticktock::notifications::effectFactor(own, fallback);
        };
        const double all = m_fixedMotion ? *m_fixedMotion : allEffects();
        m_layer->setProperty("motionScale", all);
        m_layer->setProperty("notificationScale", m_fixedMotion ? all : speed(m_settings.notificationSpeed(), "NotificationSpeed", all));
        m_layer->setProperty("recallScale", m_fixedMotion ? all : speed(m_settings.recallSpeed(), "RecallSpeed", all));
        // ticktockrc is the whole shell's: every component's write rereads it
        // here, so only a change in what this one uses is logged.
        QString line;
        QDebug(&line) << "settings: hide delay" << hideDelay() << "ms, per app" << appDelays << "muted" << muted << "dnd" << doNotDisturb();
        if (line != m_settingsLine) {
            m_settingsLine = line;
            qCInfo(lcHost).noquote() << line;
        }
    }

Q_SIGNALS:
    /// The recall button's count changed (rule 6.3).
    void WaitingChanged(int count);
    /// Do not disturb was turned on or off, from any source: the pie, the
    /// SetDoNotDisturb call or the settings file.
    void DoNotDisturbChanged(bool on);

private Q_SLOTS:
    void onPieChanged()
    {
        const bool open = pieOpen();
        if (open != m_pieWasOpen) {
            m_pieWasOpen = open;
            onChanged();
        }
    }
    void onChanged()
    {
        const int w = waiting();
        if (w != m_lastWaiting) {
            m_lastWaiting = w;
            Q_EMIT WaitingChanged(w);
        }
        if (wanted() && !m_window->isVisible()) {
            show();
        } else if (!wanted() && m_window->isVisible()) {
            // Looked at again once every change of this turn is in: a pie
            // closing is only marked as closing after its own closed signal.
            QMetaObject::invokeMethod(this, "hideIfUnwanted", Qt::QueuedConnection);
        }
        scheduleRegion();
    }
    void hideIfUnwanted()
    {
        if (!wanted() && m_window->isVisible()) {
            m_window->hide();
            // A surface that had the keyboard (a pie) is let go of entirely,
            // and the next show makes a new one. Qt keeps a hidden window as
            // its focus window, and its Wayland surface too; when KWin's
            // keyboard leave for the hidden surface came only after the
            // surface was shown again (a pie opened again right away, on a
            // busy machine), Qt took the leave against that stale focus and
            // lost the enter that followed: the new pie was open without the
            // keyboard, and Esc did nothing (e2e reopen; history on Ubuntu
            // runners, shell#106, #118, #156). Destroying the window clears
            // Qt's focus at once, and the late leave goes to the old surface.
            if (std::exchange(m_hadKeyboard, false) || m_window->isActive()) {
                m_window->destroy();
            }
            m_regionText.clear();
        }
    }
    void scheduleRegion()
    {
        m_regionTimer.start();
    }
    void applyRegion()
    {
        if (!m_window->isVisible()) {
            return;
        }
        QRegion region;
        const QRect full(QPoint(), m_window->size());
        if (m_layer->property("fullInput").toBool()) {
            region = QRegion(full);
            if (recallOpen() && !pieOpen()) {
                region -= m_center->property("footprint").toRectF().toAlignedRect();
                // Whatever an expanded pill covers is the pill's.
                if (m_layer->property("pillExpanded").toBool()) {
                    region += layerRect("expandedRect").toAlignedRect();
                }
            }
        } else {
            QVariant rects;
            QMetaObject::invokeMethod(m_layer, "hitRects", Q_RETURN_ARG(QVariant, rects));
            for (const QVariant &v : rects.toList()) {
                region += v.toRectF().toAlignedRect();
            }
            if (region.isEmpty()) {
                region = QRegion(0, 0, 1, 1); // an empty mask would mean "everywhere"
            }
        }
        QStringList parts;
        for (const QRect &r : region) {
            parts << rectString(r);
        }
        if (parts.join(u';') == m_regionText) {
            return;
        }
        m_regionText = parts.join(u';');
        m_window->setMask(region == QRegion(full) ? QRegion() : region);
        qCDebug(lcHost) << "input region" << region;
        commitStateForTests();
    }
    /// While a pill is expanded the surface is on the overlay layer, above
    /// The Timepiece's and other top-layer surfaces; otherwise on top. An
    /// incoming call ringing behind a fullscreen app has it there too, above
    /// that app (maintainer, 2026-12-17: only calls break through).
    void applyLayer()
    {
        const bool overlay = m_layer->property("pillExpanded").toBool() || m_layer->property("callOverFullscreen").toBool();
        if (overlay == m_overlay) {
            return;
        }
        m_overlay = overlay;
        applyShown();
        LayerShellQt::Window::get(m_window)->setLayer(overlay ? LayerShellQt::Window::LayerOverlay : LayerShellQt::Window::LayerTop);
        if (m_window->isVisible()) {
            m_window->requestUpdate();
            commitStateForTests();
        }
        scheduleRegion();
    }
    void applyKeyboardMode()
    {
        auto *layer = LayerShellQt::Window::get(m_window);
        if (pieOpen()) {
            layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
        } else if (m_layer->property("wantsKeyboard").toBool()) {
            layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
        } else {
            layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        }
    }
    void applyKeyboard()
    {
        applyKeyboardMode();
        if (m_layer->property("wantsKeyboard").toBool()) {
            m_window->requestActivate();
            m_layer->forceActiveFocus();
        }
        onChanged(); // a pie may need the surface mapped
        applyRegion();
    }
    void onCopy(const QString &text)
    {
        // PLACEHOLDER: on Wayland the clipboard takes this only while the
        // surface has keyboard focus (a pie open); otherwise it is lost.
        QGuiApplication::clipboard()->setText(text);
    }
    void onMute(const QString &app, bool muted)
    {
        m_shared->setMuted(app, muted);
    }
    void onDoNotDisturb(bool on)
    {
        Q_EMIT DoNotDisturbChanged(on);
        if (m_applyingDnd) {
            return; // the settings or the hours: the switch is as it was
        }
        // Turned off within the hours, it stays off until they end.
        // Until the end of this span only, however long the machine sleeps
        // (NT-14).
        m_hoursOffUntil = !on && inHours() ? spanEnd() : QDateTime();
        const QDateTime now = QDateTime::currentDateTime();
        if (m_shared->doNotDisturb(now) == on) {
            return; // read from the settings: nothing to write
        }
        // Plasma's: on until turned off, as its applet's switch.
        m_shared->setDoNotDisturb(on, now);
    }
    /// The lock screen came or went.
    void onLocked(bool locked)
    {
        m_lockHeard = true;
        m_locked = locked;
        applyShown();
        onChanged(); // hidden while locked, shown again after
    }
    /// Whether anything of the surface can be seen; the water in a
    /// transfer's bead waits while not. KWin goes on asking for frames under
    /// a full-screen window, so The Timepiece says that: it is behind one,
    /// and so is this surface, unless an expanded pill has it above.
    void applyShown()
    {
        const bool fullscreen = m_timepiece.value(u"Presence"_s).toString() == u"behind"_s;
        m_layer->setProperty("behindFullscreen", fullscreen);
        m_layer->setProperty("surfaceShown", m_window->isExposed() && !outOfSight() && !(fullscreen && !m_overlay));
    }
    /// What it announced, taken as it is: its signals and answers come in
    /// the order it sent them.
    void onTimepieceChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
    {
        if (interface != u"org.ticktock.Timepiece"_s || m_timepiece.isEmpty()) {
            return; // not read yet: the answer under way has this
        }
        m_timepiece.insert(changed);
        placeByTimepiece(true);
    }
    void onTimepieceScreen(const QString &screen)
    {
        if (!m_timepiece.isEmpty()) {
            m_timepiece.insert(u"Screen"_s, screen);
            placeByTimepiece(true);
        }
    }
    /// Recall closed: the move it held back (LW-10).
    void placeAfterRecall()
    {
        if (m_heldByRecall && !recallOpen()) {
            m_heldByRecall = false;
            if (!m_timepiece.isEmpty()) {
                placeByTimepiece(true);
            }
        }
    }
    void readTimepiece()
    {
        if (m_timepieceAsking) {
            return;
        }
        m_timepieceAsking = true;
        QDBusMessage get = QDBusMessage::createMethodCall(u"org.ticktock.Timepiece"_s, u"/Timepiece"_s,
                                                          u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
        get << u"org.ticktock.Timepiece"_s;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get, kTimepieceTimeoutMs), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            m_timepieceAsking = false;
            const QDBusPendingReply<QVariantMap> all = *w;
            if (all.isError() && all.error().type() == QDBusError::NoReply) {
                // There but slow (stopped, or busy): keep the last place.
                return;
            }
            if (all.isError()) {
                if (!m_fallback) {
                    const QSize s = m_window->screen()->size();
                    QMetaObject::invokeMethod(m_center, "useFallbackAnchor", Q_ARG(qreal, s.width()), Q_ARG(qreal, s.height()));
                    m_fallback = true;
                    m_lastAnchor = {}; // back at the same place, it counts again
                }
                return;
            }
            m_timepiece = all.value();
            if (m_timepiece.contains(u"MoveMs"_s)) {
                m_timepiecePoll.stop(); // it announces the rest
            }
            placeByTimepiece(false);
        });
    }
    /// Puts the pills where The Timepiece said it is (m_timepiece), on its
    /// signal or from a reading.
    void placeByTimepiece(bool announced)
    {
        m_fallback = false;
        const QVariantMap &p = m_timepiece;
        // Decision 19 (2026-12-01): notifications follow The Timepiece's
        // screen. Its rectangles are in that screen's coordinates.
        if (followScreen(p.value(u"Screen"_s).toString())) {
            m_enter = true;
            m_onScreen.start();
        }
        // Its rectangles there can follow a moment after its output's name.
        const bool newScreen = m_onScreen.isValid() && m_onScreen.elapsed() < 500;
        const QString placement = p.value(u"Placement"_s).toString();
        const QString presence = p.value(u"Presence"_s).toString();
        applyShown();
        // Behind a full-screen window it is not on screen and has no
        // footprint. Nor can the pills be seen: they stay where they were.
        // (Placed by that, they were off the screen, and with room for one
        // bead the others went to recall early.)
        if (presence == u"behind"_s && m_lastRecall.isValid() && !m_enter) {
            return;
        }
        const QString edge = placement.section(u'-', 0, 0);
        const QRectF clock = parseRect(p.value(u"ClockRect"_s).toString());
        QRectF footprint = parseRect(p.value(u"Footprint"_s).toString());
        if (footprint.isEmpty()) {
            footprint = clock;
        }
        QRectF recall = parseRect(p.value(u"RecallRect"_s).toString());
        if (recall.isEmpty() && p.contains(u"RecallRect"_s)) {
            if (recallOpen() && m_lastRecall.isValid()) {
                // The Timepiece has no recall button for a moment (it folded
                // to a bead): an open recall list stays where it was (LW-10).
                m_heldByRecall = true;
                return;
            }
            // Folded, its recall button gathers into the bead (rule 4.18):
            // the pills follow it there (maintainer, 2026-12-13: the pills
            // follow The Timepiece when it dodges).
            recall = clock;
        }
        if (!recall.isEmpty()) {
            m_lastRecall = recall;
        }
        if (recall.isEmpty() && !clock.isEmpty()) {
            // An older Timepiece without RecallRect: the button (32 px) sits
            // next to the clock, toward the middle of The Timepiece
            // (centered: before the clock).
            const bool vertical = edge == u"left"_s || edge == u"right"_s;
            const QPointF c = clock.center();
            const QPointF mid = footprint.center();
            const bool before = vertical ? mid.y() <= c.y() : mid.x() <= c.x();
            recall = vertical ? QRectF(c.x() - 16, before ? clock.top() - 32 : clock.bottom(), 32, 32)
                              : QRectF(before ? clock.left() - 32 : clock.right(), c.y() - 16, 32, 32);
        }
        const auto anchor = std::make_tuple(edge, footprint, clock, recall);
        if (anchor == m_lastAnchor) {
            return;
        }
        m_lastAnchor = anchor;
        // The pills move with The Timepiece, in its time and easing (0: at
        // once). On another output they enter again at the new spot rather
        // than slide across. An older Timepiece does not say: their own move.
        int ms = newScreen ? -1 : 0;
        if (!newScreen && p.contains(u"MoveMs"_s)) {
            ms = p.value(u"MoveMs"_s).toInt();
            ms = ms > 0 ? ms : -1;
        }
        const bool coasts = p.value(u"MoveEasing"_s).toString() == u"OutQuad"_s;
        m_layer->setProperty("followEasing", int(coasts ? QEasingCurve::OutQuad : QEasingCurve::InOutCubic));
        m_layer->setProperty("followMs", ms);
        QMetaObject::invokeMethod(m_center, "setAnchor", Q_ARG(QString, edge), Q_ARG(QRectF, footprint), Q_ARG(QRectF, clock),
                                  Q_ARG(QRectF, recall));
        if (std::exchange(m_enter, false)) {
            QMetaObject::invokeMethod(m_layer, "reentered");
        }
        m_followDone.start(std::max(ms, 0) + 100);
        if (m_window->isVisible() && lcHost().isDebugEnabled()) {
            // Tests: when the first frame of the move is drawn.
            connect(m_window, &QQuickWindow::afterAnimating, this, [presence, placement, ms, coasts, announced] {
                qCDebug(lcHost).noquote() << "follows The Timepiece:" << presence << placement << ms << "ms" << (coasts ? "OutQuad" : "InOutCubic") << (announced ? "(announced)" : "(read)");
            }, Qt::SingleShotConnection);
            // And where the first bead is now and in each of its frames, by
            // the wall clock and by the one Qt's animations go by (on a busy
            // machine that one steps by frames drawn, not by time passed).
            logMove();
            m_sinceMove.start();
            m_moveClock.start();
            m_moved = u"0,0:"_s + ItemCenter(u"bead"_s);
            m_moveFrames = connect(m_window, &QQuickWindow::afterAnimating, this, [this] {
                m_moved += u" %1,%2:%3"_s.arg(m_sinceMove.elapsed()).arg(m_moveClock.currentTime()).arg(ItemCenter(u"bead"_s));
            });
        }
    }
    /// Tests: the frames of the move that just ended.
    void logMove()
    {
        disconnect(m_moveFrames);
        m_moveClock.stop();
        if (!m_moved.isEmpty()) {
            qCDebug(lcHost).noquote() << "moved:" << std::exchange(m_moved, {}).trimmed();
        }
    }

private:
    static QString settingsFile()
    {
        return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/ticktockrc"_s;
    }
    static QString plasmaSettingsFile()
    {
        return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/plasmanotifyrc"_s;
    }
    /// Rereads ticktockrc and plasmanotifyrc when the file there is not the
    /// one last read: a change whose notification never came still counts.
    void freshenSettings()
    {
        const QFileInfo plasma(plasmaSettingsFile());
        if (plasma.lastModified() != m_plasmaRead || plasma.size() != m_plasmaReadSize) {
            qCInfo(lcHost) << "settings: plasmanotifyrc changed with no notification heard; reread";
            m_shared->reload();
            ReloadSettings();
        }
        const QFileInfo file(settingsFile());
        if (file.lastModified() == m_read && file.size() == m_readSize) {
            return;
        }
        qCInfo(lcHost) << "settings: ticktockrc changed with no notification heard; reread";
        ReloadSettings();
    }
    /// The all-effects factor (allEffectsFactor in motion.h).
    double allEffects() const
    {
        const KConfigGroup kde = m_kdeglobals->group(u"KDE"_s);
        std::optional<double> plasma;
        if (kde.hasKey("AnimationDurationFactor")) {
            plasma = kde.readEntry("AnimationDurationFactor", 1.0);
        }
        const KConfigGroup animation = m_config->group(u"Animation"_s);
        const bool moved = animation.readEntry("MovedToPlasma", false);
        const QByteArray text = animation.readEntry("AllEffects", QString()).toUtf8();
        const std::string_view step(text.constData(), size_t(text.size()));
        if (!plasma && !moved && !text.trimmed().isEmpty() && !ticktock::notifications::parseAnimationSpeed(step)) {
            qCWarning(lcHost) << "settings: unreadable [Animation] AllEffects" << text << "; ignored";
        }
        return ticktock::notifications::allEffectsFactor(plasma, moved, step);
    }
    QRectF m_lastRecall; ///< the Timepiece's last recall button (LW-10)
    std::tuple<QString, QRectF, QRectF, QRectF> m_lastAnchor; ///< the last place given to the center
    QVariantMap m_timepiece; ///< what The Timepiece says of itself; empty until it answers
    QElapsedTimer m_onScreen; ///< since the surface went to another output
    bool m_enter = false; ///< the pills enter again at their next spot (another output)
    bool m_heldByRecall = false; ///< a move waits for the open recall list to close
    QMetaObject::Connection m_moveFrames; ///< records the frames of a move (debug logging only)
    QElapsedTimer m_sinceMove;
    QVariantAnimation m_moveClock; ///< only for its time: the animations' clock
    QString m_moved; ///< its frames so far
    QTimer m_followDone; ///< ends a move with The Timepiece (followMs back to 0)
    QString m_settingsLine; ///< what the last settings log line said
    QString m_scaleLine; ///< the scale and output last logged
    QRectF layerRect(const char *function) const
    {
        QVariant r;
        QMetaObject::invokeMethod(m_layer, function, Q_RETURN_ARG(QVariant, r));
        return r.toRectF();
    }
    /// Whether the surface should be up: a bead, the recall list, a pie, or a
    /// pie still closing is on it. Never under the lock screen, where nothing
    /// of it can be seen: a surface that is up gets drawn on, and with the
    /// screens off KWin presents nothing. Seen twice on an NVIDIA desktop
    /// (up to 2026-12-23 and 12-24): the server took nothing from a while into a
    /// locked session until the unlock, and then the whole backlog at once,
    /// the likeliest cause being a frame that waited for the screens and held
    /// the main thread with it (Qt Quick's main thread waits for its render
    /// thread at the next frame). The second time, an output had come and
    /// gone meanwhile; Qt bound it after the unlock, after KWin had removed
    /// it, and KWin ended the connection (a protocol error; Qt exits 255).
    /// Unmapped, the surface draws nothing; it is shown again on unlocking.
    /// The same with the screens off and no lock screen (power saving with
    /// locking turned off; the maintainer, 2026-12-25): KWin keeps the
    /// outputs then and presents nothing on them, so the surface is down
    /// while the screen it is on is off, and up again when it comes on.
    bool wanted() const
    {
        if (outOfSight()) {
            return false;
        }
        return m_center->property("beads").value<QObject *>()->property("count").toInt() > 0 || recallOpen() || pieOpen()
            || m_layer->property("pieClosing").toBool() || m_center->property("clearing").toBool();
    }
    /// Under the lock screen, or its screen is off.
    bool outOfSight() const
    {
        return m_locked || (m_power && m_power->isDark(m_window->screen()));
    }
    bool inHours() const
    {
        const QTime now = QTime::currentTime();
        return m_hours && m_hours->contains(now.hour() * 60 + now.minute());
    }
    /// The switch (Plasma's Do not disturb) or the hours.
    void applyDoNotDisturb()
    {
        const bool within = inHours();
        const bool offByHand = m_hoursOffUntil.isValid() && QDateTime::currentDateTime() < m_hoursOffUntil;
        if (!offByHand) {
            m_hoursOffUntil = QDateTime();
        }
        // An app asking for quiet (org.freedesktop.Notifications.Inhibit: a
        // call, a presentation) is Do not disturb while it lasts (NT-34).
        const bool inhibited = NotificationManager::Server::self().inhibitedByApplication();
        m_applyingDnd = true;
        m_center->setProperty("doNotDisturb", m_shared->doNotDisturb(QDateTime::currentDateTime()) || (within && !offByHand) || inhibited);
        m_applyingDnd = false;
    }
    /// Puts the surface on the output named `name`; the primary screen when
    /// it is empty or names no output here. A layer surface is bound to its
    /// output when it is made, so it is made again there, on a new Wayland
    /// surface: one shown again on another output keeps the scale it had
    /// (KWin sends it no new fractional scale), so pills that moved from a
    /// 1.25 output to a 1.0 one were drawn at 1.25 and scaled down unevenly
    /// (as found in tick-tock-home-search#103). Qt takes a new surface's
    /// output from the window's geometry, so that moves too; LayerShellQt 6.6
    /// and later are told the output directly. The layer-shell settings stay
    /// on the QWindow.
    ///
    /// `remake` makes the surface again even when Qt already has the window on
    /// that screen: Qt moves a window off a removed screen by itself, but the
    /// layer surface stays made for the removed output.
    bool followScreen(const QString &name, bool remake = false)
    {
        m_wantScreen = name;
        QScreen *want = QGuiApplication::primaryScreen();
        for (QScreen *s : QGuiApplication::screens()) {
            if (!name.isEmpty() && s->name() == name) {
                want = s;
            }
        }
        if (!want || (want == m_window->screen() && want == m_madeOn && !remake)) {
            return false;
        }
        // Shown again if it was, or if KWin closed it while something is on it.
        const bool shown = m_window->isVisible() || wanted();
        if (m_window->isVisible()) {
            m_window->hide();
        }
        m_window->destroy();
        m_hadKeyboard = false;
        m_madeOn = want;
        m_window->setScreen(want);
        m_window->setGeometry(want->geometry());
#ifdef TICKTOCK_NOTIFICATIONS_LAYERSHELL_SCREEN
        LayerShellQt::Window::get(m_window)->setScreen(want);
#endif
        if (shown && !outOfSight()) {
            show();
        }
        if (m_fallback) {
            const QSize sz = want->size();
            QMetaObject::invokeMethod(m_center, "useFallbackAnchor", Q_ARG(qreal, sz.width()), Q_ARG(qreal, sz.height()));
        }
        qCInfo(lcHost) << "screen: on" << want->name() << (name.isEmpty() || want->name() == name ? "" : "(asked for a screen not here)");
        return true;
    }
    static const QQuickItem *findVisible(const QQuickItem *root, const QString &name)
    {
        for (const QQuickItem *child : root->childItems()) {
            if (!child->isVisible() || child->opacity() <= 0) {
                continue;
            }
            if (child->objectName() == name) {
                return child;
            }
            if (const QQuickItem *found = findVisible(child, name)) {
                return found;
            }
        }
        return nullptr;
    }
    void show()
    {
        // Before KWin hears of the window: a pie opened from nothing takes
        // the keyboard from its first commit, not as a change after it.
        applyKeyboardMode();
        m_window->show();
        applyKeyboard();
    }
    QString rowsText(const char *which) const
    {
        auto *model = m_center->property(which).value<QObject *>();
        QStringList out;
        const int n = model->property("count").toInt();
        for (int i = 0; i < n; ++i) {
            QVariantMap r;
            QMetaObject::invokeMethod(model, "get", Q_RETURN_ARG(QVariantMap, r), Q_ARG(int, i));
            QStringList ids;
            for (const QVariant &v : r.value(u"ids"_s).toList()) {
                ids << v.toString();
            }
            out << u"%1:%2:%3,%4:%5:%6:%7"_s.arg(r.value(u"key"_s).toString(), ids.join(u'+'))
                       .arg(qRound(r.value(u"cx"_s).toDouble()))
                       .arg(qRound(r.value(u"cy"_s).toDouble()))
                       .arg(r.value(u"docking"_s).toBool() ? u"docking"_s : r.value(u"kind"_s).toString())
                       .arg(r.value(u"count"_s).toInt())
                       .arg(r.value(u"progress"_s).toDouble());
        }
        return out.join(u'|');
    }
    // TEST-ONLY WORKAROUND (TICKTOCK_NOTIFICATIONS_COMMIT_STATE=1, set by the
    // end-to-end tests), as in tick-tock-timepiece: in the lab's headless
    // nested KWin nothing composites, so Qt never sends a second frame and
    // the new input region or keyboard mode would never apply. This commits
    // the surface's pending state without a new buffer. Never set it in a
    // real session.
    void commitStateForTests()
    {
#ifdef TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE
        if (!m_commitState || !m_window->isVisible()) {
            return;
        }
        auto *native = QGuiApplication::platformNativeInterface();
        if (auto *surface = static_cast<wl_surface *>(native ? native->nativeResourceForWindow("surface", m_window) : nullptr)) {
            wl_surface_commit(surface);
            if (auto *display = static_cast<wl_display *>(native->nativeResourceForIntegration("wl_display"))) {
                wl_display_flush(display);
            }
        }
#endif
    }

    QQuickWindow *m_window;
    QObject *m_center;
    QQuickItem *m_layer;
    QObject *m_pie;
    bool m_pieWasOpen = false;
    bool m_locked = false;
    ScreenPower *m_power = nullptr; ///< each screen's power (KWin's DPMS state)
    bool m_lockHeard = false; ///< ActiveChanged came: the answer to GetActive is older
    bool m_countsFrames = false; // tests
    int m_frames = 0;
    bool m_overlay = false;
    std::optional<ticktock::notifications::DndHours> m_hours;
    QDateTime m_hoursOffUntil; ///< turned off by hand: until the current span ends
    /// When the current span of the hours ends (the first minute outside it).
    QDateTime spanEnd() const
    {
        QDateTime t = QDateTime::currentDateTime();
        t.setTime(QTime(t.time().hour(), t.time().minute()));
        for (int i = 0; i < 24 * 60 && m_hours && m_hours->contains(t.time().hour() * 60 + t.time().minute()); ++i) {
            t = t.addSecs(60);
        }
        return t;
    }
    bool m_applyingDnd = false;
    QTimer m_hoursTimer;
    QString m_wantScreen; ///< what The Timepiece last reported
    QPointer<QScreen> m_madeOn; ///< the screen the current surface was made for
    bool m_hadKeyboard = false; ///< the surface had the keyboard since it was last shown
    QTimer m_reshow; ///< shows a surface KWin closed again
    int m_reshows = 0; ///< times in a row, without a frame shown between
    static constexpr int kMaxReshows = 3;
    std::optional<double> m_fixedMotion;
    NotificationsSettings m_settings;
    KSharedConfig::Ptr m_config;
    KConfigWatcher::Ptr m_watcher;
    /// What of Plasma's notification settings (plasmanotifyrc) Tick-Tock
    /// shares, with the old keys' copy.
    std::optional<ticktock::notifications::host::PlasmaNotificationSettings> m_shared;
    KConfigWatcher::Ptr m_plasmaWatcher;
    /// Plasma's animation speed (the full cascade, as Plasma reads it).
    KSharedConfig::Ptr m_kdeglobals = KSharedConfig::openConfig(u"kdeglobals"_s);
    KConfigWatcher::Ptr m_kdeWatcher;
    QFileSystemWatcher m_files;
    QDateTime m_read; ///< ticktockrc's time when last read
    qint64 m_readSize = -1; ///< and its size
    QDateTime m_plasmaRead; ///< plasmanotifyrc's time when last read
    qint64 m_plasmaReadSize = -1; ///< and its size
    QTimer m_timepiecePoll;
    QTimer m_regionTimer;
    QString m_regionText;
    int m_lastWaiting = -1;
    bool m_fallback = false;
    bool m_timepieceAsking = false;
    static constexpr int kTimepieceTimeoutMs = 400;
    const bool m_commitState = qEnvironmentVariableIntValue("TICKTOCK_NOTIFICATIONS_COMMIT_STATE") == 1;
};

namespace
{
// In $XDG_RUNTIME_DIR/tick-tock/ (gone at logout):
//   notifications.recall    the recall list, kept across a crash
// The crash-loop guard keeps its own file there (TickTock::CrashGuard).
QString runtimeFile(const QString &name)
{
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty()) {
        dir = QDir::tempPath();
    }
    dir += u"/tick-tock"_s;
    QDir().mkpath(dir);
    return dir + u"/"_s + name;
}
} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(u"tick-tock-notifications"_s);
    app.setDesktopFileName(u"org.ticktock.Notifications"_s);
    app.setQuitOnLastWindowClosed(false);
    // Restarted after a crash, as plasmashell and tick-tock-home are: the
    // notification server must not stay gone for the rest of the login. The
    // new run takes org.freedesktop.Notifications again (Server::init) and
    // brings the recall list back. DrKonqi still reports. The shared loop
    // guard (SH-C2): after three restarts within a minute this run starts
    // without AutoRestart, so the next crash stays down.
    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption motion(u"motion"_s, u"Effects speed, over the settings' animation speed: 1 is standard (the half-speed look), 0 no animation."_s, u"scale"_s);
    parser.addOptions({motion});
    parser.process(app);

    // One server per session: take the name before touching the runtime
    // files, so a second copy (or one started by hand) leaves the running
    // one's crash bookkeeping and recall list alone (NT-11). After a crash
    // KCrash starts this run while the crashed one may still own the name
    // for a moment: wait for it to go, up to 10 s.
    auto bus = QDBusConnection::sessionBus();
    bool named = false;
    for (int i = 0; i < 50; ++i) {
        if (bus.registerService(u"org.ticktock.Notifications"_s)) {
            named = true;
            break;
        }
        QThread::msleep(200);
    }
    if (!named) {
        qCritical("tick-tock-notifications: org.ticktock.Notifications is taken (%s); another server runs here",
                  qPrintable(bus.lastError().message()));
        return 1;
    }

    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
        QFile::remove(runtimeFile(u"notifications.recall"_s)); // a clean quit starts empty
    });
#ifdef TICKTOCK_NOTIFICATIONS_HAS_KCRASH
    KCrash::initialize();
    if (TickTock::CrashGuard::allowAutoRestart(u"notifications"_s)) {
        KCrash::setFlags(KCrash::AutoRestart);
    } else {
        qWarning("tick-tock-notifications: restarted 3 times within 60 s; not restarting after the next crash");
    }
#endif

    QQmlApplicationEngine engine;
    auto *images = new NotificationImages; // the engine owns it
    engine.addImageProvider(u"notification"_s, images);
    engine.load(QUrl(u"qrc:/qt/qml/org/ticktock/notificationshost/NotificationsSurface.qml"_s));
    if (engine.rootObjects().isEmpty()) {
        qCritical("tick-tock-notifications: could not load the surface (are org.ticktock.notifications and org.ticktock.pieengine installed?)");
        return 1;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    std::optional<double> fixedMotion;
    if (parser.isSet(motion)) {
        fixedMotion = parser.value(motion).toDouble();
    }

    QScreen *screen = QGuiApplication::primaryScreen();
    window->setScreen(screen);
    window->setGeometry(screen->geometry());
    auto *layer = LayerShellQt::Window::get(window);
    layer->setLayer(LayerShellQt::Window::LayerTop);
    layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft
                                                    | LayerShellQt::Window::AnchorRight));
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    layer->setScope(u"tick-tock-notifications"_s);

    auto *center = window->property("center").value<QObject *>();
    NotificationsHost host(window, fixedMotion);
    NotificationSource source(center);
    source.setWindow(window);
    source.setImages(images);

    const bool registered = bus.registerObject(u"/Notifications"_s, &host, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals);
    if (!registered) {
        qWarning("tick-tock-notifications: cannot register on the session bus: %s", qPrintable(bus.lastError().message()));
    }
    // The recall list survives a crash (not a logout: the runtime directory
    // goes then). Brought back before the server starts, saved as it changes.
    {
        QFile in(runtimeFile(u"notifications.recall"_s));
        if (in.open(QIODevice::ReadOnly)) {
            QMetaObject::invokeMethod(center, "restoreRecallJson", Q_ARG(QByteArray, in.readAll()));
        }
    }
    Throttle saveRecall(300);
    QByteArray saved;
    QObject::connect(&saveRecall.timer, &QTimer::timeout, [&] {
        QByteArray now;
        QMetaObject::invokeMethod(center, "recallSnapshotJson", Q_RETURN_ARG(QByteArray, now));
        if (now != saved) {
            QSaveFile out(runtimeFile(u"notifications.recall"_s));
            if (out.open(QIODevice::WriteOnly) && out.write(now) >= 0 && out.commit()) {
                saved = now;
            }
        }
    });
    QObject::connect(center, SIGNAL(changed()), &saveRecall, SLOT(poke()));
    source.start();
    return app.exec();
}

#include "main.moc"
