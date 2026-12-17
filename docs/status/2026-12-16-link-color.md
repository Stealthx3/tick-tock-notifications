## Links in a body in the theme's link color: in review (branch `link-color`)

Round 32: links in a notification's body were dark blue on the dark pill and hard to read. The blue was Qt's: `Text.linkColor` is `#0000ff` unless set, and it does not follow the palette. The body now sets `linkColor: themePalette.link`, the theme's text-link color (tick-tock-themes, branch `link-color`: Ember's accent `#ffb23f`). That PR merges first. Before it, `themePalette.link` was the accent at 60 %, 4.4:1 on the pill.

- Measured in the pill (e2e `links`, Arch image): before, `#0000ff` at 2.20:1 against the pill; after, `#ffb23f` at 10.51:1. The link stays underlined: a 113 px run under "receipt for order 1024".
- Test: the new e2e case `links` sends a body with a link, expands the pill and reads the snapshot (`tests/e2e/linkcheck.py`). It checks at least 4.5:1 against the pill, the worse of a black and a white desktop under it. It also checks an underline of at least 12 px or 3:1 against the text. The body's text has the objectName `body`.
- Open points: links in the body are drawn but not clickable (no `onLinkActivated`). Interface needs: none.
