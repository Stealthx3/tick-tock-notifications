# Clear all and Do not disturb next to the recall button (recall-controls-near)

Status: merged (pull request 77); its pictures were approved by the maintainer on 2026-12-16.

The maintainer (2026-12-16): "Move the "clear all" and "Do not disturb" buttons so that they are always the row closest to the notification recall button. Also give them highlight, and click/tap animations."

## Done

- **Placement** (settles open point 10, until now a GUESS). The two buttons are the first row from the recall button, the newest notification after them: next to The Timepiece on the top and bottom edges, level with the recall button on a side edge. Their place depends on The Timepiece and recall's zoom only (`recallGeometry` in the core): the list's length, its scroll and an expanded row never move or cover them. Rows end at the band's near edge, always; a row scrolled half behind it comes out whole when it expands. The beads that arrive keep their places.
- **"N more"** is at the far end, where the list goes on (integration's choice).
- **Aimed** (mouse, pen, keyboard): the accent's tint and a thicker edge, as the controls' Back and More, in the theme's aimFill and aimDrain.
- **Pressed** (mouse, touch, pen, Enter, Space): the dip and the flash (selectFlash), at once for a finger. It acts as it is let go; sliding off first cancels. The input area is the button's own place, not its shrinking drawing. The flash is stronger than Back's (0.7 of the flash color, not 0.45; approved with the pictures): a middling fill under text is hard to read. The label is whichever of the theme's two reads better on the fill at that moment.
- **Do not disturb** is filled with the theme's `accentFill` while on and turns over like a flip slice (`flip`), also when it is changed elsewhere. Aimed while on, only its edge and size change, as a flip slice is only outlined.
- **Clear all:** everything is cleared, recall is closed and the pointer and keys are let go at once. The press still shows, then the rows fold into their beads and go to the recall button one after the other, the newest last (as the watch's recall, motion guesses). All of them go by one clock, so they do not jump where frames come late. With nothing to clear it is dimmed, and a click on it does nothing.
- **Sounds:** the theme's `select`, `flip` and `flipOff`, at the notifications' volume. A change from elsewhere makes none here.
- **Reduced motion** (effects speed Off): only the colors change, and the list closes at once.
- **Keyboard:** Tab, or an arrow toward the recall button from the newest row, goes to the buttons, Clear all first; see `docs/accessibility.md`.
- **Beside a capsule clock** (The Timepiece's wide digital clock, lying or standing): beads and pills take their sizes from the clock's thickness, not its height. Everything else goes by its center and edges, which hold for a capsule; the countdown is round our own bead.
- **Fixed on the way:** with The Timepiece a bead in the bottom corner of a side edge, the list grew down, off the screen (the bead is clock and recall button in one, so neither was above the other). It grows toward the farther end now.

## Tests

- Core `theButtonsComeFirstInRecall` and center `theButtonsStandStill`: the ten placements, with no, few and many rows, while rows come and go and the list scrolls. Center `clearedRowsLeaveForTheButton`.
- Core `fromABeadOnASideEdgeTheListGrowsIntoTheScreen` and center `besideACapsuleClock`: capsules given by hand. With The Timepiece's own (its unfinished branch `feat/face-beads`, face `wide-digital`, `TICKTOCK_TEST_FACE`) the cases `lifecycle`, `bead`, `follow`, `followbead` and `recallbuttons` pass.
- `renderer.recallbutton`: every state by mouse, touch, pen and keys, sliding off, the turn, dimmed, reduced motion.
- e2e `recallbuttons`: the ten placements with The Timepiece, with 0, 3 and 20 rows, the buttons at the same pixel each time; mouse, finger and keys; scrolled with an expanded row; clearing.
- Dell (dell-slot, nested KWin, The Timepiece with #161): 43 of 43 tests, 34 of them e2e, no coredumps.

## Open points

- Approved with the pictures: a row takes 280 ms to leave, with at most 240 ms between the first and the last. No study times the desktop's Clear all.
- A controller: nothing sends its events in release 1, and the input matrix has no list rows for one. The buttons take the focus, so it needs only those rows (motion guesses: X clears all).
- Seen on the way, older than this: opening recall while nothing is on screen logs a binding loop for `wantsKeyboard` (showing the surface sets its size, which lays the list out again). The value is right.

## Interface needs

- None now. For release 2, tick-tock-input: list rows for a controller.
