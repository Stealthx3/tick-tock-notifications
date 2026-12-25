# A pie opened again right away keeps the keyboard (history-focus)

Status: open, waiting for the integration session's review.

## What happened

Round 44's pins (tick-tock-shell#156) failed `e2e.history` once on Ubuntu 26.04: the history pie, opened a second time, was mapped and wanted the keyboard, but had none for 5 s, and Esc did nothing. Seen before on Ubuntu runners (shell#106, shell#118), never reproduced elsewhere.

## Cause

Not #92 (the trace shows the same Wayland surface used again; none of #92's ways of making it again ran). It is a race in how Qt keeps keyboard focus, and users could meet it too: a pie opened right after one closed, on a busy machine, opens without the keyboard (Esc and typed keys go nowhere; the pointer still works).

- When the surface is hidden, Qt keeps the hidden window as its focus window, and keeps its Wayland surface.
- Normally KWin's `wl_keyboard.leave` for the hidden surface comes at once. On a busy runner it came only after the surface had been shown again. Qt then handled the leave (focus to none, decided against its stale focus window, and queued) and right after it the `enter` for the new pie (focus to the pie, compared with the focus window, which the queued change had not reached yet, so nothing was sent). The queued "none" won: no keyboard.
- **Reproduced** in the Ubuntu 26.04 image by holding KWin (SIGSTOP) while the history pie closes (The Timepiece's fan opens: one pie at a time) and opens again: the trace shows `leave`, `sync done`, `enter`, `sync done` in a row and the pie without the keyboard. With the unchanged code, two of three runs of five rounds lost it.

## Fixed

A surface that had the keyboard since it was last shown is also destroyed when it is hidden (`hideIfUnwanted`). Destroying the window clears Qt's focus window at once, the late leave goes to the old surface, and the next show makes a new one. Only after a pie (or a pill that took the keyboard); a surface that never had the keyboard is hidden as before.

## Tests

- New e2e `reopen`: the forced order above, eight rounds; each time the pie opens again, has the keyboard a second later and closes on Esc. The server runs with the Wayland trace on (as in `history`): it slows the client enough that the race shows reliably.
- The whole notifications suite (54 tests) passes in the same build.
- Looped in the Ubuntu 26.04 image (`localhost/tt-trayrules:u2604`, whole-shell build at main with this branch as the notifications source): `reopen` 24 runs (192 forced reopens), all pass, three loops at once; `history`, `onepie`, `pie` and `replykeys` 30 runs each with one CPU per container, all pass. Unchanged code, same image: `reopen` failed two runs of three.
