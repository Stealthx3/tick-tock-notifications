# The water in a transfer's bead moves, and an upload drains (transfer-beads)

Status: open, waiting for the integration session's review.

Approved by the maintainer on 2026-12-16 (the study "Transfer beads": "Download as designed" and "Upload A"), without the shine: "no glass shine … Otherwise the download/upload bead A examples are perfect".

## Done

- **Download:** the glass fills from below with the app's color, and its surface moves gently, as in the motion study "A call and a download". The wave is a tenth of the radius high, and none below 1 % and above 99 %. One wave passes in 1.6 s.
- **Upload:** it starts full and drains as the file leaves, and the wave runs the other way. The percentage counts up in the pill and for a screen reader.
- **What is an upload:** a job from this computer to another one or a phone. libnotificationmanager gives the destination but no source; KIO's jobs state it as the first field of their description. Which programs say it, and what counts as away: `docs/transfers.md`. A job that does not say it is a download, as before.
- **How it is drawn:** one small shader per bead (`shaders/water.frag`), whose only moving part is a number. Nothing is built again for a frame. One clock in the layer steps every bead at once, 30 times a second whatever the screen's rate.
- **When it draws:** only while the job runs and its bead can be seen. No frames when it is paused, stopped, full or empty, folding or docked, hidden by recall, under another's expanded pill, behind a full-screen window or on a locked screen. KWin goes on asking for frames under a full-screen window, so that one comes from The Timepiece's `Presence`; without The Timepiece the water keeps moving there. A paused wave stands as it was.
- **Reduced motion** (effects speed Off): flat and still.
- **Without Qt Shader Tools** at build time, or with the software renderer: the old flat level, for both directions. Configuring warns. `ModuleInfo.shaders` says whether the shader is there.
- **Fixed on the way: beads behind a full-screen window.** The Timepiece has no footprint then, and the beads were placed off the screen by it. With room for only one, the others went to recall at once. They stay where they were now.
- **The history pie opened from nothing** (the integration session's finding from CI: `e2e.history`, Ubuntu 26.10, shell#118). There the pie was open and mapped and had no keyboard for 5 s, so Esc did not close it. Not reproduced: about 1,450 openings, on the Dell and in the Ubuntu 26.04 image, idle, loaded, on one core and without a graphics device. A trace showed one thing to put right: the window was shown before the pie opened, so KWin first heard of a window that takes no keys, and of the exclusive keyboard only as a change. Now it says so from its first commit. Whether that was the cause is not known; if it comes back, the case now logs what the server and KWin said to each other.

## What it costs

Measured on the Dell (its own graphics, nested KWin, 3440x1440 at scale 1.25, 120 Hz), two runs each, the job running all the time. Figures are per second.

| | Frames | Program, CPU | KWin, CPU | Program, graphics |
|---|---|---|---|---|
| Three beads, flat and still | 0 | 0 to 1 ms | 0 ms | 0 ms |
| For comparison: one bead's countdown, as it was before this | 20 | 22 to 23 ms | 14 ms | 50 ms |
| **One bead, water moving (30 steps a second)** | 30 | 19 to 21 ms | 18 to 22 ms | 73 to 74 ms |
| **Three beads** | 30 | 24 to 26 ms | 18 to 21 ms | 75 to 77 ms |
| Three beads, at 20 steps | 20 | 16 to 17 ms | 13 ms | 51 ms |
| One bead, at every frame of the screen | 120 | 90 to 93 ms | 72 to 75 ms | 234 to 256 ms |
| Three beads, at every frame | 120 | 113 to 118 ms | 72 to 78 ms | 215 to 257 ms |

- A frame costs about 2.5 ms of graphics time, as a countdown's frame does: the whole surface is drawn again for it. The water itself is hardly measurable (two more beads add about 1 ms a second). So what counts is how often, and at 30 steps the wave's surface goes up or down by less than a quarter of a pixel between two of them.
- KWin's own graphics time could not be read there.
- A bead goes to recall when its countdown ends, so the water moves for the hide delay (5 s unless set longer), and while recall is open.

## Tests

- Core `transfer`: places (schemes, paths, network mounts, a vault, a stick) and directions, by what each program reports.
- Renderer `transferglass`: the flat water, both directions, at the right height. Center `downloadsFill`: direction and pause reach the bead.
- e2e `transfers`: both directions and the wave's, the percentage, the frames with one and two beads, recall, the lock screen, a full-screen window, animations off, KDE Connect's way of saying it, paused and resumed, full, and ended early.
- A real copy with Dolphin on the Dell, to a folder over sftp and back (a server of the test's own): the upload drained from 0.93 to 0.02 while its percentage went from 7 to 98, the download filled.
- Dell (dell-slot, nested KWin, The Timepiece with #161): 46 of 46 tests, 35 of them e2e, no coredumps.

## Interface needs

- tick-tock-shell: `qt6-shadertools` (Arch) and `qt6-shadertools-dev` (Debian, Ubuntu) are already in its `ci/install-deps.sh`. This project's CI installs them now too.
- tick-tock-timepiece: nothing new. `Presence` "behind" is now used.

## Open points

- Progress still comes in the job's own steps; the level does not glide between two of them.
- A job's text has its folder as a link in Qt's default blue, hard to read on a dark pill. It was so before this.
- KDE Connect's "send to a phone" is told by what it leaves out (no destination), which a later version may change. It would then be a download again.
