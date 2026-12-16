// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "moduleinfo.h"

#include <ticktock_notifications.h>

QString ModuleInfo::coreVersion() const
{
    const auto v = ticktock::notifications::version();
    return QString::fromUtf8(v.data(), static_cast<qsizetype>(v.size()));
}

bool ModuleInfo::shaders() const
{
    return TICKTOCK_NOTIFICATIONS_HAVE_SHADERS;
}

#include "moc_moduleinfo.cpp"
