# Notifications read Plasma's own settings (2026-12-25, branch `feat/plasma-notification-settings`)

Settings fold, phase 3, for this component. The maintainer decided on 2026-12-25 that the animation speed, the notification hide delay and Do not disturb are shared with the plain Plasma session. This change is plumbing only and nothing a person sees changes here. It lands with tick-tock-themes#202, approved by the maintainer. That change removes the old Notifications page; its replacement, Tick-Tock Notifications, writes only `DoNotDisturbHours` and the per-app `HideDelay` and links to Plasma's Notifications page for the rest. By the settings conventions, nothing writes a copy of Plasma's settings to `ticktockrc`.

## Done

- **Animation speed.** The all-effects factor is Plasma's `kdeglobals [KDE] AnimationDurationFactor` (the full cascade) when that key is set, negative read as 0. Without it, `ticktockrc [Animation] AllEffects` is read as before, but only while `[Animation] MovedToPlasma` is not `true`; after that it is 1. `NotificationSpeed` and `RecallSpeed` still win when set. `kdeglobals` is watched (group `KDE`) and reread live. This component never writes `kdeglobals` or `[Animation] MovedToPlasma`: tick-tock-themes does that copy. Core: `allEffectsFactor` and `effectFactor` in `src/core/motion.h`.
- **Hide delay.** Plasma's `plasmanotifyrc [Notifications] PopupTimeout` (5 s when unset) is the countdown for every app, as Plasma stores it. The maintainer accepted Plasma's 1 to 120 s range on 2026-12-25 (answers 2 and 4): 120 s is 120 s, and nothing is clamped to Tick-Tock's old 3 to 60 s. Only a value of 0 or less, which is no length at all, gives Plasma's default of 5 s. Until dismissed stays only as a per-app value (`[Notifications][Applications][<app>] HideDelay`, still 3 s to 1 min or Until dismissed).
  - **The bead's countdown and the range.** The only place that assumed the old range was `Lifecycle::setHideDelay`, which clamped the delay for every app to 3 s to 1 min. It now takes the value as it is (negative is still Until dismissed, 0 the default). The amber arc is drawn from `Lifecycle::fraction()`, remaining time over the full delay, so a 2 min countdown simply runs down more slowly. No ring scale, step or label depends on the range. `minHideDelay`, `maxHideDelay` and `clampHideDelay` now apply only to per-app values. The unit test `hideDelayAsPlasmasPopupTimeout` checks that a 2 min countdown is at half at 1 min and folds at 2 min.
