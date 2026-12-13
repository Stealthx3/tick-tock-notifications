# The pills follow The Timepiece when it dodges (follow-dodge)

Status: open, waiting for the integration session's review.

The maintainer (2026-12-13): "Lets have the notification bubbles follow the timepiece when it dodges."

## Done

- **Live.** While anything is on the surface, the host reads The Timepiece every 100 ms instead of 500 ms. A new place moves the beads, pills, recall and the history pie's anchor together, because they all hang off the one anchor.
- **To the bead.** Folded to its bead, The Timepiece has no recall button: the pills now dock on the bead itself (rule 4.18: everything gathers into the clock's spot). Before, they stayed where the recall button last was. An open recall list still stays put while The Timepiece folds (LW-10).
- **In its time.** The move takes The Timepiece's own duration for that move, times its `MotionScale`, with its easing (InOutCubic): folding into the bead 320 ms, folding back from the opened bead 760, opening the bead 600, a dodge 600, back to the default spot 1280. PLACEHOLDER: The Timepiece does not publish these, so the host mirrors its `Timepiece.qml` constants. If it publishes a `MoveMs` property, the host takes that instead (interface need below).
- **Stacking side.** The edge comes from the new placement, so the pills grow away from the edge they are now on.
- **Another output.** The surface is made again there (from #71), and the pills appear at their new spot at once and enter again (their arrival motion), rather than sliding across.

## Tests

- e2e `follow` (two outputs, real motion on both sides, a 60 s hide delay): a pill showing; a maximized window folds The Timepiece to its bead; the pill docks over the bead, and its drawn position passes between the old and new spots (it slides from where it was). Its input region is one rectangle at the new spot (nothing left behind). Closing the window brings both back, the pill sliding back the slower way. Changing Plasma's primary output (kscreen-doctor) moves The Timepiece (timepiece#151): the surface follows to that output and the pill holds still at its new spot. The case reports the output step as not run where kscreen-doctor is missing or The Timepiece predates #151.
- Dell (dell-slot, nested KWin, The Timepiece built from its main): see the PR.

## Open points

- The Timepiece's move times are mirrored, not read (above). The Timepiece thread is auditing its motion now; if its constants change before it publishes them, this table needs the same change.
- Reading every 100 ms means the pills start their move up to 100 ms after The Timepiece's. A change signal from The Timepiece (PropertiesChanged on Placement, Presence and the rectangles) would remove both the delay and the polling.

## Interface needs

- **tick-tock-timepiece:** publish its move on D-Bus: `MoveMs` (the move now under way, in ms, with its motion scale applied), ideally with a PropertiesChanged signal for Placement, Presence, ClockRect and RecallRect. Until then this project mirrors its constants.
