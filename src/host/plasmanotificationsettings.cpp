// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "plasmanotificationsettings.h"

#include <lifecycle.h>

#include <KConfigGroup>
#include <notificationmanager/settings.h>

#include <string_view>
#include <utility>

using namespace Qt::StringLiterals;
using NotificationManager::Settings;

namespace ticktock::notifications::host
{

namespace
{
// Plasma's file, as libnotificationmanager's Settings opens it (the same
// shared object): only to see whether a key is set at all, since Settings
// gives the default for one that is not.
KSharedConfig::Ptr plasmaConfig()
{
    return KSharedConfig::openConfig(u"plasmanotifyrc"_s);
}
std::optional<qint64> parseDelay(const QString &value)
{
    const QByteArray text = value.toUtf8();
    return parseHideDelay(std::string_view(text.constData(), size_t(text.size())));
}
} // namespace

PlasmaNotificationSettings::PlasmaNotificationSettings(KSharedConfig::Ptr ticktockrc, Settings *plasma)
    : m_ticktockrc(std::move(ticktockrc))
    , m_plasma(plasma)
{
}

QDateTime PlasmaNotificationSettings::untilTurnedOff(const QDateTime &now)
{
    // plasma-workspace applets/notifications: global/Globals.qml
    // toggleDoNotDisturbMode() ("Effectively 'in a year' is 'until turned
    // off'") and FullRepresentation.qml's switch and "Until manually
    // disabled": d.setFullYear(d.getFullYear() + 1).
    return now.addYears(1);
}

bool PlasmaNotificationSettings::moved() const
{
    return m_ticktockrc->group(u"Notifications"_s).readEntry("MovedToPlasma", false);
}

std::optional<qint64> PlasmaNotificationSettings::oldHideDelay() const
{
    const KConfigGroup mine = m_ticktockrc->group(u"Notifications"_s);
    if (!mine.hasKey("HideDelay")) {
        return std::nullopt;
    }
    return parseDelay(mine.readEntry("HideDelay", QString()));
}

bool PlasmaNotificationSettings::copyOnce(const QDateTime &now)
{
    if (moved()) {
        return false;
    }
    KConfigGroup mine = m_ticktockrc->group(u"Notifications"_s);
    const KSharedConfig::Ptr plasma = plasmaConfig();
    if (const auto delay = oldHideDelay(); delay && !plasma->group(u"Notifications"_s).hasKey("PopupTimeout")) {
        m_plasma->setPopupTimeout(int(plasmaPopupTimeout(*delay)));
    }
    if (mine.readEntry("DoNotDisturb", false)) {
        const QDateTime until = m_plasma->notificationsInhibitedUntil();
        if (!until.isValid() || until <= now) {
            m_plasma->setNotificationsInhibitedUntil(untilTurnedOff(now));
        }
    }
    const KConfigGroup oldApps = mine.group(u"Applications"_s);
    const KConfigGroup plasmaApps = plasma->group(u"Applications"_s);
    for (const QString &app : oldApps.groupList()) {
        if (oldApps.group(app).readEntry("Mute", false) && !plasmaApps.group(app).hasKey("ShowPopups")) {
            writeMuted(app, true);
        }
    }
    m_plasma->save();
    mine.writeEntry("MovedToPlasma", true, KConfig::Notify);
    m_ticktockrc->sync();
    return true;
}

qint64 PlasmaNotificationSettings::hideDelay() const
{
    const qint64 plasmaValue = hideDelayFromPlasma(m_plasma->popupTimeout());
    std::optional<qint64> plasma;
    if (plasmaConfig()->group(u"Notifications"_s).hasKey("PopupTimeout")) {
        plasma = plasmaValue;
    }
    return foldedSetting(plasma, moved(), oldHideDelay(), plasmaValue);
}

bool PlasmaNotificationSettings::doNotDisturb(const QDateTime &now) const
{
    std::optional<bool> plasma;
    if (plasmaConfig()->group(u"DoNotDisturb"_s).hasKey("Until")) {
        const QDateTime until = m_plasma->notificationsInhibitedUntil();
        plasma = until.isValid() && now < until;
    }
    const KConfigGroup mine = m_ticktockrc->group(u"Notifications"_s);
    std::optional<bool> old;
    if (mine.hasKey("DoNotDisturb")) {
        old = mine.readEntry("DoNotDisturb", false);
    }
    return foldedSetting(plasma, moved(), old, false);
}

QStringList PlasmaNotificationSettings::mutedApps() const
{
    const KConfigGroup plasmaApps = plasmaConfig()->group(u"Applications"_s);
    const KConfigGroup oldApps = m_ticktockrc->group(u"Notifications"_s).group(u"Applications"_s);
    QStringList apps = plasmaApps.groupList();
    for (const QString &app : oldApps.groupList()) {
        if (!apps.contains(app)) {
            apps << app;
        }
    }
    const bool isMoved = moved();
    QStringList muted;
    for (const QString &app : std::as_const(apps)) {
        std::optional<bool> plasma;
        if (plasmaApps.group(app).hasKey("ShowPopups")) {
            plasma = !m_plasma->applicationBehavior(app).testFlag(Settings::ShowPopups);
        }
        const KConfigGroup old = oldApps.group(app);
        std::optional<bool> oldMute;
        if (old.hasKey("Mute")) {
            oldMute = old.readEntry("Mute", false);
        }
        if (foldedSetting(plasma, isMoved, oldMute, false)) {
            muted << app;
        }
    }
    return muted;
}

void PlasmaNotificationSettings::writeDoNotDisturb(bool on, const QDateTime &now)
{
    if (on) {
        m_plasma->setNotificationsInhibitedUntil(untilTurnedOff(now));
    } else {
        // As Plasma's applet turns it off (revokeInhibitions): no date.
        m_plasma->resetNotificationsInhibitedUntil();
    }
}

void PlasmaNotificationSettings::writeMuted(const QString &app, bool muted)
{
    Settings::NotificationBehaviors behavior = m_plasma->applicationBehavior(app);
    behavior.setFlag(Settings::ShowPopups, !muted);
    m_plasma->setApplicationBehavior(app, behavior);
}

void PlasmaNotificationSettings::setDoNotDisturb(bool on, const QDateTime &now)
{
    writeDoNotDisturb(on, now);
    m_plasma->save();
    m_ticktockrc->group(u"Notifications"_s).writeEntry("DoNotDisturb", on, KConfig::Notify);
    m_ticktockrc->sync();
    if (m_seen) {
        m_seen->doNotDisturb = on;
    }
}

void PlasmaNotificationSettings::setMuted(const QString &app, bool muted)
{
    writeMuted(app, muted);
    m_plasma->save();
    m_ticktockrc->group(u"Notifications"_s).group(u"Applications"_s).group(app).writeEntry("Mute", muted, KConfig::Notify);
    m_ticktockrc->sync();
    if (m_seen) {
        if (muted) {
            m_seen->muted.insert(app);
        } else {
            m_seen->muted.remove(app);
        }
    }
}

PlasmaNotificationSettings::OldKeys PlasmaNotificationSettings::readOldKeys() const
{
    OldKeys keys;
    const KConfigGroup mine = m_ticktockrc->group(u"Notifications"_s);
    if (mine.hasKey("HideDelay")) {
        keys.hideDelay = mine.readEntry("HideDelay", QString());
    }
    keys.doNotDisturb = mine.readEntry("DoNotDisturb", false);
    const KConfigGroup apps = mine.group(u"Applications"_s);
    for (const QString &app : apps.groupList()) {
        if (apps.group(app).readEntry("Mute", false)) {
            keys.muted.insert(app);
        }
    }
    return keys;
}

bool PlasmaNotificationSettings::passOnOldEdits(const QDateTime &now)
{
    const OldKeys keys = readOldKeys();
    const std::optional<OldKeys> seen = std::exchange(m_seen, keys);
    // Before the copy the old keys are read as they are: nothing to pass on.
    if (!seen || !moved() || *seen == keys) {
        return false;
    }
    if (keys.hideDelay != seen->hideDelay) {
        if (!keys.hideDelay) {
            m_plasma->resetPopupTimeout(); // the page's default, 5 s, is Plasma's
        } else if (const auto delay = parseDelay(*keys.hideDelay)) {
            m_plasma->setPopupTimeout(int(plasmaPopupTimeout(*delay)));
        }
    }
    if (keys.doNotDisturb != seen->doNotDisturb) {
        writeDoNotDisturb(keys.doNotDisturb, now);
    }
    for (const QString &app : keys.muted - seen->muted) {
        writeMuted(app, true);
    }
    for (const QString &app : seen->muted - keys.muted) {
        writeMuted(app, false);
    }
    m_plasma->save();
    return true;
}

} // namespace ticktock::notifications::host
