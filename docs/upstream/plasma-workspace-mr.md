# Draft: plasma-workspace merge request (for the maintainer to file)

From tick-tock-notifications, open point 24 (packaging bug, open point 20). Checked against plasma-workspace master on 2026-11-30:

- `libnotificationmanager/CMakeLists.txt` links `notificationmanager` PUBLIC to `KF6::ConfigCore`.
- `libnotificationmanager/LibNotificationManagerConfig.cmake.in` has `find_dependency` lines for Qt6Core, Qt6Gui, Qt6Quick and KF6ItemModels, but none for KF6Config.

## Title

libnotificationmanager: find KF6Config in the CMake package config

## Description

`notificationmanager` links `KF6::ConfigCore` publicly, but `LibNotificationManagerConfig.cmake` doesn't look for KF6Config. A project that calls `find_package(LibNotificationManager)` without finding KF6Config first fails at generate time with "Target ... links to target KF6::ConfigCore but the target was not found".

This adds the missing `find_dependency`, next to the existing one for KF6ItemModels.

Seen with Plasma 6.8.3 (Arch Linux) when building an out-of-tree notification server against libnotificationmanager.

## Diff

```diff
--- a/libnotificationmanager/LibNotificationManagerConfig.cmake.in
+++ b/libnotificationmanager/LibNotificationManagerConfig.cmake.in
@@
 find_dependency(Qt6Quick "@QT_MIN_VERSION@")
 find_dependency(KF6ItemModels "@KF6_MIN_VERSION@")
+find_dependency(KF6Config "@KF6_MIN_VERSION@")
```

## After it lands

Keep the workaround in tick-tock-notifications' `CMakeLists.txt` (finding KF6Config before LibNotificationManager) until every supported Plasma release has the fix. Then remove it and close open points 20 and 24.
