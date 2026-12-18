# The notification pie draws the artbook's glyphs (2026-12-18, branch `feat/artbook-glyphs`)

Artbook edition 5.17's icon set draws App actions (p. 18) and Snooze (p. 19, a timer); tick-tock-themes now has App actions' glyph (its `docs/icons.md`).

- **App actions** is `tt-widgetactions` (was Breeze's `application-menu`).
- **Snooze** has the icon set's timer, `tt-timer` (it had no icon).
- Both in the pie and in its descriptor (`pies-notification.json`).
- **Test:** `menus` `theDescriptorMatchesThePie`: the descriptor's icons are the pie's, and every one is a `tt-` glyph.

## Interface needs

tick-tock-themes' artbook glyphs pull request first (App actions' glyph changes shape there).
