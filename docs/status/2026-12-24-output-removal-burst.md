# The server lives through the lock screen and outputs coming and going; no message text in the log (output-removal-burst)

Status: open, waiting for the integration session's review.

## What happened

On a two-monitor desktop with an NVIDIA card (Ubuntu 26.04: KWin 6.6.7, Qt 6.10.2), the notification server ended after an unlock with

    wl_registry#2: error 0: invalid global wl_output (82)
    The Wayland connection experienced a fatal error: Protocol error

and exit status 255, and its systemd unit stayed failed for the rest of the login. Right before, a burst of about 70 queued notifications was logged within a fraction of a second. The day before, the same thing had happened without the crash: a burst after an unlock.

## Cause

- **The server's main thread stood still under the locked session,** from a while after the lock until the unlock: it took no notification in that time (the apps' calls waited in its bus socket, hence the burst), and it read no Wayland events. It ran again within half a second of the unlock, both times.
- **Meanwhile an output was removed** (monitors sleeping and waking while the screens were off). KWin announces a removed `wl_output` as gone and destroys it 300 s later (its scanner's deferred destroy, KWin 6.6).
- After the unlock, Qt read the backlog in order: the output's announcement, and then its removal. Qt binds every `wl_output` as soon as it is announced, so it asked for one that KWin had destroyed long before. KWin ended the connection (protocol error), and Qt exits with 255 then, without a signal, so KCrash never sees it.
- **Reproduced** in the lab's `ubuntu-plasma` image (the same KWin, Qt and libwayland), unchanged code: the server stopped (SIGSTOP), an output disabled, enabled and disabled again with `kscreen-doctor`, 310 s, then the server continued: `invalid global wl_output (70)`, the same protocol error, gone. With 8 s or 70 s instead of 310 s it lives (the global still exists then). On Arch (KWin 6.8.3, Qt 6.12) a 70 s stall did not end it either.
- **Why the thread stood still** could not be measured here (it needs the NVIDIA card; the lab has no GPU and the Dell was unreachable). What is known: the surface is up only while something shows, a notification arriving under the lock brings it up and it is drawn on, KWin presents nothing while the screens are off, and Qt Quick's main thread waits for its render thread at the next frame. So the likeliest cause is a frame that waited for the screens.
- Not the cause: the layer surfaces themselves. There is one surface, not one per popup, and creating or resizing it during the burst raised no error. The `qt.core.qfuture.continuations` warning comes from Qt Multimedia's PipeWire device list (KWin logs the same warning at the same moments, when the monitors' audio devices come and go); this project uses no continuation. It is harmless.

## Fixed

- **Not up under the lock screen.** Nothing of the surface can be seen there, so it is unmapped when the lock comes (`org.freedesktop.ScreenSaver.ActiveChanged`) and draws nothing until the unlock; notifications are still taken at once, run down and wait in recall. A server started (or restarted) under the lock asks `GetActive` once. Under the lock there is no visible change: the lock screen covered the surface before too.
- **An output going.** Qt moves the window off a removed screen by itself, but its layer surface stays made for the removed output, and KWin closes it. Before, it stayed closed until the next notification. Now it is made again at once on a screen that is still there, and moves back when The Timepiece's output returns. A surface KWin closes for any reason is shown again while something is on it (at most three times in a row without a frame shown, so a session with no output cannot make it loop).
- **The name after a restart.** If another program took `org.freedesktop.Notifications` while the server was down, the server takes it as soon as it is free.
- **Privacy in the log.** Arrivals and jobs were logged at info level with the app's name and the summary (a job: its title). Now only the id and the app's desktop id, at debug level; never the summary, body, app name, a job's title or file names. Off by default, so the journal gets nothing per notification.
- **Restarted after an abnormal exit:** tick-tock-shell's restart drop-in for the autostart unit (`Restart=on-failure`, three starts a minute; see the shell's pull request). KCrash still restarts a crash by signal.

## Tests

New e2e cases (headless nested KWin):
- `outputs`: two outputs; while a pill shows, the output the surface is on is disabled, and the surface is up again on the other with nothing new arriving (with the unchanged host code it stays down); a burst of 20 sent as the output goes again, all taken, one process; outputs disabled and enabled three times in quick turns with a notification each time; no protocol error.
- `locked`: the surface goes down when the lock comes while a pill shows (with the unchanged host code it stays up); three notifications under the lock are taken at once, are in the list and run down to recall, the surface stays down; after the unlock a new one shows.
- `handover`: another program holds the name as the server starts; the server takes it when it is freed, and shows a notification.
- `privacy`: made-up app name, summary, body, a replacement, a second notification and a job with a title and file names; none of the words is in the server's log with its categories at debug level, while the ids are.

Run in the lab (whole-shell build at the round 42 pins, this branch as the local notifications source):
- `ubuntu-plasma` (Plasma 6.6.7, Qt 6.10.2): all 51 notifications tests pass (`ctest -R 'tick-tock-notifications\.(e2e|core|renderer)'`; no KF6Crash there, so no crash cases).
- `arch-plasma` (Plasma 6.8.3, Qt 6.12): the four new cases, lifecycle, screens, scales, kinds, stall, crash, crashloop and the unit tests pass. `follow`, `followbead` and `transfers` fail there with the unchanged code as well (transfers: the job client finds no `org.kde.JobViewServer` in that image); not looked into.

## Open points

- **To check on the NVIDIA desktop** (hand check, not possible in the lab): lock, let the screens turn off, send a few notifications, wait some minutes, unlock: they were taken at their time, not in a burst at the unlock (with `QT_LOGGING_RULES=org.ticktock.notifications.source.debug=true` the arrivals are logged with their times).
- Screens off without the lock screen (power saving with locking turned off) are not covered: the surface is still up while a pill shows then. KWin's DPMS state per output (`org_kde_kwin_dpms`) could tell; ask if wanted.
- The stale `wl_output` bind is Qt's and KWin's (any client that stands still for 300 s across an output removal ends the same way). Worth a report upstream; not filed.
