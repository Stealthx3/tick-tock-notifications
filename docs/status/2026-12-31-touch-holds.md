# A pill's press and hold is the shared one (2026-12-31, branch `feat/touch-holds`)

A notification's pie opens by a right-click or a press and hold on its pill (rule 6.5). The hold had its own 500 ms in two places; a mouse could move any distance meanwhile, and a finger that moved by 5 px opened no pie at all. It is now the gesture vocabulary's (tick-tock-shell `docs/design/gesture-vocabulary.md`): 500 ms within 12 px, for a finger, a pen and the mouse's button alike.

- **`HoldArea.qml`:** a MouseArea that gives one result for a press, `tapped` or `held`, or neither. The events' own times decide, so a busy computer neither turns a quick tap into a hold nor loses a hold whose lift came before the timer. A second finger (`Fingers.qml`) or a lost touch gives neither. The same two files are in tick-tock-windows, tick-tock-home-search and tick-tock-shell.
- **The numbers** are `NotificationLayer`'s `pressHoldMs` and `pressHoldDistance`, from tick-tock-input's `GestureValues`; with an input module from before matrix format 16, the same numbers of its own.
- **The stroke** (hold, slide, lift) is the same from the whole pill. Before, a press held on an expanded pill below its first line opened the pie, but its movement and its lift did not reach the pie.
- **A second finger, or a lost touch, during the stroke:** the pie stays open and nothing is chosen, by either finger. Before, a second finger could choose from the pie, and the first one's lift still chose.
- **With the mouse:** a press that has moved more than 12 px opens no pie. The time is the same 500 ms. Clicks, the right-click and the keys are as they were.
- **Test:** e2e `touchhold`; `ticktock-fake-input` has a second finger (`touch2`, `lift2`). `holdpick` is the mouse's.

Open points: a press that moved more than 12 px and is let go on the pill still opens the notification, as in any MouseArea; the vocabulary does not say. The server hears only of fingers on its own pills: one on another window does not end a press here. The two files could live in tick-tock-input instead of in four repositories.

Interface needs: tick-tock-input with `GestureValues` (matrix format 16) for the values to follow it. Not needed to build or to pass the tests.
