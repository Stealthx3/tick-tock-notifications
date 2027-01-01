# Child rings for a finger on a PC handheld (2026-12-31, branch `feat/handheld-rings`)

The notification pie was always opened as a node chain, whatever the input matrix said. The device matrix gives a handheld's touch screen child rings: App actions and Snooze now open as rings round the pie.

- **A finger held on a pill** opens the pie in the touch screen's mode, from tick-tock-input. The mouse, the pen and the keyboard open it as before.
- **The history pie** does not name its input. It opens as before, and the first finger on it turns its submenus to rings.
- **On a desktop,** and with a tick-tock-input that has no handheld rows, nothing changes.

**Tests:** `e2e.touchrings`, with the handheld's rows on: one stroke twice, and a tap in the ring. `e2e.touchhold` and `e2e.holdpick` are the desktop's.

**Open:** not tried on a real handheld.
