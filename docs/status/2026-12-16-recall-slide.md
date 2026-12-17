# The open list makes room, and a replaced notification's text fades in (recall-slide)

Status: open, waiting for the integration session's review. On top of `transfer-beads`.

Approved by the maintainer on 2026-12-16 (motion studies "A notification arrives while the list is open", the variant "slide", and "A notification changes its text").

## Done

- **A newcomer in the open recall list:** the rows slide one place to make room (280 ms at the default speed), and the new one enters as a pill does. Before, every row jumped, and the row under the pointer was suddenly another one. The row it pushes past the far edge is drawn until it is out of sight. A second newcomer on the way goes on from where the rows are.
- **What slides:** only what a newcomer pushes. `NotificationCenter` finds it by comparing the list with the one before, so the scroll, the zoom and The Timepiece's moves can't set it off. They move the rows at once, as before, and so does the gap of a row that goes.
- **An older one replaced by its app** goes to the newest place, as before, and now slides there.
- **A replaced notification:** its title, line and message come up from a quarter (180 ms), and the countdown ring fills from where it was, at most once a second. Only when the words did change, and only for a replacement: a job's changing file names don't fade.
- **Reduced motion** (effects speed Off): all at once, as before. Both follow their own speed settings (recall's, the notifications').

## Tests

- `renderer.center`: what counts as a push and what does not; a replacement that says something else.
- `e2e.recallslide` (new), at ten times the standard: every row's way as drawn, in and out at both edges; the scroll and a closed gap at once; the fade, one a second, and the ring.
- Dell, whole run: 47 of 47, 36 of them end to end.

## Open

- The color of a link in a notification's text is Qt's own dark blue: `bodyLabel` in `BeadPill.qml` sets no `linkColor`. It waits for a color readable on the pill from tick-tock-themes (`ThemePalette.link` is there already).
- A dismissed row's gap still closes at once: not in the approved study. Decided 2026-12-17 (it slides): `2026-12-17-gap-slide.md`.
- The animations thread measures the cost on the Dell.
