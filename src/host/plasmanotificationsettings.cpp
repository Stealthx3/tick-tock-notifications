// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "plasmanotificationsettings.h"

#include <lifecycle.h>

#include <KConfigGroup>
#include <notificationmanager/donotdisturbsettings.h>
#include <notificationmanager/notificationsettings.h>

#include <string_view>

using namespace Qt::StringLiterals;

namespace ticktock::notifications::host
{

namespace
{
std::optional<qint64> parseDelay(const QString &value)
{
    const QByteArray text = value.toUtf8();
    return parseHideDelay(std::string_view(text.constData(), size_t(text.size())));
}
} // namespace

PlasmaNotificationSettings::PlasmaNotificationSettings(KSharedConfig::Ptr ticktockrc)
    : m_ticktockrc(std::move(ticktockrc))
    , m_dnd(std::make_unique<NotificationManager::DoNotDisturbSettings>())
    , m_notifications(std::make_unique<NotificationManager::NotificationSettings>())
{
    // Written with KConfig's notify flag, so Plasma and the rest of the
    // shell hear them change (KConfigWatcher), as with Plasma's own writes.
    m_dnd->findItem(u"Until"_s)->setWriteFlags(KConfigBase::Notify);
    m_notifications->findItem(u"PopupTimeout"_s)->setWriteFlags(KConfigBase::Notify);
}

PlasmaNotificationSettings::~PlasmaNotificationSettings() = default;

KSharedConfig::Ptr PlasmaNotificationSettings::plasmaConfig()
{
    // The same shared object the generated classes open (their kcfgfile).
    return KSharedConfig::openConfig(u"plasmanotifyrc"_s);
}

QDateTime PlasmaNotificationSettings::untilTurnedOff(const QDateTime &now)
{
    // plasma-workspace applets/notifications: global/Globals.qml
    // toggleDoNotDisturbMode() ("Effectively 'in a year' is 'until turned
    // off'") and FullRepresentation.qml's switch and "Until manually
    // disabled": d.setFullYear(d.getFullYear() + 1).
    return now.addYears(1);
}

void PlasmaNotificationSettings::reload()
{
    plasmaConfig()->reparseConfiguration();
    m_dnd->load();
    m_notifications->load();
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
    // As the copy writes it: an old Until dismissed is Plasma's maximum.
    if (const auto delay = parseDelay(mine.readEntry("HideDelay", QString()))) {
        return plasmaPopupTimeout(*delay);
    }
    return std::nullopt;
}

bool PlasmaNotificationSettings::copyOnce(const QDateTime &now)
{
    if (moved()) {
        return false;
    }
    reload();
    KConfigGroup mine = m_ticktockrc->group(u"Notifications"_s);
    const KSharedConfig::Ptr plasma = plasmaConfig();
    if (const auto delay = oldHideDelay(); delay && !plasma->group(u"Notifications"_s).hasKey("PopupTimeout")) {
        m_notifications->setPopupTimeout(int(*delay));
        m_notifications->save();
    }
    if (mine.readEntry("DoNotDisturb", false)) {
        const QDateTime until = m_dnd->until();
        if (!until.isValid() || until <= now) {
            m_dnd->setUntil(untilTurnedOff(now));
            m_dnd->save();
        }
    }
    const KConfigGroup oldApps = mine.group(u"Applications"_s);
    const KConfigGroup plasmaApps = plasma->group(u"Applications"_s);
    for (const QString &app : oldApps.groupList()) {
        if (oldApps.group(app).readEntry("Mute", false) && !plasmaApps.group(app).hasKey("ShowPopups")) {
            writeMuted(app, true);
        }
    }
    plasma->sync();
    mine.writeEntry("MovedToPlasma", true, KConfig::Notify);
    m_ticktockrc->sync();
    return true;
}

qint64 PlasmaNotificationSettings::hideDelay() const
{
    const qint64 plasmaValue = hideDelayFromPlasma(m_notifications->popupTimeout());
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
        const QDateTime until = m_dnd->until();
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
        // libnotificationmanager's per-app behavior: ShowPopups, true when unset.
        const KConfigGroup rule = plasmaApps.group(app);
        std::optional<bool> plasma;
        if (rule.hasKey("ShowPopups")) {
            plasma = !rule.readEntry("ShowPopups", true);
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

void PlasmaNotificationSettings::writeMuted(const QString &app, bool muted)
{
    // As libnotificationmanager's Settings::setApplicationBehavior writes it:
    // the default (shown) goes back to no key.
    KConfigGroup rule = plasmaConfig()->group(u"Applications"_s).group(app);
    if (!muted && !rule.hasDefault("ShowPopups")) {
        rule.revertToDefault("ShowPopups", KConfig::Notify);
    } else {
        rule.writeEntry("ShowPopups", !muted, KConfig::Notify);
    }
}

void PlasmaNotificationSettings::setDoNotDisturb(bool on, const QDateTime &now)
{
    reload(); // what is on disk now, not what was last heard
    // Off as Plasma's applet turns it off (revokeInhibitions): no date, so
    // the key goes.
    m_dnd->setUntil(on ? untilTurnedOff(now) : QDateTime());
    m_dnd->save();
}

void PlasmaNotificationSettings::setMuted(const QString &app, bool muted)
{
    writeMuted(app, muted);
    plasmaConfig()->sync();
}

} // namespace ticktock::notifications::host
