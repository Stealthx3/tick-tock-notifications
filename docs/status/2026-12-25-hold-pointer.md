# The e2e session keeps one fake input device (2026-12-25, branch `test/hold-pointer`)

tick-tock-table#141 and tick-tock-home-search#130 fixed two flakes with one cause: the nested KWin has no input device of its own. Each fake-input call adds a fake device (pointer, keyboard and touch) and removes it about 100 ms after its last event, so the seat gains and loses its pointer with every call. Qt then destroys and makes again its `wl_pointer` each time. It may drop an event it has not handed on yet (#141), and KWin sends the new pointer an old enter serial (#130).

- **Change (test only):** `tests/e2e/session.sh` starts one fake-input `sleep 600000` once the app is up and before any case sends input, as a computer keeps its mouse, and kills it when the session ends.
- **One check changed:** in `kinds`, after the click on the call's Answer the held pointer rested where the next pills come, and a pointer over a pill holds its arc: the Kettle notification never ran down (`expired-stays-docked` read `showing`, every run). The pointer now moves away from the pills after Answer.
- **Runs:** the whole-shell build (tick-tock-shell main, each component at its main with this branch), in the shell CI's Ubuntu 26.04 and 26.10 images, all 44 notifications e2e tests per run. Per image: 3 unlimited runs and 1 held to two CPUs. Unlimited: 3 of 3 in each image. Two CPUs: 26.10 1 of 1; 26.04 1 of 2. The failed run lost `reopen`'s first round (`round-1-keeps-the-keyboard`) while ten other e2e containers ran beside it. `reopen` alone on two CPUs in 26.04 then passed 8 of 8 runs with this change and 8 of 8 without it. No fake-input process was left after the sessions.
- **Users:** not affected; a real seat keeps its mouse.

## Seen on the way: no hover on the recall list's buttons when the pointer was there first

The holder first started before the app. Then `recallbuttons` failed in every run in both images (7 of 7), always the same two checks: Clear all is never aimed when the pointer moves onto it (`aimed-by-the-mouse` read `0.00 0.00 0.00`), and pressed, it shows pressed but not aimed. A press still works. Moving onto the button in 20 small steps, or in two moves inside it, or wiggling on it changed nothing. With the holder started after the app (this branch), `recallbuttons` passes in every run. Pills still take hover either way (`quickreply`, `kinds`).

A real session has its mouse before tick-tock-notifications starts, so users may meet this: Clear all and Do not disturb may never light up under the mouse. Not changed here (test-only branch); it wants a look on real hardware. Not checked there.

Open points: the recall buttons' hover above. Interface needs: none.
