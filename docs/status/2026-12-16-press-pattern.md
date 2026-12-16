# Checks that went by a moment (press-pattern)

Status: open, waiting for the integration session's review. Tests only.

- e2e `recallbuttons`, `the-press-shows`: it took a press shown partway only, so one already shown in full failed (pins round 31, Ubuntu 26.04: "1.00 1.00 0.00"). Now anything above 0 passes.
- The same case, `tab-goes-on-to-the-list`: it wanted the highlight to have begun to fade. It goes by the button's state now, no longer aimed or focused.
- The other cases' patterns were read for the same: none. `turns-over-from-elsewhere` does look for a value partway, in twelve samples, on purpose: it shows that the button turns over and does not jump.
- e2e `second`, `bookkeeping-untouched`: failed once on the Dell, because the first server writes its own recall file 2 to 3 s after it starts, and that could fall between the two listings. The case waits for that file first.
