# The notification pie's Settings opens Plasma's Notifications page (2026-12-25, branch `feat/settings-link-plasma`)

Settings fold, phase 5, for this component. The hide delay, Do not disturb and an app's popups are now Plasma's own settings, shared with the plain Plasma session; the maintainer decided this on 2026-12-25, and #98 wires it. The notification pie's Settings slice now opens the page where those settings live.

## Change

- **`NotificationSource::onConfigure`** used to open `kcmshell6 kcm_ticktock_notifications` (tick-tock-themes' page) whenever that module was installed. That page is going away (tick-tock-themes#202). The slice now always opens Plasma's Notifications page:
  - `systemsettings kcm_notifications`, so the page opens inside System Settings beside Tick-Tock Notifications (Apps & Windows). That page holds Do not disturb hours and the per-app hide delay, and links to Plasma's.
  - `kcmshell6 kcm_notifications` on its own when System Settings is not installed, or does not start.
  - As before, the page is opened at the notifying app's rules: `--args "--desktop-entry <entry>"`, or `--notifyrc <name>` for a service.
- **Visible change:** only which page opens. Before, it was Tick-Tock's page where installed, else Plasma's page on its own. Now it is always Plasma's page, in System Settings.
- **e2e `slices`:** `settings-is-tick-tocks` becomes `settings-is-plasmas`, which checks for `kcm_notifications` at the app's desktop entry. Where System Settings is installed, `settings-in-system-settings` also checks that System Settings is the program that opened it.

## Runs

In podman, on the Arch dev image (Plasma 6.8.4), with a whole-shell build (tick-tock-shell main, the other components at their pins) in nested headless KWin.

- **e2e `slices`:**
  - At origin/main (8169955): passes. Tick-Tock's page is not installed there, so it opened `kcmshell6 kcm_notifications --args --desktop-entry org.ticktock.e2e`.
  - With this change: passes, and the new checks pass. It opened `systemsettings kcm_notifications --args --desktop-entry org.ticktock.e2e`.
- **Standalone build** (`-DBUILD_TESTING=ON`, ctest): 9 of 9 pass at origin/main and with this change, and `notificationsource.cpp` builds without warnings.

## Open points

None. Interface needs: none (tick-tock-themes#202 adds the link from Tick-Tock Notifications to Plasma's page).
