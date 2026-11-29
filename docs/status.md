# Status

## Milestone M0 (Groundwork): done, in review

Pull request from branch `m0-groundwork`:

- CMake skeleton with the layer split (plan section 4): a core target (`src/core`, `TickTock::NotificationsCore`, C++ standard library only), a renderer QML module (`src/renderer`, `org.ticktock.notifications` on Qt Quick, linking the core), a host target (`src/host`, `TickTock::NotificationsHost`) that links libnotificationmanager only to prove the dependency resolves. All of it is a placeholder: the core only reports its version, and the QML module only exposes it as `ModuleInfo.coreVersion`.
- One placeholder test (`tick-tock-notifications.core.version`).
- An exported, versioned CMake package: `find_package(TickTockNotifications 0.1 REQUIRED)`; `tests/consumer` checks it after install.
- CI: `plasma-free` and `with-plasma` jobs on Arch Linux containers, and a REUSE lint job.
- Build and test commands in `CLAUDE.md`; workstation standards (lab, PII, phone alerts) set up.

Checked in the lab guest (2026-11-29): builds and passes its test on its own and inside the tick-tock-shell integration build, with no Plasma installed and against Plasma 6.8.3 for the host layer; the installed package is found by `tests/consumer`.

## Next

Once the Timepiece has its recall button: bead and pill for real notifications.

## Open points

- See the release 1 plan, section 10, for design points this component touches.
- Placeholder names chosen at M0 by the integration session, not by a design document: CMake package `TickTockNotifications`, targets `TickTock::NotificationsCore`/`TickTock::NotificationsHost`, QML URI `org.ticktock.notifications`. To confirm or rename before other projects depend on them.
- Toolchain minimums (CMake 3.24, Qt 6.8, KDE Frameworks 6.13) are the lowest that Debian 13 brings; whether release 1 needs lower or higher ones follows from the 6.6 LTS question (plan section 10).
- Upstream packaging bug: `LibNotificationManagerConfig.cmake` (plasma-workspace, seen on Plasma 6.8.3) links `KF6::ConfigCore` without finding KF6Config, so `find_package(LibNotificationManager)` fails alone. Worked around in `CMakeLists.txt` by finding `KF6 Config` first. To report upstream as a merge request (KDE foundations p. 11).

## Interface needs

- None recorded yet.
