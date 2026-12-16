# The follow tests hold on a busy machine (steady-follow)

Status: open, waiting for the integration session's review.

Pins round 30 (tick-tock-shell#113) failed twice on the Ubuntu 26.04 leg, in the timing checks of `follow` and `followbead`. The pills had followed correctly in the first run; in the second The Timepiece took the flick for a drop.

## Done

- **Lag** (`follow`): six moves instead of two, and the middle one counts. It may take three frames as long as this run drew them (counted as at least 20 ms each), and never 100 ms. Every move must still have come on the signal.
- **Coast** (`followbead`): judged from the frames the host drew, not from D-Bus questions. With debug logging on, the host writes one `moved:` line a move: the bead's place in each frame, with the time of the clock Qt's animations go by. On a busy machine that clock steps by frames drawn, not by time passed. `tests/e2e/moves.awk` reads it. Limits: within 0.05 of OutQuad, and less than half as far from it as from InOutCubic.
- **Flick:** its release speed is set (`SetReleaseVelocity`, tick-tock-timepiece#161). With an older Timepiece it is tried up to four times.
- **Also in `follow`:** it watches a slide until the bead stands still, looks for the slide in the drawn frames too, and both cases begin once the host has The Timepiece's place (not the fallback's).
- Nothing changes for people: the recording is only there with debug logging on.

## Tests

- Dell (dell-slot, The Timepiece with #161): 41 of 41 tests, 33 of them e2e, no coredumps. On one core shared with four busy loops `follow` passed 10 of 10 and `followbead` 3 of 3; the middle move was 31 to 45 ms behind, with frames of 38 to 39 ms.
- Broken on purpose, they fail: a host that only polls (every 250 ms) and claims it heard the signal, 6 of 6 (middle move 70 to 140 ms); a pill that always moves InOutCubic, 5 of 5 (0.13 to 0.14 from OutQuad, a right one 0.001 at most).
- **Plasma 6.6 is not slower.** The whole shell at round 30's pins (The Timepiece at main), built in the local Ubuntu 26.04 image (KWin 6.6.7, Qt 6.10.2, as in CI) and the Arch one (KWin 6.8.4, Qt 6.12.1). Milliseconds from The Timepiece's change to the pills' first frame, median / 90th percentile / longest:

| | Ubuntu 26.04 | Arch |
|---|---|---|
| Machine free, 60 moves | 3 / 8 / 13 | 3 / 11 / 26 |
| 4 cores, 24 moves | 2 / 8 / 9 | 3 / 4 / 22 |
| One core shared with two busy loops, 24 moves | 22 / 42 / 65 | 25 / 41 / 47 |

## Open points

- Why the hosted runner is slower on that leg alone is not known; it did not show in the same image here. One difference: CI renders through a virtual device (vgem), here there is a real render node.
- The times are to the frame the host begins to draw, not to the screen.

## Interface needs

- None.
