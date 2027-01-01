# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Renderer layer: QML module org.ticktock.notifications. Depends on Qt and the core, never on Plasma.
ecm_add_qml_module(TickTockNotificationsQml URI "org.ticktock.notifications" VERSION 0.1 GENERATE_PLUGIN_SOURCE
    DEPENDENCIES "QtQuick" "org.ticktock.themes" "org.ticktock.input" "org.ticktock.controls")
target_sources(TickTockNotificationsQml PRIVATE
    moduleinfo.cpp moduleinfo.h
    keyedlistmodel.cpp keyedlistmodel.h
    notificationcenter.cpp notificationcenter.h
    appcolors.cpp appcolors.h
)
# NotificationLayer.qml imports org.ticktock.pieengine (tick-tock-pie-engine's
# renderer) at run time for the notification and history pies, and
# org.ticktock.themes for the active theme's look and palette.
ecm_target_qml_sources(TickTockNotificationsQml SOURCES NotificationLayer.qml BeadPill.qml RecallButton.qml TransferGlass.qml)
ecm_target_qml_sources(TickTockNotificationsQml PRIVATE SOURCES HoldArea.qml Fingers.qml)
target_link_libraries(TickTockNotificationsQml PRIVATE Qt6::Qml Qt6::Quick TickTock::NotificationsCore)
if(TARGET TickTock::PieEngineCore)
    target_link_libraries(TickTockNotificationsQml PRIVATE TickTock::PieEngineCore)
    target_compile_definitions(TickTockNotificationsQml PRIVATE TICKTOCK_NOTIFICATIONS_PIE_LAYOUTS=1)
endif()
# The water in a transfer's bead (TransferGlass.qml): qrc:/ticktock-notifications/shaders/.
# ModuleInfo.shaders says whether it is there.
if(TARGET Qt6::ShaderTools)
    qt6_add_shaders(TickTockNotificationsQml ticktock_notifications_shaders
        PREFIX "/ticktock-notifications"
        FILES shaders/water.frag
    )
    target_compile_definitions(TickTockNotificationsQml PRIVATE TICKTOCK_NOTIFICATIONS_HAVE_SHADERS=1)
else()
    target_compile_definitions(TickTockNotificationsQml PRIVATE TICKTOCK_NOTIFICATIONS_HAVE_SHADERS=0)
endif()
ecm_finalize_qml_module(TickTockNotificationsQml DESTINATION ${KDE_INSTALL_QMLDIR})
