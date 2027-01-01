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
foreach(_test lifecycle listgeometry menus appcolor transfer)
    ecm_add_test(${_test}_test.cpp
        TEST_NAME tick-tock-notifications.core.${_test}
        LINK_LIBRARIES TickTock::NotificationsCore Qt6::Test)
endforeach()
target_compile_definitions(tick-tock-notifications.core.menus PRIVATE
    PIE_DESCRIPTOR="${PROJECT_SOURCE_DIR}/src/host/pies-notification.json")

# The notification settings shared with Plasma (the host's
# PlasmaNotificationSettings, compiled into the test): read rules, the
# one-time copy and the writes, on real files in a private XDG_CONFIG_HOME.
if(TICKTOCK_BUILD_HOST)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui)
    add_executable(notifications_plasmasettings_test plasmasettings_test.cpp
        ${PROJECT_SOURCE_DIR}/src/host/plasmanotificationsettings.cpp)
    set_target_properties(notifications_plasmasettings_test PROPERTIES AUTOMOC ON)
    target_include_directories(notifications_plasmasettings_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(notifications_plasmasettings_test PRIVATE
        TickTock::NotificationsCore PW::LibNotificationManager KF6::ConfigCore KF6::ConfigGui Qt6::Gui Qt6::Test)
    add_test(NAME tick-tock-notifications.host.plasmasettings COMMAND notifications_plasmasettings_test)
endif()

# The renderer's NotificationCenter, compiled into the test (no QML engine needed).
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Qml Gui)
    add_executable(notifications_center_test center_test.cpp
        ${PROJECT_SOURCE_DIR}/src/renderer/notificationcenter.cpp
        ${PROJECT_SOURCE_DIR}/src/renderer/keyedlistmodel.cpp
        ${PROJECT_SOURCE_DIR}/src/renderer/appcolors.cpp)
    set_target_properties(notifications_center_test PROPERTIES AUTOMOC ON)
    target_include_directories(notifications_center_test PRIVATE ${PROJECT_SOURCE_DIR}/src/renderer)
    target_link_libraries(notifications_center_test PRIVATE TickTock::NotificationsCore Qt6::Qml Qt6::Gui Qt6::Test)
    if(TARGET TickTock::PieEngineCore)
        target_link_libraries(notifications_center_test PRIVATE TickTock::PieEngineCore)
        target_compile_definitions(notifications_center_test PRIVATE TICKTOCK_NOTIFICATIONS_PIE_LAYOUTS=1)
    endif()
    add_test(NAME tick-tock-notifications.renderer.center COMMAND notifications_center_test)

    # Sampling a real icon of a known color (needs a QGuiApplication: offscreen).
    add_executable(notifications_appcolors_test appcolors_test.cpp ${PROJECT_SOURCE_DIR}/src/renderer/appcolors.cpp)
    set_target_properties(notifications_appcolors_test PROPERTIES AUTOMOC ON)
    target_include_directories(notifications_appcolors_test PRIVATE ${PROJECT_SOURCE_DIR}/src/renderer)
    target_link_libraries(notifications_appcolors_test PRIVATE TickTock::NotificationsCore Qt6::Gui Qt6::Test)
    add_test(NAME tick-tock-notifications.renderer.appcolors COMMAND notifications_appcolors_test)
    set_tests_properties(tick-tock-notifications.renderer.appcolors PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Milestone M4's exit check, end to end, in a nested kwin_wayland. It needs
# the host, kwin_wayland, tick-tock-pie-engine's QML module and
# tick-tock-themes' and tick-tock-input's with its matrix data (in the same
# build, the tick-tock-shell integration build, or at
# TICKTOCK_PIEENGINE_QML_DIR, TICKTOCK_THEMES_QML_DIR, TICKTOCK_INPUT_QML_DIR
# and TICKTOCK_INPUT_MATRIX). With The Timepiece (in the same build, or at
# TICKTOCK_TIMEPIECE_EXECUTABLE) recall is opened by clicking its recall
# button. tick-tock-controls' modules (TICKTOCK_CONTROLS_QML_DIR) are needed
# too: the pies' pull past the rim, and The Timepiece.
set(TICKTOCK_PIEENGINE_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.pieengine QML module, for the end-to-end tests")
set(TICKTOCK_THEMES_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.themes QML module, for the end-to-end tests")
set(TICKTOCK_INPUT_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.input QML module, for the end-to-end tests")
set(TICKTOCK_INPUT_MATRIX "" CACHE FILEPATH "tick-tock-input's data/desktop-release1.json, for the end-to-end tests")
if(NOT TICKTOCK_INPUT_MATRIX AND ticktockinput_SOURCE_DIR)
    set(TICKTOCK_INPUT_MATRIX "${ticktockinput_SOURCE_DIR}/data/desktop-release1.json")
endif()
set(TICKTOCK_CONTROLS_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.controls QML modules, for the end-to-end tests")
set(TICKTOCK_TIMEPIECE_EXECUTABLE "" CACHE FILEPATH "tick-tock-timepiece, for the end-to-end tests (optional)")
set(_qml_path "${CMAKE_BINARY_DIR}/bin")
foreach(_dir TICKTOCK_PIEENGINE_QML_DIR TICKTOCK_INPUT_QML_DIR TICKTOCK_THEMES_QML_DIR TICKTOCK_CONTROLS_QML_DIR)
    if(${_dir})
        set(_qml_path "${_qml_path}:${${_dir}}")
    endif()
endforeach()
set(_have_engine_qml OFF)
if((TARGET TickTockPieEngineQml OR TICKTOCK_PIEENGINE_QML_DIR)
   AND (TARGET TickTockThemesQml OR TICKTOCK_THEMES_QML_DIR)
   AND (TARGET TickTockInputQml OR TICKTOCK_INPUT_QML_DIR) AND TICKTOCK_INPUT_MATRIX
   AND (TARGET TickTockControlsQml OR TICKTOCK_CONTROLS_QML_DIR))
    set(_have_engine_qml ON)
endif()
set(_timepiece "${TICKTOCK_TIMEPIECE_EXECUTABLE}")
if(NOT _timepiece AND TARGET tick-tock-timepiece)
    set(_timepiece "$<TARGET_FILE:tick-tock-timepiece>")
endif()

# RecallButton.qml's states by each input, offscreen. It needs this module
# built with its plugin and the modules it imports.
if(TICKTOCK_BUILD_RENDERER AND _have_engine_qml)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Quick)
    add_executable(notifications_recallbutton_test recallbutton_test.cpp)
    set_target_properties(notifications_recallbutton_test PROPERTIES AUTOMOC ON)
    target_link_libraries(notifications_recallbutton_test PRIVATE Qt6::Quick Qt6::Test)
    if(TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE)
        # A pen's events go in where the platform gives them to Qt.
        target_link_libraries(notifications_recallbutton_test PRIVATE Qt6::GuiPrivate)
        target_compile_definitions(notifications_recallbutton_test PRIVATE HAVE_GUI_PRIVATE=1)
    endif()
    add_test(NAME tick-tock-notifications.renderer.recallbutton COMMAND notifications_recallbutton_test)
    set_tests_properties(tick-tock-notifications.renderer.recallbutton PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${_qml_path}")
    if(TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE)
        # The same, with the mouse as a real Wayland session gives it: from
        # the touchpad device Qt's Wayland platform registers.
        add_executable(notifications_recallbutton_touchpad_test recallbutton_test.cpp)
        set_target_properties(notifications_recallbutton_touchpad_test PROPERTIES AUTOMOC ON)
        target_link_libraries(notifications_recallbutton_touchpad_test PRIVATE Qt6::Quick Qt6::Test Qt6::GuiPrivate)
        target_compile_definitions(notifications_recallbutton_touchpad_test PRIVATE HAVE_GUI_PRIVATE=1 MOUSE_AS_TOUCHPAD=1)
        add_test(NAME tick-tock-notifications.renderer.recallbutton-touchpad COMMAND notifications_recallbutton_touchpad_test)
        set_tests_properties(tick-tock-notifications.renderer.recallbutton-touchpad PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${_qml_path}")
    endif()

    # A transfer's glass where its shader cannot run: flat, still, right.
    add_executable(notifications_transferglass_test transferglass_test.cpp)
    set_target_properties(notifications_transferglass_test PROPERTIES AUTOMOC ON)
    target_link_libraries(notifications_transferglass_test PRIVATE Qt6::Quick Qt6::Test)
    add_test(NAME tick-tock-notifications.renderer.transferglass COMMAND notifications_transferglass_test)
    set_tests_properties(tick-tock-notifications.renderer.transferglass PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${_qml_path}")
endif()

find_program(KWIN_WAYLAND_EXECUTABLE kwin_wayland)
if(TICKTOCK_BUILD_HOST AND KWIN_WAYLAND_EXECUTABLE AND _have_engine_qml)
    enable_language(C)
    find_package(WaylandScanner REQUIRED)
    find_package(PlasmaWaylandProtocols REQUIRED)
    set(_fake_sources e2e/fakeinput.c)
    ecm_add_wayland_client_protocol(_fake_sources
        PROTOCOL ${PLASMA_WAYLAND_PROTOCOLS_DIR}/fake-input.xml
        BASENAME fake-input)
    add_executable(notifications-fake-input ${_fake_sources})
    set_target_properties(notifications-fake-input PROPERTIES AUTOMOC OFF LINKER_LANGUAGE C)
    target_link_libraries(notifications-fake-input PRIVATE Wayland::Client m)

    # One output off or on (the screensoff case).
    set(_dpms_sources e2e/dpms.c)
    ecm_add_wayland_client_protocol(_dpms_sources
        PROTOCOL ${PLASMA_WAYLAND_PROTOCOLS_DIR}/dpms.xml
        BASENAME dpms)
    add_executable(notifications-dpms ${_dpms_sources})
    set_target_properties(notifications-dpms PROPERTIES AUTOMOC OFF LINKER_LANGUAGE C)
    target_link_libraries(notifications-dpms PRIVATE Wayland::Client)

    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS DBus)
    add_executable(notifications-job-client e2e/jobclient.cpp)
    target_link_libraries(notifications-job-client PRIVATE Qt6::DBus)
    # A maximized window: The Timepiece folds to its bead (the bead case).
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui)
    add_executable(notifications-test-window e2e/testwindow.cpp)
    target_link_libraries(notifications-test-window PRIVATE Qt6::Gui)

    # Every case but lifecycle changes the surface's input region or keyboard
    # mode after its first frame, which needs the host's test-only state
    # commit while the lab's headless nested KWin cannot composite.
    set(_cases lifecycle migrate speed screens sound second unheard handover privacy)
    if(TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE)
        list(APPEND _cases pie quickreply kinds history edges icon stall dnd overflow onepie layout ontop collapse fold replykeys slices recallzoom holdpick touchhold touchrings a11y bead scales follow followbead recallbuttons recallslide gapslide transfers links kdeconnect outputs locked screensoff reopen)
    else()
        message(STATUS "tick-tock-notifications: e2e cases pie, quickreply, kinds, history, edges, icon, stall, dnd, overflow, onepie, layout, ontop, collapse, recallzoom and a11y need Qt's private Gui headers here; left out")
    endif()
    # A crash restart is KCrash's; without its development files the app has none.
    set(_nocore "")
    get_property(_has_kcrash GLOBAL PROPERTY TICKTOCK_NOTIFICATIONS_HAS_KCRASH)
    if(TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE)
        if(_has_kcrash)
            list(APPEND _cases crash crashloop)
            # Preloaded into the server the crash cases crash on purpose: no
            # core and no DrKonqi (tests/e2e/no-core.c, from tick-tock-table).
            enable_language(C)
            add_library(notifications-no-core MODULE e2e/no-core.c)
            set_target_properties(notifications-no-core PROPERTIES AUTOMOC OFF LINKER_LANGUAGE C PREFIX "")
            set(_nocore $<TARGET_FILE:notifications-no-core>)
        else()
            message(STATUS "tick-tock-notifications: e2e cases crash and crashloop need KF6Crash; left out")
        endif()
    endif()
    if(TARGET TickTock::PieEngineCore AND TICKTOCK_NOTIFICATIONS_CAN_COMMIT_STATE)
        list(APPEND _cases formlayout)
    endif()
    # Ember's icons, as built beside this project in the whole shell's build;
    # elsewhere an installed tick-tock-themes has them.
    set(_data_dirs "$ENV{XDG_DATA_DIRS}")
    if(NOT _data_dirs)
        set(_data_dirs "/usr/local/share:/usr/share")
    endif()
    if(ticktockthemes_BINARY_DIR)
        set(_data_dirs "${ticktockthemes_BINARY_DIR}/share:${_data_dirs}")
    endif()
    foreach(_case ${_cases})
        add_test(NAME tick-tock-notifications.e2e.${_case}
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" ${_case}
                $<TARGET_FILE:tick-tock-notifications> "${_qml_path}"
                $<TARGET_FILE:notifications-fake-input> $<TARGET_FILE:notifications-job-client>
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e" "${_timepiece}" "${_nocore}")
        set_tests_properties(tick-tock-notifications.e2e.${_case} PROPERTIES LABELS e2e TIMEOUT 180 SKIP_RETURN_CODE 77
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TT_TESTWIN=$<TARGET_FILE:notifications-test-window>;TT_DPMS=$<TARGET_FILE:notifications-dpms>;XDG_DATA_DIRS=${_data_dirs}")
    endforeach()
else()
    message(STATUS "tick-tock-notifications: the end-to-end tests need the host layer, kwin_wayland, the org.ticktock.pieengine, org.ticktock.themes, org.ticktock.input and org.ticktock.controls QML modules and tick-tock-input's matrix; skipped")
endif()
