# gapslide waits for the pie's close before counting frames (gapslide-settles)

Status: open, waiting for the integration session's review.

`e2e.gapslide` failed once on `nothing-runs-after` (2 frames in the second after the rows came to rest, 0 wanted) and passed when run again (`2026-12-17-kdeconnect-incoming-calls.md`).

## Cause

Nothing in the list runs on. What draws in that second is the notification pie's own close. The case pulls Dismiss from the pie, and at the case's ten times the standard the theme's close plays for about 4 s from the release (the look's `closing` measured at 4.0 s). The rows' slide is over by then (slide 2.8 s, the gap's end 2.85 s), but the four-second sample and the at-rest check end within about 0.1 s of the pie's last frame, so the counted second sometimes starts before it. With every frame logged: frames up to the pie's last one (about 0.1 s after the look's `closing` ends), then none at all until the next step of the case.

So the window was too early, not a bug in the list.

Seen on the way, not changed:
- The pie engine's `PieView.closing` gives up after `maxCloseMs` (2 s), while the look's close at ten times the standard plays 4 s. Only test speeds are that long.
- Beads behind the open list follow their new places with their 3.2 s move after a dismissal (at ten times the standard), about 0.4 s past the slide's end, inside the pie's close.

## Done

- `tests/e2e/session.sh`, case `gapslide`: after `at-rest`, a new check `the-pie-closes-too` waits until no frame comes for 0.25 s (at most 3 s), then `nothing-runs-after` counts a whole second as before. A timer or an animation that keeps running still fails it.
- The same wait for a row its app closes and a snoozed one (`closed-settles`, `snoozed-settles`): the end of the next row's way is read from one more sample taken once the slide has settled, not where the fixed 4 s sample stops. Under load `snoozed-gap-closes` once read 623 for 624, the slide not quite over.

## Tests

In podman `ubuntu-plasma` (Plasma 6.6 LTS), headless nested KWin, the integration build with this checkout, three cases at a time:
- before: `nothing-runs-after` failed 6 of 24 runs (1 to 4 frames)
- after: see the pull request.
- Round 33's pins run on Ubuntu 26.10 also failed on `nothing-runs-after` (3 frames).
