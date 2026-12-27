# e2e `screensoff`: ask KWin again when a DPMS request did not take (2026-12-27, branch `fix/e2e-screensoff-ask-again`)

`e2e.screensoff` failed once in tick-tock-shell's round 46 CI, on Ubuntu 26.10 (pins 479b51d, attempt 2). Arch and Ubuntu 26.04 passed:

```
check both-off FAIL want 'Virtual-0=off Virtual-1=off' got 'Virtual-0=on Virtual-1=on'
info the server heard: Virtual-0=on Virtual-1=on
check down-when-the-screens-go-off FAIL want 'boolean false' got 'boolean true'
check not-up-while-off FAIL want 'boolean false' got 'boolean true'
```

Every later DPMS step in that run passed: `off-again`, `both-on`, `its-screen-off` and `all-on-again`.

## What happened

- **KWin never turned the screens off.** The server logs every mode change KWin reports (`screens: …`). In that run its first such line came only at `off-again`, after the output was turned back on, so it heard no change at all for the first request.
- **The product behaved correctly.** The server kept its surface up for screens that were on.
- **How KWin turns screens off.** It does not do so at once (KWin 6.7, `Workspace::requestDpmsState`): it fades them first, for its kscreen effect's 250 ms, with a DPMS input filter installed. Input in that time turns them back on before any output changes.
- **What the probes showed.** In the 26.10 image, under load (4 CPUs, `-j2` build beside it):
  - kscreen-doctor's request on its own: KWin says off, and the server heard 2 changes.
  - A fake pointer move right after the request: KWin says on, and the server heard **0** changes. This is exactly what the CI run shows.
  - The same move 0.6 s later: KWin says on, but the server heard 4 changes (off, then on again). So a wake after the screens were off would have shown in the log.
- **What kept them on in CI is not known.** Nothing in the case sends input at that point. As far as libkscreen's source shows, kscreen-doctor's request is sent before it quits, so a lost request is unlikely but not ruled out.
- **Not reproduced.** 25 runs of the case and a 30-request loop at the same point, all under load, took every time. The CI log does not keep `kscreen.log`.
- **"Too early" does not fit.** The request comes after the app's surface has been up for a second or more, and the loop's first request at that point always took.

## Change (tests only, `tests/e2e/session.sh`)

- `dpmsto` gives KWin its 5 s per request as before. If KWin still reports the old modes after that, it asks again, at most twice.
- Each repeat writes an info line with what KWin and the server reported at that moment, so a run where it happened says so.
- Every check is unchanged. The server's checks (`down-when-the-screens-go-off`, `not-up-while-off` and the rest) still run only once KWin says the screens are off. `both-off` still fails if KWin never says so.

## Runs

- Whole-shell build of round 46: tick-tock-shell 479b51d, with notifications at the #101 merge (82fb3b6). It ran in podman on the Ubuntu 26.10 dev image, limited to 4 CPUs, with a `-j2` build loop and two busy loops beside it.
  - With input injected right after the first request, the old script fails with exactly CI's three checks, and every later check passes.
  - With the same injection, this script writes one "asked again" line and passes.
  - Without injection, this script passed 10 of 10 runs in a row.

Open points: what kept the screens on in CI is not known; the info line will show when it happens again. Interface needs: none.
