# Exit check (plan task 7.6), 2026-12-06

"Done when" (plan section 5.7): apps send notifications unchanged, every kind matches its plate, and the hide delay comes from settings (3 s to 1 min or Until dismissed, per-app override, 5 s the default guess). Run on the Dell, nested KWin, all e2e cases green.

| # | Check | Result | Proof |
|---|---|---|---|
| 1 | Apps send notifications unchanged (notify-send / D-Bus Notify, actions, hints, timeouts) | pass | e2e `lifecycle`, `quickreply`, `kinds` (notify-send or gdbus, no app change) |
| 2 | Actions and inline reply map onto quick replies | pass | e2e `quickreply` |
| 3 | Progress jobs (org.kde.JobViewServer) show in a bead | pass | e2e `kinds` (job client) |
| 4 | Reminder, download, call and group each match their plate | hand check | Walk: `docs/artbook-walk.md` (what differs and why). Steps: send one of each kind (notify-send with a time/hint, a file copy in Dolphin, a call from a test app, three from one app) and compare with plates nt-variants, nt-anatomy, nt-expanded |
| 5 | Hide delay from settings, 3 s to 1 min or Until dismissed | pass | e2e `lifecycle` (HideDelay=3), `speed`; unit `hideDelayRangeAndParsing` (clamping) |
| 6 | Per-app hide delay override | pass | unit `lifecycle` (per-app); not e2e |
| 7 | Default is 5 s (a guess) | pass | constant in core/lifecycle.h; the value is a placeholder until the maintainer decides |
| 8 | Settings reread when changed | pass | e2e `dnd` (file watcher), `speed` |
| 9 | Recall: history, Clear all, Do not disturb, overflow, zoom | pass | e2e `lifecycle`, `overflow`, `recallzoom`, `dnd` |
| 10 | Pie for a notification / history pie, per-form layouts | pass | e2e `pie`, `onepie`, `history`, `formlayout` |
| 11 | Sizes follow The Timepiece's clock | pass | unit `sizesFollowTheClock`, e2e `edges` (with Timepiece #89 merged: hand check on the Dell) |
| 12 | Crash recovery (7.2) | pass | e2e `crash` |
| 13 | Accessibility (7.1) | pass | e2e `a11y` |
| 14 | Recall history survives a restart | not provable yet | Not persisted by design so far; needs a decision |
| 15 | Real screen: pill and bead edges smooth, nothing cut off at the screen edge, multi-monitor | hand check | Dell on the physical screen; `screens` e2e covers two virtual outputs |
