// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "notificationsource.h"

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QFile>
#include <QFutureWatcher>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QWindow>
#include <QUrl>

#include <KWaylandExtras>
#include <kwindowsystem_version.h>

#include <KIO/ApplicationLauncherJob>
#include <KIO/OpenUrlJob>
#include <KProtocolInfo>
#include <KService>

#include <notificationmanager/job.h>
#include <notificationmanager/jobsmodel.h>
#include <notificationmanager/notification.h>
#include <notificationmanager/notifications.h>
#include <notificationmanager/server.h>

#include <transfer.h>

using namespace Qt::StringLiterals;
using namespace NotificationManager;
namespace tn = ticktock::notifications;

// What reaches the log about a notification or a job: its id and, at debug
// level, the app's desktop id. Never its app name, summary, body, a job's
// title or file names: they are people's messages (e2e privacy).
Q_LOGGING_CATEGORY(lcSource, "org.ticktock.notifications.source", QtInfoMsg)

namespace
{
// Jobs have no notification id; theirs start here, clear of the server's.
constexpr uint kJobIdBase = 0x40000000;
// How long an action waits for an activation token before going without.
constexpr int kTokenWaitMs = 300;

QString plainOneLine(const QString &html)
{
    QString s = QTextDocumentFragment::fromHtml(html).toPlainText();
    s.replace(QRegularExpression(u"\\s+"_s), u" "_s);
    return s.trimmed();
}

// The server hands the body sanitized and wrapped as
// <?xml version="1.0"?><html>…</html>; the pill wants the inside.
QString unwrap(const QString &body)
{
    QString s = body;
    s.remove(QRegularExpression(u"^<\\?xml[^>]*\\?>"_s));
    s.remove(QRegularExpression(u"^\\s*<html>"_s));
    s.remove(QRegularExpression(u"</html>\\s*$"_s));
    return s.trimmed();
}

// KDE Connect's incoming phone call (kdeconnect-kde, plugins/telephony): a
// KNotification of its notifyrc ("kdeconnect") event callReceived, sent from
// kdeconnectd (desktop entry org.kde.kdeconnect.daemon), with no category.
// Its one action, while the phone rings, mutes the phone's ringtone ("Mute
// Call"). A missed call is another event (missedCall): a plain notification.
bool isKdeConnectCall(const Notification &n)
{
    return n.eventId() == u"callReceived"_s && (n.notifyRcName() == u"kdeconnect"_s || n.desktopEntry() == u"org.kde.kdeconnect.daemon"_s);
}

QString kindOf(const Notification &n)
{
    const QString cat = n.category();
    // An incoming call, the only kind that breaks through a fullscreen app
    // (maintainer, 2026-12-17), from any app, KDE Connect's phone calls too.
    if (cat == u"call.incoming"_s || cat == u"x-kde.call.incoming"_s || isKdeConnectCall(n)) {
        return u"call"_s;
    }
    // PLACEHOLDER (open point): no standard marks a reminder or carries its
    // event time. KDE's calendar reminders come from these daemons.
    const QString entry = n.desktopEntry();
    if (cat.startsWith(u"x-kde.calendar"_s) || entry == u"org.kde.kalendarac"_s || entry == u"org.kde.merkuro.reminder"_s) {
        return u"reminder"_s;
    }
    return u"plain"_s;
}
} // namespace

NotificationSource::NotificationSource(QObject *center, QObject *parent)
    : QObject(parent)
    , m_center(center)
{
    auto &server = Server::self();
    connect(&server, &Server::notificationAdded, this, &NotificationSource::onAdded);
    connect(&server, &Server::notificationReplaced, this, &NotificationSource::onReplaced);
    connect(&server, &Server::notificationRemoved, this, [this](uint id, Server::CloseReason reason) {
        // One we expired stays in recall (its actions dimmed).
        if (reason == Server::CloseReason::Expired && m_known.value(id).expired) {
            return;
        }
        onRemoved(id);
    });
    connect(center, SIGNAL(closeRequested(uint)), this, SLOT(onClose(uint)));
    connect(center, SIGNAL(actionRequested(uint, QString)), this, SLOT(onAction(uint, QString)));
    connect(center, SIGNAL(replyRequested(uint, QString)), this, SLOT(onReply(uint, QString)));
    connect(center, SIGNAL(configureRequested(uint)), this, SLOT(onConfigure(uint)));
    connect(center, SIGNAL(launchRequested(uint)), this, SLOT(onLaunch(uint)));
    connect(center, SIGNAL(expireRequested(uint)), this, SLOT(onExpire(uint)));
}

