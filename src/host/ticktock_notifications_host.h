// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Host layer of tick-tock-notifications: Plasma-facing code. Milestone M0 placeholder.

#pragma once

namespace ticktock::notifications::host
{
/// True once the host layer is linked; the real API arrives with the component.
bool available() noexcept;
}
