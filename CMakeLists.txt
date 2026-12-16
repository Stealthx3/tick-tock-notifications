# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

cmake_minimum_required(VERSION 3.24)

project(TickTockNotifications VERSION 0.1.0 LANGUAGES CXX)

# Minimums: the oldest stack the supported Plasma range can bring (see
# tick-tock-shell/docs/status.md, "Toolchain minimums", an open point).
set(QT_MIN_VERSION "6.8.0")
set(KF_MIN_VERSION "6.13.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs6)
include(KDECompilerSettings NO_POLICY_SCOPE)
if(PROJECT_IS_TOP_LEVEL)
    # Global settings (uninstall target, output folders) belong to the top level
    # only; tick-tock-shell includes this project with FetchContent.
    include(KDECMakeSettings)
endif()
include(ECMSetupVersion)
include(ECMQmlModule)
include(CMakePackageConfigHelpers)
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Strict Qt string casts on every target, tests included, whatever ECM's
# compiler-settings level (Debian 13's set them, other legs might not): only
# the Debian leg caught a C string passed as a QString in pie-engine#100 and
# timepiece#125. Set here, every CI leg does.
add_compile_definitions(QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_URL_CAST_FROM_STRING)

option(TICKTOCK_BUILD_RENDERER "Build the renderer layer (QML module on Qt Quick)" ON)
option(TICKTOCK_BUILD_HOST "Build the Plasma host layer where a component has one" ON)

ecm_setup_version(PROJECT
    VARIABLE_PREFIX TICKTOCK_NOTIFICATIONS
    VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/src/core/ticktock_notifications_version.h"
    PACKAGE_VERSION_FILE "${CMAKE_CURRENT_BINARY_DIR}/TickTockNotificationsConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion
)

# Core layer: C++ standard library only, no Qt GUI and no Plasma.
add_subdirectory(src/core)

# Renderer layer: a QML module on Qt 6 (KDE Frameworks join as they are needed).
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Qml Quick)
    # Qt Shader Tools compile the water in a transfer's bead, at build time
    # only; its own package, as in tick-tock-themes. Without it the water is
    # flat and still.
    find_package(Qt6ShaderTools ${QT_MIN_VERSION} QUIET)
    set_package_properties(Qt6ShaderTools PROPERTIES TYPE OPTIONAL
        PURPOSE "The moving water in a transfer's bead (flat and still without it)")
    if(NOT TARGET Qt6::ShaderTools)
        message(WARNING "tick-tock-notifications: built WITHOUT the moving water in a transfer's bead: Qt Shader Tools were not found "
            "(qt6-shadertools on Arch, qt6-shadertools-dev on Debian and Ubuntu). It will be flat and still.")
    endif()
    # The engine's core, for the person's pie order in each form (fan and
    # corner fan): tick-tock-shell builds it first; standalone, an installed
    # package. Without it the pie keeps one order in every form.
    if(NOT TARGET TickTock::PieEngineCore)
        find_package(TickTockPieEngine 0.1 QUIET)
    endif()
    if(NOT TARGET TickTock::PieEngineCore)
        message(STATUS "tick-tock-notifications: no TickTockPieEngine package; per-form pie layouts are left out")
    endif()
    add_subdirectory(src/renderer)
endif()

# Host layer: needs Plasma's own libraries (libnotificationmanager comes from plasma-workspace).
# Off in the Plasma-free CI job, which proves core and renderer need no Plasma.
if(TICKTOCK_BUILD_HOST)
    # LibNotificationManagerConfig.cmake links KF6::ConfigCore without finding it
    # (upstream packaging bug; see docs/status.md), so find KF6Config first.
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui Qml Quick DBus)
    # Optional: the host's test-only state commit (src/host/main.cpp) reaches
    # the wl_surface through Qt's platform native interface, a private API.
    if(Qt6_VERSION VERSION_GREATER_EQUAL 6.9)
        find_package(Qt6 ${QT_MIN_VERSION} QUIET COMPONENTS GuiPrivate)
    endif()
    # KIO and Service: Open with no default action starts the app from its
    # desktop entry, and a finished download opens what it made.
    find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Config WindowSystem KIO Service)
    find_package(LibNotificationManager REQUIRED)
    find_package(LayerShellQt REQUIRED)
    find_package(Wayland REQUIRED COMPONENTS Client)
    add_subdirectory(src/host)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# Exported, versioned CMake package: find_package(TickTockNotifications 0.1 REQUIRED)
set(CMAKECONFIG_INSTALL_DIR "${KDE_INSTALL_CMAKEPACKAGEDIR}/TickTockNotifications")
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/TickTockNotificationsConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockNotificationsConfig.cmake"
    INSTALL_DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockNotificationsConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockNotificationsConfigVersion.cmake"
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(EXPORT TickTockNotificationsTargets
    NAMESPACE TickTock::
    FILE TickTockNotificationsTargets.cmake
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)

if(PROJECT_IS_TOP_LEVEL)
    feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
endif()
