# The surface is down while its screen is off, also without the lock screen (screens-off-unlocked)

Status: open, waiting for the integration session's review.

## Why

The fix for the crash after an unlock (output-removal-burst, 2026-12-24) takes the surface down under the lock screen: a surface that is up gets drawn on while KWin presents nothing, the likeliest reason the server's main thread stood still until the unlock, and with it the stale `wl_output` bind that ended the connection. Its open point: the screens turning off *without* the lock screen (power saving with locking turned off) were not covered; the surface stayed up and drawn on while a pill showed. The maintainer decided on 2026-12-25 that the fix covers that case too.

## What KWin does with the screens off and no lock

Checked in headless nested KWin, `kwin_wayland --virtual` with one and two outputs, in the Ubuntu 26.04 image (KWin 6.6.7, Qt 6.10.2) and the Ubuntu 26.10 image (KWin 6.7.5, Qt 6.11.2):

- `kscreen-doctor --dpms off` (KWin's `org_kde_kwin_dpms`, the protocol PowerDevil uses) keeps every output and its `wl_output`; only their power mode changes. Nothing is removed, so no stale global can come from the power change itself.
- One output asked to go off through the protocol turns all of them off, in both KWin versions. (`kscreen-doctor --dpms-excluded` matches the model name, which the virtual outputs lack, so it cannot keep one on there.)
- An output disabled and enabled again while they are off turns them all on again (a monitor dropping off DisplayPort and coming back does the same).
- KWin's virtual outputs say DPMS is not supported and still report the mode they are in; the server goes by the mode.
- The protocol is offered to any client, without `KWIN_WAYLAND_NO_PERMISSION_CHECKS`.

## Reproduced?

- **The gap, yes:** with the unchanged code the surface stays up while the screens are off and a pill shows (with one output and with both), and while one output is asked to go off.
- **The stall and the stale bind, no:** with the screens off the server took notifications at once (three in under 300 ms), answered its D-Bus object within 200 ms throughout, lived through an output disabled for 310 s while the screens were off and enabled again, and logged no protocol error. As for the lock case on 12-24, the stall needs the NVIDIA card: software rendering in a headless KWin does not wait for frames. So the surface being drawn on while nothing is presented remains the precondition to remove, as under the lock.

## Fixed

- **Down while its screen is off.** The server reads each screen's power from KWin (`org_kde_kwin_dpms`, on Qt's own Wayland connection and queue, with Qt's `wl_output` of each screen; nothing new is bound). While the screen the surface is on is off (standby, suspend or off), the surface is not up, exactly as under the lock screen: notifications are still taken at once, run down and wait in recall, and nothing is drawn. When the screen comes on, the surface comes up again for what shows. A surface made again on another screen (an output going) is not shown while that screen is off.
- Where the compositor has no such protocol, or before KWin has said, every screen counts as on (the old behaviour).
- New D-Bus property `ScreenPower` on `org.ticktock.Notifications` ("Virtual-0=on Virtual-1=off"), for the tests; the log says the same at info level when it changes (output names only).

## Tests

New e2e case `screensoff` (two outputs, a Timepiece running, hide delay 60 s so a pill is showing at every step):
- both screens off while a pill shows: the surface goes down, the pill is still in the list; three notifications sent then are taken at once and listed; the server's main thread answers within 1.5 s throughout (measured: well under 0.2 s);
- with the screens off, an output disabled (the surface moves to the remaining screen and stays down), a wait (5 s; `TICKTOCK_TEST_SCREENSOFF_WAIT=310` waits past KWin's 300 s for a removed output, and run-e2e.sh gives the session the time), enabled again, off again: still down, the notification sent meanwhile is taken, same process;
- on again: a new notification shows on a surface that is up;
- one output (the surface's) asked to go off with the new test tool `notifications-dpms` (`tests/e2e/dpms.c`): down; on again: up;
- one process all along, no protocol error.

With the unchanged host code the case fails at the five "down/not up" checks (checked on Ubuntu 26.04); the other checks pass there, so the server was not stalling in this setup.

Runs (whole-shell build at tick-tock-shell's main, round 44 pins, this branch as the notifications source; headless, podman):

- Ubuntu 26.04 (KWin 6.6.7, Qt 6.10.2): `screensoff` 5 of 5, once more limited to 2 CPUs (pass), once with the 310 s wait (pass); all 56 notifications tests pass (45 e2e, the unit tests).
- Ubuntu 26.10 (KWin 6.7.5, Qt 6.11.2): the same: 5 of 5, 2 CPUs pass, 310 s wait pass; all 56 pass.
- Unchanged host code (26.04), short and 310 s wait: fails only at the five "down/not up" checks; no stall, no protocol error.

## Open points

- **Hand check on the NVIDIA desktop:** locking off, let the screens turn off while a pill shows, send a few notifications, wait some minutes (a monitor sleeping meanwhile), wake the screens: the server still runs, the notifications arrived at their time, the surface is up for the next one.
- **One screen off, the other on** cannot happen through KWin 6.6 or 6.7's DPMS (it turns all outputs off together). If it ever does, the surface waits for its own screen (The Timepiece's, decision 19) rather than moving to a lit one; whether notifications should go to a lit screen then is a design question for the artbook, not settled here.
- The stale `wl_output` bind after a 300 s stall is still Qt's and KWin's; the upstream draft is on the list the maintainer approved (drafts wait for a yes).