NotificationSource::~NotificationSource() = default;

bool NotificationSource::start()
{
    const bool ok = Server::self().init();
    if (!ok) {
        qCWarning(lcSource) << "cannot own org.freedesktop.Notifications: another notification server runs (Plasma's popups?); taken when it goes";
    }
    // Whoever held the name going away (another server that took it while
    // this one was down, say, after a crash): taken then. Only one may run in
    // a Tick-Tock session; Plasma's popups do not run there at all.
    auto *owner = new QDBusServiceWatcher(u"org.freedesktop.Notifications"_s, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration, this);
    connect(owner, &QDBusServiceWatcher::serviceUnregistered, this, [] {
        if (!Server::self().isValid() && Server::self().init()) {
            qCInfo(lcSource) << "owns org.freedesktop.Notifications now";
        }
    });
    m_jobs = JobsModel::createJobsModel();
    if (m_jobs->init()) {
        connect(m_jobs.get(), &QAbstractItemModel::rowsInserted, this, &NotificationSource::onJobsInserted);
        connect(m_jobs.get(), &QAbstractItemModel::dataChanged, this, &NotificationSource::onJobsChanged);
        connect(m_jobs.get(), &QAbstractItemModel::rowsAboutToBeRemoved, this, &NotificationSource::onJobsAboutToBeRemoved);
    } else {
        qCWarning(lcSource) << "cannot own org.kde.JobViewServer: downloads get no progress";
    }
    return ok;
}

QVariantMap NotificationSource::toMap(const Notification &n) const
{
    QVariantList actions;
    const QStringList names = n.actionNames();
    const QStringList labels = n.actionLabels();
    // A call's buttons by what they do (BeadPill.qml): a call.incoming app's
    // first two are Answer and Decline, in its order; KDE Connect's phone
    // call offers neither, only muting the phone's ringtone.
    const bool kdeConnectCall = isKdeConnectCall(n);
    for (int i = 0; i < names.size(); ++i) {
        QVariantMap action{{u"key"_s, names[i]}, {u"label"_s, labels.value(i)}};
        if (kdeConnectCall && i == 0) {
            action.insert(u"role"_s, u"mute"_s);
        }
        actions << action;
    }
    const QString appName = n.applicationName();
    const QString key = n.desktopEntry().isEmpty() ? appName : n.desktopEntry();
    QString image;
    QString iconName;
    if (n.icon().startsWith(u'/') || n.icon().startsWith(u"file:"_s)) {
        image = QUrl::fromUserInput(n.icon()).toString();
    } else {
        iconName = n.icon();
    }
    // The app's own image (image-data or image-path, decoded by the library):
    // a chat's avatar, a screenshot, an album cover (NT-32).
    if (m_images) {
        if (!n.image().isNull()) {
            m_images->put(n.id(), n.image());
            image = u"image://notification/%1?%2"_s.arg(n.id()).arg(++m_imageSerial);
        } else {
            m_images->drop(n.id());
        }
    }
    // The bead shows the app's icon (rule 6.1): the app's own (from its
    // desktop entry), else the icon name the notification carries.
    const QString appIcon = n.applicationIconName().isEmpty() ? iconName : n.applicationIconName();
    return {
        {u"id"_s, n.id()},
        {u"app"_s, key},
        {u"appName"_s, appName.isEmpty() ? key : appName},
        {u"appIcon"_s, appIcon},
        {u"desktopEntry"_s, n.desktopEntry()},
        {u"title"_s, n.summary()},
        {u"text"_s, plainOneLine(n.rawBody().isEmpty() ? n.body() : n.rawBody())},
        {u"body"_s, unwrap(n.body())},
        {u"kind"_s, kindOf(n)},
        // Critical, or never to expire (timeout 0, as the spec says): it stays until dismissed.
        {u"persistent"_s, n.urgency() == Notifications::CriticalUrgency || n.timeout() == 0},
        // Only critical ones show in Do not disturb, as in Plasma.
        {u"critical"_s, n.urgency() == Notifications::CriticalUrgency},
        // The app's own timeout (expire_timeout above 0; -1 is the server's
        // default, which here is the hide delay).
        {u"expireTimeout"_s, n.timeout() > 0 ? n.timeout() : 0},
        {u"resident"_s, n.resident()},
        // The app asks for no sound (spec hint suppress-sound): the theme's
        // arrival sound stays silent too. Apps otherwise defer to the theme's
        // sound: the server advertises "sound" (open point 28, decided).
        {u"silent"_s, n.hints().value(u"suppress-sound"_s).toBool()},
        {u"launchable"_s, launchable(n.desktopEntry(), n.urls())},
        {u"actions"_s, actions},
        {u"hasDefault"_s, n.hasDefaultAction()},
        {u"hasReply"_s, n.hasReplyAction()},
        {u"replyLabel"_s, n.replyActionLabel()},
        {u"replyPlaceholder"_s, n.replyPlaceholderText()},
        {u"replySubmit"_s, n.replySubmitButtonText()},
        {u"configurable"_s, n.configurable()},
        {u"image"_s, image},
        {u"created"_s, n.created().toMSecsSinceEpoch()},
    };
}

