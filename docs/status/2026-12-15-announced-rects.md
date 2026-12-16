# The pills follow The Timepiece by its signals alone (announced-rects)

Status: open, waiting for the integration session's review.

Follow-up to #73, now that tick-tock-timepiece#160 announces its rectangles too.

## Done

- **One reading, then signals.** The host reads The Timepiece once, then keeps what it said up to date from the values in PropertiesChanged and ScreenChanged. The reading twice a second stops.
- **An older Timepiece** (no `MoveMs` in its answer) is still read twice a second, as is the bus while no Timepiece answers. One with #158 but without #160 would be taken for a new one; the shell never pinned such a commit.
- **What the reading did on the side** now has its own trigger:
  - The Timepiece gone or back (its bus name's owner changes): read again, and the fallback place while it is gone.
  - An open recall list stays put while The Timepiece folds (LW-10); when it closes, the pills take the place it held back.
  - On another output, the new rectangles can come a moment after the output's name: for half a second after the change the pills are placed at once, so they do not slide there.
- **Fixed on the way:** a Timepiece that went and came back at the very same place left the pills at the fallback place.

## Tests

- New e2e `followbead`:
  - no reading in 3 s while nothing happens (counted on the bus);
  - an open recall list while The Timepiece folds, then closed;
  - the bead dragged along its edge and let go: the pills follow in 320 ms, InOutCubic;
  - the bead flicked: the pills follow in its coasting time. Their drawn way is sampled and must be nearer OutQuad than InOutCubic, within 0.1 of it on average;
  - The Timepiece gone (fallback) and back (its place, then no reading again).
- `follow` now gives the other output a scale of 1.25, so the spot there is another one and a slide across would show.
- Dell (dell-slot, nested KWin, The Timepiece built from #160's head, the same tree as its merge): 41 of 41 tests, 33 of them e2e, no coredumps; `followbead` passed ten more runs in a row, 0.02 to 0.07 from OutQuad.
- Against a Timepiece from before #158 both cases pass: it is read 6 times in 3 s.

## Open points

- The fix for a Timepiece back at the very same place has no test of its own: in `followbead` it starts unfolded before it folds again, which would hide the fault.
- While the bead is carried the pills stay where they were; they move when it is let go (agreed with the integration session).
- For other projects' tests: `date +%3N` drops leading zeros with uutils' date (0.12.0, on the Dell); `%N` is right.

## Interface needs

- None. #73's need is met by tick-tock-timepiece#160.
