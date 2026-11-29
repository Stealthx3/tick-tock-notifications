# Status

## Check first: inline reply and actions onto the quick replies (answered 2026-11-29)

**Result: everything the bead, the pill and the notification pie need is in libnotificationmanager. No patch is needed, and apps keep sending notifications unchanged.** Measured on Plasma 6.8.3 (Arch, the lab's `arch-plasma` image): a probe linked to libnotificationmanager owned `org.freedesktop.Notifications` and `org.kde.JobViewServer` on a private session bus, and `gdbus` and a Qt D-Bus client played the apps.

The server, `NotificationManager::Server::self().init()`:

- **Capabilities:** `body`, `body-hyperlinks`, `body-markup`, `body-images`, `icon-static`, `actions`, `persistence`, `inline-reply`, `sound`, `x-kde-urls`, `x-kde-origin-name`, `x-kde-display-appname` and `inhibitions`. It reports itself as `Plasma`, `KDE`, `6.8.3`, spec version `1.2`.
- **Jobs:** `JobsModel::createJobsModel()->init()` owns `org.kde.JobViewServer` (interfaces `JobViewServer` and `JobViewServerV2`) and `org.kde.kuiserver`.

How each Tick-Tock piece maps:

| Tick-Tock (rule) | libnotificationmanager | What the app sees (freedesktop or KDE wire) | Measured |
|---|---|---|---|
| **Quick replies** in the expanded pill, at most three (6.4) | `Notification::actionNames()` and `actionLabels()`, in the app's order. `default`, `settings` and `inline-reply` are already taken out | `ActionInvoked(id, key)`, after `ActivationToken(id, token)` | yes: an app's `yes`, `no`, `later` and `maybe` arrive as four actions; invoking `yes` sends `ActionInvoked(1, "yes")` |
| **Reply** as a quick reply and the **Reply** slice (6.4, 6.5) | `hasReplyAction()`, `replyActionLabel()`, `replyPlaceholderText()` and `replySubmitButtonText()` (hints `x-kde-reply-*`). `Server::reply(service, id, text)` sends it | `NotificationReplied(id, text)`, to the sending connection only. That is KDE's `inline-reply` extension ([xdg-specs MR 24](https://gitlab.freedesktop.org/xdg/xdg-specs/-/merge_requests/24)) | yes: `inline-reply` with the label "Reply" and the placeholder "Reply to Bob"; the text arrives as `NotificationReplied(2, "on my way")` |
| **Open** slice and a click on the pill (6.5) | `hasDefaultAction()`; `Server::invokeAction(id, "default", token, …)` | `ActionInvoked(id, "default")` | yes, the same path as the actions |
| **App actions** slice (6.5) | the same action list as the quick replies, all of them, as a ring | `ActionInvoked` | yes |
| **Settings** slice | `configurable()` (needs a known desktop entry or notifyrc name); `Notifications::configure()` opens Plasma's settings page for it | nothing | `configurable` is false for an app whose desktop file is not installed |
| **Dismiss** slice, Clear all (6.5, 6.6) | `Server::closeNotification(id, DismissedByUser)` | `NotificationClosed(id, 2)` | (as the spec says) |
| Fold and dock (6.3) | nothing: the server never times out a notification by itself (the timeout lives in Plasma's models, which Tick-Tock does not use for this), so a docked notification stays open and its actions keep working from recall | nothing until it is dismissed | yes: nothing expired by itself |
| A call: Answer and Decline (6.8) | category `call.incoming` (freedesktop categories); its two actions; `resident()`, and urgency critical when the app sets it | `ActionInvoked(id, "accept")` (whatever keys the app chose) | yes: Answer and Decline arrive as `accept` and `reject` |
| **Download** progress, the glass (6.8) | `JobsModel` rows: `PercentageRole`, `JobStateRole` (running, then stopped), `SummaryRole` (the title), `DesktopEntryRole`, `ApplicationNameRole` | `org.kde.JobViewServerV2.requestView`, then `org.kde.JobViewV3.update({percent, title})` and `terminate`. KIO jobs (Dolphin, Ark and other KDE apps) report this way; the older `org.kde.JobViewServer.requestView` works too | yes: 25, 50, 75, then 100 % arrive as changes of one row, and `terminate` turns it stopped |
| Do not disturb (6.6) | `Server::setInhibited()`; apps' own inhibitions (`Inhibit`, for example during a presentation) show as `inhibitedByApplication()` | `Inhibit` and `UnInhibit` | (not measured yet) |

Limits found:

- **One owner.** Only one process can own `org.freedesktop.Notifications` and `org.kde.JobViewServer`. In a Tick-Tock session, Plasma's own notification popups (the plasmoid in plasmashell) must not run. Otherwise whoever starts first wins and the other gets `serviceOwnershipLost`. For tick-tock-shell's session (interface needs).
- **A job with no owner is gone.** A job view closes when the D-Bus connection that asked for it goes away (that is why `gdbus` alone cannot drive a job). Real apps keep their connection open.
- **Desktop entries are checked.** A `desktop-entry` hint naming a desktop file that is not installed is dropped; the app name is then the only key for the app's bead, color and per-app rules.
- **Bodies come sanitized**, wrapped as `<?xml version="1.0"?><html>…</html>`. The pill's one line uses `rawBody()` with the markup stripped.
- **Browser downloads** (Firefox, Chromium) do not report through `JobViewServer`. They send an ordinary notification when the download ends, so they get no glass. Only KIO-style jobs fill the bead.
- **Activation tokens.** `Server::invokeAction` passes on the token it is given. To raise the app's window on Wayland the shell needs a real `xdg_activation_v1` token from its own surface (KWindowSystem). The probe passed none. To do with Open.
- **Quick replies are the app's actions** (and Reply), not canned texts. No document names canned replies; that reading is open point 2 below.

## Milestone M4 (notifications): in progress

Branch `m4-notifications`. **Work in progress (stopped 2026-11-29 at a usage limit).**

Done:
- Core (`src/core`, standard C++): `lifecycle.h` (arrive, countdown with holds, fold to docked, recall without a timer, snooze, mute, Do not disturb, groups sharing a bead, calls and persistent ones with no countdown, download progress), `listgeometry.h` (rule 6.6 on every edge; arrivals use the recall column, a GUESS), `menus.h` (the notification pie and the history pie as menu documents, format version 1). Tests: `core.lifecycle`, `core.listgeometry` and `core.menus`. listgeometry and menus pass in the lab; lifecycle had one wrong test, fixed and not yet re-run.
- Renderer, **written but not yet built or registered in `src/renderer/CMakeLists.txt`**: `keyedlistmodel.*`, `notificationcenter.*` and `BeadPill.qml`.

Next:
1. `NotificationLayer.qml` (bead and recall repeaters, the pies through the engine's `PieController`/`summonFanJson`, recall's Clear all and Do not disturb, `hitRects()` and `regionChanged()` for the input region). Then register everything in CMake and build it.
2. Host program `tick-tock-notifications`: `Server::self().init()` and `JobsModel` mapped to `NotificationCenter` (see the check above), settings from KConfig `tick-tock-notificationsrc` (`HideDelay` in seconds, per-app overrides, Mute) with KConfigWatcher. A layer-shell top surface whose input region is the beads and pills, or the full screen while a pie or recall is open. D-Bus `org.ticktock.Notifications` `/Notifications`: `Waiting`, `RecallOpen`, `ToggleRecall()`, `OpenHistory()`, `Snapshot()` and the `WaitingChanged` signal. It reads the Timepiece's `Placement`, `Footprint` and `ClockRect`, and falls back to `fallbackAnchor`. Copy the Timepiece's test-only state commit.
3. PR to tick-tock-timepiece: the recall button shows the count and the amber ring from `org.ticktock.Notifications`, a click calls `ToggleRecall`, a right-click calls `OpenHistory`, and a `RecallRect` property plus a change signal go on `/Timepiece`.
4. e2e test (`notify-send`; the lab images lack libnotify, so use `gdbus` as a fallback and add `libnotify` to tick-tock-shell's install-deps): arrives, runs down, docks, recall brings it back.
5. Open points to record: arrival position, fold and dock timings, Tonight and Tomorrow times, Open with no default action, where Clear all and Do not disturb go, reminder detection and event time, plate 3 (progress "in a second color") against rule 6.8 (amber countdown, glass fill), and recall listing showing ones too.

## Open points

- See the release 1 plan, section 10, for design points this component touches.
- Placeholder names chosen at M0 by the integration session, not by a design document: CMake package `TickTockNotifications`, targets `TickTock::NotificationsCore`/`TickTock::NotificationsHost`, QML URI `org.ticktock.notifications`. To confirm or rename before other projects depend on them.
- Toolchain minimums (CMake 3.24, Qt 6.8, KDE Frameworks 6.13) are the lowest that Debian 13 brings; whether release 1 needs lower or higher ones follows from the 6.6 LTS question (plan section 10).
- Upstream packaging bug: `LibNotificationManagerConfig.cmake` (plasma-workspace, seen on Plasma 6.8.3) links `KF6::ConfigCore` without finding KF6Config, so `find_package(LibNotificationManager)` fails alone. Worked around in `CMakeLists.txt` by finding `KF6 Config` first. To report upstream as a merge request (KDE foundations p. 11).
- Quick replies (rule 6.4, "up to three quick replies"): read as the app's first three actions, with Reply first when the app has inline reply. Canned answers ("OK", "On my way") are not built.

## Interface needs

- **tick-tock-shell (session):** Plasma's notification plasmoid must not run in a Tick-Tock session, so this project's host owns `org.freedesktop.Notifications` and `org.kde.JobViewServer` (see "One owner" above).
