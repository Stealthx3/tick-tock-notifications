# Exit check (plan task 7.6), 2026-12-06, second pass 2026-12-11

"Done when" (plan section 5.7): apps send notifications unchanged, every kind matches its plate, and the hide delay comes from settings (3 s to 1 min or Until dismissed, per-app override, 5 s the default guess).

Second pass (after the 2026-12-06 audit and its fix pass): main at 128f920, built on the Dell against its live build (every component from main, 2026-12-11: pie engine, input, themes, controls and The Timepiece from `/usr`). Nested headless KWin, `ctest --no-tests=error`: 37 tests ran, 29 of them e2e, all pass. No core dumps and no DrKonqi.

| # | Check | Result | Proof |
|---|---|---|---|
| 1 | Apps send notifications unchanged (notify-send / D-Bus Notify, actions, hints, timeouts) | pass | e2e `lifecycle`, `quickreply`, `kinds` (notify-send or gdbus, no app change) |
| 2 | Actions and inline reply map onto quick replies | pass | e2e `quickreply`, `replykeys` |
| 3 | Progress jobs (org.kde.JobViewServer) show in a bead | pass | e2e `kinds` (job client: the bead fills, the pill shows 60%) |
| 4 | Reminder, download, call and group each match their plate | hand check | The e2e covers what the audit changed: a call has no countdown and no time, a group lists its members, a download shows its percent (`kinds`); a reminder shows a time of day (unit `reminderShowsATime`). The walk is in `docs/artbook-walk.md`. Steps: send one of each kind (notify-send with a time/hint, a file copy in Dolphin, a call from a test app, three from one app) and compare with plates nt-variants, nt-anatomy, nt-expanded |
| 5 | Hide delay from settings, 3 s to 1 min or Until dismissed | pass | e2e `lifecycle` (HideDelay=3), `speed`; unit `hideDelayRangeAndParsing` (clamping) |
| 6 | Per-app hide delay override | pass | unit `lifecycle` (per-app); not e2e |
| 7 | Default is 5 s (a guess) | pass | constant in core/lifecycle.h; the value is a placeholder until the maintainer decides |
| 8 | Settings reread when changed | pass | e2e `dnd`, `speed`; `unheard` (#66): with no watch at all, the file is reread as a notification arrives and with the 5 s poll, so a lost `kwriteconfig6 --notify` signal changes nothing |
| 9 | Recall: history, Clear all, Do not disturb, overflow, zoom | pass | e2e `lifecycle`, `overflow`, `recallzoom`, `dnd` (also the recall button and app inhibitions) |
| 10 | Pie for a notification / history pie, per-form layouts | pass | e2e `pie` (Dismiss pulled past the rim), `slices`, `holdpick`, `onepie` (now passes against the installed Timepiece), `history`, `formlayout` |
| 11 | Sizes follow The Timepiece's clock | pass | unit `sizesFollowTheClock`, e2e `edges` (all ten placements, with the installed Timepiece). Beside the real clock on the physical screen: row 15 |
| 12 | Crash recovery (7.2) | pass | e2e `crash`: back in 0.8 s, recall kept, a real notification shows afterwards; `crashloop`: the guard stops the fourth restart. Every intended crash runs with no core (#66): 5 checked, "No coredumps found" |
| 13 | Accessibility (7.1) | pass | e2e `a11y`: arrival announced politely, the pill named and described, the recall buttons; since 12-06 also the group's member buttons and a download's percent (this pass) |
| 14 | Recall history survives a restart | pass | e2e `crash` (`recall-kept`): the list is saved in the runtime directory as it changes and brought back after a crash. A logout ends it, as the runtime directory goes |
| 15 | Real screen: pill and bead edges smooth, nothing cut off at the screen edge, multi-monitor | hand check | Steps: on the Dell's own screen send a few notifications (`notify-send Tester Hello`), hover one, open recall from The Timepiece; look at the bead and pill edges and the screen edges; with a second monitor, move The Timepiece and send again. The `screens` e2e covers two virtual outputs, `arrive` and `kinds` check the anti-aliasing |
