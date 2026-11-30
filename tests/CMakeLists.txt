# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Milestone M0 placeholder test: the core reports the project version.
add_executable(notifications_core_version_test core_version_test.cpp)
target_link_libraries(notifications_core_version_test PRIVATE TickTock::NotificationsCore)
target_compile_definitions(notifications_core_version_test PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
add_test(NAME tick-tock-notifications.core.version COMMAND notifications_core_version_test)

# Core tests use Qt Test as a harness only; the core itself stays standard C++.
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
include(ECMAddTests)
foreach(_test lifecycle listgeometry menus)
    ecm_add_test(${_test}_test.cpp
        TEST_NAME tick-tock-notifications.core.${_test}
        LINK_LIBRARIES TickTock::NotificationsCore Qt6::Test)
endforeach()

# The renderer's NotificationCenter, compiled into the test (no QML engine needed).
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Qml Gui)
    add_executable(notifications_center_test center_test.cpp
        ${PROJECT_SOURCE_DIR}/src/renderer/notificationcenter.cpp
        ${PROJECT_SOURCE_DIR}/src/renderer/keyedlistmodel.cpp)
    set_target_properties(notifications_center_test PROPERTIES AUTOMOC ON)
    target_include_directories(notifications_center_test PRIVATE ${PROJECT_SOURCE_DIR}/src/renderer)
    target_link_libraries(notifications_center_test PRIVATE TickTock::NotificationsCore Qt6::Qml Qt6::Gui Qt6::Test)
    add_test(NAME tick-tock-notifications.renderer.center COMMAND notifications_center_test)
endif()
