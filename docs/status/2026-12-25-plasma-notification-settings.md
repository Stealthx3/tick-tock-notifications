# Notifications read Plasma's own settings (2026-12-25, branch `feat/plasma-notification-settings`)

Settings fold, phase 3, for this component. The maintainer decided on 2026-12-25 that the animation speed, the notification hide delay and Do not disturb are shared with the plain Plasma session. This change is plumbing only: nothing a person sees changes, and Tick-Tock's settings page (tick-tock-themes) keeps working until a later change there writes Plasma's keys itself.

## Done

- **Animation speed.** The all-effects factor is Plasma's `kdeglobals [KDE] AnimationDurationFactor` (the full cascade) when that key is set, negative read as 0. Without it, `ticktockrc [Animation] AllEffects` is read as before, but only while `[Animation] MovedToPlasma` is not `true`; after that it is 1. `NotificationSpeed` and `RecallSpeed` still win when set. `kdeglobals` is watched (group `KDE`) and reread live. This component never writes `kdeglobals` or `[Animation] MovedToPlasma`: tick-tock-themes does that copy. Core: `allEffectsFactor` and `effectFactor` in `src/core/motion.h`.
- **Hide delay.** Plasma's `plasmanotifyrc [Notifications] PopupTimeout`, read through `NotificationManager::Settings::popupTimeout()` (5 s when unset). Plasma's largest value (120000 ms, the most its page offers) reads as Until dismissed. Anything else is clamped to 3 s to 1 min, as before.
- **Do not disturb.** Plasma's `[DoNotDisturb] Until`, through `NotificationManager::Settings` (`notificationsInhibitedUntil`, `setNotificationsInhibitedUntil`, `save()`). It is on while that time is in the future, so a timed Do not disturb set in Plasma counts too, and the 5 s hours poll notices when it ends. Turning it on from the recall list's button or `SetDoNotDisturb` (The Timepiece's Status switch calls that) writes the year-ahead date described below. Turning it off resets the key, as Plasma's applet does (`revokeInhibitions`).
- **Muted apps.** Plasma's per-app `[Applications][<desktop entry>] ShowPopups`, through `applicationBehavior` and `setApplicationBehavior`. The notification pie's Mute app writes `ShowPopups=false`.
- **The one-time copy** (`PlasmaNotificationSettings::copyOnce`, at start, after the older `tick-tock-notificationsrc` move). An old key is copied only when it is set and Plasma's is not:
  - `HideDelay` becomes `PopupTimeout` in ms (`until-dismissed` becomes 120000).
  - `DoNotDisturb=true` becomes `Until` a year ahead. This also happens when Plasma's `Until` is set but already past, since a past date means off.
  - `Mute=true` becomes `ShowPopups=false`.

  The copy then writes `[Notifications] MovedToPlasma=true` (with Notify). Only this component writes that marker. Nothing is deleted. Before the marker, an old key is read wherever Plasma has no key of its own (`foldedSetting` in `src/core/lifecycle.h`). After it, the old keys are ignored.
- **Stay Tick-Tock's:** `DoNotDisturbHours` and the per-app `HideDelay`. They are unchanged.
- **Tick-Tock's settings page, until it changes.** tick-tock-themes' Notifications page still edits `HideDelay`, `DoNotDisturb` and `Mute` in `ticktockrc`. After the copy those keys are ignored, so the page's controls would have stopped working. Two things keep it working:
  - When `ticktockrc` is reread, a change in those old keys is passed on to Plasma's (`passOnOldEdits`; the first read only notes their values). A key the page removes (its defaults: 5 s, off, unmuted) resets Plasma's.
  - The writes from this component (Do not disturb, Mute app) set the old key too. The page therefore shows them, and they are not passed back.

  This is a bridge for one release. Remove it when the page writes Plasma's keys.
- **Missed change notices:** as with `ticktockrc`, the host checks `plasmanotifyrc`'s time and size when a notification arrives and on the 5 s poll, and rereads it if either changed (`Settings::load()`). With `TICKTOCK_NOTIFICATIONS_TEST_NO_WATCH` the library's own watch is off too.

## "Until turned off": the form used

Plasma has no separate "Do not disturb on" key. Its notification applet stores "until turned off" as **`Until` = now plus one year** (local time). The places that do it, in plasma-workspace v6.8.4 (the release in the test image), `applets/notifications/`:

- `global/Globals.qml`, `toggleDoNotDisturbMode()` (the global shortcut and middle-click): `var d = new Date(); d.setFullYear(d.getFullYear() + 1); notificationSettings.notificationsInhibitedUntil = d; notificationSettings.save();`, with the comment "Effectively 'in a year' is 'until turned off'".
- `FullRepresentation.qml`, the Do not disturb switch and the menu's "Until manually disabled": the same `setFullYear(getFullYear() + 1)`.
- Off: `revokeInhibitions()` sets `notificationsInhibitedUntil = undefined`, which resets it (`resetNotificationsInhibitedUntil`, an invalid date). KConfigXT then removes the key, because it equals the default. The tooltip treats anything over 100 days away as "active" with no end time.

The installed plugin (`/usr/lib/qt6/plugins/plasma/applets/org.kde.plasma.notifications.so`, 6.8.4) contains the same strings (`setFullYear`, `getFullYear`, "Until manually disabled"). `PlasmaNotificationSettings::untilTurnedOff()` is `now.addYears(1)`. On disk KConfig writes it as `Until=2027,12,25,10,0,0`.

## Plasma's other Do not disturb sources, and the bead

- **Inhibited by an app** (`org.freedesktop.Notifications.Inhibit`): this server is the one being asked, and the bead already counts that as Do not disturb (NT-34, `Server::inhibitedByApplication()`). No change.
- **Fullscreen, mirrored screens, screen sharing** (`[DoNotDisturb] WhenFullscreen` and the others, all true by default in Plasma): Plasma's applet applies these itself (`checkInhibition()` in Globals.qml); the server does not. In a Tick-Tock session nothing reads them, and the bead keeps its own behaviour over fullscreen: a call can go above it (`callOverFullscreen`), and The Timepiece's "behind" presence. Honouring Plasma's fullscreen rule would change what people see, so it is left for a decision (open point 2).
- Constructing `NotificationManager::Settings` makes the library start its own fullscreen tracker (a `TaskManager::TasksModel`) and mirrored-screens tracker (KScreen) while those settings are on. They only watch, and nothing here reads them, but they are new in this process (open point 3).
- Plasma's per-app "Show in Do not disturb" (`ShowPopupsInDndMode`, set by default for Spectacle and PowerDevil in `/etc/xdg/plasmanotifyrc`) is still not followed. Before and after this change, only calls and critical notifications show in Do not disturb.

## Tests

The Arch dev image `arch-plasma-triage` (Plasma 6.8.4, KF 6.33, Qt 6.12.1), in podman. The Dell was unreachable.

- **Standalone build** (`cmake -S . -B build-podman -DBUILD_TESTING=ON`, ctest):
  - Before (origin/main 0d5c9a2): 9 of 9 pass.
  - After: 10 of 10 pass. The new test is `tick-tock-notifications.host.plasmasettings`.
  - The e2e cases are not registered in this build, which lacks the pie engine's, themes', input's and controls' QML modules.
- **New unit tests:**
  - `core.lifecycle`:
    - `allEffectsFollowPlasma`: Plasma's key wins; negative reads 0; `AllEffects` is honoured when Plasma's key is absent and not moved, and ignored after `MovedToPlasma`; a per-effect key still wins.
    - `foldedSettingsReadRules`.
    - `hideDelayAsPlasmasPopupTimeout`: until-dismissed is 120000, and the value round-trips.
  - `host.plasmasettings` (the host's `PlasmaNotificationSettings` against real files, private `XDG_CONFIG_HOME` and `XDG_CONFIG_DIRS`):
    - Plasma's key wins.
    - The old key is read when Plasma's is absent and nothing has moved, and ignored after `MovedToPlasma`. Covered for the hide delay, Do not disturb and muted apps.
    - The copy runs once, never deletes, keeps whatever Plasma already has, and copies until-dismissed as 120000.
    - Turning Do not disturb on and off writes Plasma's `Until` (a year ahead, then no key).
    - Mute writes `ShowPopups=false`.
    - Edits to the old keys are passed on after the copy, not before, and this component's own writes are not passed back.
- **e2e** (`tests/e2e/session.sh`):
  - `speed`: Plasma's factor wins, live through `kwriteconfig6 --notify`, and `AllEffects` is ignored after `MovedToPlasma`.
  - `migrate`: the copy into `plasmanotifyrc`, the marker, Do not disturb on and off written to Plasma's, and a timed `Until` from Plasma turning it on and its removal turning it off.
- **e2e runs:** a whole-shell build (tick-tock-shell main, the other components at their pins, this project at origin/main and then at this branch), in podman with nested headless KWin (`kwin_wayland --virtual`):
  - Before, `lifecycle`, `migrate`, `speed`, `unheard`, `privacy` and `dnd` pass, and `recallbuttons` fails one check (`tab-aims-the-next`).
  - After, the same six pass, with the new checks, and `recallbuttons` fails the same check.
  - All 44 cases after: 40 pass. `recallbuttons` fails as above. `follow`, `followbead` and `transfers` fail their frame-timing checks, and they fail the same way at origin/main in this container, so the failures come from the container, not from this change.

## Next

- tick-tock-themes: the Notifications page reads and writes Plasma's keys (or links to Plasma's page) for the hide delay, Do not disturb and muted apps. Then drop `passOnOldEdits` and the old-key writes here.
- Phase 4: a small "Tick-Tock notifications" page for `DoNotDisturbHours` and the per-app `HideDelay`.
- After one release: stop reading the old keys at all.

## Open points

1. **Hide delays over 1 min.** Plasma's page offers 1 s to 2 min. Tick-Tock's range is still 3 s to 1 min, or Until dismissed. A Plasma value of 61 to 119 s is shortened to 1 min, and 120 s (Plasma's maximum) means Until dismissed, so that a copied Until dismissed keeps working. Values under 3 s become 3 s. Should the range follow Plasma's? That needs a design answer.
2. **Plasma's fullscreen, mirrored-screen and screen-sharing Do not disturb**: should the bead honour them? Today it does not, and its fullscreen behaviour is its own.
3. The library's fullscreen and screens trackers now run in this process, unused. If that matters, the generated `DoNotDisturbSettings`, `NotificationSettings` and `BehaviorSettings` (also installed by libnotificationmanager) could be used directly instead of `Settings`.
4. **Apps with no desktop entry** are keyed by name, as before. Plasma's `[Applications]` group is meant for desktop entries, so muting such an app writes `[Applications][<name>]`. Plasma itself would use `[Services][<notifyrc name>]` for some of them.
5. **The bridge for the old page** only sees edits made while this server runs. A page edit made while it is stopped is not passed on.

## Interface needs

- tick-tock-themes (settings page): the old notification keys are ignored after `[Notifications] MovedToPlasma`. Until the page moves, its edits are passed on by this component.
- The D-Bus interface (`DoNotDisturb`, `DoNotDisturbChanged`, `SetDoNotDisturb`) is unchanged.
