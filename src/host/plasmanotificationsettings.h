// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The notification settings Tick-Tock shares with Plasma (the maintainer's
// decision, 2026-12-25): the hide delay is Plasma's popup timeout, Do not
// disturb is Plasma's, and a muted app is one Plasma shows no popups for.
// They are read and written through libnotificationmanager's Settings, in
// plasmanotifyrc, as Plasma's own notification applet and settings page do,
// so the plain Plasma session and Tick-Tock's agree.
//
// Tick-Tock's old keys (ticktockrc [Notifications] HideDelay, DoNotDisturb
// and [Applications][<app>] Mute) are copied there once, and the copy is
// marked with [Notifications] MovedToPlasma=true, which only this component
// writes. Before the mark an old key is still read where Plasma has no value
// of its own; after it the old keys are ignored (foldedSetting in
// lifecycle.h). Nothing is ever deleted.
//
// DoNotDisturbHours and the per-app HideDelay stay Tick-Tock's.

#pragma once

#include <QDateTime>
#include <QSet>
#include <QString>
#include <QStringList>

#include <KSharedConfig>

#include <optional>

namespace NotificationManager
{
class Settings;
}

namespace ticktock::notifications::host
{

class PlasmaNotificationSettings
{
public:
    /// `ticktockrc`: the shell's settings file; `plasma`: libnotificationmanager's
    /// settings (plasmanotifyrc). Neither is owned.
    PlasmaNotificationSettings(KSharedConfig::Ptr ticktockrc, NotificationManager::Settings *plasma);

    /// "Do not disturb until turned off", as Plasma's notification applet
    /// stores it (its switch, its "Until manually disabled" and its global
    /// shortcut): a year from now. Plasma has no separate "on" key.
    static QDateTime untilTurnedOff(const QDateTime &now);

    /// ticktockrc [Notifications] MovedToPlasma: the copy has run.
    bool moved() const;
    /// The one-time copy of the old keys to Plasma's, then the mark. Each old
    /// key is copied only when it is set and Plasma's is not (for Do not
    /// disturb: Plasma's is not in the future); never deletes. Returns
    /// whether it ran (false once marked).
    bool copyOnce(const QDateTime &now);

    /// The hide delay for every app, in ms, or untilDismissed.
    qint64 hideDelay() const;
    /// The Do not disturb switch (not its hours, nor an app's inhibition).
    bool doNotDisturb(const QDateTime &now) const;
    /// The apps shown no popups.
    QStringList mutedApps() const;

    /// The switch turned on (until turned off) or off, in Plasma's key; the
    /// old one follows, for Tick-Tock's settings page until it moves too.
    void setDoNotDisturb(bool on, const QDateTime &now);
    /// Mute app: no popups for `app` in Plasma's per-app rules; the old key
    /// follows, as above.
    void setMuted(const QString &app, bool muted);

    /// Until Tick-Tock's settings page writes Plasma's keys itself (a later
    /// change in tick-tock-themes), what it changes in the old keys after the
    /// copy is passed on to Plasma's: called each time ticktockrc is reread.
    /// The first call only notes the old keys as they are. Returns whether
    /// anything was passed on.
    bool passOnOldEdits(const QDateTime &now);

private:
    struct OldKeys {
        std::optional<QString> hideDelay; ///< absent: not set
        bool doNotDisturb = false;
        QSet<QString> muted;
        bool operator==(const OldKeys &) const = default;
    };
    OldKeys readOldKeys() const;
    std::optional<qint64> oldHideDelay() const;
    void writeDoNotDisturb(bool on, const QDateTime &now);
    void writeMuted(const QString &app, bool muted);

    KSharedConfig::Ptr m_ticktockrc;
    NotificationManager::Settings *m_plasma;
    std::optional<OldKeys> m_seen; ///< the old keys at the last reread
};

} // namespace ticktock::notifications::host
