// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "notificationsource.h"

#include <QDateTime>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QUrl>

#include <notificationmanager/jobsmodel.h>
#include <notificationmanager/notification.h>
#include <notificationmanager/notifications.h>
#include <notificationmanager/server.h>

using namespace Qt::StringLiterals;
using namespace NotificationManager;

Q_LOGGING_CATEGORY(lcSource, "org.ticktock.notifications.source", QtInfoMsg)

namespace
{
// Jobs have no notification id; theirs start here, clear of the server's.
constexpr uint kJobIdBase = 0x40000000;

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

QString kindOf(const Notification &n)
{
    const QString cat = n.category();
    if (cat == u"call.incoming"_s || cat == u"x-kde.call.incoming"_s) {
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
    connect(&server, &Server::notificationRemoved, this, [this](uint id, Server::CloseReason) {
        onRemoved(id);
    });
    connect(center, SIGNAL(closeRequested(uint)), this, SLOT(onClose(uint)));
    connect(center, SIGNAL(actionRequested(uint, QString)), this, SLOT(onAction(uint, QString)));
    connect(center, SIGNAL(replyRequested(uint, QString)), this, SLOT(onReply(uint, QString)));
    connect(center, SIGNAL(configureRequested(uint)), this, SLOT(onConfigure(uint)));
}

NotificationSource::~NotificationSource() = default;

bool NotificationSource::start()
{
    const bool ok = Server::self().init();
    if (!ok) {
        qCWarning(lcSource) << "cannot own org.freedesktop.Notifications: another notification server runs (Plasma's popups?)";
    }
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
    for (int i = 0; i < names.size(); ++i) {
        actions << QVariantMap{{u"key"_s, names[i]}, {u"label"_s, labels.value(i)}};
    }
    const QString appName = n.applicationName();
    const QString key = n.desktopEntry().isEmpty() ? appName : n.desktopEntry();
    QString image;
    if (n.icon().startsWith(u'/') || n.icon().startsWith(u"file:"_s)) {
        image = QUrl::fromUserInput(n.icon()).toString();
    }
    return {
        {u"id"_s, n.id()},
        {u"app"_s, key},
        {u"appName"_s, appName.isEmpty() ? key : appName},
        {u"title"_s, n.summary()},
        {u"text"_s, plainOneLine(n.rawBody().isEmpty() ? n.body() : n.rawBody())},
        {u"body"_s, unwrap(n.body())},
        {u"kind"_s, kindOf(n)},
        // Critical, or never to expire (timeout 0, as the spec says): it stays until dismissed.
        {u"persistent"_s, n.urgency() == Notifications::CriticalUrgency || n.timeout() == 0},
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

void NotificationSource::onAdded(const Notification &n)
{
    m_known[n.id()] = {n.dBusService(), n.desktopEntry(), n.notifyRcName(), n.resident()};
    qCInfo(lcSource) << "arrived" << n.id() << n.applicationName() << n.summary();
    QMetaObject::invokeMethod(m_center, "add", Q_ARG(QVariantMap, toMap(n)));
}

void NotificationSource::onReplaced(uint replacedId, const Notification &n)
{
    m_known[n.id()] = {n.dBusService(), n.desktopEntry(), n.notifyRcName(), n.resident()};
    if (replacedId != n.id()) {
        QMetaObject::invokeMethod(m_center, "remove", Q_ARG(uint, replacedId));
    }
    QMetaObject::invokeMethod(m_center, "update", Q_ARG(QVariantMap, toMap(n)));
}

void NotificationSource::onRemoved(uint id)
{
    m_known.remove(id);
    QMetaObject::invokeMethod(m_center, "remove", Q_ARG(uint, id));
}

void NotificationSource::onClose(uint id)
{
    if (id >= kJobIdBase) {
        const QPersistentModelIndex idx = m_jobRows.value(id);
        if (idx.isValid() && m_jobs) {
            m_jobs->close(idx);
        }
        return;
    }
    if (m_known.contains(id)) {
        Server::self().closeNotification(id, Server::CloseReason::DismissedByUser);
    }
}

void NotificationSource::onAction(uint id, const QString &key)
{
    if (!m_known.contains(id)) {
        return;
    }
    // TODO with Open's activation: a real xdg_activation_v1 token from this
    // surface (KWindowSystem), so the app may raise its window.
    const auto behavior = m_known[id].resident ? Notifications::None : Notifications::Close;
    Server::self().invokeAction(id, key, QString(), behavior, m_window);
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
    // Plasma's own settings page for this app's notifications.
    const Known k = m_known.value(id);
    QStringList args{u"kcm_notifications"_s};
    if (!k.desktopEntry.isEmpty()) {
        args << u"--args"_s << u"--desktop-entry %1"_s.arg(k.desktopEntry);
    } else if (!k.notifyRc.isEmpty()) {
        args << u"--args"_s << u"--notifyrc %1"_s.arg(k.notifyRc);
    }
    QProcess::startDetached(u"kcmshell6"_s, args);
}

// ---- Jobs ---------------------------------------------------------------------

uint NotificationSource::jobId(const QModelIndex &idx) const
{
    for (auto it = m_jobRows.cbegin(); it != m_jobRows.cend(); ++it) {
        if (it.value() == idx) {
            return it.key();
        }
    }
    return 0;
}

QVariantMap NotificationSource::jobMap(const QModelIndex &idx) const
{
    const QString app = idx.data(Notifications::DesktopEntryRole).toString();
    const QString name = idx.data(Notifications::ApplicationNameRole).toString();
    return {
        {u"app"_s, app.isEmpty() ? name : app},
        {u"appName"_s, name.isEmpty() ? app : name},
        {u"title"_s, idx.data(Notifications::SummaryRole).toString()},
        {u"text"_s, idx.data(Notifications::BodyRole).toString()},
        {u"kind"_s, u"download"_s},
    };
}

void NotificationSource::onJobsInserted(const QModelIndex &, int first, int last)
{
    for (int r = first; r <= last; ++r) {
        const QModelIndex idx = m_jobs->index(r, 0);
        const uint id = kJobIdBase + ++m_jobSerial;
        m_jobRows[id] = QPersistentModelIndex(idx);
        QVariantMap m = jobMap(idx);
        m[u"id"_s] = id;
        qCInfo(lcSource) << "job" << id << m.value(u"appName"_s) << m.value(u"title"_s);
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
