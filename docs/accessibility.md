# Accessibility (plan task 7.1)

The notification pie is covered by the pie engine's survey (`docs/accessibility.md` there). This file covers the surfaces that are not a pie.

| Item | Role | Name | Description |
|---|---|---|---|
| A notification (pill and bead as one) | static text | "App: title" (several from one app: "App, N new: title") | the text (or full message), then the time (a download: its percent, as the pill shows it) |
| An expanded group's member (opens it) | button | "sender: line" | |
| The bead, the count badge, the glyphs inside buttons | ignored | | decorative |
| Quick replies, Answer and Decline | button | the action's label | |
| Inline reply field | editable text | Reply | |
| Recall: Clear all | button | Clear all | disabled while there is nothing to clear |
| Recall: Do not disturb | button, checkable | Do not disturb | checked while on |
| Recall: "N more" | static text | "N older" | |

Hidden items (the reply field, the recall buttons while recall is closed) are ignored, not exposed. A docking notification is ignored.

**Announcements.** A notification arriving says "App: title" politely (`Accessible.announce`, Polite). A fold, a dock and a fade say nothing. Opening recall brings no announcement; its items are reachable in the tree.

**Check.** The e2e case `a11y` (`tests/e2e/atspi-notifications.py`): a notification arrives (announcement heard, pill named and described), recall opens (the two buttons have role and name, Do not disturb is checkable); then, walking the tree as it is, an expanded group's members are buttons named "sender: line" and a download's description holds its percent (added 2026-12-11 for what came after 12-06). It needs python-gobject and at-spi2-core; without them it reports "not walked".

**Keyboard.** Open, recall has the keys: the arrows, Page, Home and End scroll the list and Esc closes it. Tab, or an arrow toward the recall button from the newest row, goes to the buttons, Clear all first, then Do not disturb; Tab again, or an arrow toward the list, goes back to it. Left and Right go between the two. Enter or Space presses the one that is aimed, as it is let go. The pie's keyboard path is the engine's. The inline reply field takes focus when it opens.
