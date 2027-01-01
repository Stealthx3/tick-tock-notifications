#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Milestone M4's exit check for notifications, end to end in a nested KWin
# (kwin_wayland --virtual, 1280x800, headless; or a window on the lab display
# when TICKTOCK_LAB_DISPLAY names its socket). One case per run:
#   lifecycle   notify-send: a pill arrives over the recall button, runs down
#               for the hide delay from settings (3 s here), folds into a bead
#               and docks on the recall button (Waiting 1); recall brings it
#               back (by clicking The Timepiece's recall button when The
#               Timepiece runs, else by the call that button makes)
#   pie         right-click a pill: the notification pie, eight slices left to
#               right with Reply dimmed; its arc waits; Esc closes it;
#               Dismiss closes the notification for the app
#   quickreply  hovering a pill holds its arc and expands it; a quick reply
#               invokes the app's action; inline reply sends typed text
#   kinds       a call has no countdown and answers with its own action; two
#               from one app share a bead with a count; a download's progress
#               reaches its bead (org.kde.JobViewServer); a notification with
#               its own timeout expires: the app hears "expired", it stays in recall
#   touchhold   a finger held on a pill: hold, slide, lift chooses; a tap
#               opens; moved, or with a second finger, nothing
#   touchrings  with a PC handheld's rows of the input matrix a finger's
#               submenu is a child ring; skips (exit 77) with an input module
#               without those rows
#   history     the history pie: one slice per app
#   scales      two outputs at scale 1 and 1.25: the surface follows to each on
#               a new surface, at that output's scale (1, 1.25, 1, 1.25)
#   follow      the pills follow The Timepiece's moves (to its bead and back,
#               to the other output), in its time
#   followbead  by what it announces alone, never read while nothing happens:
#               its bead dragged along the edge and flicked, an open recall
#               list meanwhile, The Timepiece gone and back
#   recallslide  a newcomer in the open list: the rows make room, the new one
#              enters; a replaced notification's text fades in
#   gapslide   a row that leaves the open list fades where it was while the
#              others close its gap by sliding (pulled, several quickly, its
#              app closing it, a snooze, the oldest, the last)
#   recallbuttons  Clear all and Do not disturb: the row nearest the recall
#               button on all ten placements, with few, many and no rows; at
#               rest, aimed and pressed by mouse, touch and keys; Do not disturb
#               turning over; the rows leaving; an expanded row beside them
#   bead        The Timepiece folded to its bead (a maximized window): pills
#               still run down and dock, also after the bead opened
#   kdeconnect  KDE Connect's phone call (its event callReceived) is an
#               incoming call with its Mute button; its other notifications are
#               not; over a fullscreen app only a call is seen and heard
#   links       a link in an expanded pill's body: readable on the pill
#               (WCAG 4.5:1) and underlined (tests/e2e/linkcheck.py)
#   outputs     two outputs: the one the surface is on goes (kscreen-doctor),
#               the surface is made again on the other by itself; a burst of
#               20 arrives as it goes again; outputs going and coming in
#               quick turns; one process all along
#   locked      under the lock screen the surface is not up (nothing drawn);
#               notifications are still taken and wait; up again after
#   screensoff  the screens off without the lock screen (kscreen-doctor
#               --dpms): the surface is not up while its screen is off, on
#               both or on one; notifications are still taken and wait, the
#               server keeps answering; an output going and coming meanwhile;
#               up again when they come on
#   handover    another program holds org.freedesktop.Notifications as the
#               server starts: taken as soon as it is free
#   privacy     no app name, summary, body or job title reaches the log
#   reopen      the history pie opened again while KWin is held, so KWin's
#               keyboard leave for the closed one comes after the new show:
#               it has the keyboard and closes on Esc, eight times
# Apps are played by notify-send (or gdbus, the same D-Bus call, where
# libnotify is not installed) and a job client; the state is read from the
# host's D-Bus object (org.ticktock.Notifications).
#
# Usage: run-e2e.sh <case> <tick-tock-notifications> <qml import path>
#                   <fake-input> <job-client> <e2e folder> [tick-tock-timepiece]
#                   [notifications-no-core library, for the crash cases]
# TICKTOCK_TEST_KEEP=<dir> keeps the logs and snapshots there.
# TICKTOCK_TEST_FACE=<face> gives The Timepiece that clock face.
set -u
CASE="$1"; APP="$2"; QMLPATH="$3"; FAKE="$4"; JOB="$5"; E2E="$6"; TIMEPIECE="${7:-}"; NOCORE="${8:-}"