bool NotificationSource::launchable(const QString &desktopEntry, const QList<QUrl> &urls) const
{
    return !urls.isEmpty() || (!desktopEntry.isEmpty() && KService::serviceByDesktopName(desktopEntry));
}

void NotificationSource::onAdded(const Notification &n)
{
    m_known[n.id()] = {n.dBusService(), n.desktopEntry(), n.notifyRcName(), n.resident(), n.urls()};
    qCDebug(lcSource).noquote() << "arrived" << n.id() << n.desktopEntry();
    QMetaObject::invokeMethod(m_center, "add", Q_ARG(QVariantMap, toMap(n)));
}

void NotificationSource::onReplaced(uint replacedId, const Notification &n)
{
    m_known[n.id()] = {n.dBusService(), n.desktopEntry(), n.notifyRcName(), n.resident(), n.urls()};
    if (replacedId != n.id()) {
        QMetaObject::invokeMethod(m_center, "remove", Q_ARG(uint, replacedId));
    }
    QMetaObject::invokeMethod(m_center, "update", Q_ARG(QVariantMap, toMap(n)));
}

void NotificationSource::onRemoved(uint id)
{
    m_known.remove(id);
    if (m_images) {
        m_images->drop(id);
    }
    QMetaObject::invokeMethod(m_center, "remove", Q_ARG(uint, id));
}

void NotificationSource::onClose(uint id)
{
    if (m_jobRows.contains(id)) {
        const QPersistentModelIndex idx = m_jobRows.value(id);
        if (idx.isValid() && m_jobs) {
            m_jobs->close(idx);
        }
        return;
    }
    if (m_known.contains(id)) {
        if (m_known.value(id).expired) {
            m_known.remove(id); // already closed at the server
            return;
        }
        Server::self().closeNotification(id, Server::CloseReason::DismissedByUser);
    }
}

void NotificationSource::onAction(uint id, const QString &key)
{
    if (!m_known.contains(id) || m_known.value(id).expired) {
        return;
    }
    const Known k = m_known.value(id);
    const auto behavior = k.resident ? Notifications::None : Notifications::Close;
    withActivationToken(k.desktopEntry, [this, id, key, behavior](const QString &token) {
        if (m_known.contains(id)) {
            Server::self().invokeAction(id, key, token, behavior, m_window);
        }
    });
}

void NotificationSource::withActivationToken(const QString &appId, std::function<void(const QString &)> then)
{
    if (!m_window || !m_window->isVisible()) {
        then(QString());
        return;
    }
    // The token proves the click came from this surface, so KWin lets the
    // app raise its window (xdg_activation_v1). `context` owns the wait:
    // deleting it drops the timer and the connections, whichever came first.
    auto *context = new QObject(this);
    auto finish = [context, then](const QString &token) {
        if (context->property("done").toBool()) {
            return;
        }
        context->setProperty("done", true);
        then(token);
        context->deleteLater();
    };
    QTimer::singleShot(kTokenWaitMs, context, [finish] {
        qCInfo(lcSource) << "no activation token in time; acting without one";
        finish(QString());
    });
#if KWINDOWSYSTEM_VERSION >= QT_VERSION_CHECK(6, 19, 0)
    auto *watcher = new QFutureWatcher<QString>(context);
    connect(watcher, &QFutureWatcherBase::finished, context, [watcher, finish] {
        finish(watcher->result());
    });
    watcher->setFuture(KWaylandExtras::xdgActivationToken(m_window, appId));
#else
    // KWindowSystem before 6.19 (Debian 13 has 6.13): ask by serial and
    // match the answer on it.
    const quint32 serial = KWaylandExtras::lastInputSerial(m_window);
    connect(KWaylandExtras::self(), &KWaylandExtras::xdgActivationTokenArrived, context, [serial, finish](int arrived, const QString &token) {
        if (quint32(arrived) == serial) {
            finish(token);
        }
    });
    KWaylandExtras::requestXdgActivationToken(m_window, serial, appId);
#endif
}

