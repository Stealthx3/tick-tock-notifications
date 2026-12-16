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
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QObject>
#include <QPersistentModelIndex>
#include <QUrl>

#include <transfer.h>

#include <functional>
#include <memory>
#include <optional>

namespace NotificationManager
{
class Notification;
class JobsModel;
}

class QWindow;

/// The notifications' own images (the image-data and image-path hints,
/// decoded by libnotificationmanager), for the expanded pill's preview:
/// image://notification/<id>. Asked for from the image loader's thread.
class NotificationImages : public QQuickImageProvider
{
public:
    NotificationImages()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }
    void put(uint id, const QImage &image)
    {
        const QMutexLocker lock(&m_lock);
        m_images.insert(id, image);
    }
    void drop(uint id)
    {
        const QMutexLocker lock(&m_lock);
        m_images.remove(id);
    }
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        QImage image;
        {
            const QMutexLocker lock(&m_lock);
            image = m_images.value(id.section(u'?', 0, 0).toUInt());
        }
        if (size) {
            *size = image.size();
        }
        if (!image.isNull() && requestedSize.isValid() && !requestedSize.isEmpty()) {
            image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        return image;
    }

private:
    QMutex m_lock;
    QHash<uint, QImage> m_images;
};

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
    /// Where the notifications' own images go (owned by the QML engine).
    void setImages(NotificationImages *images) { m_images = images; }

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
    std::optional<bool> jobUploads(const QModelIndex &idx) const;
    uint jobId(const QModelIndex &idx) const;
    bool jobLaunchable(const QModelIndex &idx) const;
    /// Asks the compositor for an xdg-activation token for `appId` (so the
    /// app may raise its window), then calls `then` with it, or with an empty
    /// token when none comes in time.
    void withActivationToken(const QString &appId, std::function<void(const QString &)> then);
    /// What Open starts when there is no live default action: a URL the
    /// notification carries, the app's desktop entry, or a download's
    /// result. False when there is nothing to start.
    bool launchable(const QString &desktopEntry, const QList<QUrl> &urls) const;

    QObject *m_center;
    QWindow *m_window = nullptr;
    NotificationImages *m_images = nullptr;
    mutable uint m_imageSerial = 0; ///< a new URL per image, so a replaced one is not cached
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
    std::vector<ticktock::notifications::Mount> m_mounts; // as the newest job found them
    uint m_jobSerial = 0;
};
