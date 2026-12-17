# 2026-12-17: KDE Connect's phone calls are incoming calls; only calls break through a fullscreen app (round 33)

The maintainer, 2026-12-17: over a fullscreen app only incoming calls break through, their sound and their notification; everything else stays quiet. A call that comes through KDE Connect is an incoming call, the same as a native one.

## Done
- **KDE Connect's call recognised** (host, `kindOf`). kdeconnectd sends a ringing phone as a KNotification of its notifyrc event `callReceived` (kdeconnect-kde, `plugins/telephony/telephonyplugin.cpp`): app name "KDE Connect", hints `x-kde-appname` `kdeconnect`, `x-kde-eventId` `callReceived`, `desktop-entry` `org.kde.kdeconnect.daemon`, never expiring, no category. That event, from `kdeconnect` (by notifyrc name or desktop entry), is now kind `call`: no countdown, the pulsing ring, the call sound over a fullscreen app (round 32), shown in Do not disturb, as a native call. Its other events (`missedCall`, `notification`, ...) stay plain.
- **Its action mapped.** While the phone rings KDE Connect offers one action, "Mute Call" (key `1`), which mutes the phone's ringtone; there is no Answer or Decline. The host marks it `role: "mute"`; the pill draws it as one round grey button with a white speaker and cross (drawn: icon themes draw theirs dark, unreadable on the button), where a native call has Decline and Answer. Native calls are unchanged: the app's first two actions, Answer then Decline.
- **A call has a bead of its own** (core `Lifecycle::beads`, renderer bead keys). Beads were grouped by app only, so a KDE Connect call and the phone's other notifications shared one bead, the newest one's pill shown: a chat message arriving while the phone rang hid the call's ring and button behind its own pill. A call now never shares a bead or a hold; the others still group.
- **Only calls break through a fullscreen app, on screen too.** Before, only the call's sound did (round 32): the surface stays on the top layer, below a fullscreen window, so no bead could be seen there. Now, while The Timepiece says it is behind a fullscreen window (`Presence` `behind`), the layer hides every bead but a call's, and while a call rings there (`callOverFullscreen`) the host puts the surface on the overlay layer, above that window. When the call ends, the surface goes back to the top layer, behind the window.
- Tests: `RowsDrawn` lists only beads that are drawn (the hidden ones behind a fullscreen app left out); unchanged otherwise.

## Tests
- core `lifecycle`: `aCallSharesNoBead`. renderer `center`: `aCallHasABeadOfItsOwn` (separate keys, the mute role passed through, the others dock while the call stays).
- e2e `kdeconnect` (new): a KDE Connect call sent over D-Bus as kdeconnectd sends it is a call, with no countdown, no Answer button and a Mute button that invokes KDE Connect's action `1`; its missed call and an ordinary KDE Connect notification are plain. With a Timepiece, over a fullscreen window: the ordinary KDE Connect notification is silent, not drawn and the surface stays on top; the KDE Connect call sounds, puts the surface on the overlay layer and is the only bead drawn; closed (answered on the phone), the surface goes back to top; a native call breaks through the same way.
- Run in podman `ubuntu-plasma` (Plasma 6.6 LTS), headless nested KWin, in the integration build with this checkout: unit tests 8 of 8; e2e 38 of 39, `kdeconnect` 21 of 21 checks. `gapslide` failed once on `nothing-runs-after` (2 frames in the second after rest, 0 wanted) and passed twice when run again: a timing check, not touched here. Not run on the Dell; nothing GPU-dependent was measured.

## Open
- Without The Timepiece nothing says a fullscreen window is up: calls do not break through on screen then (their sound does not either, as in round 32).
- KDE Connect's call carries no category; it is recognised by its event id, which is KDE Connect's own name. If the telephony plugin reuses its ringing notification for a missed call (a missed-call packet handled before the ringing one is deleted), that update keeps the event id `callReceived` and stays a call until closed.
- The mute button's look is a placeholder: plate nt-variants draws only Answer and Decline. tick-tock-themes owns it.
- Invoking Mute closes the notification, as in Plasma (KDE Connect's notification is not resident): the call's bead goes once the ringtone is muted.

## Interface needs
None. The action map gains an optional `role` ("mute") for a call's buttons; renderer and host are in this project.
