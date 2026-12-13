# Stuck notification, surfaces per output, quieter settings log (pill-bead-presence)

Status: open, waiting for the integration session's review.

## The stuck notification (workstation, 2026-12-13 00:55)

- **Cause.** The notification was most likely #22, Plasma's "Widget Removed", which arrived at 00:55:30 while Do not disturb was on and The Timepiece was placed (drawn as pills; it became a bead 3 s later). Plasma sends it as never to expire (timeout 0, with Undo). The lifecycle let every never-expiring notification through Do not disturb, so it showed as a pill with no countdown and stayed. Our documented rule (status.md, item 11) was already "calls and critical ones still show, as in Plasma"; the code was wider than the rule.
- **Fix.** Only calls and critical urgency show in Do not disturb. A notification that only asks never to expire goes to recall with the rest. The source passes `critical` apart from `persistent`; outside Do not disturb, nothing changes (never-expiring ones still keep no countdown).
- **Checked first, and not the cause.** Pills while The Timepiece is a bead, after the bead opened and folded again, with the pointer resting on the bead, and Do not disturb switched on and off while one showed: on the Dell (nested KWin, the Timepiece from round 26, a maximized window forcing the bead), all ran down and docked in the hide delay. No change of screen was logged on the workstation, so the pill was not following a Timepiece across outputs.
- **Tests.** Unit: `doNotDisturbAndMute` (lifecycle) and `muteAndDoNotDisturb` (center) cover a never-expiring one being quiet and a critical one still showing. e2e: the `dnd` case checks both with real Notify calls; the new `bead` case (with `notifications-test-window`, a maximized window) checks pills dock while a bead, with the pointer on it, while open and after it opened.

## Surfaces per output (audit from the integration session)

- **Before.** The surface followed The Timepiece's screen by hide, `setScreen`, show: the same `wl_surface` shown again on the other output. KWin sends a reused surface no new fractional scale, so pills that moved from the 1.25 output to a 1.0 one would draw at 1.25 there and be scaled down unevenly (the mechanism tick-tock-home-search#103 found).
- **Fix** (`followScreen`). On a change of output: hide, `QWindow::destroy`, `setScreen` with the screen's geometry (Qt picks a new surface's output from it), and `LayerShellQt::Window::setScreen` on LayerShellQt 6.6 and later; then show. The pill, the beads, recall and the history pie are one surface, so all of them follow together.
- **Log and test hook.** The host logs the ratio and output whenever they change ("screen: drawing at 1.25 on DP-2 (screen scale 2)"); the D-Bus test property `Scale` reads "1.25 DP-2".
- **e2e** `scales`: two virtual outputs set with kscreen-doctor as on the workstation (1.0 at 0,72; 1.25 beside it), the surface following to each in turn with a pill shown: 1, 1.25, 1, 1.25. It reports "case not run" where kscreen-doctor is missing. A control build without the new surface fails on the third step.

## Settings log

- ticktockrc is the whole shell's file, and every component's write rereads it here: the host logged "settings: hide delay …" up to 28 times a second. It is now logged only when what it says changes.

## Open points

- Hand check on the workstation: turn Do not disturb on, remove a desktop widget (its "Widget Removed" goes to recall, not a pill); pills on DP-2 at 1.25 draw evenly after The Timepiece moves screens.
- The bead keeps the pills at the last recall button's place (LW-10), which may be far from the bead itself; unchanged here.

## Interface needs

None. `Scale` is a test-only D-Bus property.
