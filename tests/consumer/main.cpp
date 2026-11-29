// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include <ticktock_notifications.h>

#include <cstdio>

int main()
{
    const auto v = ticktock::notifications::version();
    std::printf("found tick-tock-notifications %.*s\n", int(v.size()), v.data());
    return v.empty() ? 1 : 0;
}
