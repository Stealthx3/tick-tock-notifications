# A line icon on a bead is white (2026-12-18, branch `fix/icon-audit`)

Found by the icon audit, in the running shell.

## Done

- A notification whose icon is one of Ember's glyphs (`call-start`) drew it black on the app's color, because the glyph's file is black and the bead gave it no color. Ember's app glyphs took the window text color there, so they were dark in a light color scheme. Line icons are now white, like the letter for an app without an icon. Icons in full color are unchanged.

## Checked

- e2e `icon`: white pixels in the icon's place for `call-start` (`edgecheck.py`, new mode `ink`).

## Open points

- A warning (`dialog-warning`) is orange on an orange bead, since the bead takes the icon's color (rule 6.1): only its "!" shows. A line drawing of it is on the icon audit's contact sheet.
- Answer and Decline are the characters ✓ and ✕: handsets are on the same sheet.

## Interface needs

- None.
