# e2e: Plasma's speed key announced with gdbus (2026-12-26, branch `fix/e2e-plasma-speed-heard`)

After #100, `e2e.transfers` failed once in tick-tock-shell's round 46 CI, on Ubuntu 26.10 only (Arch and Ubuntu 26.04 passed):

```
check no-frames-with-animations-off FAIL want '0' got '31'
check flat-with-animations-off FAIL want 'download 0.60 flat *' got 'download 0.60 moving 3.568 shader 60%'
check moving-again ok ...
```

## Cause

The host never heard that animations were turned off. 31 frames a second is the water's full rate.

- **How the host hears it.** It follows kdeglobals only through KConfigWatcher, which waits for the `org.kde.kconfig.notify.ConfigChanged` signal. There is no file-watch fallback, unlike for ticktockrc.
- **Where the signal can go missing.** #100's `plasma_speed` sent that signal with `kwriteconfig6 --notify`. kwriteconfig6 can exit before its signal reaches the bus. tick-tock-table#99 saw the same with plasmashell.
- **Measured.** In the shell CI's Ubuntu 26.10 image, limited to 4 CPUs with a `-j2` build running, a session bus heard:
  - with `kwriteconfig6 --notify`: 299 of 300, then 996 of 1000 and 987 of 1000 announced changes;
  - with `gdbus emit` after the same writes: 300 of 300, 1000 of 1000 and 1000 of 1000.
- **Same failure on demand.** I wrote the key without any signal (`kwriteconfig6` without `--notify`) in the merged script. It fails with exactly CI's two checks (`got '31'`, `moving ... shader 60%`), and `moving-again` passes.
- **Not slow delivery.** When the signal arrives, the host has the new speed within milliseconds (6 ms measured under the same load).

The product follows Plasma's key the way Plasma's own components do, and Plasma's Animations page is a long-running process whose signal goes out. Only the test's writer lost it.

## Change (tests only, `tests/e2e/session.sh`)

- `plasma_speed` writes the key with `kwriteconfig6` alone and announces it with `gdbus emit`, as context-pies#162 does. gdbus returns only once the signal is sent. Both the `speed` and `transfers` cases use the helper.
- `transfers`:
  - After turning animations off, the case waits up to 3 s for the host's `MotionScale` to read 0.
  - A new check, `off-heard`, says so, so a lost signal is named, not reported as frames.
  - The frame and flat checks are unchanged. After the key is removed, the case waits for `MotionScale` 1.

## Runs

- Whole-shell build of round 46: tick-tock-shell `chore/round-46-pins` at 479b51d, every component at its pin, notifications at b3b3769. It ran in podman on the Ubuntu 26.10 dev image, in a container limited to 4 CPUs, with a `-j2` build of the pie engine running in a loop beside it.
  - The merged script passed 5 of 5 runs there (the loss is rare).
  - With the signal left out, it fails as in CI.
  - With this `session.sh`, `e2e.speed` and `e2e.transfers` pass 5 times in a row (`ctest --repeat until-fail:5`).

Open points:

- The other `kwriteconfig6 --notify` writes in `session.sh` (Plasma's Do not disturb in `migrate`) have the same small risk. They are not changed here.
- Whether the host should also watch kdeglobals as a file, as it does ticktockrc, is a product question. It is not needed for the tests.

Interface needs: none.
