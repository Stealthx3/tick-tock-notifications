# The end-to-end pulls reach a notch 150 px out (2026-12-20, branch `fix/pull-tests-150`)

tick-tock-controls moves the pull's notch from 110 to 150 px at zoom 1 (tick-tock-controls#111, `feat/pull-later-snap`). The tests' pulls went just far enough for 110, so they go further out now. They pass the old notch too, so this can go in first.

Open points: run with the new notch in the shell's combined build, at the next pins. Interface needs: none.
