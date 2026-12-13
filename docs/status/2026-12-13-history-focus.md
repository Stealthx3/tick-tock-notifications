# e2e history: the second Esc made robust (2026-12-13, in review)

Pins round 26 (shell#106, run 49038553015) failed `e2e.history` on Ubuntu: `closed-again` and `unmapped-after-the-pie`. The reopened history pie stayed open after the second Esc.
- It is intermittent, not a regression: across the run's two attempts the case failed once on each Ubuntu leg (26.10 in attempt 1, 26.04 in attempt 2) and passed on the other. Arch and Debian passed it, and notifications did not change since round 25.
- The Timepiece is not the cause. On the Dell, against The Timepiece at round 25 (7f4e245) and at round 26 (5080399), the case passed 5 runs out of 5 each. Under 4 busy loops it passed 8 out of 8, both before and after this change. timepiece#146 only reads Plasma's tray file and grabs no focus.
- The likely cause is a lost fake-input key, as with the second click in shell#93: the first Esc in the same case always works.

Change:
- The host's test interface gains `HasKeyboard`, whether the surface has keyboard focus now.
- Before each Esc the case waits up to 5 s for focus and says how long it took. If the pie is still open 1 s after the second Esc, it records the host's state and sends Esc once more.
- The first Esc stays a single key, so a broken Esc still fails the case.

Checked on the Dell (headless nested KWin, `--no-tests=error`, The Timepiece at round 26): `e2e.history` passed 3 runs out of 3, with focus present before each Esc.
