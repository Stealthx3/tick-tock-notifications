# Cross-repo follow-ups and intended crashes without cores (2026-12-11, in review)

## Strict Qt string casts on every target

`QT_NO_CAST_FROM_ASCII`, `QT_NO_CAST_TO_ASCII` and `QT_NO_URL_CAST_FROM_STRING` are now set at the top level with `add_compile_definitions`, whatever ECM's compiler-settings level, so every CI leg checks what only Debian 13 caught in pie-engine#100 and timepiece#125. Nothing needed fixing: ECM 6.13's settings already applied them here, and no `.arg()` takes a C string. The consumer test links only the standard-library core and has no Qt to check.

## Settings reread where they decide (from tick-tock-table#117)

`kwriteconfig6 --notify` can exit before KConfig's `ConfigChanged` leaves for the bus, and then no process hears it. The host already watched `ticktockrc` with a file watch beside the KConfigWatcher; a save the watch misses could still leave Do not disturb, its hours, mute, the hide delays, the pie layout or the speeds stale. The host now compares the file's time and size with the copy it read, and rereads it when they differ, at the moments those settings decide something:
- as a notification arrives or is replaced (connected before the source, so it runs before the arrival is handled);
- when recall is toggled (its Do not disturb button);
- with the hours poll, every 5 s.

No e2e step used `--notify`: every step writes the file with `printf`. The new `unheard` case starts the host with no watch at all (`TICKTOCK_NOTIFICATIONS_TEST_NO_WATCH`, tests only). It writes the switch and sends at once (reread on arrival: docked, Do not disturb on), removes it and waits for the poll (off, the next one shows), and checks that the host logged both rereads.

## Intended crashes leave no core and start no DrKonqi

The `crash` and `crashloop` e2e cases crash the server on purpose. Under systemd-coredump the kernel ignores RLIMIT_CORE, and each journal entry starts DrKonqi's "crashed" notification in the maintainer's real session. As in tick-tock-table#114, the server runs under `ulimit -c 0` with `KDE_DEBUG=1` and `notifications-no-core` preloaded (`tests/e2e/no-core.c`, copied from table: RLIMIT_CORE 0 and undumpable before `main`), and KCrash's restarts inherit it. Before each crash the case checks the preload's line for that pid and that `/proc/PID/status` belongs to root. Afterwards, where systemd-coredump runs, it checks that `coredumpctl` has no entry for any crashed pid.

## Status files

From this PR on, each PR adds its own entry under `docs/status/` (`<date>-<branch>.md`). `docs/status.md` keeps its old entries, with a line pointing here. `CLAUDE.md`'s status lines say the same (the maintainer's answer): write the pull request's entry here, and read `docs/status.md` with the newest files here.

## Checked on the Dell

Nested KWin, `ctest --no-tests=error`, pie engine main 719f3ca:
- the full suite before the `unheard` case: 36 tests ran, 28 of them e2e; 27 e2e passed. `onepie` failed, as before only on the Dell: the installed Timepiece's home fan.
- every object compiled with the three defines (50 of 50);
- core_pattern pipes to systemd-coredump: 5 intended crashes checked (1 in `crash`, 4 in `crashloop`) (no-core, undumpable, no coredump each), `coredumpctl list --since <start>` says "No coredumps found.". The one DrKonqi launcher running came from an unrelated `kactivitymanagerd` abort 9 minutes before the run began.
- after the `unheard` case was added: `e2e.unheard` passed 3 runs out of 3 (`rereads-logged` 2 each), and `e2e.dnd` passed. No coredumps and no DrKonqi.
