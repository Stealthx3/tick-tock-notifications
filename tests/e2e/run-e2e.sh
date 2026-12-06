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
#   history     the history pie: one slice per app
# Apps are played by notify-send (or gdbus, the same D-Bus call, where
# libnotify is not installed) and a job client; the state is read from the
# host's D-Bus object (org.ticktock.Notifications).
#
# Usage: run-e2e.sh <case> <tick-tock-notifications> <qml import path>
#                   <fake-input> <job-client> <e2e folder> [tick-tock-timepiece]
# TICKTOCK_TEST_KEEP=<dir> keeps the logs and snapshots there.
set -u
CASE="$1"; APP="$2"; QMLPATH="$3"; FAKE="$4"; JOB="$5"; E2E="$6"; TIMEPIECE="${7:-}"

if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    home="$TICKTOCK_TEST_KEEP/$CASE"; rm -rf "$home"; mkdir -p "$home"
else
    home=$(mktemp -d); trap 'rm -rf "$home"' EXIT
fi
mkdir -p "$home/config" "$home/runtime" "$home/data"
chmod 700 "$home/runtime"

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
[ "$CASE" = screens ] && outputs="--output-count 2"

TT_HOME="$home" TT_CASE="$CASE" TT_APP="$APP" TT_QMLPATH="$QMLPATH" TT_FAKE="$FAKE" TT_JOB="$JOB" TT_TIMEPIECE="$TIMEPIECE" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_RUNTIME_DIR="$home/runtime" KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    QT_FORCE_STDERR_LOGGING=1 timeout 150 dbus-run-session -- kwin_wayland $backend $outputs --width "${TICKTOCK_TEST_WIDTH:-1280}" --height "${TICKTOCK_TEST_HEIGHT:-800}" --no-lockscreen \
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
