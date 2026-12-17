# Status

Per-PR entries are in docs/status/, newest first by file name.

## e2e dnd and fold fixed for shell pins round 20 (2026-12-11, in review)

Shell#93 (run 48695130341) failed two cases of ours:
- `e2e.dnd`, every Plasma leg, `button-turns-it-off`: the second click on the recall list's Do not disturb button (NT-42 test, #57) came from a new fake-input run with no motion first, and such a click reaches no surface: the host neither saved nor reloaded anything (reproduced on the Dell with no Timepiece at all; even 1.5 s later a click without motion is lost, after a 1 px move it works). Not the Timepiece's. The case now moves onto the button again before the second click.
- `e2e.fold`, Arch: at ten times the motion the pill may start folding before it has fully opened, and on a slower runner the width was never read twice the same, so #64's wait never settled. The case now samples the pill's width from arrival until it has docked and gone (25 s at most) and passes when, after its widest, it is seen drawn and narrower.

Checked on the Dell against pie engine main (719f3ca): `ctest --no-tests=error -R 'e2e\.(dnd|fold)$' --repeat until-fail:3`, both pass 3 runs out of 3.

## e2e fold waits for the pill to open (2026-12-10, in review)

Shell pins round 20 (shell#93, run 48666204244) failed `e2e.fold` on all three Plasma legs: "full pill" read empty. The case (new in #52) read the pill once, as soon as the bead was in; at ten times the motion the pill is still opening then and not yet drawn. A test timing fault, not a regression in the pill. The case now reads the pill until two readings agree. Checked on the Dell against pie engine main (719f3ca): the one-shot reading is empty there too; with the wait, `e2e.fold` passes 3 runs out of 3 (the full pill after 18 readings, 309 px; folding 0.8 s later, 299 px).

## e2e slices: a minimal XDG menu for KService (2026-12-10, in review)

After #62, shell#87 still failed `e2e.slices` on Ubuntu 26.04 only: the CI result lists `Settings(dim)`. KService indexes applications through the XDG menu; the image installs no `applications.menu`, and KService's built-in fallback menu only came with KF 6.29 (kservice 761b3752), so on KF 6.24 no application was known and the Settings slice stayed dimmed (the Dell and Arch have KF 6.29 or later, so they passed). Reproduced in `ubuntu:26.04` with a KService probe: the desktop entry alone is not found; with a minimal menu it is. `run-e2e.sh` now writes the entry and the menu for the slices case before KWin starts, and gives each case its own `XDG_CACHE_HOME`. Checked on the Dell against pie engine main (719f3ca), `ctest --no-tests=error -L e2e`: 27 e2e tests ran, all pass (Settings enabled in slices; each case's ksycoca in its own cache folder).

## e2e slices aims at slices by label (2026-12-10, in review)

Shell pins round 19 (shell#87, Ubuntu 26.04): `e2e.slices` failed with every component at main ("check settings FAIL want 'settings:2' got 'action:1:yes'"): the case stroked fixed angles on an eight-slice half circle, and pie engine main lays the fan out differently, so the Settings stroke chose nothing. The host's test interface gains `SliceCenter(label)` (where the engine draws that slice of the open pie, its icon box; the band's middle on older engines), and the case picks Copy, App actions, Settings, Open, Mute app and Snooze by name. Where a slice sits is the engine's to test. Checked on the Dell against pie engine main (719f3ca), `ctest --no-tests=error`: 2 e2e tests ran, `slices` (13 checks) and `holdpick` (4 checks), both pass.

## Check first: inline reply and actions onto the quick replies (answered 2026-11-29)

**Result: everything the bead, the pill and the notification pie need is in libnotificationmanager. No patch is needed, and apps keep sending notifications unchanged.** Measured on Plasma 6.8.3 (Arch, the lab's `arch-plasma` image): a probe linked to libnotificationmanager owned `org.freedesktop.Notifications` and `org.kde.JobViewServer` on a private session bus, and `gdbus` and a Qt D-Bus client played the apps.

The server, `NotificationManager::Server::self().init()`:

- **Capabilities:** `body`, `body-hyperlinks`, `body-markup`, `body-images`, `icon-static`, `actions`, `persistence`, `inline-reply`, `sound`, `x-kde-urls`, `x-kde-origin-name`, `x-kde-display-appname` and `inhibitions`. It reports itself as `Plasma`, `KDE`, `6.8.3`, spec version `1.2`.
- **Jobs:** `JobsModel::createJobsModel()->init()` owns `org.kde.JobViewServer` (interfaces `JobViewServer` and `JobViewServerV2`) and `org.kde.kuiserver`.

How each Tick-Tock piece maps:

| Tick-Tock (rule) | libnotificationmanager | What the app sees (freedesktop or KDE wire) | Measured |
|---|---|---|---|
| **Quick replies** in the expanded pill, at most three (6.4) | `Notification::actionNames()` and `actionLabels()`, in the app's order. `default`, `settings` and `inline-reply` are already taken out | `ActionInvoked(id, key)`, after `ActivationToken(id, token)` | yes: an app's `yes`, `no`, `later` and `maybe` arrive as four actions; invoking `yes` sends `ActionInvoked(1, "yes")` |
| **Reply** as a quick reply and the **Reply** slice (6.4, 6.5) | `hasReplyAction()`, `replyActionLabel()`, `replyPlaceholderText()` and `replySubmitButtonText()` (hints `x-kde-reply-*`). `Server::reply(service, id, text)` sends it | `NotificationReplied(id, text)`, to the sending connection only. That is KDE's `inline-reply` extension ([xdg-specs MR 24](https://gitlab.freedesktop.org/xdg/xdg-specs/-/merge_requests/24)) | yes: `inline-reply` with the label "Reply" and the placeholder "Reply to Bob"; the text arrives as `NotificationReplied(2, "on my way")` |
| **Open** slice and a click on the pill (6.5) | `hasDefaultAction()`; `Server::invokeAction(id, "default", token, …)` | `ActionInvoked(id, "default")` | yes, the same path as the actions |
| **App actions** slice (6.5) | the same action list as the quick replies, all of them, as a ring | `ActionInvoked` | yes |
| **Settings** slice | `configurable()` (needs a known desktop entry or notifyrc name); `Notifications::configure()` opens Plasma's settings page for it | nothing | `configurable` is false for an app whose desktop file is not installed |
| **Dismiss** slice, Clear all (6.5, 6.6) | `Server::closeNotification(id, DismissedByUser)` | `NotificationClosed(id, 2)` | (as the spec says) |
| Fold and dock (6.3) | nothing: the server never times out a notification by itself (the timeout lives in Plasma's models, which Tick-Tock does not use for this), so a docked notification stays open and its actions keep working from recall | nothing until it is dismissed | yes: nothing expired by itself |
| An app's own timeout (`expire_timeout` above 0) | `Notification::timeout()`; Tick-Tock times it and calls `Server::closeNotification(id, Expired)`, as Plasma's popups do | `NotificationClosed(id, 1)` | yes (e2e `kinds`, since M4's follow-up) |
| A call: Answer and Decline (6.8) | category `call.incoming` (freedesktop categories); its two actions; `resident()`, and urgency critical when the app sets it | `ActionInvoked(id, "accept")` (whatever keys the app chose) | yes: Answer and Decline arrive as `accept` and `reject` |
| **Download** progress, the glass (6.8) | `JobsModel` rows: `PercentageRole`, `JobStateRole` (running, then stopped), `SummaryRole` (the title), `DesktopEntryRole`, `ApplicationNameRole` | `org.kde.JobViewServerV2.requestView`, then `org.kde.JobViewV3.update({percent, title})` and `terminate`. KIO jobs (Dolphin, Ark and other KDE apps) report this way; the older `org.kde.JobViewServer.requestView` works too | yes: 25, 50, 75, then 100 % arrive as changes of one row, and `terminate` turns it stopped |
| Do not disturb (6.6) | `Server::setInhibited()`; apps' own inhibitions (`Inhibit`, for example during a presentation) show as `inhibitedByApplication()` | `Inhibit` and `UnInhibit` | (not measured yet) |

Limits found:

- **One owner.** Only one process can own `org.freedesktop.Notifications` and `org.kde.JobViewServer`. In a Tick-Tock session, Plasma's own notification popups (the plasmoid in plasmashell) must not run. Otherwise whoever starts first wins and the other gets `serviceOwnershipLost`. For tick-tock-shell's session (interface needs).
- **A job with no owner is gone.** A job view closes when the D-Bus connection that asked for it goes away (that is why `gdbus` alone cannot drive a job). Real apps keep their connection open.
- **Desktop entries are checked.** A `desktop-entry` hint naming a desktop file that is not installed is dropped; the app name is then the only key for the app's bead, color and per-app rules.
- **Bodies come sanitized**, wrapped as `<?xml version="1.0"?><html>…</html>`. The pill's one line uses `rawBody()` with the markup stripped.
- **Browser downloads** (Firefox, Chromium) do not report through `JobViewServer` by themselves. They send an ordinary notification when the download ends, so they get no glass. With Plasma's browser extension they do report a job. Which programs do, and which say an upload from a download: `docs/transfers.md`.
- **Activation tokens.** `Server::invokeAction` passes on the token it is given. To raise the app's window on Wayland the shell needs a real `xdg_activation_v1` token from its own surface. Done since M4's follow-up: the host asks KWindowSystem (`KWaylandExtras::xdgActivationToken`, from KWindowSystem 6.19; before that, `requestXdgActivationToken` and its signal, matched on the input serial, for Debian 13's 6.13) before every action and Open, and goes without after 300 ms.
- **Quick replies are the app's actions** (and Reply), not canned texts. No document names canned replies; that reading is open point 2 below.

## The surface waits for the pie's close (in review)

Branch `pie-close`, release-blocking (tick-tock-pie-engine#57, `docs/looks.md` "Closing"). The surface stays mapped while `PieView.closing` (or a control folding away) and is hidden only when that ends; the check is queued, because the engine marks the pie as closing after its own `closed` signal. `closePieState()` stays on `closed`, and the input region shrinks at once.

Checked on the Dell (nested, engine at main): 24 of 24, and a temporary motion run (history pie closed with Esc; Dismiss pulled, the last notification) kept the surface up and then unmapped it. **The installed Ember look declares neither `closeMs` nor `closeDone`, so the engine closes it at once**: nothing shows until tick-tock-themes adds one. The run used a temporary copy of the look with `closeMs`.

## Dismiss is pulled past the rim (in review)

Branch `dismiss-pull`, the maintainer's decision of 2026-12-05: the notification pie's Dismiss is destructive (decision 17), as on plate nt-pie. It is a `pull` control (menu format 2): a click or a stroke only aims it; pulled past the rim to the notch and let go, it dismisses. The layer drives the pies through tick-tock-controls' `ControlHost` and draws the pull with its `ControlLayer`: a new runtime dependency (`org.ticktock.controls`).

Tests: `core.menus` `dismissIsAPull`; the e2e case `pie` (a click leaves the pie open; the pull dismisses). The `dnd` case now waits for the state instead of a fixed second (it failed once on the Dell). Dell: 24 of 24.

## The artbook walk (merged; the plates' pill size in review)

Branch `artbook-walk` (plan task 7.5): `docs/artbook-walk.md` has each plate, each motion, what was fixed, what went to themes and the pie engine, and what was decided. Branch `pill-size`: the pill is the plates' 220 × 34 (10 and 9 px text), 1.3 times as wide expanded; rows stay 48 px apart. Dell: 24 of 24.

## The notification pie's arrangement (merged)

Branch `pie-layout`, the maintainer's decision of 2026-12-04 that every static pie is editable in System Settings (tick-tock-themes `docs/pie-layouts.md`, tick-tock-themes#51).

- The descriptor `share/tick-tock/pies/notification.json` offers the eight slices of rule 6.5 (ids `copy`, `settings`, `actions`, `open`, `reply`, `snooze`, `mute`, `dismiss`; at most 8; no apps or folders). `dismiss` is fixed: it is the only way to dismiss one notification (PLACEHOLDER, as the shared document leaves fixed slices to each owner).
- `ticktockrc [Layouts] notification` is read (never written) and reread live; it applies from the next summon. An unknown or repeated entry keeps its place as a gap, as themes' `PieLayout::load` does (tick-tock-themes#52); with no slice, or without `dismiss`, the default stays. A gap is a blank, disabled slot (PLACEHOLDER until the engine has true gaps). The rules are applied in this project's core, so there is no build dependency on tick-tock-themes.
- No descriptor for the history pie: it is built entirely from the apps with notifications waiting. The app's own actions and the snooze choices, in their submenus, are not arranged either.

Tests: `core.menus` (arranging; the fallbacks; the descriptor matches the pie), the e2e case `layout` (a layout written while running arranges the next pie). Lab `arch-plasma`: 24 of 24.

## The settings schema installed (merged)

## Do not disturb hours (merged)

Branch `dnd-hours` (check 6.4). `ticktockrc [Notifications] DoNotDisturbHours = HH:MM-HH:MM`, every day; empty is off; a span may cross midnight (integration decision, 2026-12-04). In the installed `.kcfg`.

- Do not disturb is on when its switch (`DoNotDisturb`) is on, or within the hours. The D-Bus `DoNotDisturb` property and `DoNotDisturbChanged` give that effective state; `ticktockrc DoNotDisturb` holds only the switch, so read the state over D-Bus.
- Turned off by hand within the hours, it stays off until they end (open point 30). Checked every 5 s, so a changed clock or a resume from sleep is caught.

Tests: `lifecycle` `doNotDisturbHours`, the e2e case `dnd`. Lab `arch-plasma`: 23 of 23 (the Dell dropped the connection mid-run).

## Notifications' and recall's own speeds (merged)

Branch `notification-speeds` (check 6.4). `ticktockrc [Notifications] NotificationSpeed` (the beads and pills: arriving, growing, folding, docking) and `RecallSpeed` (the recall list's rows), values as `[Animation] AllEffects`; absent or unknown follows it. Both are in the installed `.kcfg`, read live, never written. The pies keep `AllEffects` (the pie engine owns their speeds). `--motion` wins over all three.

The recall list has no coming-back animation yet (rows appear at once; no study or plate times one), so `RecallSpeed` scales only what its rows animate today (the pill growing on hover). Open until the artbook or motion studies give that effect.

Test: the e2e case `speed`. Lab `arch-plasma`: 23 of 23.

## The settings schema installed (in review)

Branch `install-kcfg`, for tick-tock-themes (plan task 6.3): `notificationssettings.kcfg` is installed to `${KDE_INSTALL_KCFGDIR}` (`share/config.kcfg/`), so the Tick-Tock modules in System Settings read and write `[Notifications]` through it. Per-app rules (`[Notifications][Applications][<app>]`) stay as they are; the modules use KConfigGroup for them. Checked: `cmake --install` puts it at `share/config.kcfg/notificationssettings.kcfg`.

## The app's color (merged)

Branch `app-colors`, the maintainer's decision of 2026-12-01: the bead's color (rule 6.1, "the app's icon on the app's color") is the dominant color of the app's icon, sampled once per app and cached; the hue hashed from the app's key stays as the fallback when there is no icon. A theme may override it per app later.

- Core `appcolor.h`: `dominantColor()` over the icon's pixels. Transparent and neutral pixels (greys, near black, white) do not count; colorful ones go into coarse bins, and the fullest bin's average wins. Under 5 % colorful pixels gives no color, so a monochrome or symbolic icon keeps the fallback (interpretation).
- Renderer `AppColors`: loads the icon (a theme icon name, or an absolute file path) at 32 px once per app and caches the color. That is 1024 pixels once per app, so it stays on the GUI thread, where QIcon and QPixmap must live. The center uses it for each row's `color`.

Tests: `core.appcolor` (the dominant color wins; neutral, empty, transparent and nearly grey icons give none), `renderer.appcolors` (a teal icon file of a known color samples as teal; cached per app; no icon gives the hashed hue). Lab `arch-plasma`: 22 of 22.

## The pies' input through PieInputArea (merged)

Branch `pie-input`. The notification and history pies now take their input through tick-tock-input's `PieInputArea` (`controller: pie`), over the whole surface while a pie is open, like The Timepiece's pies (rule 1.11). The placeholder MouseArea that fed the engine's pointer intents directly is gone. So every input the matrix knows works in them: pointer, touch, pen, keys, the wheel and a controller, with the matrix's back, cancel and zoom. A press-and-hold stroke that opened the notification pie from a pill stays with the pill until it is released, which forwards it (rule 6.5's stroke). Keyboard focus follows what is open: the pie, else an open reply field, else recall's list, else the layer.

Tests: the existing e2e cases drive the pies through it (`pie`, `quickreply`, `kinds`, `history`). Lab `arch-plasma`: 19 of 19.

## Apps defer to the theme's sound (merged)

Branch `sound-capability`, the maintainer's decision on open point 28 (2026-12-01): Tick-Tock plays the theme's sound and apps defer to it. The server advertises the `sound` capability, so KNotification-based apps leave the sound to it and play none of their own: libnotificationmanager's `GetCapabilities` already lists `sound` (Plasma 6.6 and master), and an e2e test now holds that. A notification that asks for silence (`suppress-sound`) still gets no theme sound, on arrival or fold.

Test: the e2e case `sound` (`sound` in the capabilities; `suppress-sound` plays nothing; a plain one plays `notificationArrive`), `center` (`silent`). Lab `arch-plasma`: 21 of 21.

## Notification sounds (merged)

Branch `sounds`. The theme's notification sounds (rule 1.18), through tick-tock-themes' `FeedbackSounds` with the active theme: `notificationArrive` when a notification arrives as a bead and pill (new, replaced by its app, or back from a snooze), `notificationFold` when it folds to the recall button (Ember has none yet, so it stays silent). One that goes straight to recall (a muted app, Do not disturb) makes no sound, and Do not disturb mutes them. PLACEHOLDER: the volume and per-sound levels wait for the shared `[Sound]` settings (reserved by tick-tock-themes); until then full volume. The center gains an `arrived(id)` signal; the host a test property `LastSound`.

Tests: `center` `muteAndDoNotDisturb` (arrived only when showing: not muted, not in Do not disturb; again on a replacement), the e2e case `lifecycle` (`notificationArrive` played). Lab `arch-plasma`: 20 of 20.

## One pie at a time (merged)

Branch `pie-closed`, for tick-tock-pie-engine#35: when any pie opens anywhere in the session, every other pie closes with `closed(Dismissed)` and runs nothing. Checked here: the notification pie and the history pie (recall opens no other pie) close through the same `onClosed` path as Esc. It releases the held countdown (`closePieState`), the layer's `wantsKeyboard` and `fullInput` fall, so the host drops the exclusive keyboard and the full-surface input region, and the surface hides when nothing else is on it. The host now also follows the pie's `open` directly, so the surface hides on a close even when nothing else changes. Before this it relied on some other change arriving; in the lab it always did, so this is a safeguard, not a fix of a seen failure.

Test: the e2e case `history` now waits for every notification to dock, opens the history pie (mapped), closes it, and checks the surface is unmapped. Branch `one-pie-e2e`: the e2e case `onepie` opens the notification pie, then The Timepiece's home fan in its own process (`OpenFan home`). The Timepiece's pie opens, the notification pie closes and runs nothing, the notification is still showing, and its arc runs again until it folds. Lab `arch-plasma` with tick-tock-pie-engine and The Timepiece at main: passes (with `pie` and `history`). Merged (#21).

## Recall's scroll gestures from the input matrix (merged)

Branch `recall-input`. Recall's scroll gestures now come from tick-tock-input's matrix, format 7 (tick-tock-input#19, agreed with the input thread): `when: list` and the `scroll-list` intent.

- A `PieInputArea` (`overList`, `listOlderUp` when recall grows up) lies over recall's band. It takes no presses, touches or hover, so rows and the drag still get them. Its `listScrollRequested(amount, unit)` drives the center: `rows` → `scrollRecall`, `pixels` → `scrollRecallBy`, `pages` → rows times a page, `ends` → the newest or the oldest. Positive is toward older.
- The wheel, a touchpad's two-finger scroll, Up, Down, Page Up, Page Down, Home and End (and a controller, from the release 2 draft) come through it; this project's own wheel and key handling is gone. Drags stay in recall's DragHandler, which the matrix's drag rows describe. Keys the matrix has no list row for (Esc) still reach the layer, so Esc closes recall. Recall takes the keyboard focus while open and gives it back when it closes.
- New dependency: tick-tock-input's QML module (`org.ticktock.input`) and its matrix (`TICKTOCK_INPUT_MATRIX`, or installed). The e2e tests take `TICKTOCK_INPUT_QML_DIR` and `TICKTOCK_INPUT_MATRIX`, and `TICKTOCK_CONTROLS_QML_DIR` for The Timepiece, whose main now needs tick-tock-controls.

Tests: the e2e case `overflow` (Home, a wheel notch, Up a row, a drag, Esc closes) through the matrix. With The Timepiece at main, `lifecycle` now checks the surface is on The Timepiece's screen (`Virtual-0`). Lab `arch-plasma`, every dependency at main: 19 of 19.

## Following The Timepiece's screen (merged)

Branch `follow-screen`, the maintainer's decision 19 of 2026-12-01 (open point 23): notifications follow The Timepiece's screen. The Timepiece reports the output it is on as `Screen` (`s`, `QScreen::name()`, empty while unknown) and `ScreenChanged(s)`, from tick-tock-timepiece#49; the host already reads its properties every 500 ms, so it follows a change within that.

- The surface moves to the output with that name, made again there (a layer surface is bound to its output when it is made). An empty name, or one with no output here, means the primary screen. When an output comes or goes, it goes back onto the one named, or the primary screen.
- The Timepiece's rectangles are in its own screen's coordinates, so the beads line up against it there. With no Timepiece, the fallback anchor uses the screen the surface is on.
- D-Bus: `Screen` (the output the surface is on) and, for tests, `FollowScreen(s)`.

Tests: the e2e case `screens` (nested KWin with two outputs, no Timepiece): onto the second, a notification arrives and shows there, then a name not here goes back to the primary. The `lifecycle` case checks the surface is on The Timepiece's screen once The Timepiece reports one. Lab `arch-plasma`, merged with main: 19 of 19.

## The shell's animation speed (merged)

Branch `animation-speed`. The bead and pill motion follows the shell's speed, `ticktockrc [Animation] AllEffects` (tick-tock-themes `docs/settings-conventions.md`, decided 2026-12-01): `off` (instant), `faster` 0.5×, `fast` 0.75×, `standard` 1×, `slow` 1.5×, `slower` 2×. Standard is today's look (the half-speed timings of 29 November), so the durations here are unchanged. It is read, never written, and reread when the file changes; an unreadable value is standard, with a warning. The hide countdown is a duration and is never scaled. `--motion` still wins (the tests run with 0). No per-effect overrides yet (`[Notifications] <Effect>Speed` would hold them).

Tests: `lifecycle` `animationSpeeds` (`parseAnimationSpeed` in the core's `motion.h`), and the e2e case `speed` (`slower` from the file, then `off` when it changes, and the file left as written). Lab `arch-plasma`: 18 of 18.

## Recall as one continuous list (merged)

Branch `recall-list`, the maintainer's decision on open point 26 (2026-12-01): recall is one continuous list. Where it goes on past the visible area, the row there shows cut off and faded. Each input scrolls it with its own gesture, an "N more" count sits beside Clear all, and Clear all and Do not disturb stay on screen.

- **Continuous scroll.** The center keeps a pixel offset (`recallOffset`), not a row index. Rows move with it and are cut off at the edges of the band where recall shows (`recallBand`); each row carries how much is cut (`cut`). Half a row (PLACEHOLDER) of the next one shows at the far edge while the list goes on. The offset stops when the oldest is the last whole row. Recall opens on the newest.
- **Cut off and faded.** The rows sit in a clipping viewport over the band, and a cut row is drawn at 45 % opacity (PLACEHOLDER: tick-tock-themes owns the look).
- **"N more"** (`recallOlder`: rows past the far end not wholly shown) sits between Clear all and Do not disturb while there are any. Clicking it pages on. The controls sit past the band's far edge (`recallControlsAt`) and stay on screen.
- **Gestures.** The wheel moves one row per notch; a touchpad's two-finger scroll moves by its pixels; a touch, pen or mouse drag moves the list with the pointer (a tap still reaches the row); Up and Down move a row, Page Up and Page Down a page, Home goes to the newest and End to the oldest (Up is toward the top of the screen). Recall takes the keyboard on demand while open, so Esc closes it too.

Tests: `center` `overflowCapsBeadsAndScrollsRecall` (seven rows, the seventh cut; pixel offsets; clamps), the e2e case `overflow` (Home, the "N more" count, a wheel notch, Up a row, a 70 px drag scrolls 70 px and keeps recall open). The fake-input driver gains `scroll`. Lab `arch-plasma`: 17 of 17.

## Settings in ticktockrc (merged)

Branch `settings-kcfg`, the maintainer's decision 18 of 2026-12-01: KConfigXT-generated classes, all in one `~/.config/ticktockrc`, one group per component.

- `src/host/notificationssettings.kcfg` generates `NotificationsSettings`: `[Notifications] HideDelay` and `DoNotDisturb`. Do not disturb is written with KConfig's notify flag, so other parts of the shell hear it change.
- Per-app rules are keyed by app id, which KConfigXT cannot express, so they sit in `[Notifications][Applications][<app>]` and are read with KConfigGroup (the hybrid).
- **Migration:** while `[Notifications]` is empty, an older `tick-tock-notificationsrc` is copied in once (its `[General]` entries and `[Applications]` rules). The old file is left in place.

Test: the new e2e case `migrate` (from the old file only: the hide delay and a mute rule come across, and Do not disturb is written to `ticktockrc`). The other cases now seed `ticktockrc`. Lab `arch-plasma`, merged with main: 17 of 17.

## More notifications than fit (merged)

Branch `overflow`, the maintainer's decision of 2026-12-01 on open point 25:

- **Beads are capped** at the rows that fit on the screen (`rowsThatFit` in the core's list geometry; the center knows the surface's size). Past the cap, the oldest bead folds early and docks, at once, from where it stands. A call, or a bead that is held (hovered, aimed, its pie open), never folds early; the newest never does.
- **Recall scrolls.** It shows the rows that fit and keeps Clear all and Do not disturb on screen past the last one. The wheel scrolls the older rows in (toward the far end of the list, whichever way it grows). Recall always opens on the newest.

Tests: `lifecycle` `beadsAreCappedAndTheOldestFoldsEarly`, `listgeometry` `rowsThatFitTheScreen`, `center` `overflowCapsBeadsAndScrollsRecall`, and the e2e case `overflow` (24 notifications: 15 beads show, recall shows 14 with 10 older, scrolls to the oldest, the controls stay on screen). Lab `arch-plasma`: 16 of 16.

## Do not disturb signal (merged)

Branch `dnd-signal`. The D-Bus interface `org.ticktock.Notifications` now sends `DoNotDisturbChanged(bool on)` whenever Do not disturb turns on or off, whatever turned it (the recall list's button, `SetDoNotDisturb`, or the settings file). It is sent once per real change, never for a write of the same value. The Table can listen for it instead of polling the `DoNotDisturb` property every 5 s.

Test: the new e2e case `dnd` turns it on twice and off once, and checks that exactly two signals arrive (true, then false).

Also: the plasma-workspace merge request text for open point 24 is now in the repository, at `docs/upstream/plasma-workspace-mr.md`.

## Reading The Timepiece without blocking (merged)

Branch `timepiece-async`. Two robustness fixes in how the host follows The Timepiece:

- **No blocking.** It read The Timepiece every 500 ms with a blocking D-Bus call on the UI thread. A Timepiece that stalled (stopped, or busy) froze the notifications for up to D-Bus's 25 s timeout. Now one call at a time goes out asynchronously, with a 400 ms timeout. While The Timepiece is there but does not answer, the last place is kept. The fallback (bottom center) is only for a Timepiece that is gone.
- **One step.** A move was applied as four property writes (edge, footprint, clock, recall button). Each one laid the beads out again, against a mix of the old place and the new. `NotificationCenter::setAnchor` now applies it whole: one change and one layout.

Tests: `center` `theAnchorMovesInOneStep`. The new e2e case `stall` moves The Timepiece to the top, stops it (SIGSTOP), and checks that a notification still arrives at once (93 ms in the lab) and that the anchor stays at the top.

## The app's icon on the bead (merged)

Branch `bead-app-icon`. Rule 6.1 says the bead shows the app's icon; it showed a letter. The host now passes `appIcon` (the app's icon from its desktop entry, else the icon name the notification carries; for a download, the job's app icon). The bead draws it with tick-tock-themes' `ThemeIcon`, full color, at 60 % of the bead (PLACEHOLDER size). The letter stays as the fallback when the icon theme has no such icon. The app's color is still a placeholder (tick-tock-themes). Tests: `center` checks that the role passes through. The new e2e case `icon` checks that `dialog-information` draws and that an unknown name falls back to the letter.

## The hide delay's range (merged)

Branch `hide-delay-range`. The plan (section 5.7) and the shell settings list give the hide delay a range of 3 s to 1 min, or Until dismissed. It was not enforced: a settings file with `HideDelay=1` gave a 1 s arc, and `600` gave ten minutes. The core now clamps every hide delay, general or per app, into the range (`clampHideDelay`), and reads the settings text itself (`parseHideDelay`, unit-tested). An unreadable per-app `HideDelay` used to become 5 s; now it is ignored and the app keeps the general delay, with a warning in the log. Test: `lifecycle` `hideDelayRangeAndParsing`.

## The notification pie's remembered zoom (merged)

Branch `notification-zoom-key`, after tick-tock-pie-engine#10. Every pie remembers its own zoom, an accessibility setting (maintainer's decision; pie engine `docs/zoom.md`). The notification pie is summoned with the zoom key `notification`. The history pie passes `history` (the pie engine adds it to the key table in `docs/zoom.md`). The host has two new test properties, `PieZoomKey` and `PieZoom`. The e2e case `pie` seeds `ticktockrc` `[Pie][Zoom] notification=1.5` and checks that the open pie uses that key and size; `history` checks its key.

## Pills expand away from the edge (merged)

Branch `recall-expand-away`. The maintainer's decision (2026-11-30, after the Dell run): an expanding pill grows away from the screen edge, so it is never cut off. On the bottom edge it grows up, on the top edge down. On a side edge it grows away from the corner The Timepiece is aligned to (its clock sits at the corner end, so this is the way the list grows).

- Core: `ListGeometry::growY` and `expandedPillRect()`. Renderer: `NotificationCenter::pillGrowth`.
- BeadPill: the first line (title, time, Answer and Decline) stays on the bead's row whichever way the pill grows, so nothing moves under the pointer. Growing up, the body, preview and quick replies stack above it, in the same order.
- The notification pie's fan sits on the pill's edge away from the screen edge: its top edge, facing up, except on the top edge and the top corners of the side edges, where it sits on the bottom edge, facing down. Rule 6.5 says "top edge"; this applies the same never-cut-off reasoning, confirmed (open point 22, for the artbook to reword).
- Tests: `listgeometry` `expandsAwayFromTheEdge` (all ten placements of rule 4.8, the newest pill and three older ones fully expanded, on screen and clear of The Timepiece), `center` `pillsGrowAwayFromTheEdge`, and the new e2e case `edges`. With The Timepiece, `edges` moves it to each of the ten placements (`SetDefaultPlacement`), expands a pill and checks it. `quickreply` checks the upward growth on the bottom edge, and `pie` reads the open pill's top edge. The host has a new test method, `ItemRect`.
- Lab, 2026-11-30: `arch-plasma` 11 of 11, then `edges` on its own, with The Timepiece at all ten placements. Dell (Ubuntu 26.10, Plasma 6.7.5, Qt 6.11; native build against the installed pie engine, themes and Timepiece; headless nested KWin): 12 of 12, and the snapshots show the expansion at each placement.

## Ember's look and palette (merged)

Branch `ember-theme-palette`, after tick-tock-themes#7 (`ActiveTheme`, `ThemePalette`). On real hardware the notification pies and pills showed the desktop's blue accent where Ember's amber belongs. Now the notification and history pies draw in `ActiveTheme.look`, and BeadPill and the recall buttons take their colors from `ThemePalette` (`id: themePalette`, since every Qt 6 Item has its own `palette`) instead of `SystemPalette`. The renderer module depends on `org.ticktock.themes`; the e2e tests need it on the import path (`TICKTOCK_THEMES_QML_DIR`, or tick-tock-themes in the same build). The amber's own shade in BeadPill stays a placeholder until the theme gives it a token.

## After M4: Open, activation tokens and app timeouts (merged)

Branch `m4-open-and-expiry`, after [#2](https://github.com/Stealthx3/tick-tock-notifications/pull/2) merged. The gaps M4 left in its "Next":

- **Open with no default action** starts the app from its desktop entry (KIO's `ApplicationLauncherJob`). A notification carrying URLs (`x-kde-urls`, for example a screenshot) opens the first one, and a finished download opens what it made (`effectiveDestUrl`, KIO's `OpenUrlJob`). The notification pie's Open slice is live whenever one of these can run. The host now needs KF6 KIO and Service, and KF6 WindowSystem for the tokens.
- **Activation tokens:** every action, Open and Answer asks the compositor for an `xdg_activation_v1` token for the app first, so it may raise its window.
- **App timeouts** (`expire_timeout` above 0): the arc never runs longer than the app's timeout. When the timeout ends, the app hears `NotificationClosed(id, 1)` (expired) and the notification stays in recall with its actions dimmed, as in Plasma. Holds, recall and snoozes do not stop that clock. A resident notification keeps its actions. A replacement starts the timeout again.
- Tests: `lifecycle` (`appTimeoutExpiresAndCapsTheArc`), `center` (`appTimeoutAndOpenWithoutDefault`), and e2e `kinds` (a 1.5 s timeout under the 3 s hide delay: docked at 1.5 s, the app hears "expired", it stays in recall).

Lab, 2026-11-30: `arch-plasma` (Plasma 6.8.3, KF 6.32) 11 of 11, with the e2e cases; `arch-plasma-free` 5 of 5. `ubuntu-plasma` (Plasma 6.6.7, rebuilt image with KIO, KService, Qt private headers and libnotify-bin) 10 of 10, the e2e cases included, with the real `notify-send` and the engine built for that image (no Timepiece in that run).

## Milestone M4 (notifications): merged

Merged as [#2](https://github.com/Stealthx3/tick-tock-notifications/pull/2) on 2026-11-30. Branch `m4-notifications`. Exit check (this project's share of M4): *in the nested session, a notification sent with `notify-send` arrives as a pill, runs down, folds into a bead and docks on the recall button, and recall brings it back; apps send notifications unchanged; end-to-end tests cover it.* Result: **passed**, see below.

What this project adds:

- **Core** (`src/core`, standard C++ only; time is passed in, so every rule is tested without waiting):
  - `lifecycle.h`, the life of a notification:
    - it arrives and its arc runs down for the hide delay, from settings, with per-app overrides (rule 6.2);
    - hovering, aiming or an open pie holds the arc;
    - it folds into the bead and docks, then waits until dismissed (6.3);
    - recall shows them all without a timer (6.6);
    - snooze, Mute app and Do not disturb (6.5, 6.6);
    - several from one app share a bead and its countdown (6.8);
    - calls and persistent ones (critical, or the app asked never to expire) have no countdown;
    - a download keeps the countdown, and its progress keeps filling after it docks (6.8).
  - `listgeometry.h`: where beads and pills stand, following the clock (rule 6.6, plates pp. 136 and 137) on every edge, centered or aligned.
  - `menus.h`: the notification pie (rule 6.5), eight slices left to right, with Reply, App actions, Open and Settings dimmed in place when missing. Snooze opens 10 min, 1 hour, Tonight and Tomorrow. Also the history pie (rule 6.7): one slice per app with its count, the total in the hub, and the app's notifications as a ring. Both are menu documents in the engine's format version 1.
- **Renderer** (`org.ticktock.notifications`):
  - `NotificationCenter`: notifications in, beads, the recall list and the requests to the host out. Its keyed list models keep each delegate alive through updates, so the fold and dock animate.
  - `NotificationLayer.qml` and `BeadPill.qml`: the bead with its amber arc running down like a clock hand, the pill (title, one line, the time), and the expanded pill (the full message, a preview, up to three quick replies, inline reply).
  - The kinds: a reminder shows its event time; a download fills the bead like glass; a call has a pulsing full ring with Answer and Decline; a group shows a count.
  - Recall with Clear all and Do not disturb. The notification pie and the history pie use the engine's `PieController` (the anchored fan, `summonFanJson`).
- **Host** (`tick-tock-notifications`, a program):
  - **Notifications:** `NotificationSource` owns `org.freedesktop.Notifications` and `org.kde.JobViewServer` through libnotificationmanager, and maps everything as in "Check first" above.
  - **Surface:** a full-screen, top-layer layer-shell surface with no exclusive zone. Its input region is the beads and pills; while a pie or recall is open it is the whole screen, minus The Timepiece, so the recall button still closes recall. With nothing to show it is unmapped.
  - **Settings:** the shell's one `~/.config/ticktockrc`, group `[Notifications]` (decision 18, 2026-12-01), reread when it changes. `HideDelay` (seconds, or `until-dismissed`) and `DoNotDisturb` through the KConfigXT class `NotificationsSettings` (`src/host/notificationssettings.kcfg`); per-app rules in `[Notifications][Applications][<app>]` (`HideDelay`, `Mute`), keyed by app, read with KConfigGroup.
  - **Where The Timepiece is:** read from `org.ticktock.Timepiece` (`Placement`, `Footprint`, `ClockRect`, and `RecallRect` from tick-tock-timepiece#4).
  - **D-Bus:** `org.ticktock.Notifications` at `/Notifications`. `Waiting` and its `WaitingChanged` signal give the recall button's count; `ToggleRecall()` and `OpenHistory()` are its click and right-click. `DoNotDisturb`, with its `DoNotDisturbChanged` signal and `SetDoNotDisturb()`, is the Do not disturb switch. It also reports the state for tests.
- **The recall button:** [tick-tock-timepiece#4](https://github.com/Stealthx3/tick-tock-timepiece/pull/4) makes it show the count with an amber ring, call `ToggleRecall` and `OpenHistory`, and report `RecallRect` and `RecallCount`.
- **Tests:**
  - core: `lifecycle`, `listgeometry`, `menus`;
  - renderer: `center`, with a manual clock;
  - end to end in a nested `kwin_wayland --virtual`: `lifecycle`, `pie`, `quickreply`, `kinds`, `history` (`tests/e2e/`).

### Exit check

**Passed** in the lab on 2026-11-29, on `arch-plasma` (Plasma 6.8.3), against tick-tock-pie-engine main (`5bdd48e`) and The Timepiece from tick-tock-timepiece#4. 11 of 11 tests. `notify-send` 0.8.9 from libnotify was installed in a throwaway container for the `lifecycle` case; the images lack libnotify (interface needs), and there the tests send the same `Notify` call through `gdbus`.

| Case | What it shows |
|---|---|
| `lifecycle` | `notify-send` sends a notification and it arrives as a pill whose bead stands over the recall button. It is still showing at 2 s and docked after 3 s, the hide delay from the settings file (the default is 5 s). `Waiting` goes from 0 to 1, The Timepiece's recall button shows 1, and the surface unmaps. A click on The Timepiece's real recall button opens recall with the notification in it; a second click closes it, and it is still waiting. |
| `pie` | A right-click on a pill opens the notification pie: Copy, Settings (dimmed), App actions, Open (dimmed), Reply (dimmed), Snooze, Mute app, Dismiss. Its arc waits past the hide delay while the pie is open. Esc closes it. Dismiss closes the notification, and the app gets `NotificationClosed(id, 2)`. |
| `quickreply` | Hovering holds the arc past the hide delay and expands the pill. A quick reply sends `ActionInvoked(id, "yes")`. An app with inline reply: Reply, typing "ok", then Enter sends `NotificationReplied(id, "ok")`. |
| `links` | A link in an expanded pill's body is drawn in the theme's link color, at least 4.5:1 against the pill, and underlined (`tests/e2e/linkcheck.py`; 2026-12-16, `docs/status/2026-12-16-link-color.md`). |
| `kinds` | A call (`call.incoming`) has no countdown, and Answer sends `ActionInvoked(id, "accept")`. Two from one app share a bead with the count 2. A KIO-style job reaches its bead as a download at 60 %. |
| `history` | Three notifications from two apps: the history pie has one slice per app. |

Also passed:

- `arch-plasma-free` (no Plasma): 5 of 5, the core and renderer tests.
- `ubuntu-plasma` (Plasma 6.6.7, the 6.6 LTS): the host builds, and 5 of 5 pass. The e2e cases were not run there: that image had no engine build, and it has no Qt private headers for the test-only state commit.

**Lab limitation, as for The Timepiece.** The headless nested KWin never composites, so a Qt client draws only its first frame. That has two effects:

- **State.** The e2e runs set `TICKTOCK_NOTIFICATIONS_COMMIT_STATE=1`, a test-only switch that commits the input region and keyboard mode directly (`main.cpp`).
- **Layout.** Qt Quick's positioners (`Column`, `Row`) lay out only when a frame is drawn, so the pill lays itself out with anchors and fixed positions instead.

### Needs real hardware (tick-tock-shell's checklist)

- Every kind against its plate (pp. 131 to 139). README's "Done when". Nothing the nested tests draw is composited.
- The motion at the default half-speed look: arrive, the arc running down, the fold and dock, the expanded pill, the call's pulse, the glass filling. The tests run with motion off.
- Real apps: KDE Connect or a chat app with inline reply, Dolphin copies (JobViewServer), Firefox and Chromium downloads (no job: plain notifications), Flatpak apps through the portal, a calendar reminder.
- A real session: no plasmashell notification popups (one owner), and keyboard focus for inline reply.
- Copy to the clipboard, which on Wayland needs keyboard focus (placeholder).
- A second monitor (primary screen only for now).

## Next

- Review and merge `pie-layout`.
- On real hardware: check that actions and Open raise the app's window (KWin grants the token only after recent input on this surface).

## Open points

Questions the design documents do not answer; each has a marked placeholder in code (`PLACEHOLDER` or `GUESS` comments).

1. **The hide delay's default, 5 s,** is the shell settings list's guess (its range, 3 s to 1 min or Until dismissed, is enforced). Stored in `ticktockrc` `[Notifications]` (decision 18, 2026-12-01).
2. **Quick replies** (rule 6.4, "up to three"): read as Reply first, when the app has inline reply, then the app's actions in its order. Canned texts ("OK", "On my way") are not built.
3. **Where a notification arrives:** in the recall list's column, newest nearest the recall button, so the dock is a short move. No plate shows arrival on the desktop.
4. **Timings:** the fold, 320 ms, and the dock, 320 ms. The brief has only the bead's fade at the button, 160 ms authored. The call's pulse is 1 s shown (motion guesses, notifkinds). Press and hold is 500 ms.
5. **Progress color (plate p. 135 against rule 6.8).** The plate says progress "fills its ring in a second color instead of running down". Rule 6.8, the decision log and the motion brief say a download keeps the amber countdown and its progress fills the bead like glass. The rule is followed. Route to the artbook owner. The second color (decision log: soft blue #9DB7FF) is unused.
6. **Kinds with no countdown:** calls, and notifications that are critical or that the app asked never to expire. Alarms are not recognized yet (decision log "Calls and alarms").
7. **Reminders:** no standard marks a reminder or carries its event time. The placeholder recognizes the category `x-kde.calendar…` and KDE's reminder daemons, and the event time is empty until a source is found.
8. **Groups:** while showing, notifications from one app share a bead and the newest's countdown, and the pill shows the newest. Recall lists every notification on its own row.
9. **Recall** lists everything not dismissed, the ones still showing included, and holds every countdown while open.
10. **Clear all and Do not disturb** are the row nearest the recall button, the newest after them (maintainer, 2026-12-16; `docs/status/2026-12-16-recall-controls-near.md`).
11. **Do not disturb:** new notifications go straight to recall with no pill. Calls and critical ones still show, as in Plasma.
12. **Mute app:** that app's notifications go straight to recall with no pill; they are not dropped.
13. **Snooze times:** Tonight is 19:00 (after 18:00, three hours on); Tomorrow is 9:00 the next day.
14. **A click on a pill** runs Open, its default action. With no default action (or once expired), Open starts the app, opens the URL the notification carries, or opens a download's result. Plasma does nothing there; rule 6.5 only says Open "opens the app". GUESS.
15. **Countdown color** stays amber, as the rules say. Whether it should be the app's own color is open (decision log).
16. **The history pie** opens from the recall button as a fan with a hub showing the total. Choosing a notification in it runs Open.
17. **The bead's icon and color:** the app's icon (a letter when the icon theme has none), on a color made from the app's key (a placeholder until themes give app colors).
18. **Placeholder names** chosen at M0: CMake package `TickTockNotifications`, QML URI `org.ticktock.notifications`. Now also the program `tick-tock-notifications`, its desktop file `org.ticktock.Notifications.desktop`, and the D-Bus name `org.ticktock.Notifications`.
19. **Toolchain minimums** (CMake 3.24, Qt 6.8, KDE Frameworks 6.13), as at M0.
20. **Upstream packaging bug:** `LibNotificationManagerConfig.cmake` (Plasma 6.8.3) links `KF6::ConfigCore` without finding KF6Config. Worked around in `CMakeLists.txt`; to report upstream as a merge request (KDE foundations p. 11). The maintainer files it (decision of 2026-12-01); keep the workaround until every supported Plasma release has the fix.
21. **App timeouts.** No document covers an app's own `expire_timeout`. Read as Plasma does: the arc runs no longer than the app's timeout, then the notification expires (the app is told, its actions dim) and waits in recall. The timeout runs on the wall clock, not paused by hovering, recall or snoozing. GUESS.
22. **Where the notification pie's fan sits when the pill grows down.** Rule 6.5 puts the fan on the pill's top edge. Where pills grow down (the top edge, and the top corners of the side edges), it now sits on the pill's bottom edge, facing down, so it is not cut off and does not cover the edge. This follows the maintainer's decision on expanding away from the edge. Confirmed by the integration session (2026-11-30) as part of that decision; open only for the artbook to reword rule 6.5.
23. **More than one screen.** The surface covers the primary screen only. The Timepiece reports its place in its own screen's coordinates and does not say which screen that is. So if it were on another screen, the beads would line up against the right shape on the wrong screen. Recommended default: notifications follow The Timepiece's screen. That needs The Timepiece to report its screen (for example a `Screen` property with the output's name) and this host to put its surface on that output. Decided (2026-12-01): notifications follow The Timepiece's screen; The Timepiece adds a `Screen` property (tick-tock-timepiece#49). Built on branch `follow-screen`.
24. **Reporting the packaging bug upstream (open point 20).** Decided (2026-12-01): the maintainer files it. As drafted: file it against plasma-workspace (`LibNotificationManagerConfig.cmake.in`, which has `find_dependency` lines for Qt6Core, Qt6Gui, Qt6Quick and KF6ItemModels but none for KF6Config: add one), and keep the workaround until the Plasma range has it. The merge request text, ready to file: `docs/upstream/plasma-workspace-mr.md`.
25. **More notifications than fit.** Decided (2026-12-01): recall scrolls its older rows and keeps Clear all and Do not disturb on screen; the beads showing are capped and the oldest folds away early. Built on branch `overflow` (wheel scrolling).
26. **Showing that recall has more.** Decided (2026-12-01): one continuous list, the row where it goes on cut off and faded, each input's own scroll gesture, and an "N more" count beside Clear all. Built on branch `recall-list`. Still placeholders: how much of the cut row shows (half a row), its fade (45 % opacity), and the count's look; they go to tick-tock-themes.
27. **Aiming a notification without a pointer.** Closed (maintainer, 2026-12-01): nothing in release 1. The pointer's hover holds the arc (rule 6.2); the keyboard and a gamepad act once a pie is open.
28. **Two sounds for one notification.** Closed (maintainer, 2026-12-01: "App defers"): the theme's sound plays and apps defer to it (the `sound` capability); `suppress-sound` still means silence. Built on branch `sound-capability`.
29. **The app's color.** Decided (maintainer, 2026-12-01): the dominant color of the app's icon, cached per app, the hashed hue as fallback; a theme may override it later. Built on branch `app-colors`.
30. **Turning Do not disturb off during its hours.** Nothing says what the switch does then. Built: off until the current span ends, then the hours apply again. PLACEHOLDER.
31. **The expanded pill and its own pie.** The maintainer asked for expanded pills above everything, open pies included (2026-12-04). Its own notification pie stays above it: the fan rests on the pill's edge, and raising the pill would cover the hub. Recommended default: keep this.

## Expanded pills on top (maintainer's live test, 2026-12-04)

Cause of the cut: recall's list clipped an expanded row at its band's edge, and a tall pill far up the column grew past the screen. Now an expanded row is not clipped, the pill shifts inward at the screen's edges, it takes the pointer over its whole area, and the surface is on the overlay layer while a pill is expanded. Also fixed: a bead that moved up its column left its input region behind. All of this lasts until the collapse has finished, not just the hover. Tested by e2e `ontop` and `collapse` (D-Bus test properties `Layer`, `ExpandedPill`).

## Per-form pie layouts

The notification pie takes the person's fan and corner-fan orders (`[Layouts] notification@fan`, `@corner`) through the engine's `applyPieLayouts` (tick-tock-pie-engine#66). Built only where `TickTock::PieEngineCore` is found: always in tick-tock-shell (the engine is configured first), standalone with the engine installed. Test: e2e `formlayout`, run where it is built.

## Sizes follow The Timepiece's clock (maintainer's live test, 2026-12-04)

The bead is as wide as The Timepiece's clock (its reported `ClockRect`, which carries timepiece#89's screen rule, zoom and Tray size), the pill and text in the proportions of the plate "Desktop: every part in its place": beside an 84 px clock, pill 420 x 76, title 20 px, two lines of body at 17 px. Floors for readability (GUESS): pill 260 x 54, text 12/11/10 px. Without The Timepiece, its screen rule is applied here (6 % of the shorter side, 44 to 80). Until timepiece#89 is in, the clock is 44 px and everything sits at the floors.

## Recall zoom

Recall zooms with Ctrl and the wheel, a pinch and Ctrl +/- (tick-tock-input#33: `listZoomRequested`, matrix 10), 0.5 to 3, remembered under `recall` (tick-tock-pie-engine#67) and applied live. A plain scroll still scrolls. No pen zoom. Controller triggers: no host feeds them yet. A zoomed pill is at most three quarters of the screen's width (GUESS).

## Interface needs

- **tick-tock-shell (CLAUDE.md "Requirements"):** the renderer links `TickTock::PieEngineCore` when present.

- **tick-tock-pie-engine `docs/zoom.md`:** the key `history` (the history pie) in the key table; the integration session has asked the pie engine.
- **tick-tock-timepiece:** the recall button's count and clicks, and `RecallRect`, from [tick-tock-timepiece#4](https://github.com/Stealthx3/tick-tock-timepiece/pull/4), merged 2026-11-30. Without it, this project still docks on the button, its spot reckoned from `ClockRect`, and recall opens through `ToggleRecall`.
- **tick-tock-shell (images):** the host now needs KF6 WindowSystem, KIO and Service. KIO and Service are in `ci/install-deps.sh` since tick-tock-shell#5. `CLAUDE.md`'s "Requirements" line is the integration session's to update.
- **tick-tock-shell (session):** Plasma's notification plasmoid must not run in a Tick-Tock session, so that `tick-tock-notifications` owns `org.freedesktop.Notifications` and `org.kde.JobViewServer`, and the session starts `tick-tock-notifications`: in tick-tock-shell#7.
- **tick-tock-shell (images):** `libnotify` (Arch) and `libnotify-bin` (Ubuntu) in `ci/install-deps.sh` (being added by the integration session), so the e2e tests use `notify-send` itself. The integration build should pass `TICKTOCK_PIEENGINE_QML_DIR` and `TICKTOCK_THEMES_QML_DIR`, or build the engine and tick-tock-themes first, so the e2e tests run there. With the Timepiece in the same build, they click its real recall button.
- **tick-tock-shell (standing rules):** the host now also needs layer-shell-qt and wayland-client. Qt's private Gui headers are optional, for the e2e tests only. `CLAUDE.md`'s "Requirements" line is the integration session's to update.
- **tick-tock-input:** a way for components other than the summoned pie to route an open pie's input through `PieInputArea` (as The Timepiece asked).
- **tick-tock-themes:** the bead and pill look, the amber, app icons and colors; the countdown is a duration, not an animation (shell settings list).

## Phase 7.2: crash recovery (2026-12-06)

KCrash auto-restart (`KCrash::AutoRestart`, as home does; DrKonqi still reports), when KF6Crash is found. The new run takes org.freedesktop.Notifications again (`Server::init`) and waits up to 10 s for its own bus name. e2e `crash`: SIGSEGV, back with a new process in about 1.8 s, the server on the bus, one notification shown. The recall history is not persisted: after a restart it starts empty (open point: persist it if the maintainer wants it kept). Loop guard: in the nested test a second SIGSEGV right after the restart was restarted again (KCrash showed no guard of its own there), so a crash loop would restart without end; the autostart unit's own policy (Restart=no) is what stopped it before. Decision for the integration session.

## Phase 7.1 and 7.6 (2026-12-06)

Accessibility of pills and the recall list: `docs/accessibility.md`; e2e `a11y`. Exit check pre-run: `docs/exit-check.md` (14 rows pass, hand checks: plates per kind, Timepiece #89 sizes, physical screen; open: recall history not persisted).

## Crash loop guard and recall across a crash (2026-12-06)

Decisions (integration session, Phase-7-brief §7.2): after 3 restarts within 60 s the run starts without AutoRestart, so the next crash stays down (one warning line logged; DrKonqi still reports); the recall list survives a crash, not a logout. Built: `$XDG_RUNTIME_DIR/tick-tock/notifications.{running,crashes,recall}` (a leftover `running` marker counts as a crash; a clean quit removes `running` and `recall`). Restored notifications come back docked with their actions dimmed, under ids from 0x40000000 so they cannot meet the server's (it restarts at 1). e2e `crash` (list kept, works again) and `crashloop` (3 restarts, then down, guard logged). Not kept: the image of a notification that was not plain JSON (none today).

## E2E crash cases in CI (2026-12-06)

Integration CI failed `e2e.crash` and `e2e.crashloop`: on Ubuntu 26.04 the build has no KF6Crash development files, so the app never restarts (cases are now left out of that build, with a CMake status line); on Arch a loaded runner restarted later than the 5 s wait. Both cases now wait on state (a new process that owns the `org.freedesktop.Notifications` name and answers) for up to 60 s before the next kill; "restarted in time" allows 15 s. Passed on the Dell with load about 12. The e2e teardown no longer prints `/proc/.../environ` errors.

## E2E crash with a real fault (2026-12-06)

Without DrKonqi (CI images) KCrash's handler returns from a signal sent with `kill`, and does not restart a run that crashes within some seconds of starting. The `crash` and `crashloop` cases now call `CrashForTests` (D-Bus, only with `TICKTOCK_NOTIFICATIONS_TEST_CRASH` set, which the harness sets for these two cases), let each run live 11 s, and follow the owner of the `org.freedesktop.Notifications` name. Passed on the Dell with DrKonqi, with it hidden (unshare, bind mount), and hidden under 4 busy loops.

## Minor fixes from the audit (2026-12-07: NT-13, NT-14, NT-16, NT-17, NT-18, NT-20, NT-21, NT-22, NT-24, NT-34)

- A notification replaced or snoozed during its dock flight is no longer also flying to the button.
- Do not disturb turned off by hand within its hours stays off until that span ends, not until a poll happens to land outside the hours.
- An app's inhibition (`Inhibit`: a call, a presentation) is Do not disturb while it lasts. Calls and critical ones still show, as with the switch.
- Every arrival is announced to screen readers (a bead's later ones and replacements too). The accessible description is plain text, without the body's tags.
- Beads and pills sit on whole pixels.
- The recall buttons are translatable, and as wide as their labels need.
- The amber is one property of the layer, until themes has a token.
- A download shows its percentage where the time usually is.
- Hidden arcs are not worked out on every tick.

## Sound once per arrival (2026-12-07, audit NT-05)

An app updating a notification already on screen (`replaces_id`) shows the new text with a fresh arc, but no longer plays the arrival sound again. Brought back from recall or a snooze by a replacement, it still arrives with its sound. A burst of arrivals is the theme layer's to space out (a minimum gap in `FeedbackSounds`, routed to tick-tock-themes).
## Recall placement and the history pie (2026-12-07: live walk LW-10, LW-43; audit NT-26, NT-42)

- On the top and bottom edges the pills run away from the clock unless that side has no room for an expanded pill on the screen. Then they run toward it (an open Timepiece in a corner).
- While the Timepiece has no recall button (folded to a bead), the last anchor stays, so an open recall list does not jump.
- A history-pie leaf that can neither run its default action nor start anything is dimmed, as Open is.
- The recall list fades back under the history pie.
- e2e `dnd` clicks the recall Do not disturb button twice (NT-42).
## Pill fixes from the audit (2026-12-07: NT-06, NT-09, NT-15, NT-29, NT-30, NT-35, NT-36, NT-37, LW-18, LW-19)

- The fold is seen: the pill stays drawn while its width runs down into the bead (e2e `fold`, at ten times the standard motion).
- The pill's text is laid out in the pill as drawn, so nothing sits past its rounded ends while it grows or folds.
- Collapsed, the text is one line, so it no longer runs under the pill's bottom in recall.
- A call shows no time, and keeps room for Answer and Decline when expanded.
- A long app name is elided in the middle, within 40 % of the row.
- A group of three names all three ("Sam, Priya and Ben"); four or more say "and N others".
- A reminder shows a time of day, never "now". The event time is still an open point: no standard carries it.
- A right click, or a held press, anywhere on an expanded pill opens its pie.
## An expanded group lists its members (2026-12-07, audit NT-31)

Hovered, a bead shared by several notifications from one app lists them, newest first: the sender, one line and a click to open each. Five at most, then "N more" (plate nt-variants: "expanding lists them"). e2e `kinds` (`group-lists-members`).
## Shared crash-loop guard (2026-12-07, audit SH-C2)

- The host's own crash bookkeeping (`notifications.crashes`, `notifications.running`) is gone; it uses `TickTock::CrashGuard` from tick-tock-pie-engine (#79): three KCrash restarts within 60 s and the next crash stays down. Its file is `$XDG_RUNTIME_DIR/tick-tock/tick-tock-notifications.crashes`.
- Interface need: tick-tock-pie-engine at a commit with `TickTock::CrashGuard` (merge of #79 or later). Without it the host builds but does not restart after a crash (configure says so), and the crash e2e cases are left out.
## Keyboard after a reply (2026-12-07, audit NT-07, input IN-5, live walk LW-71)

- A reply sent or let go hands the keys back to recall when it is open (Esc closes it, the arrows scroll), else to the layer.
- A reply field whose notification goes away (the app closed it) no longer keeps the keyboard.
- While a reply field is open in recall, the list's input area is off, so presses reach the field (IN-5).
- The keys go back one event later, once the list's input area is on again (LW-71: after a reply typed in recall, Esc and outside clicks closed nothing).
- e2e `replykeys` (the pie path and the pointer path, Esc and an outside click); test property `WantsKeyboard`.
## Test hooks and crash tests (2026-12-07, audit NT-10, NT-11, NT-23; integration's process item)

- `CrashForTests` marks the process non-dumpable before its fault. Our crash e2e had sent cores through systemd-coredump to DrKonqi's launcher in the logged-in session (journal, 2026-12-06 22:38), whose "closed unexpectedly" notifications reached the live server and rewrote its recall file. With no dump that path is closed. KCrash still restarts.
- `Snapshot` writes a file only in a test run (`TICKTOCK_NOTIFICATIONS_COMMIT_STATE=1`).
- The server takes `org.ticktock.Notifications` before it touches the runtime files, and exits (1) when another one holds it. A second copy, or `--help`, no longer counts a phantom crash or deletes the running one's recall list. e2e `second`.
- e2e `crashloop` checks for 20 s that nothing comes back after the guard, not 6 s.
## Anti-aliasing on main (2026-12-07, audit NT-01)

PR 42 (2026-12-05) was merged into `recall-zoom` after that branch had already landed, so its anti-aliasing never reached main. Main has carried aliased edges since; the audit found it in the 1366×768 renders. Re-landed and extended:
- The countdown arc and the download glass are `Shape`s with `preferredRendererType: Shape.CurveRenderer` (fix-pass rule 5; pie-engine OC-2, OC-3).
  - The paused arc's dashes need Qt 6.11's curve renderer. Older Qt draws the pause solid.
  - The glass is the circle's segment below the level, not a Canvas clip (LW-50).
- Every rounded `Rectangle` has `antialiasing: true`: pill, ring, disc, pulse, count, quick replies, reply field, call buttons and the recall buttons.
- The preview image is `smooth` and `mipmap`, and is decoded at the size drawn (NT-19).
- e2e `lifecycle` (`arc-anti-aliased`) and `kinds` (`glass-anti-aliased`) count blended pixels along the curves in the snapshots (`tests/e2e/edgecheck.py`). The aliased arc scores 0.
## The Settings slice and image previews (2026-12-07, audit NT-32, NT-33)

- Settings opens Tick-Tock's own page (System Settings → Tick-Tock → Notifications, `kcm_ticktock_notifications` from tick-tock-themes), whose hide delay and mute this server reads. Plasma's page is only the fallback where that page is not installed. Opening it at the app's own row needs an argument the page does not take yet (themes).
- The expanded pill previews the notification's own image (the image-data and image-path hints) through an image provider (`image://notification/<id>`), as well as an icon given as a file path.
- e2e `icon` (`preview-shown`) and the new `slices`, which runs every slice of the notification pie.
## Timers, snoozes and restored ids (2026-12-07, audit NT-02, NT-03, NT-04, NT-12)

- Restored recall entries take ids from 0x60000000; the download jobs keep 0x40000000. Jobs are recognised by their row, not by an id range. A restored entry's Open starts its app from the desktop entry it kept.
- The 50 ms redraw runs only while an arc visibly runs down or a bead docks (`Lifecycle::animating`). Snoozes and app timeouts wait on one single-shot timer. The recall file's save is throttled (at most every 300 ms), not debounced.
- Snoozes end on the wall clock, re-read every 30 s, so a suspend does not push "Tomorrow" past 9:00. Snoozed entries are kept across a crash, still snoozed.

## Press and hold, then let go over a slice (2026-12-07, audit NT-38)

- Not reproduced. In one held stroke the pie opens under the held button, the stroke aims, and the release chooses the slice (e2e `holdpick`, on the Dell at 1366x768). The pie engine shows the same in engine#89.
- The audit's walk most likely pressed and released in two fake-input runs. KWin lets go of a fake-input button when its client goes, so the hub took the release (it keeps the pie open) and the later "up" had no press behind it. A held stroke must stay in one fake-input run (see `holdpick`).

## Maintainer decisions (2026-12-08)

- Answering or declining a call has no keyboard path. The open point is closed with no change.
- NT-27: the notification pie's half hub stays as it is.
- Notification sounds follow themes' All sounds master. They play through themes' `FeedbackSounds`, which applies the `[Sound]` settings (master `FeedbackVolume`) itself, so nothing changes here. Check again when themes#107 lands.

