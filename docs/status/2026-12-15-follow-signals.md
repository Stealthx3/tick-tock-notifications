# The pills move on The Timepiece's own signal (follow-signals)

Status: open, waiting for the integration session's review.

Follow-up to #72, now that tick-tock-timepiece#158 announces its moves.

## Done

- **On its signal.** The host listens to The Timepiece's PropertiesChanged (Presence, Placement, MoveMs, MoveEasing) and ScreenChanged, and reads its place at once. An answer already on its way when the signal comes is dropped and the question asked again, since it may be from before the change.
- **In its time and easing.** `MoveMs` and `MoveEasing` (InOutCubic, or OutQuad for a flicked bead) drive the pills' move; `MoveMs` 0 places them at once. The mirrored PLACEHOLDER durations of #72 are gone.
- **No fast polling.** The 100 ms reading while something shows is gone. The reading twice a second stays, for what The Timepiece does not announce (below) and for an older one.
- **An older Timepiece** (no `MoveMs`): the pills follow on the next reading, up to half a second later, with their own 320 ms motion.

## Tests

- e2e `follow` also measures, for the fold and the return, the time from The Timepiece's change (its log) to the first frame of the pills' move (ours). Checks: both moves came from the signal, the quicker started within 34 ms (two frames) and the slower within 150 ms. The looser second limit is for a busy test machine; it is still below the half-second reading.
- Dell (dell-slot, nested KWin, The Timepiece with #158): 40 of 40 tests, 32 of them e2e, no coredumps. Over six runs of `follow` the 12 moves started 7 to 30 ms after The Timepiece's.
- The same case against a Timepiece from before #158 passes on the reading alone (121 and 232 ms behind); the lockstep checks are reported as not run there.

## Open points

- A flicked bead (OutQuad) and a bead dragged along its edge are not covered by the e2e.

## Interface needs

- #72's need (`MoveMs`, PropertiesChanged) is met by tick-tock-timepiece#158.
- **tick-tock-timepiece**, not urgent: Footprint, ClockRect and RecallRect are not announced when they change alone (a bead dragged along one edge, icons coming and going). The pills catch up on the half-second reading.
