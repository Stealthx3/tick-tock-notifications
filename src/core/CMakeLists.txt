# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

add_library(tick_tock_notifications_core STATIC
    version.cpp
    lifecycle.cpp lifecycle.h
    listgeometry.cpp listgeometry.h
    menus.cpp menus.h
    motion.cpp motion.h
    appcolor.cpp appcolor.h
    dndhours.cpp dndhours.h
    transfer.cpp transfer.h
)
add_library(TickTock::NotificationsCore ALIAS tick_tock_notifications_core)
set_target_properties(tick_tock_notifications_core PROPERTIES
    EXPORT_NAME NotificationsCore
    POSITION_INDEPENDENT_CODE ON
)
target_include_directories(tick_tock_notifications_core PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>"
    "$<INSTALL_INTERFACE:${KDE_INSTALL_INCLUDEDIR}/TickTock/Notifications>"
)
target_compile_features(tick_tock_notifications_core PUBLIC cxx_std_20)

install(TARGETS tick_tock_notifications_core EXPORT TickTockNotificationsTargets ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES
    ticktock_notifications.h
    lifecycle.h
    listgeometry.h
    menus.h
    motion.h
    appcolor.h
    dndhours.h
    transfer.h
    "${CMAKE_CURRENT_BINARY_DIR}/ticktock_notifications_version.h"
    DESTINATION "${KDE_INSTALL_INCLUDEDIR}/TickTock/Notifications"
)
