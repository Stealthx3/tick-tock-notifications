// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Core layer of tick-tock-notifications: C++ standard library only (KDE foundations p. 10).
// The model: lifecycle.h (arrive, run down, fold, dock, recall), listgeometry.h
// (where beads and pills stand) and menus.h (the notification and history pies).

#pragma once

#include <string_view>

namespace ticktock::notifications
{
/// Version of this component's core library, for example "0.1.0".
std::string_view version() noexcept;
}
