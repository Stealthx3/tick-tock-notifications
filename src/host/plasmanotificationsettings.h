// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The notification settings Tick-Tock shares with Plasma (the maintainer's
// decision, 2026-12-25): the hide delay for every app is Plasma's popup
// timeout, Do not disturb is Plasma's, and a muted app is one Plasma shows
// no popups for. They live in plasmanotifyrc, read and written with the same
// keys and in the same form as Plasma's own notification applet and settings
// page, so the plain Plasma session and Tick-Tock's agree. They go through
// libnotificationmanager's generated settings classes (DoNotDisturbSettings,
// NotificationSettings) and its [Applications] groups, not its Settings
// class, which would also start its fullscreen and screens trackers here.
//
// Tick-Tock's old keys (ticktockrc [Notifications] HideDelay, DoNotDisturb
// and [Applications][<app>] Mute) are copied there once, and the copy is
// marked with [Notifications] MovedToPlasma=true, which only this component
// writes. Before the mark an old key is still read where Plasma has no value
// of its own; after it only Plasma's keys count (foldedSetting in
// lifecycle.h). Nothing is ever deleted, and nothing writes the old keys.
//
// DoNotDisturbHours and the per-app HideDelay stay Tick-Tock's.

#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

#include <KSharedConfig>

#include <memory>
#include <optional>

namespace NotificationManager
{
class DoNotDisturbSettings;
class NotificationSettings;
}

namespace ticktock::notifications::host
{

class PlasmaNotificationSettings
{
public:
    /// `ticktockrc`: the shell's settings file. Plasma's is plasmanotifyrc
    /// (the full cascade, as Plasma reads it).
    explicit PlasmaNotificationSettings(KSharedConfig::Ptr ticktockrc);
    ~PlasmaNotificationSettings();

    /// plasmanotifyrc, the shared object everything here reads and writes.
    static KSharedConfig::Ptr plasmaConfig();
    /// "Do not disturb until turned off", as Plasma's notification applet
    /// stores it (its switch, its "Until manually disabled" and its global
    /// shortcut): a year from now. Plasma has no separate "on" key.
    static QDateTime untilTurnedOff(const QDateTime &now);

    /// Rereads plasmanotifyrc (a change Plasma or anyone else made).
    void reload();

    /// ticktockrc [Notifications] MovedToPlasma: the copy has run.
    bool moved() const;
    /// The one-time copy of the old keys to Plasma's, then the mark. Each old
    /// key is copied only when it is set and Plasma's is not (for Do not
    /// disturb: Plasma's is not in the future); never deletes. Returns
    /// whether it ran (false once marked).
    bool copyOnce(const QDateTime &now);

    /// The hide delay for every app, in ms: Plasma's popup timeout as it is.
    qint64 hideDelay() const;
    /// The Do not disturb switch (not its hours, nor an app's inhibition).
    bool doNotDisturb(const QDateTime &now) const;
    /// The apps shown no popups.
    QStringList mutedApps() const;

    /// The switch turned on (until turned off) or off, in Plasma's key.
    void setDoNotDisturb(bool on, const QDateTime &now);
    /// Mute app: no popups for `app` in Plasma's per-app rules.
    void setMuted(const QString &app, bool muted);

private:
    std::optional<qint64> oldHideDelay() const;
    void writeMuted(const QString &app, bool muted);

    KSharedConfig::Ptr m_ticktockrc;
    std::unique_ptr<NotificationManager::DoNotDisturbSettings> m_dnd;
    std::unique_ptr<NotificationManager::NotificationSettings> m_notifications;
};

} // namespace ticktock::notifications::host
