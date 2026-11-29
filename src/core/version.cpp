// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ticktock_notifications.h"
#include "ticktock_notifications_version.h"

namespace ticktock::notifications
{
std::string_view version() noexcept
{
    return TICKTOCK_NOTIFICATIONS_VERSION_STRING;
}
}
