# Call buttons and warnings draw Ember's glyphs (2026-12-18, branch `feat/icon-picks`)

The maintainer's choice from the icon audit's contact sheet.

- **Incoming calls:** Answer is a handset, Decline one laid down, Mute a struck bell, in white on their colors (were ✓, ✕ and a drawn speaker). Without the glyphs, ✓ and ✕ stay.
- **A warning's bead** draws a line triangle in white: Breeze's orange sign vanished on the disc, which takes the icon's color.
- **Tests:** e2e `kinds` (both call glyphs are drawn) and `icon` (the warning is white). The glyph checks run where Ember's icons are found; the whole shell's build now gives them to the tests, which notifications#89's check needed too.

## Interface needs

tick-tock-themes' `feat/icon-picks` first.
