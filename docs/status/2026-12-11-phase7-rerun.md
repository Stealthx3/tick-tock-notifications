# Phase 7, second pass (2026-12-11, in review)

Re-run of 7.1, 7.2, 7.5 and 7.6 on main 128f920, after the audit's fix pass, built on the Dell against its live build (every component from main, 2026-12-11).

- **7.6, exit check** (`docs/exit-check.md`): `ctest --no-tests=error` ran 37 tests, 29 of them e2e, and all passed, `onepie` included now that the installed Timepiece is current. Rows 1 to 3 and 5 to 14 pass; row 14 (recall survives a restart) moves from "not provable yet" to pass (e2e `crash`). Rows 4 (kinds against their plates) and 15 (the physical screen) stay hand checks, with steps.
- **7.1, accessibility:** `a11y` passes (3 runs out of 3 with the additions below). Two items new since 12-06 had no way in for a screen reader:
  - an expanded group's members open their notification on a click, and are now buttons named "sender: line";
  - a download's description now ends in its percent, as the pill shows it.
  The `a11y` case walks both.
- **7.2, crash recovery:** `crash` brings the server back in 0.8 s with the recall list kept, and a notification shows afterwards; `crashloop`'s guard stops the fourth restart. 5 intended crashes, "No coredumps found", no DrKonqi.
- **7.5, artbook:** the rows the audit touched are marked in `docs/artbook-walk.md` ("Second pass"). All match or are fixed, except the App actions glyph (themes).

Next: the maintainer's hand checks (exit-check rows 4 and 15). Open points: the event time of a reminder (no standard carries it); the 5 s default hide delay is still a guess.
