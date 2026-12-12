# Artbook walk: notifications (plan task 7.5)

2026-12-04, closed out 2026-12-06 against main (marks: matches / fixed / decided / still differs). Plates `nt-*` (desktop) and the motion brief, motion guesses and shell settings list, in Ember. Renders: the end-to-end snapshots on the Dell, native, in nested headless KWin. Sizes come from the plates' generator (1920 px screen, clock 84 px; The Timepiece's clock here is 44 px).

## Plates

| Plate | Matches | Differs, and what happens to it |
|---|---|---|
| nt-anatomy | Bead: dark ring, disc in the app's color (60 of 74), amber arc on the ring; pill beside it with a 6 px gap; title, one line, time | Fixed here: ring structure, gap. Sizes as the bird's-eye plate "Desktop: every part in its place", in proportion to The Timepiece's clock (84 px bead and 420 × 76 pill beside an 84 px clock), 1.3 times as wide expanded. App icons are the apps' own, not line glyphs (rule 6.1). Pill and ring hairlines look brighter than the plate's 14 % white (themes) |
| nt-expanded | Full message, preview, up to three quick replies, first one filled amber; dashed paused arc; "App · now" | Fixed here: filled first reply, dashed arc, app name. No file-name caption on the preview. Grows away from the screen edge, not always down (maintainer, 2026-11-30), with the first line staying on the bead's row |
| nt-variants | Reminder's time in amber; call: round Decline and Answer; group: "App · N new" over the senders, count badge | Fixed here: all three. Download keeps the amber countdown and fills the bead like glass (rule 6.8); the plate draws a blue progress ring (plate older than the rule). Call button colors are the plate's, as placeholders (themes) |
| nt-lifecycle | Arrive with a full arc, run down, fold, dock; count on the recall button | Fixed here: the slide-in on arrival and the fade on reaching the button |
| nt-recall | Beads over the recall button, pills away from the clock, newest nearest, Clear all and Do not disturb side by side | Fixed here: the two buttons sit together. "N more" appears between them when the list goes on (maintainer, 2026-12-01) |
| nt-recall-side | Along the side edge toward the clock, growing away from it | Matches (e2e `edges`, all ten placements) |
| nt-pie | Fan on the pill's top edge, hub names the sender, Snooze's four times, arc paused | Fixed here: slices name the artbook glyphs (`tt-copy`, `tt-settings`, `tt-open`, `tt-reply`, `tt-mute`, `tt-close`, from tick-tock-themes#60); Snooze is a word, as on the plate. App actions has no artbook glyph (told themes). The plate draws a full ring below the pill; rule 6.5 says a fan on top of the pill, which is what is built (the written rule wins). Dismiss is destructive (maintainer, 2026-12-05): a pull past the rim, tinted as a pull slice is. Hub's second line has no "App · now" |
| nt-history | One slice per app, total in the hub, an app's notifications in a ring | Fixed here: slices carry the app's icon. A fan from the recall button: the plate shows a full pie, but rule 1.6 (a pie too close to a screen edge opens as an edge fan) wins. Each slice carries its count as a badge (tick-tock-pie-engine#54). Hub says "N notifications / History", the plate "N new" |
| nt-phone, nt-tv, nt-xr, nt-watch | not walked | Release 1 is desktop only |

## Motion

| Motion | Study / ruling | Built |
|---|---|---|
| Arrive | "Slides in under The Timepiece with a full arc"; no timing | Slide and fade, 280 ms shown, ease-out. Fixed here. GUESS |
| Pill unfold on hover | Growing on aim (settings list); no timing | Height 160 ms × speed |
| Countdown arc | Runs down clockwise; pauses on hover, aim or open pie | Matches; dashed while paused (fixed here) |
| Fold | Pill folds into the bead; no timing | Width 320 ms ease-in |
| Dock | Bead travels to the recall button | 320 ms in-out, shrinking to half |
| Fade at the button | 320 ms shown (motion brief), on reaching it | Fixed here: after the travel, not during it |
| Call pulse | Once every 500 ms authored (guess) | 1 s shown |
| Download | Same timer; the bead fills like glass | Matches; the level steps, no easing |
| Recall coming back | Beads and pills come back from the button; no desktop timing | Out of the button, 320 ms. Fixed here. GUESS |
| Pie open, close, aim | The pie engine's | Not ours |

Not checked by eye: the motions themselves (snapshots are stills, and the tests run with motion off). One motion-on run showed no QML errors.

## Routed

- **themes:** hairline brightness of the pill and ring; call button colors; a glyph for App actions (it still names `application-menu`).
- **pie engine:** nothing left (count badges are in, tick-tock-pie-engine#54).

## Decided

The maintainer's rule for the walk (2026-12-04): a written rule wins over a plate; where no rule speaks, the plate counts. So the notification pie and the history pie are fans (rules 6.5 and 1.6), and the pill takes the plates' size.

## Close-out (7.5, 2026-12-06)

D = Decisions-answered-2026-12-01.md.

| Plate | Item | Mark |
|---|---|---|
| nt-anatomy | Sizes beside the clock | **fixed**: sized from The Timepiece's clock, bigger on large screens (PRs 40, 41; maintainer, 2026-12-04, D "Desktop vs plate") |
| nt-anatomy | App icons are the apps' own, not line glyphs | **decided**: rule 6.1 wins (D "Plates vs written rules") |
| nt-anatomy | Hairlines brighter than 14 % white | **still differs**: a themes token (routed to themes); not ours to set |
| nt-expanded | No file-name caption on the preview | **still differs**: libnotificationmanager gives the image, not a file name, and no rule asks for one; small, left until the maintainer wants it |
| nt-variants | Download: glass fill, not a blue ring | **decided**: rule 6.8 wins over the older plate (D "Plates vs written rules") |
| nt-variants | Call button colors | **still differs**: placeholders until themes has call colors (routed) |
| nt-pie | Fan on the pill, not a full ring | **decided**: rule 6.5 (D "Plates vs written rules": the notification pie stays a fan) |
| nt-pie | Dismiss | **decided**: destructive, a pull past the rim (D, 2026-12-04, "Dismiss"); built |
| nt-pie | Hub second line | **decided**: D "Conflicts checked" (1): only with a description |
| nt-pie | App actions has no artbook glyph | **still differs**: still names `application-menu`; routed to themes |
| nt-history | Fan from the recall button, not a full pie | **decided**: rule 1.6 |
| nt-history | Hub says "N notifications / History", plate "N new" | **decided**: D "Conflicts checked" (1) (no plate-style hub line); the count is on the hub's first line |

Since the first walk: recall zoom (D "Conflicts checked" (3)), anti-aliasing (D 2026-12-05), expansions always on top (D "Notification pill expansion") and crash restart are all in. Not checked by eye: motions; the Timepiece-sized pills beside a Timepiece with timepiece#89 (hand check).

## Second pass (7.5, 2026-12-11)

The rows the 2026-12-06 audit touched, re-checked on main 128f920 against the Dell's live build: the e2e checks and its snapshots (`arrive`, `expanded`, `kinds`, `pie`), nested headless KWin.

| Plate | Item | Mark |
|---|---|---|
| nt-anatomy | Pill: title, one line, time; the text inside the pill as drawn; a long app name elided in the middle | **fixed** (#52). Collapsed, one line; nothing past the rounded ends (snapshot `arrive`) |
| nt-lifecycle | Fold: the pill folds into the bead | **fixed** (#52: NT-06): the pill is seen drawn and narrowing into the bead (e2e `fold`, at ten times the motion: 420 px down to 23 px, then gone) |
| nt-variants | Call | **fixed** (#52): no countdown and no time; Answer and Decline keep their room expanded (e2e `kinds`) |
| nt-variants | Group | **fixed** (#52, #55: NT-31): "Sam, Priya and Ben", then "and N others"; expanded, it lists its members (e2e `kinds`) |
| nt-variants | Download | **fixed** (#58: NT-22): its percent where the time usually is (snapshot `kinds`, 60 %); the glass fill stays (rule 6.8) |
| nt-variants | Reminder | **fixed** (#52): a time of day, never "now"; the event time is still an open point (no standard carries it) |
| nt-pie | Dismiss | **matches** (decided: D, 2026-12-04, "Dismiss"): a click only aims it, a pull past the rim dismisses (e2e `pie`); drawn tinted at the fan's far end (snapshot `pie`) |
| nt-pie | App actions glyph | **still differs**: still names `application-menu` (routed to themes) |
| nt-history | What cannot open | **fixed** (#57: NT-26): dimmed |

Not checked by eye, as before: the motions themselves.
