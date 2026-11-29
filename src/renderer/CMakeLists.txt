# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Renderer layer: QML module org.ticktock.notifications. Depends on Qt and the core, never on Plasma.
ecm_add_qml_module(TickTockNotificationsQml URI "org.ticktock.notifications" VERSION 0.1 GENERATE_PLUGIN_SOURCE)
target_sources(TickTockNotificationsQml PRIVATE moduleinfo.cpp moduleinfo.h)
target_link_libraries(TickTockNotificationsQml PRIVATE Qt6::Qml Qt6::Quick TickTock::NotificationsCore)
ecm_finalize_qml_module(TickTockNotificationsQml DESTINATION ${KDE_INSTALL_QMLDIR})
