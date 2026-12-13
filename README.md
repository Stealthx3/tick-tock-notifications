# tick-tock-notifications

Notifications for Tick-Tock, the pie-driven shell for KDE Plasma. Release 1, component 7.

Part of the Tick-Tock release 1 candidate: install the [.deb from tick-tock-shell](https://github.com/Stealthx3/tick-tock-shell/releases/tag/v0.1.0-rc.20261212).

Bead and pill, the amber countdown, expanding, the notification pie, recall, the history pie, and every kind (reminders, downloads, calls, groups).

| | |
|---|---|
| Depends on | tick-tock-pie-engine (the pies), tick-tock-themes (the active look, palette and icons), tick-tock-input (recall's scroll gestures, matrix format 7), tick-tock-controls (Dismiss's pull past the rim), tick-tock-timepiece (recall button). |
| Builds on | libnotificationmanager, including `inline-reply` and `org.kde.JobViewServer`. |
| First prototype | Bead and pill for real notifications, with the countdown and the dock on the recall button. |
| Done when | Apps send notifications unchanged, every kind matches its plate, and the hide delay comes from settings. |
| Check first | Inline reply and actions mapping onto the quick replies. |
| Design sources | Artbook ch. 6, rules 6.1 to 6.8 (pp. 131 to 139); case study pp. 51 and 52. |

## As it runs in the release candidate

Screenshots of the notifications surface as it runs for the release 1 candidate (this repository's main on 12 Dec 2026, with the Timepiece from pins round 26, in a nested KWin with the Ember theme), on a plain backdrop. The notifications are the end-to-end tests' own.

<table>
<tr>
<td><img src="docs/readme/shot-bead-pill.png" alt="A pill reading Hello, From an app, unchanged, beside its bead with the amber countdown arc running round it."></td>
<td><img src="docs/readme/shot-history-pie.png" alt="The history pie: one slice for Chat and one for Mail, each with its count, and 3 notifications in the hub; recall's pills beside it."></td>
</tr>
<tr>
<td><sub><b>Bead and pill.</b> A new notification arrives as a pill; the amber arc on its bead counts down the hide delay.</sub></td>
<td><sub><b>The history pie.</b> One slice per app, with how many each has waiting.</sub></td>
</tr>
</table>

## Roadmap

Tick-Tock grows one form factor at a time, on the same pie engine. Every release keeps the earlier ones working.

| Release | What it adds | First hardware |
|---|---|---|
| **Release 1** (release candidate now) | The desktop and laptop shell on KDE Plasma 6 (Wayland): the home pie and search, controls inside the pie, context pies, the Timepiece, notifications, the window overview, the Table and widgets, and themes. Mouse, touchpad, keyboard, pen and touch screen. Shipped as a `.deb` for Ubuntu 26.04. | A Linux desktop and a 2016 laptop as the low-end floor |
| **Release 1.5** | Gestures and game controllers on the desktop: shared hold timings, a gesture vocabulary in the input layer, and SDL3 controllers working alongside KWin. | The same machines, plus a desktop controller |
| **Release 2** | PC handhelds: a 10-foot-friendly layout driven by the controls and the touch screen. | Steam Deck |
| **Release 3** | The living room: TV and remote, with a game mode. | A home theater PC |
| **Release 4** | Tablets. | A Linux tablet |
| **Later** | Phones, watches and XR, on thin hosts around the same portable core. | |

Alongside the releases, **Tick-Tock OS** is planned: an Ubuntu 26.04 LTS based distribution with Tick-Tock as its default session, starting after the first package release.

License: GPL-2.0-or-later.

Visibility: public on GitHub (decided 29 Nov 2026) until the project owner says otherwise.
