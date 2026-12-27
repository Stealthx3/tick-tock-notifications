# e2e `speed` and `transfers`: Plasma's keys, as the settings fold left them (2026-12-26, branch `fix/e2e-plasma-speed`)

Both cases failed in tick-tock-shell's round 46 build (tick-tock-shell#164) on Arch, Ubuntu 26.04 and Ubuntu 26.10. This component's own CI does not run the e2e cases: they need the themes, input, controls and pie engine QML modules, so they run only in the whole shell. The product reads both settings as intended. Only the tests change.

## Causes

- **`speed`:** `off-when-changed` and `own-keys-gone-follow-again` read `double 2`, but the test expected `double 0`.
  - Since tick-tock-themes#200, each `ThemeSettings` that is created copies `[Animation] AllEffects` once into kdeglobals `[KDE] AnimationDurationFactor`, then sets `MovedToPlasma=true`. This host and The Timepiece load tick-tock-themes, so the copy runs at their start.
  - The case starts with `AllEffects=slower`. A probe right after the first check found kdeglobals `AnimationDurationFactor=2`, and `MovedToPlasma=true` in ticktockrc.
  - Plasma's key wins from then on, so the later `AllEffects=off` did nothing.
  - This is the same break that context-pies#162 and windows#76 fixed.
- **`transfers`:** every "no frames" check (`no-frames-with-animations-off`, `-while-paused`, `-when-full`, `-once-it-ended`) counted 20 frames a second, and `its-wave` read `+++00`.
  - The case relied on `[Notifications] HideDelay=never` meaning "no countdown". Since #98, the hide delay for every app is Plasma's PopupTimeout.
  - The one-time copy writes an old Until dismissed as Plasma's longest timeout, 2 min. The host logged `hide delay 120000 ms`, and plasmanotifyrc held `PopupTimeout=120000`.
  - So each transfer's bead had a countdown ring running at 20 frames a second. Until dismissed now exists only as a per-app hide delay (`lifecycle.h`).

## Change (tests only, `tests/e2e/session.sh`)

- A `plasma_speed` helper writes and announces Plasma's key, as Plasma's Animations page does. `--delete` stands for 1x, as Plasma stores it.
- **`speed`:**
  - The start is unchanged. `AllEffects=slower` reads 2 either way: read directly, or copied first.
  - The change to off and the 0.5 step now go through Plasma's key. `never-written` checks that the AllEffects left in the file is untouched.
  - A new last check, `all-effects-before-the-move`, writes AllEffects with no marker and no Plasma key, and expects 2. That is the right value whether or not tick-tock-themes copies it meanwhile.
- **`transfers`:**
  - The apps the case plays (`org.kde.dolphin`, `org.kde.ark` and `org.kde.kdeconnect.daemon`) get a per-app `HideDelay=never`, in place of the general one.
  - Animations off goes through Plasma's key, so the water's check no longer depends on whether tick-tock-themes copied AllEffects. In the run before the change this check did not fail for that reason: it failed only because of the ring.
  - The countdown-ring part at the end still rewrites ticktockrc without the per-app keys, so its ring runs as before.

## Runs

- Whole-shell build: tick-tock-shell round 46 (`chore/round-46-pins`), every component at its round-46 pin. It ran in podman on the Ubuntu 26.10 dev image with `-DTICKTOCK_LOCAL_SOURCES`, `-DBUILD_TESTING=ON`, `-DTICKTOCK_BUILD_HOST=ON`, built with `-j2`.
  - Before the change: both cases fail exactly as reported.
  - With this `session.sh`: both pass, then pass three more times in a row (`ctest --repeat until-fail:3`).
- Standalone build: Arch, the CI's with-plasma job, with the pie engine's core installed. 10 of 10 pass. The e2e cases are skipped there, as in CI.

Open points: none. Interface needs: none.