- **How Plasma's keys are read and written.** Through libnotificationmanager's generated settings classes, `DoNotDisturbSettings` (`Until`) and `NotificationSettings` (`PopupTimeout`), written with KConfig's notify flag, and its `[Applications][<app>]` groups through KConfig, in the same form as `Settings::setApplicationBehavior`: `ShowPopups=false`, and the default goes back to no key. This uses the same keys as `NotificationManager::Settings` but not that class, whose constructor also starts the library's fullscreen tracker (a `TaskManager::TasksModel`) and mirrored-screens tracker (KScreen). The first version of this branch used it, and its test log showed libtaskmanager starting. With the generated classes those warnings are gone, and the host binary no longer references `NotificationManager::Settings`.
- **Do not disturb.** Plasma's `[DoNotDisturb] Until`. It is on while that time is in the future, so a timed Do not disturb set in Plasma counts too, and the 5 s hours poll notices when it ends. Turning it on from the recall list's button or `SetDoNotDisturb` (The Timepiece's Status switch calls that) writes the year-ahead date described below. Turning it off resets the key, as Plasma's applet does (`revokeInhibitions`). Before writing, the file is reread, so the switch acts on what is on disk, not on what was last heard.
- **Muted apps.** Plasma's per-app `[Applications][<desktop entry>] ShowPopups`. The notification pie's Mute app writes `ShowPopups=false`.
- **The one-time copy** (`PlasmaNotificationSettings::copyOnce`, at start, after the older `tick-tock-notificationsrc` move). An old key is copied only when it is set and Plasma's is not:
  - `HideDelay` becomes `PopupTimeout` in ms. `until-dismissed` becomes 120000, Plasma's maximum; before the copy an old global `until-dismissed` is read as 120000 too.
  - `DoNotDisturb=true` becomes `Until` a year ahead. This also happens when Plasma's `Until` is set but already past, since a past date means off.
  - `Mute=true` becomes `ShowPopups=false`.

  The copy then writes `[Notifications] MovedToPlasma=true` (with Notify). Only this component writes that marker. Nothing is deleted. Before the marker, an old key is read wherever Plasma has no key of its own (`foldedSetting` in `src/core/lifecycle.h`). After it, only Plasma's keys count. This component never writes the old keys: the Do not disturb switch and Mute app write only Plasma's.
- **Stay Tick-Tock's:** `DoNotDisturbHours` and the per-app `HideDelay`. They are unchanged.
- **Missed change notices:** as with `ticktockrc`, the host checks `plasmanotifyrc`'s time and size when a notification arrives and on the 5 s poll, and rereads it if either changed. Live changes come from a `KConfigWatcher` on `plasmanotifyrc`, which is off with `TICKTOCK_NOTIFICATIONS_TEST_NO_WATCH`.

## "Until turned off": the form used

Plasma has no separate "Do not disturb on" key. Its notification applet stores "until turned off" as **`Until` = now plus one year** (local time). The places that do it, in plasma-workspace v6.8.4 (the release in the test image), `applets/notifications/`:

- `global/Globals.qml`, `toggleDoNotDisturbMode()` (the global shortcut and middle-click): `var d = new Date(); d.setFullYear(d.getFullYear() + 1); notificationSettings.notificationsInhibitedUntil = d; notificationSettings.save();`, with the comment "Effectively 'in a year' is 'until turned off'".
- `FullRepresentation.qml`, the Do not disturb switch and the menu's "Until manually disabled": the same `setFullYear(getFullYear() + 1)`.
- Off: `revokeInhibitions()` sets `notificationsInhibitedUntil = undefined`, which resets it (`resetNotificationsInhibitedUntil`, an invalid date). KConfigXT then removes the key, because it equals the default. The tooltip treats anything over 100 days away as "active" with no end time.

The installed plugin (`/usr/lib/qt6/plugins/plasma/applets/org.kde.plasma.notifications.so`, 6.8.4) contains the same strings (`setFullYear`, `getFullYear`, "Until manually disabled"). `PlasmaNotificationSettings::untilTurnedOff()` is `now.addYears(1)`. On disk KConfig writes it as `Until=2027,12,25,10,0,0`.

## Plasma's other Do not disturb sources, and the bead

- **Inhibited by an app** (`org.freedesktop.Notifications.Inhibit`): this server is the one being asked, and the bead already counts that as Do not disturb (NT-34, `Server::inhibitedByApplication()`). No change.
- **Fullscreen, mirrored screens, screen sharing** (`[DoNotDisturb] WhenFullscreen` and the others, all true by default in Plasma): Plasma's applet applies these itself (`checkInhibition()` in Globals.qml); the server does not. In a Tick-Tock session nothing reads them, and the bead keeps its own behaviour over fullscreen: a call can go above it (`callOverFullscreen`), and The Timepiece's "behind" presence. Honouring Plasma's fullscreen rule would change what people see, so it is left for a decision (open point 2).
- Plasma's per-app "Show in Do not disturb" (`ShowPopupsInDndMode`, set by default for Spectacle and PowerDevil in `/etc/xdg/plasmanotifyrc`) is still not followed. Before and after this change, only calls and critical notifications show in Do not disturb.

## Tests

The Arch dev image `arch-plasma-triage` (Plasma 6.8.4, KF 6.33, Qt 6.12.1), in podman. The Dell was unreachable.

- **Standalone build** (`cmake -S . -B build-podman -DBUILD_TESTING=ON`, ctest):
  - Before (origin/main 0d5c9a2): 9 of 9 pass.
  - First version of this branch (7596db1): 10 of 10 pass. The new test is `tick-tock-notifications.host.plasmasettings`.
  - Now, with no bridge, Plasma's range and the generated classes: 10 of 10 pass. The `plasmasettings` test has 15 cases, and its log no longer shows libtaskmanager starting.
  - The e2e cases are not registered in this build, which lacks the pie engine's, themes', input's and controls' QML modules.
- **New unit tests:**
  - `core.lifecycle`:
    - `allEffectsFollowPlasma`: Plasma's key wins; negative reads 0; `AllEffects` is honoured when Plasma's key is absent and not moved, and ignored after `MovedToPlasma`; a per-effect key still wins.
    - `foldedSettingsReadRules`.
    - `hideDelayAsPlasmasPopupTimeout`: the copy writes until-dismissed as 120000. Plasma's value is read as stored (120000 stays 120000, 1000 stays 1000). A 2 min countdown is at half at 1 min and folds at 2 min.
    - `hideDelayRangeAndParsing`: the delay for every app is no longer clamped; the per-app range is unchanged.
  - `host.plasmasettings` (the host's `PlasmaNotificationSettings` against real files, private `XDG_CONFIG_HOME` and `XDG_CONFIG_DIRS`):
    - Plasma's key wins.
    - The old key is read when Plasma's is absent and nothing has moved, and ignored after `MovedToPlasma`. Covered for the hide delay, Do not disturb and muted apps.
    - The copy runs once, never deletes, keeps whatever Plasma already has, and copies until-dismissed as 120000.
    - Plasma's popup timeout is read as stored: 1 s, 90 s and 120 s.
    - Turning Do not disturb on and off writes Plasma's `Until` (a year ahead, then no key), acts on what is on disk, and writes nothing to `ticktockrc`.
    - Mute writes `ShowPopups=false`, unmute removes it, and neither writes `Mute`.
    - After the copy, changes to the old keys are neither read nor copied.
- **e2e** (`tests/e2e/session.sh`):
  - `speed`: Plasma's factor wins, live through `kwriteconfig6 --notify`, and `AllEffects` is ignored after `MovedToPlasma`.
  - `migrate`: the copy into `plasmanotifyrc`, the marker, Do not disturb on and off written to Plasma's and not to `ticktockrc`, and a timed `Until` from Plasma turning it on and its removal turning it off.
- **e2e runs:** a whole-shell build (tick-tock-shell main, the other components at their pins, this project at origin/main and then at this branch), in podman with nested headless KWin (`kwin_wayland --virtual`):
  - Before, `lifecycle`, `migrate`, `speed`, `unheard`, `privacy` and `dnd` pass, and `recallbuttons` fails one check (`tab-aims-the-next`).
  - After, the same six pass, with the new checks, and `recallbuttons` fails the same check.
  - All 44 cases after: 40 pass. `recallbuttons` fails as above. `follow`, `followbead` and `transfers` fail their frame-timing checks, and they fail the same way at origin/main in this container, so the failures come from the container, not from this change.
  - Now, with no bridge, Plasma's range and the generated classes: the same six pass, including the new checks, and the run of all 44 cases gives the same result (40 pass; the same four fail the same checks).

## Next

- tick-tock-themes#202 (approved) lands with this change: the Tick-Tock Notifications page for `DoNotDisturbHours` and the per-app `HideDelay`, with a link to Plasma's Notifications page.
- After one release: stop reading the old keys at all.

## Open points

1. **Plasma's fullscreen, mirrored-screen and screen-sharing Do not disturb**: should the bead honour them? Today it does not, and its fullscreen behaviour is its own.
2. **Apps with no desktop entry** are keyed by name, as before. Plasma's `[Applications]` group is meant for desktop entries, so muting such an app writes `[Applications][<name>]`. Plasma itself would use `[Services][<notifyrc name>]` for some of them.
3. A per-app `HideDelay` keeps the old 3 s to 1 min range (or Until dismissed), while the delay for every app now follows Plasma's 1 to 120 s. Whether the per-app range should widen too is for the Tick-Tock Notifications page (tick-tock-themes#202).

## Interface needs

- tick-tock-themes (#202): after `[Notifications] MovedToPlasma`, `ticktockrc`'s `HideDelay`, `DoNotDisturb` and per-app `Mute` are ignored and never written. `DoNotDisturbHours` and the per-app `HideDelay` are read as before.
- The D-Bus interface (`DoNotDisturb`, `DoNotDisturbChanged`, `SetDoNotDisturb`) is unchanged.