if [ "$CASE" = touchrings ]; then
    if ! grep -q '"pc-handheld"' "$TICKTOCK_INPUT_MATRIX"; then
        echo "skip: this tick-tock-input has no rows for a handheld"
        exit 77
    fi
    export TICKTOCK_HANDHELD=1 TICKTOCK_INPUT_DEVICE=auto
fi

if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    home="$TICKTOCK_TEST_KEEP/$CASE"; rm -rf "$home"; mkdir -p "$home"
else
    home=$(mktemp -d); trap 'rm -rf "$home"' EXIT
fi
mkdir -p "$home/config" "$home/runtime" "$home/data" "$home/cache"
chmod 700 "$home/runtime"

# The slices case: an app the server knows, so its notifications can be
# configured (libnotificationmanager: an installed desktop entry that is
# shown). KService indexes applications through the XDG menu, and before
# kservice 761b3752 (2026-07) it had no built-in one: where no
# applications.menu is installed (the Ubuntu 26.04 image, shell#87) it knew
# no application. So the case brings a minimal menu. Both are written before
# KWin starts: KWin builds the service cache first, and a later rebuild only
# notices directories it already watched.
if [ "$CASE" = slices ]; then
    mkdir -p "$home/data/applications" "$home/config/menus"
    printf '[Desktop Entry]\nType=Application\nName=Tick-Tock e2e\nExec=true\nIcon=dialog-information\n' \
        >"$home/data/applications/org.ticktock.e2e.desktop"
    printf '<!DOCTYPE Menu PUBLIC "-//freedesktop//DTD Menu 1.0//EN" "http://www.freedesktop.org/standards/menu-spec/menu-1.0.dtd">\n<Menu>\n  <Name>Applications</Name>\n  <DefaultAppDirs/>\n  <DefaultDirectoryDirs/>\n  <Include><All/></Include>\n</Menu>\n' \
        >"$home/config/menus/${XDG_MENU_PREFIX:-}applications.menu"
fi

if [ -n "${TICKTOCK_LAB_DISPLAY:-}" ] && [ -S "$TICKTOCK_LAB_DISPLAY" ]; then
    backend=""
    export WAYLAND_DISPLAY="$TICKTOCK_LAB_DISPLAY"
else
    backend="--virtual"
    unset WAYLAND_DISPLAY
fi

# The screens case has two outputs (decision 19: notifications follow The
# Timepiece's screen).
outputs=""
case "$CASE" in screens|scales|follow|outputs|screensoff) outputs="--output-count 2" ;; esac

TT_HOME="$home" TT_CASE="$CASE" TT_APP="$APP" TT_QMLPATH="$QMLPATH" TT_FAKE="$FAKE" TT_JOB="$JOB" TT_TIMEPIECE="$TIMEPIECE" TT_NOCORE="$NOCORE" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    QT_FORCE_STDERR_LOGGING=1 timeout $((150 + ${TICKTOCK_TEST_SCREENSOFF_WAIT:-0})) dbus-run-session -- kwin_wayland $backend $outputs --width "${TICKTOCK_TEST_WIDTH:-1280}" --height "${TICKTOCK_TEST_HEIGHT:-800}" --no-lockscreen \
    --exit-with-session "$E2E/session.sh" >"$home/kwin.log" 2>&1

# Teardown: whatever still runs in this case's session (a Timepiece, the app,
# the crash reporter KCrash starts: drkonqi and its coredump launcher) is
# found by the session's own runtime directory and stopped.
for p in /proc/[0-9]*; do
    if { tr '\0' '\n' <"$p/environ" | grep -qx "XDG_RUNTIME_DIR=$home/runtime"; } 2>/dev/null; then
        kill "${p#/proc/}" 2>/dev/null
    fi
done
pkill -f "drkonqi.*--apppath $(dirname "$APP")" 2>/dev/null
sleep 0.3

echo "--- result ($CASE)"; cat "$home/result" 2>/dev/null
if [ -s "$home/result" ] && ! grep -q '^check .* FAIL' "$home/result" && grep -q '^done' "$home/result"; then
    echo "ok: $CASE"
    exit 0
fi
echo "--- app"; tail -n 40 "$home/app.log" 2>/dev/null
echo "--- kwin"; grep -v '^dbus-daemon' "$home/kwin.log" | tail -n 15
exit 1