void NotificationSource::onExpire(uint id)
{
    if (!m_known.contains(id)) {
        return;
    }
    // The app's timeout ended: tell it (reason "expired"), as Plasma does.
    // The notification stays in recall; the removal that follows is ignored.
    m_known[id].expired = true;
    Server::self().closeNotification(id, Server::CloseReason::Expired);
}

void NotificationSource::onLaunch(uint id)
{
    QUrl url;
    QString entry;
    if (m_jobRows.contains(id)) {
        // A download: open what it made.
        const QPersistentModelIndex idx = m_jobRows.value(id);
        if (const auto *job = idx.isValid() ? idx.data(Notifications::JobDetailsRole).value<Job *>() : nullptr) {
            url = job->effectiveDestUrl();
        }
        entry = idx.data(Notifications::DesktopEntryRole).toString();
    } else if (m_known.contains(id)) {
        const Known k = m_known.value(id);
        url = k.urls.value(0);
        entry = k.desktopEntry;
    } else {
        // Restored after a crash (the server no longer knows it): start its
        // app from what the center kept.
        QVariantMap n;
        QMetaObject::invokeMethod(m_center, "notification", Q_RETURN_ARG(QVariantMap, n), Q_ARG(uint, id));
        entry = n.value(u"desktopEntry"_s).toString();
        if (entry.isEmpty() && KService::serviceByDesktopName(n.value(u"app"_s).toString())) {
            entry = n.value(u"app"_s).toString();
        }
    }
    withActivationToken(entry, [url, entry](const QString &token) {
        if (url.isValid()) {
            auto *job = new KIO::OpenUrlJob(url);
            job->setStartupId(token.toUtf8());
            job->start();
            return;
        }
        const KService::Ptr service = KService::serviceByDesktopName(entry);
        if (!service) {
            qCDebug(lcSource).noquote() << "open: no app to start for" << entry;
            return;
        }
        auto *job = new KIO::ApplicationLauncherJob(service);
        job->setStartupId(token.toUtf8());
        job->start();
    });
}

void NotificationSource::onReply(uint id, const QString &text)
{
    if (!m_known.contains(id)) {
        return;
    }
    Server::self().reply(m_known[id].service, id, text, Notifications::Close);
}

void NotificationSource::onConfigure(uint id)
{
    // Plasma's own Notifications page, at this app's rules: the hide delay,
    // Do not disturb and an app's popups are Plasma's settings, shared with
    // the plain Plasma session, and this server reads them there (the
    // maintainer's decision, 2026-12-25). Tick-Tock Notifications (Do not
    // disturb hours, per-app hide delay; tick-tock-themes) sits beside it in
    // Apps & Windows and links to it. In System Settings, or on its own
    // (kcmshell6) where System Settings is not installed.
    const Known k = m_known.value(id);
    QStringList args{u"kcm_notifications"_s};
    if (!k.desktopEntry.isEmpty()) {
        args << u"--args"_s << u"--desktop-entry %1"_s.arg(k.desktopEntry);
    } else if (!k.notifyRc.isEmpty()) {
        args << u"--args"_s << u"--notifyrc %1"_s.arg(k.notifyRc);
    }
    if (!QStandardPaths::findExecutable(u"systemsettings"_s).isEmpty() && QProcess::startDetached(u"systemsettings"_s, args)) {
        return;
    }
    QProcess::startDetached(u"kcmshell6"_s, args);
}

// ---- Jobs ---------------------------------------------------------------------

bool NotificationSource::jobLaunchable(const QModelIndex &idx) const
{
    const auto *job = idx.data(Notifications::JobDetailsRole).value<Job *>();
    return job && job->effectiveDestUrl().isValid();
}

uint NotificationSource::jobId(const QModelIndex &idx) const
{
    for (auto it = m_jobRows.cbegin(); it != m_jobRows.cend(); ++it) {
        if (it.value() == idx) {
            return it.key();
        }
    }
    return 0;
}

