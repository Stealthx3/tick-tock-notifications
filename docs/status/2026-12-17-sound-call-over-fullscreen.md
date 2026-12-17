# 2026-12-17: an incoming call sounds over a fullscreen app (round 32)

The maintainer, 2026-12-17: over a fullscreen app the shell is silent except for incoming calls (rule 1.18).

## Done
- tick-tock-themes (round 32) silences every gated sound while the Timepiece is behind a fullscreen app. A call's arrival plays through a second player, `callSounds`, with `overFullscreen` set: it sounds there too. Do not disturb still mutes it, as before.
- With an older tick-tock-themes, which has no `overFullscreen`, the call stays silent there, as every sound did before.
- `LastSound` now says "silent" when the player was silent (Do not disturb, or behind a fullscreen app), "muted" when there is no audio output.

## Tests
e2e case `sound`: with a Timepiece, a fullscreen window; a plain notification is silent, a call is not, and after the window goes a plain one sounds again.

## Open
- KDE Connect calls (round 33): KDE Connect sends an incoming call as its notification event `callReceived` (notifyrc `kdeconnect`), with no `call.incoming` category, so `kindOf` takes it for a plain notification, silent over a fullscreen app. Recognising it by that event makes it a call everywhere, not only in its sound: no countdown, Answer and Decline, shown in Do not disturb. That is more than this change, so it is not built.
