# The recall list's buttons hover under a mouse that was there first (2026-12-25, branch `fix/hover-preexisting-pointer`)

Found while making the e2e session keep one fake input device (#94, `docs/status/2026-12-25-hold-pointer.md`): with the device there before the app started, `recallbuttons` failed in every run. Clear all was never aimed by the pointer, though a press on it worked and the pills still took hover. Reproduced here: 2 of 2 runs failed the same way (Ubuntu 26.04 image) with the holder moved before the app and the old button.

## Cause

Qt's Wayland platform registers a touchpad input device (device type TouchPad, pointer type Finger) for a seat that has a pointer, where the compositor offers pointer gestures, as KWin does. When the app starts with no pointer on the seat, Qt makes a generic "core pointer" mouse early and hover goes through it. When the pointer is already there as the app starts, the touchpad device is registered first, Qt makes no other mouse, and every mouse event and every hover comes with the touchpad device and pointer type Finger (seen in the e2e session: the hover reached the button from the device "touchpad", type TouchPad, pointer type Finger).

`RecallButton.qml`'s `HoverHandler` took every pointer type but Finger ("a finger does not hover"), so it ignored all of that mouse's hover. A real session always has its mouse before tick-tock-notifications starts, so for real users Clear all, Do not disturb and "N more" never lit up under the mouse or a touchpad. The keyboard's aim and the press still showed. The pills' `HoverHandler` has no filter, so they hovered.

A second difference showed once the hover came through: with the touchpad device as Qt's only mouse, Qt Quick updates no hover while the button holds the pointer, so a press slid off Clear all stayed aimed until the pointer moved after letting go. Under the old "core pointer" Qt's frame-by-frame hover went on during the press and hid this.

## Change

- **`RecallButton.qml`:** the hover handler leaves out touch screens by device type (`acceptedDevices: AllDevices & ~TouchScreen`) instead of fingers by pointer type. A finger on a touch screen still does not aim it; a mouse, a touchpad and a pen do. A press slid off the button no longer counts as hovered until the pointer moves again or comes back on it (`slidOff`). The look is the one already designed: only when the existing aim highlight shows changes.
- **Unit test:** `renderer.recallbutton-touchpad` builds `recallbutton_test.cpp` again with the mouse as a real Wayland session gives it: a TouchPad/Finger device registered before any mouse, so Qt delivers every mouse event with it. Against the old button it fails four cases (`mouse`, `onIsNotAimed`, `theLabelReadsThroughout`, `reducedMotionChangesColorsOnly`: never aimed). `slidingOffCancels` now also checks that the button is not aimed while held off it, nor lit again as it is let go (it failed in both builds without `slidOff`), and `mouse` that it stays aimed after a click. The `touch` case still checks that a finger leaves nothing aimed.
- **e2e:** `tests/e2e/session.sh` starts its one fake input device before the app and The Timepiece, as a real machine has its mouse, so `recallbuttons` guards this.

## Runs

The whole-shell build (tick-tock-shell main, each component at its main with this branch) in podman, in the Ubuntu 26.04 image (GTK themes off) and the Ubuntu 26.10 image. Two containers ran side by side.

- **Unit:** `renderer.recallbutton` and `renderer.recallbutton-touchpad` pass in both images.
- **`recallbuttons`:** 26.04: 9 of 9 runs (one held to two CPUs); 26.10: 7 of 7 (one held to two CPUs). Counted with the runs inside the whole suite below.
- **All 44 notifications e2e tests:** per image, 3 runs unlimited and 1 held to two CPUs, every run passing in both images.
- No fake-input process was left after the sessions.

## Other components

Searched at each component's main (pie-engine, input, themes, timepiece, home-search, context-pies, table, controls, windows, shell): no other hover or pointer handler leaves out the pointer type Finger or the touchpad device, so none goes blind the same way. The other `HoverHandler`s and `MouseArea` hovers take every device; tick-tock-shell's widget explorer takes `Mouse | TouchPad`; the Timepiece's and this project's touch-only handlers are meant for touch.

tick-tock-input's `PieInputArea::deviceOf` names a pointer by its device type, so in a real session the mouse comes in on the touchpad row. That project already notes that Qt reports some pointers as touchpads (its open point 6); this is why. Both rows have the same bindings, and a wheel without pixels scrolls by rows on either, so nothing a user sees changes. Left alone.

Open points: none. Interface needs: none.
