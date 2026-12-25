# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Host layer: Plasma-facing code, versioned with Plasma (KDE foundations p. 10).

# The exported host library: still the M0 placeholder; the notifications'
# host is the program below.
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

# tick-tock-notifications: the notification server, and its beads and pills
# on a layer-shell surface (main.cpp). It loads the QML modules
# org.ticktock.notifications and org.ticktock.pieengine at run time.
add_executable(tick-tock-notifications
    main.cpp
    notificationsource.cpp notificationsource.h
    plasmanotificationsettings.cpp plasmanotificationsettings.h
    screenpower.cpp screenpower.h
)
# Each screen's power (KWin's org_kde_kwin_dpms): down while its screen is off.
enable_language(C) # the protocol's generated code
find_package(PlasmaWaylandProtocols REQUIRED)
find_package(WaylandScanner REQUIRED)
ecm_add_wayland_client_protocol(tick-tock-notifications
    PROTOCOL ${PLASMA_WAYLAND_PROTOCOLS_DIR}/dpms.xml
    BASENAME dpms)
# Settings: KConfigXT, in the shell's one ticktockrc (decision 18).
kconfig_add_kcfg_files(tick-tock-notifications notificationssettings.kcfgc)
# The schema too, so the Tick-Tock modules in System Settings read and write
# [Notifications] through it (tick-tock-themes docs/settings-conventions.md).
install(FILES notificationssettings.kcfg DESTINATION ${KDE_INSTALL_KCFGDIR})
qt6_add_resources(tick-tock-notifications notificationshost_qml
    PREFIX "/qt/qml/org/ticktock/notificationshost"
    FILES NotificationsSurface.qml)
target_link_libraries(tick-tock-notifications PRIVATE
    TickTock::NotificationsCore Qt6::Gui Qt6::Quick Qt6::Qml Qt6::DBus
    PW::LibNotificationManager KF6::ConfigCore KF6::ConfigGui KF6::WindowSystem KF6::KIOGui KF6::Service
    LayerShellQt::Interface Wayland::Client)
# LayerShellQt 6.6 and later take the layer surface's output directly
# (followScreen in main.cpp); before, it follows the window's screen.
if(LayerShellQt_VERSION VERSION_GREATER_EQUAL 6.6)
    target_compile_definitions(tick-tock-notifications PRIVATE TICKTOCK_NOTIFICATIONS_LAYERSHELL_SCREEN)
endif()
# Restarted after a crash (KCrash), with the shared crash-loop guard
# TickTock::CrashGuard from tick-tock-pie-engine (audit SH-C2). Without the
# guard a crash loop would never end, so without either the app stays down.
find_package(KF6Crash ${KF_MIN_VERSION} QUIET)
if(TARGET KF6::Crash AND TARGET TickTock::CrashGuard)
    target_link_libraries(tick-tock-notifications PRIVATE KF6::Crash TickTock::CrashGuard)
    target_compile_definitions(tick-tock-notifications PRIVATE TICKTOCK_NOTIFICATIONS_HAS_KCRASH)
    set_property(GLOBAL PROPERTY TICKTOCK_NOTIFICATIONS_HAS_KCRASH ON) # the crash e2e cases need it
elseif(TARGET KF6::Crash)
    message(STATUS "tick-tock-notifications: no TickTock::CrashGuard (tick-tock-pie-engine with SH-C2); the app will not restart after a crash")
else()
    message(STATUS "tick-tock-notifications: no KF6Crash; the app will not restart after a crash")
endif()
if(TARGET Qt6::GuiPrivate)
    target_link_libraries(tick-tock-notifications PRIVATE Qt6::GuiPrivate)
    target_compile_definitions(tick-tock-notifications PRIVATE TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE=1)
    set(TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE ON PARENT_SCOPE)
else()
    message(STATUS "tick-tock-notifications: no Qt private Gui headers; the test-only state commit is left out")
    set(TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE OFF PARENT_SCOPE)
endif()
install(TARGETS tick-tock-notifications ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
# The notification pie's slices, for System Settings to arrange
# (tick-tock-themes docs/pie-layouts.md).
install(FILES pies-notification.json DESTINATION ${KDE_INSTALL_DATADIR}/tick-tock/pies RENAME notification.json)
install(FILES org.ticktock.Notifications.desktop DESTINATION ${KDE_INSTALL_APPDIR})
