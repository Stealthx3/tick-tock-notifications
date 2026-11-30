// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Feeds the renderer's NotificationCenter from libnotificationmanager, and
// sends what people chose back to the apps (docs/status.md, "Check first"):
// - notifications from NotificationManager::Server (org.freedesktop.Notifications,
//   with KDE's inline-reply), and
// - jobs from NotificationManager::JobsModel (org.kde.JobViewServer): a
//   download's progress fills its bead.
// Apps send notifications unchanged.

#pragma once

#include <QHash>
#include <QObject>
#include <QPersistentModelIndex>
#include <QUrl>

#include <functional>
#include <memory>

namespace NotificationManager
{
class Notification;
class JobsModel;
}

class QWindow;

class NotificationSource : public QObject
{
    Q_OBJECT

public:
    /// `center` is the renderer's NotificationCenter.
    explicit NotificationSource(QObject *center, QObject *parent = nullptr);
    ~NotificationSource() override;

    /// Takes the D-Bus names. False when another server owns them (for
    /// example Plasma's own notification popups).
    bool start();

    /// The surface, for activation tokens when an action raises the app.
    void setWindow(QWindow *window) { m_window = window; }

private Q_SLOTS:
    void onAdded(const NotificationManager::Notification &n);
    void onReplaced(uint replacedId, const NotificationManager::Notification &n);
    void onRemoved(uint id);
    void onClose(uint id);
    void onAction(uint id, const QString &key);
    void onLaunch(uint id);
    void onExpire(uint id);
    void onReply(uint id, const QString &text);
    void onConfigure(uint id);
    void onJobsInserted(const QModelIndex &parent, int first, int last);
    void onJobsChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight);
    void onJobsAboutToBeRemoved(const QModelIndex &parent, int first, int last);

private:
    QVariantMap toMap(const NotificationManager::Notification &n) const;
    QVariantMap jobMap(const QModelIndex &idx) const;
    uint jobId(const QModelIndex &idx) const;
    bool jobLaunchable(const QModelIndex &idx) const;
    /// Asks the compositor for an xdg-activation token for `appId` (so the
    /// app may raise its window), then calls `then` with it, or with an empty
    /// token when none comes in time.
    void withActivationToken(const QString &appId, std::function<void(const QString &)> then);
    /// What Open starts when there is no live default action: a URL the
    /// notification carries, the app's desktop entry, or a download's
    /// result. Empty when there is nothing (or no KIO to start it).
    bool launchable(const QString &desktopEntry, const QList<QUrl> &urls) const;

    QObject *m_center;
    QWindow *m_window = nullptr;
    std::shared_ptr<NotificationManager::JobsModel> m_jobs;
    struct Known {
        QString service;
        QString desktopEntry;
        QString notifyRc;
        bool resident = false;
        QList<QUrl> urls;
        bool expired = false; ///< expired at the server, kept in recall
    };
    QHash<uint, Known> m_known;
    QHash<uint, QPersistentModelIndex> m_jobRows;
    uint m_jobSerial = 0;
};
