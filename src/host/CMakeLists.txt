# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Host layer: Plasma-facing code, versioned with Plasma (KDE foundations p. 10).
# Milestone M0 placeholder that only proves the Plasma dependency resolves.
add_library(tick_tock_notifications_host STATIC hostinfo.cpp)
add_library(TickTock::NotificationsHost ALIAS tick_tock_notifications_host)
set_target_properties(tick_tock_notifications_host PROPERTIES EXPORT_NAME NotificationsHost POSITION_INDEPENDENT_CODE ON)
target_include_directories(tick_tock_notifications_host PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<INSTALL_INTERFACE:${KDE_INSTALL_INCLUDEDIR}/TickTock/Notifications>"
)
target_link_libraries(tick_tock_notifications_host PUBLIC TickTock::NotificationsCore PRIVATE PW::LibNotificationManager)
install(TARGETS tick_tock_notifications_host EXPORT TickTockNotificationsTargets ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES ticktock_notifications_host.h DESTINATION "${KDE_INSTALL_INCLUDEDIR}/TickTock/Notifications")
