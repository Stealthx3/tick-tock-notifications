# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Milestone M0 placeholder test: the core reports the project version.
add_executable(notifications_core_version_test core_version_test.cpp)
target_link_libraries(notifications_core_version_test PRIVATE TickTock::NotificationsCore)
target_compile_definitions(notifications_core_version_test PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
add_test(NAME tick-tock-notifications.core.version COMMAND notifications_core_version_test)