// Whether the job's files leave this computer (docs/transfers.md). Nothing
// is said while it cannot be told: the center then keeps what it has.
std::optional<bool> NotificationSource::jobUploads(const QModelIndex &idx) const
{
    const auto *job = idx.data(Notifications::JobDetailsRole).value<NotificationManager::Job *>();
    if (!job) {
        return std::nullopt;
    }
    const auto place = [this](const QString &url) {
        const std::string s = url.toStdString();
        const tn::Place p = tn::placeOf(s, m_mounts);
        // A scheme neither list has: KIO knows whether it is a network one.
        return p == tn::Place::Unknown && KProtocolInfo::protocolClass(QString::fromStdString(tn::schemeOf(s))) == u":internet"_s ? tn::Place::Away : p;
    };
    // The source is the first of the description's two fields; its label is
    // translated, so it goes by its position.
    const QString source = job->descriptionValue1(), second = job->descriptionValue2();
    const QUrl destination = job->destUrl();
    tn::Job j;
    j.app = idx.data(Notifications::DesktopEntryRole).toString().toStdString();
    j.destination = place(destination.isLocalFile() ? destination.toLocalFile() : destination.toString());
    j.source = second.isEmpty() ? tn::Place::Unknown : place(source);
    j.oneField = !source.isEmpty() && second.isEmpty();
    return tn::isUpload(j);
}

QVariantMap NotificationSource::jobMap(const QModelIndex &idx) const
{
    const QString app = idx.data(Notifications::DesktopEntryRole).toString();
    const QString name = idx.data(Notifications::ApplicationNameRole).toString();
    QVariantMap m{
        {u"app"_s, app.isEmpty() ? name : app},
        {u"appName"_s, name.isEmpty() ? app : name},
        {u"appIcon"_s, idx.data(Notifications::ApplicationIconNameRole).toString()},
        {u"title"_s, idx.data(Notifications::SummaryRole).toString()},
        {u"text"_s, idx.data(Notifications::BodyRole).toString()},
        {u"kind"_s, u"download"_s},
        {u"launchable"_s, jobLaunchable(idx)},
        {u"paused"_s, idx.data(Notifications::JobStateRole).toInt() == Notifications::JobStateSuspended},
    };
    if (const auto upload = jobUploads(idx)) {
        m[u"upload"_s] = *upload;
    }
    return m;
}

void NotificationSource::onJobsInserted(const QModelIndex &, int first, int last)
{
    // A job's destination may be on a network mount.
    if (QFile f(u"/proc/self/mountinfo"_s); f.open(QIODevice::ReadOnly)) {
        m_mounts = tn::parseMountInfo(f.readAll().toStdString());
    }
    for (int r = first; r <= last; ++r) {
        const QModelIndex idx = m_jobs->index(r, 0);
        const uint id = kJobIdBase + ++m_jobSerial;
        m_jobRows[id] = QPersistentModelIndex(idx);
        QVariantMap m = jobMap(idx);
        m[u"id"_s] = id;
        qCDebug(lcSource).noquote() << "job" << id << idx.data(Notifications::DesktopEntryRole).toString();
        QMetaObject::invokeMethod(m_center, "add", Q_ARG(QVariantMap, m));
        const int pct = idx.data(Notifications::PercentageRole).toInt();
        const bool running = idx.data(Notifications::JobStateRole).toInt() != Notifications::JobStateStopped;
        QMetaObject::invokeMethod(m_center, "setProgress", Q_ARG(uint, id), Q_ARG(qreal, pct / 100.0), Q_ARG(bool, running));
    }
}

void NotificationSource::onJobsChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight)
{
    for (int r = topLeft.row(); r <= bottomRight.row(); ++r) {
        const QModelIndex idx = m_jobs->index(r, 0);
        const uint id = jobId(idx);
        if (!id) {
            continue;
        }
        const int pct = idx.data(Notifications::PercentageRole).toInt();
        const bool running = idx.data(Notifications::JobStateRole).toInt() != Notifications::JobStateStopped;
        QMetaObject::invokeMethod(m_center, "setFields", Q_ARG(uint, id), Q_ARG(QVariantMap, jobMap(idx)));
        QMetaObject::invokeMethod(m_center, "setProgress", Q_ARG(uint, id), Q_ARG(qreal, pct / 100.0), Q_ARG(bool, running));
    }
}

void NotificationSource::onJobsAboutToBeRemoved(const QModelIndex &, int first, int last)
{
    for (int r = first; r <= last; ++r) {
        const uint id = jobId(m_jobs->index(r, 0));
        if (id) {
            m_jobRows.remove(id);
            QMetaObject::invokeMethod(m_center, "remove", Q_ARG(uint, id));
        }
    }
}
