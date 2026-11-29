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
