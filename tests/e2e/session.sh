#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The nested session of run-e2e.sh: reads its settings from the environment
# KWin passes down (TT_*). Writes "check <name> ok|FAIL ..." and "info ..."
# lines to $TT_HOME/result, then "done".
export QT_QPA_PLATFORM=wayland
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME 2>/dev/null
h="$TT_HOME"; r="$h/result"; : >"$r"

prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Notifications /Notifications org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Notifications "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
tprop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Timepiece /Timepiece org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Timepiece "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
call() { # method [args...]
    m="$1"; shift
    dbus-send --session --print-reply=literal --dest=org.ticktock.Notifications /Notifications "org.ticktock.Notifications.$m" "$@" 2>/dev/null | sed 's/^ *//; s/ *$//'
}
check() { # name expected actual
    if [ "$3" = "$2" ]; then echo "check $1 ok $3" >>"$r"; else echo "check $1 FAIL want '$2' got '$3'" >>"$r"; fi
}
checkmatch() { # name pattern actual
    case "$3" in
        $2) echo "check $1 ok $3" >>"$r" ;;
        *) echo "check $1 FAIL want '$2' got '$3'" >>"$r" ;;
    esac
}
info() { echo "info $*" >>"$r"; }
focused() { # what for: wait up to 5 s for keyboard focus, and say how long
    i=0
    while [ "$i" -lt 50 ] && [ "$(prop HasKeyboard)" != "boolean true" ]; do sleep 0.1; i=$((i + 1)); done
    info "$1: keyboard focus after $i tenths of a second ($(prop HasKeyboard))"
}
waitmatch() { # property pattern [tenths of a second]
    i=0
    while [ "$i" -lt "${3:-50}" ]; do
        case "$(prop "$1")" in $2) return 0 ;; esac
        sleep 0.1; i=$((i + 1))
    done
    return 1
}
tcall() { # method [args...] on The Timepiece
    m="$1"; shift
    dbus-send --session --print-reply=literal --dest=org.ticktock.Timepiece /Timepiece "org.ticktock.Timepiece.$m" "$@" 2>/dev/null | sed 's/^ *//; s/ *$//'
}
# Plasma's global animation speed (kdeglobals [KDE] AnimationDurationFactor),
# written and announced as Plasma's Animations page does; --delete is 1x, as
# Plasma stores it. Changes of the speed go here, not to ticktockrc
# [Animation] AllEffects: in the whole shell tick-tock-themes copies a present
# AllEffects into this key once and marks it moved (tick-tock-themes#200), and
# every later AllEffects change is then ignored.
# Announced with gdbus, not `kwriteconfig6 --notify`: kwriteconfig6 can exit
# before its ConfigChanged reaches the bus, and the host, which follows
# kdeglobals only by that signal, then never hears of the change (shell CI,
# round 46). gdbus returns once the signal is sent.
plasma_speed() { # factor|--delete
    kwriteconfig6 --file kdeglobals --group KDE --key AnimationDurationFactor "$@"
    gdbus emit --session --object-path /kdeglobals --signal org.kde.kconfig.notify.ConfigChanged "{'KDE': [b'AnimationDurationFactor']}" >/dev/null
}
xof() { echo "$1" | cut -d, -f1; }
yof() { echo "$1" | cut -d, -f2; }
signals() { cat "$h/signals.log" 2>/dev/null; }

# An app sending a notification, unchanged: notify-send where it is
# installed, otherwise the same Notify call through gdbus. Prints the id.
# send <app> <summary> <body> [actions json] [hints json] [timeout]
noactions='@as []'; nohints='@a{sv} {}'
send() {
    if [ -z "${4:-}" ] && [ -z "${5:-}" ] && command -v notify-send >/dev/null; then
        notify-send -p -a "$1" "$2" "$3"
        return
    fi
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.Notify \
        "$1" 0 "${TT_ICON:-}" "$2" "$3" "${4:-$noactions}" "${5:-$nohints}" "int32 ${6:--1}" | sed -E 's/^\(uint32 ([0-9]+),\)$/\1/'
}

start_timepiece() {
    QML_IMPORT_PATH="$TT_QMLPATH" QT_FORCE_STDERR_LOGGING=1 TICKTOCK_TIMEPIECE_COMMIT_STATE=1 \
        "$TT_TIMEPIECE" ${tpmotion:---motion 0} >>"$h/timepiece.log" 2>&1 &
    tppid=$!
    waitname org.ticktock.Timepiece
}
# Until the host has The Timepiece's place: one still starting answers late,
# and the pills stand at the fallback place until then.
wait_placed() {
    i=0
    while [ "$i" -lt 150 ]; do
        clock=$(tprop ClockRect)
        case "$(prop Anchor)" in *" clock=${clock:-none} "*) return 0 ;; esac
        sleep 0.1; i=$((i + 1))
    done
    info "the host has not The Timepiece's place after 15 s: $(prop Anchor), $clock"
}
start() {
    # A real fault for the crash cases: a signal sent with kill is returned from
    # by KCrash's handler where no DrKonqi starts (CI), so the process lives on.
    case "$TT_CASE" in crash|crashloop) export TICKTOCK_NOTIFICATIONS_TEST_CRASH=1 ;; esac
    # The unheard case: no settings watch at all, as if every notification
    # of a change were lost.
    [ "$TT_CASE" = unheard ] && export TICKTOCK_NOTIFICATIONS_TEST_NO_WATCH=1
    # Those crashes are intended: no core and no DrKonqi. Under
    # systemd-coredump the kernel ignores RLIMIT_CORE, and every dump it pipes
    # there starts DrKonqi's "crashed" notification in the real session. So
    # the server also runs with notifications-no-core preloaded (undumpable
    # before main) and KDE_DEBUG=1 (KCrash starts no DrKonqi itself). KCrash's
    # restarts inherit all of it.
    set --
    case "$TT_CASE" in crash|crashloop)
        if [ -n "${TT_NOCORE:-}" ]; then
            ulimit -c 0
            set -- env "LD_PRELOAD=$TT_NOCORE${LD_PRELOAD:+:$LD_PRELOAD}" TICKTOCK_NO_CORE_LOG=1 KDE_DEBUG=1
        fi ;;
    esac
    # The slices case's installed app (org.ticktock.e2e) is written by
    # run-e2e.sh, before KWin builds the service cache.
    # The a11y case: an accessibility bus, and Qt told to use it.
    if [ "$TT_CASE" = a11y ]; then
        export QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1
        for l in /usr/lib/at-spi-bus-launcher /usr/libexec/at-spi-bus-launcher; do
            [ -x "$l" ] && { "$l" --launch-immediately >"$h/atspi.log" 2>&1 & break; }
        done
        sleep 1
    fi
    # The hide delay comes from settings (shell settings list), in the
    # shell's one ticktockrc; the migrate case starts from the old file.
    # The speed case reads [Animation] AllEffects; the others run with no
    # animation.
    motionarg="--motion 0"
    # The collapse case: ten times the standard, so the receding can be hit.
    if [ "$TT_CASE" = collapse ]; then
        motionarg="--motion 10"
        printf '[Notifications]\nHideDelay=60\n' >"$XDG_CONFIG_HOME/ticktockrc"
    elif [ "$TT_CASE" = recallslide ] || [ "$TT_CASE" = gapslide ]; then
        # Ten times the standard too: the rows are caught on their way.
        motionarg="--motion 10"
        printf '[Notifications]\nHideDelay=60\n' >"$XDG_CONFIG_HOME/ticktockrc"
    elif [ "$TT_CASE" = fold ]; then
        motionarg="--motion 10"
        printf '[Notifications]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/ticktockrc"
    elif [ "$TT_CASE" = speed ]; then
        motionarg=""
        printf '[Animation]\nAllEffects=slower\n\n[Notifications]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/ticktockrc"
    elif [ "$TT_CASE" = migrate ]; then
        printf '[General]\nHideDelay=7\n\n[Applications][Quiet]\nMute=true\n' >"$XDG_CONFIG_HOME/tick-tock-notificationsrc"
    elif [ "$TT_CASE" = follow ] || [ "$TT_CASE" = followbead ]; then
        # Real motion on both sides: the pills' move is watched.
        motionarg=""; tpmotion="--motion 1"
        export QT_MESSAGE_PATTERN='%{time hh:mm:ss.zzz} %{category}: %{message}'
        printf '[Notifications]\nHideDelay=60\n' >"$XDG_CONFIG_HOME/ticktockrc"
    elif [ "$TT_CASE" = recallbuttons ]; then
        # Real motion for the notifications; The Timepiece moves at once.
        motionarg=""
        printf '[Notifications]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/ticktockrc"
    elif [ "$TT_CASE" = transfers ]; then
        # Real motion, and no countdown: frames are the water's only. Until
        # dismissed is a per-app hide delay only, for each app the case plays:
        # the general one is Plasma's PopupTimeout now, and an old
        # HideDelay=never is copied there as its longest, 2 min (#98).
        motionarg=""
        printf '[Notifications]\n' >"$XDG_CONFIG_HOME/ticktockrc"
        for app in org.kde.dolphin org.kde.ark org.kde.kdeconnect.daemon; do
            printf '\n[Notifications][Applications][%s]\nHideDelay=never\n' "$app" >>"$XDG_CONFIG_HOME/ticktockrc"
        done
    elif [ "$TT_CASE" = ontop ] || [ "$TT_CASE" = outputs ] || [ "$TT_CASE" = screensoff ]; then
        printf '[Notifications]\nHideDelay=60\n' >"$XDG_CONFIG_HOME/ticktockrc"
    else
        printf '[Notifications]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/ticktockrc"
    fi
    # Any case beside another clock face (rule 4.3), such as wide-digital.
    [ -n "${TICKTOCK_TEST_FACE:-}" ] && printf '\n[Timepiece]\nFace=%s\n' "$TICKTOCK_TEST_FACE" >>"$XDG_CONFIG_HOME/ticktockrc"
    # The screens case moves the surface itself: no Timepiece to move it back.
    if [ -n "$TT_TIMEPIECE" ] && [ "$TT_CASE" != screens ] && [ "$TT_CASE" != scales ]; then
        start_timepiece
    fi
    # The handover case: another program holds the notification server's name
    # as the server starts (one taken while it was down after a crash).
    if [ "$TT_CASE" = handover ]; then
        "$TT_JOB" --own org.freedesktop.Notifications --hold 4000 >>"$h/job.log" 2>&1 & holder=$!
        waitname org.freedesktop.Notifications
    fi
    # The history case: what the server and KWin tell each other, in case the
    # pie opened again gets no keyboard.
    { [ "$TT_CASE" = history ] || [ "$TT_CASE" = reopen ]; } && set -- env WAYLAND_DEBUG=client
    QML_IMPORT_PATH="$TT_QMLPATH" QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="org.ticktock.notifications.*.debug=true" \
        TICKTOCK_NOTIFICATIONS_COMMIT_STATE=1 "$@" "$TT_APP" $motionarg >"$h/app.log" 2>&1 &
    waitname org.ticktock.Notifications
    waitname org.freedesktop.Notifications
    sleep 1
    dbus-monitor --session "type=signal,interface=org.freedesktop.Notifications" >"$h/signals.log" 2>&1 &
    sleep 0.3
}
# The process that owns the server's bus name: the one that is up and
# answering, not a crashed one still unwinding or a restart still starting.
owner() {
    dbus-send --session --print-reply=literal --dest=org.freedesktop.DBus / org.freedesktop.DBus.GetConnectionUnixProcessID \
        string:org.freedesktop.Notifications 2>/dev/null | awk '{ print $NF }' | grep -E '^[0-9]+$'
}
# After a crash: wait until another process than $1 owns the name and
# answers (the restart is KCrash's; how long the new process takes depends on
# the machine). Sets np and restart_tenths; 300 steps of 0.2 s at most.
await_restart() { # old pid
    i=0; np=""
    while [ "$i" -lt 300 ]; do
        sleep 0.2; i=$((i + 1))
        o=$(owner)
        if [ -n "$o" ] && [ "$o" != "$1" ] && [ -n "$(prop Mapped 2>/dev/null)" ]; then
            np=$o; restart_tenths=$((i * 2)); return 0
        fi
    done
    restart_tenths=$((i * 2)); return 1
}
# The crash cases: before each intended crash of $1, that it will leave no
# core: the preload ran in this very process, and the kernel made the files in
# its /proc entry root's, as for any undumpable process (root owns them
# anyway when the test runs as root).
crashed=""; crash_at=""; ncrash=0
nocore_before() { # pid
    [ -n "${TT_NOCORE:-}" ] || return 0
    ncrash=$((ncrash + 1))
    check "no-core-$ncrash" 1 "$(grep -c "tick-tock-no-core: pid $1 core limit 0, undumpable" "$h/app.log")"
    [ "$(id -u)" = 0 ] || check "undumpable-$ncrash" 0 "$(stat -c %u "/proc/$1/status" 2>/dev/null)"
    crashed="$crashed $1"; [ -n "$crash_at" ] || crash_at=$(date +%s)
}
# After them: where systemd-coredump runs, it has no entry for any of them
# (an entry, even with no core stored, is what starts DrKonqi).
nocore_after() {
    [ -n "${TT_NOCORE:-}" ] && [ -n "$crashed" ] || return 0
    if command -v coredumpctl >/dev/null 2>&1 && [ -d /run/systemd/system ] && grep -q systemd-coredump /proc/sys/kernel/core_pattern; then
        sleep 3
        n=0
        for p in $crashed; do
            n=$((n + 1))
            check "no-coredump-$n" 0 "$(coredumpctl --no-pager list --no-legend --since="@$((crash_at - 1))" "$p" 2>/dev/null | grep -c .)"
        done
    else
        info "no systemd-coredump here: no entries to ask for"
    fi
}
# Anti-aliased edges (NT-01): blended pixels along a bead's curve in a
# snapshot, at least <min>. Python 3 reads the PNG (tests/e2e/edgecheck.py).
edgecheck() { # name png bead-rect mode min
    if ! command -v python3 >/dev/null; then info "no python3: $1 not checked"; return; fi
    n=$(python3 "$(dirname "$0")/edgecheck.py" "$2" "$3" "$4" 2>>"$h/edgecheck.log")
    info "$1: $n blended pixels"
    check "$1" yes "$([ -n "$n" ] && [ "$n" -ge "$5" ] && echo yes || echo no)"
}
# Whether Ember's glyph <name> can be drawn here: the checks of what is drawn
# need tick-tock-themes' icons (tests/CMakeLists.txt, XDG_DATA_DIRS).
glyph() {
    for d in $(echo "${XDG_DATA_DIRS:-/usr/local/share:/usr/share}" | tr : ' '); do
        [ -e "$d/icons/hicolor/scalable/actions/$1.svg" ] && return 0
    done
    info "no $1 in any icon theme here: its drawing is not checked"
    return 1
}
waitname() {
    i=0
    while [ "$i" -lt 50 ]; do
        dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
            "string:$1" 2>/dev/null | grep -q 'boolean true' && return 0
        sleep 0.2; i=$((i + 1))
    done
    info "no owner for $1"
}

# One fake input device for the whole session, there before the app starts,
# as a computer has its mouse: the nested KWin has none of its own, and each
# $TT_FAKE call adds one and takes it away again, so the seat would gain and
# lose its pointer with every call (tick-tock-table#141,
# tick-tock-home-search#130). Started after the app, it hid that the recall
# list's buttons took no hover from a pointer that was there first
# (docs/status/2026-12-25-hover-preexisting-pointer.md).
"$TT_FAKE" sleep 600000 &
input_holder=$!
trap 'kill $input_holder 2>/dev/null' EXIT
sleep 0.3
start
info "anchor: $(prop Anchor)"
case "$TT_CASE" in
lifecycle)
    command -v notify-send >/dev/null && info "sender: notify-send" || info "sender: gdbus (no notify-send here)"
    id=$(send "Tester" "Hello" "From an app, unchanged")
    info "id=$id"
    waitmatch Beads "*:$id:*" 20
    checkmatch arrives-as-a-pill "$id:Tester:showing" "$(prop State)"
    check mapped "boolean true" "$(prop Mapped)"
    check waiting-before "int32 0" "$(prop Waiting)"
    # The theme's arrival sound (rule 1.18; audible only with an audio device).
    checkmatch arrival-sound "notificationArrive *" "$(prop LastSound)"
    # Decision 19: on The Timepiece's screen (a Timepiece with Screen).
    if [ -n "$TT_TIMEPIECE" ] && [ -n "$(tprop Screen)" ]; then
        check on-the-timepieces-screen "$(tprop Screen)" "$(prop Screen)"
    fi
    bead=$(prop Beads); info "beads=$bead"
    dock=$(prop Anchor | sed 's/.*dock=//')
    check over-the-recall-button "$(xof "$dock")" "$(echo "$bead" | cut -d: -f3 | cut -d, -f1)"
    checkmatch input-on-the-pill "*,*,*,*" "$(prop InputRegion)"
    call Snapshot "string:$h/arrive.png" >/dev/null
    arrived_bead=$(call ItemRect string:bead)
    sleep 2
    checkmatch still-running-at-2s "$id:Tester:showing" "$(prop State)"
    # Read after the timing checks: decoding the PNG takes a moment.
    edgecheck arc-anti-aliased "$h/arrive.png" "$arrived_bead" arc 12
    # 3 s from settings, not the 5 s default.
    waitmatch State "$id:Tester:docked" 25
    check folded-and-docked "$id:Tester:docked" "$(prop State)"
    check waiting-after "int32 1" "$(prop Waiting)"
    check bead-gone "" "$(prop Beads)"
    check unmapped-when-empty "boolean false" "$(prop Mapped)"
    if [ -n "$TT_TIMEPIECE" ] && [ -n "$(tprop RecallRect)" ]; then
        rr=$(tprop RecallRect); info "timepiece recall button $rr"
        check timepiece-shows-the-count "int32 1" "$(tprop RecallCount)"
        rx=$(echo "$rr" | awk -F, '{ printf "%d", $1 + $3 / 2 }'); ry=$(echo "$rr" | awk -F, '{ printf "%d", $2 + $4 / 2 }')
        "$TT_FAKE" move "$rx" "$ry" sleep 150 click left sleep 600
        info "recall: clicked The Timepiece's recall button"
    else
        call ToggleRecall >/dev/null; sleep 0.5
        info "recall: called ToggleRecall (what the recall button calls)"
    fi
    check recall-open "boolean true" "$(prop RecallOpen)"
    checkmatch recall-brings-it-back "r$id:$id:*" "$(prop RecallList)"
    call Snapshot "string:$h/recall.png" >/dev/null
    if [ -n "$TT_TIMEPIECE" ] && [ -n "$(tprop RecallRect)" ]; then
        "$TT_FAKE" move "$rx" "$ry" sleep 150 click left sleep 600
    else
        call ToggleRecall >/dev/null; sleep 0.5
    fi
    check recall-closed "boolean false" "$(prop RecallOpen)"
    check still-waiting "int32 1" "$(prop Waiting)"
    ;;
pie)
    printf '[Notifications]\nHideDelay=3\n\n[Pie][Zoom]\nnotification=1.5\n' >"$XDG_CONFIG_HOME/ticktockrc"
    id=$(send "Chat" "Ann" "Lunch?" '["yes","Yes","no","No"]')
    waitmatch Beads "*:$id:*" 20
    pill=$(call ItemCenter string:pill); info "pill at $pill"
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 150 click right sleep 600
    check pie-open "boolean true" "$(prop PieOpen)"
    check which-pie notification "$(prop OpenPie)"
    # Its own remembered zoom (an accessibility setting, pie engine
    # docs/zoom.md): key "notification", read from ticktockrc at summon.
    check zoom-key notification "$(prop PieZoomKey)"
    check zoom-remembered "double 1.5" "$(prop PieZoom)"
    check one-layout "Copy|Settings(dim)|App actions|Open(dim)|Reply(dim)|Snooze|Mute app|Dismiss" "$(prop Slices)"
    call Snapshot "string:$h/pie.png" >/dev/null
    sleep 3.5
    checkmatch arc-waits-while-open "$id:Chat:showing" "$(prop State)"
    "$TT_FAKE" key 1 sleep 500
    check esc-closes "boolean false" "$(prop PieOpen)"
    # Back to the theme's size (summons reread the file), so the slice
    # offsets below hold.
    printf '[Notifications]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/ticktockrc"
    # Dismiss, at the far right of the fan on the pill's top edge. On the
    # bottom edge the pill grows upward while its pie is open, so the top
    # edge is read from the pill as drawn.
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 150 click right sleep 600
    pr=$(call ItemRect string:pill); info "open pill at $pr"
    ax=$(echo "$pr" | awk -F, '{ printf "%d", $1 + $3 / 2 }'); ay=$(yof "$pr")
    # Dismiss is destructive: a click only aims it; it is pulled past the rim
    # (rule 2.14) and let go at the notch.
    "$TT_FAKE" move $((ax + 118)) $((ay - 23)) sleep 200 click left sleep 600
    check click-does-not-dismiss "boolean true" "$(prop PieOpen)"
    "$TT_FAKE" move $((ax + 118)) $((ay - 23)) sleep 200 down left sleep 150 move $((ax + 170)) $((ay - 33)) sleep 80 \
        move $((ax + 230)) $((ay - 45)) sleep 80 move $((ax + 290)) $((ay - 56)) sleep 80 \
        move $((ax + 350)) $((ay - 67)) sleep 300 up left sleep 600
    check dismissed "dismiss:$id" "$(prop LastAction)"
    check gone "" "$(prop State)"
    sleep 0.3
    checkmatch app-told "*NotificationClosed*uint32 $id*uint32 2*" "$(signals | tr '\n' ' ')"
    ;;
quickreply)
    id=$(send "Chat" "Ann" "Lunch?" '["yes","Yes","no","No"]')
    waitmatch Beads "*:$id:*" 20
    pill=$(call ItemCenter string:pill)
    folded=$(call ItemRect string:pill)
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 4000
    checkmatch hover-holds-the-arc "$id:Chat:showing" "$(prop State)"
    # On the bottom edge the pill expands upward: its bottom stays on the
    # bead's row and its top climbs (maintainer's decision, 2026-11-30).
    grown=$(call ItemRect string:pill); info "pill $folded, expanded $grown"
    fb=$(( $(yof "$folded") + $(echo "$folded" | cut -d, -f4) ))
    gb=$(( $(yof "$grown") + $(echo "$grown" | cut -d, -f4) ))
    check expands-up-keeps-its-row "$fb" "$gb"
    check expands-up-top-climbs yes "$([ "$(yof "$grown")" -lt "$(yof "$folded")" ] && echo yes || echo no)"
    yes=$(call ItemCenter string:quick-yes); info "quick reply Yes at $yes"
    checkmatch expanded-with-quick-replies "*,*" "$yes"
    call Snapshot "string:$h/expanded.png" >/dev/null
    "$TT_FAKE" move "$(xof "$yes")" "$(yof "$yes")" sleep 150 click left sleep 600
    check quick-reply "action:$id:yes" "$(prop LastAction)"
    checkmatch app-gets-the-action "*ActionInvoked*uint32 $id*\"yes\"*" "$(signals | tr '\n' ' ')"
    "$TT_FAKE" move 100 100 sleep 300
    # Inline reply (KDE's inline-reply): Reply, type, Enter.
    rid=$(send "Chat" "Bob" "Where are you?" '["inline-reply","Reply"]' '{"x-kde-reply-placeholder-text": <"Reply to Bob">}')
    waitmatch Beads "*:$rid:*" 20
    pill=$(call ItemCenter string:pill)
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 500
    rb=$(call ItemCenter string:quick-reply); info "Reply at $rb"
    "$TT_FAKE" move "$(xof "$rb")" "$(yof "$rb")" sleep 150 click left sleep 800
    "$TT_FAKE" key 24 key 37 sleep 200 key 28 sleep 800 # o, k, Enter
    check typed-reply "reply:$rid:ok" "$(prop LastAction)"
    checkmatch app-gets-the-reply "*NotificationReplied*uint32 $rid*\"ok\"*" "$(signals | tr '\n' ' ')"
    ;;
kinds)
    cid=$(send "Phone" "Incoming call" "Carol" '["accept","Answer","reject","Decline"]' '{"category": <"call.incoming">, "urgency": <byte 2>}' 0)
    waitmatch Beads "*:$cid:*" 20
    checkmatch call-kind "*:$cid:*:call:1:*" "$(prop Beads)"
    sleep 4
    checkmatch call-has-no-countdown "*$cid:Phone:showing*" "$(prop State)"
    if glyph tt-decline; then
        checkmatch answer-is-drawn "*,*" "$(call ItemCenter string:call-glyph-accept)"
        checkmatch decline-is-drawn "*,*" "$(call ItemCenter string:call-glyph-reject)"
    fi
    ans=$(call ItemCenter string:call-accept); info "Answer at $ans"
    "$TT_FAKE" move "$(xof "$ans")" "$(yof "$ans")" sleep 150 click left sleep 600
    check answered "action:$cid:accept" "$(prop LastAction)"
    checkmatch app-gets-answer "*ActionInvoked*uint32 $cid*\"accept\"*" "$(signals | tr '\n' ' ')"
    # Away from the pills: the session's held pointer would rest where the
    # next ones come, and a pointer over a pill holds its arc.
    "$TT_FAKE" move 100 100 sleep 300
    # A group: two from one app share a bead with a count.
    g1=$(send "Mail" "Invoice" "One"); g2=$(send "Mail" "Receipt" "Two")
    waitmatch Beads "*:$g2+$g1:*" 20
    checkmatch one-bead-two "*:$g2+$g1:*:plain:2:*" "$(prop Beads)"
    # An app timeout (1.5 s, under the 3 s hide delay): its arc runs 1.5 s,
    # then it expires: the app hears "expired" (reason 1) and it stays in recall.
    eid=$(send "Kettle" "Tea" "Ready" '["ok","OK"]' "$nohints" 1500)
    sleep 2.5
    checkmatch app-hears-expired "*NotificationClosed*uint32 $eid*uint32 1*" "$(signals | tr '\n' ' ')"
    checkmatch expired-stays-docked "*$eid:Kettle:docked*" "$(prop State)"
    # A download: the job's progress reaches its bead.
    "$TT_JOB" org.kde.dolphin "Copying photos" 20 60 --hold 3000 >"$h/job.log" 2>&1 &
    waitmatch Beads "*download:1:0.6*" 30
    checkmatch download-fills "*download:1:0.6*" "$(prop Beads)"
    call Snapshot "string:$h/kinds.png" >/dev/null
    # NT-31: an expanded group lists its members.
    g3=$(send "Post" "Sam" "Three"); g4=$(send "Post" "Ben" "Four")
    waitmatch Beads "*:$g4+$g3:*" 20
    b=$(prop Beads | tr '|' '\n' | grep ":$g4+$g3:" | cut -d: -f3); "$TT_FAKE" move "$(xof "$b")" "$(yof "$b")" sleep 900
    rows=$(call ItemRect string:groupMembers); info "group members $rows"
    check group-lists-members yes "$([ -n "$rows" ] && [ "$(echo "$rows" | cut -d, -f4)" -gt 20 ] && echo yes || echo no)"
    "$TT_FAKE" move 20 20 sleep 300
    edgecheck glass-anti-aliased "$h/kinds.png" "$(call ItemRect string:bead)" glass 18
    ;;
edges)
    # The expanded pill grows away from the edge at every placement The
    # Timepiece has (maintainer's decision, 2026-11-30): it stays on screen,
    # keeps its first line on the bead's row, and grows up on the bottom
    # edge and the bottom corners of the side edges, down on the others.
    # Without The Timepiece, only the fallback (bottom center).
    if [ -n "$TT_TIMEPIECE" ] && [ -n "$(tprop RecallRect)" ]; then
        places="bottom-center bottom-left bottom-right top-center top-left top-right left-top left-bottom right-top right-bottom"
    else
        places="fallback"
    fi
    body="A longer message, so the expanded pill is tall: it runs over several lines and carries two quick replies below it, as a chat message would."
    n=0
    for p in $places; do
        n=$((n + 1))
        if [ "$p" != fallback ]; then
            check "$p-placed" "boolean true" "$(tcall SetDefaultPlacement "string:$p")"
            waitmatch Anchor "${p%%-*} *" 30
            sleep 0.5
        fi
        info "$p: $(prop Anchor)"
        id=$(send "App$n" "Edge $p" "$body" '["yes","Yes","no","No"]')
        waitmatch Beads "*:$id:*" 20
        pill=$(call ItemCenter string:pill)
        folded=$(call ItemRect string:pill)
        "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 800
        grown=$(call ItemRect string:pill); info "$p: pill $folded, expanded $grown"
        call Snapshot "string:$h/edge-$p.png" >/dev/null
        gx=$(xof "$grown"); gy=$(yof "$grown"); gw=$(echo "$grown" | cut -d, -f3); gh=$(echo "$grown" | cut -d, -f4)
        fy=$(yof "$folded"); fh=$(echo "$folded" | cut -d, -f4)
        check "$p-expanded" yes "$([ "$gh" -gt "$fh" ] && echo yes || echo no)"
        check "$p-on-screen" yes "$([ "$gx" -ge 0 ] && [ "$gy" -ge 0 ] && [ $((gx + gw)) -le 1280 ] && [ $((gy + gh)) -le 800 ] && echo yes || echo no)"
        case "$p" in
            top-* | *-top) check "$p-grows-down" "$fy" "$gy" ;;
            *) check "$p-grows-up" "$((fy + fh))" "$((gy + gh))" ;;
        esac
        "$TT_FAKE" move 640 400 sleep 200
        gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications \
            -m org.freedesktop.Notifications.CloseNotification "$id" >/dev/null
        waitmatch State "" 20
    done
    ;;
ontop)
    # An expanded pill is whole, on screen, over everything and the only
    # thing the pointer reaches there (maintainer, 2026-12-04).
    body="A longer message, so the expanded pill is tall: it runs over several lines and carries two quick replies below it, as a chat message would."
    i=0
    while [ "$i" -lt 20 ]; do
        i=$((i + 1))
        send "App$i" "Number $i" "$body" '["default","Open","yes","Yes"]' >/dev/null
    done
    sleep 1
    check top-layer top "$(prop Layer)"
    onscreen() { # name, "x,y,w,h": tall, and wholly on the 1280x800 screen
        set -- "$1" $(echo "$2" | tr ',' ' ')
        check "$1" yes "$([ "${5:-0}" -gt 60 ] && [ "$2" -ge 0 ] && [ "$3" -ge 0 ] && [ $(($2 + $4)) -le 1280 ] && [ $(($3 + $5)) -le 800 ] && echo yes || echo no)"
    }
    # The bead farthest up: no room above it, so the pill shifts inward.
    far=$(prop Beads | tr '|' '\n' | cut -d: -f3 | sort -t, -k2 -n | head -1)
    near=$(prop Beads | tr '|' '\n' | cut -d: -f3 | sort -t, -k2 -n | tail -1)
    px=$(($(xof "$far") - 100)); info "farthest bead $far, nearest $near"
    "$TT_FAKE" move "$px" "$(yof "$far")" sleep 800
    shown=$(prop ExpandedPill); info "expanded at the far end: $shown"
    onscreen far-pill-on-screen "$shown"
    check overlay-while-expanded overlay "$(prop Layer)"
    # Out in one stroke: collapsed, and back on the top layer.
    "$TT_FAKE" move "$px" "$(yof "$far")" sleep 300 move 400 60 sleep 200 move 200 90 sleep 200 move 100 100 sleep 800
    check collapsed "" "$(prop ExpandedPill)"
    check top-again top "$(prop Layer)"
    # The nearest pill grows over the ones above: a click and the pointer
    # there stay with it.
    "$TT_FAKE" move "$px" "$(yof "$near")" sleep 800
    grown=$(prop ExpandedPill); info "expanded at the near end: $grown"
    over=$(($(yof "$grown") + 8))
    before=$(prop LastAction); state=$(prop State)
    "$TT_FAKE" move "$px" "$over" sleep 500 click left sleep 800
    check click-stays-in-the-pill "$before|$state" "$(prop LastAction)|$(prop State)"
    check hover-stays-in-the-pill "$grown" "$(prop ExpandedPill)"
    call Snapshot "string:$h/ontop.png" >/dev/null
    "$TT_FAKE" move 100 100 sleep 500
    # In recall the farthest row is not cut at the list's edge.
    call ToggleRecall >/dev/null
    sleep 1
    far=$(prop RecallList | tr '|' '\n' | cut -d: -f3 | sort -t, -k2 -n | sed -n 2p)
    "$TT_FAKE" move "$px" "$(yof "$far")" sleep 800
    shown=$(prop ExpandedPill); info "expanded in recall at $far: $shown"
    onscreen recall-pill-whole "$shown"
    "$TT_FAKE" move "$px" "$(($(yof "$shown") + 8))" sleep 300 click left sleep 600
    check click-keeps-recall "boolean true" "$(prop RecallOpen)"
    call Snapshot "string:$h/ontop-recall.png" >/dev/null
    ;;
collapse)
    # Until the expansion has fully receded, the pill stays on top and keeps
    # the pointer (maintainer, 2026-12-04).
    body="A longer message, so the expanded pill is tall: it runs over several lines and carries two quick replies below it, as a chat message would."
    for i in 1 2 3; do send "App$i" "Number $i" "$body" '["default","Open","yes","Yes"]' >/dev/null; done
    sleep 5
    near=$(prop Beads | tr '|' '\n' | cut -d: -f3 | sort -t, -k2 -n | tail -1)
    px=$(($(xof "$near") - 100))
    "$TT_FAKE" move "$px" "$(yof "$near")" sleep 5000
    grown=$(prop ExpandedPill); info "expanded: $grown"
    over=$(($(yof "$grown") + 40))
    before="$(prop LastAction)|$(prop State)"
    # Out in one stroke, and a click where it still covers the pill above.
    "$TT_FAKE" move "$px" "$over" sleep 100 move 400 600 sleep 50 move 200 500 sleep 50 move 100 400 sleep 100 \
        move "$px" "$over" sleep 50 click left sleep 100 move 400 600 sleep 50 move 100 400 sleep 50
    info "receding: $(prop ExpandedPill)"
    checkmatch still-raised-while-receding "*,*" "$(prop ExpandedPill)"
    check still-overlay-while-receding overlay "$(prop Layer)"
    check click-while-receding-stays "$before" "$(prop LastAction)|$(prop State)"
    sleep 5
    check receded "" "$(prop ExpandedPill)"
    check top-after top "$(prop Layer)"
    ;;
formlayout)
    # A stored fan order (ticktockrc [Layouts] notification@fan) is what the
    # notification pie shows: it opens as an edge fan.
    printf '[Notifications]\nHideDelay=3\n\n[Layouts]\nnotification@fan=item:dismiss,item:copy\n' >"$XDG_CONFIG_HOME/ticktockrc"
    send "Chat" "Ann" "Lunch?" >/dev/null
    waitmatch Beads "*:1:*" 20
    pill=$(call ItemCenter string:pill)
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 150 click right sleep 600
    check fan-order "Dismiss|Copy" "$(prop Slices)"
    "$TT_FAKE" key 1 sleep 500
    ;;
recallzoom)
    # Recall zooms as a pie does (Ctrl and the wheel, Ctrl +/-), remembers it
    # under `recall`; a plain scroll does not zoom.
    send "Chat" "Ann" "Lunch?" >/dev/null
    waitmatch Beads "*:1:*" 20
    call ToggleRecall >/dev/null
    sleep 1
    width() { # collapsed: the pointer away from the list
        "$TT_FAKE" move 900 300 sleep 500 move 901 301 sleep 300
        call ItemRect string:pill | cut -d, -f3
    }
    before=$(width)
    pill=$(call ItemCenter string:pill)
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 200 scroll -15 sleep 600
    check scroll-does-not-zoom "$before" "$(width)"
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 200 keydown 29 sleep 100 scroll -15 sleep 100 keyup 29 sleep 800
    bigger=$(width); info "pill $before, zoomed $bigger"
    check ctrl-wheel-zooms yes "$([ "$bigger" -gt "$before" ] && echo yes || echo no)"
    checkmatch zoom-remembered "recall=1.1*" "$(grep '^recall=' "$XDG_CONFIG_HOME/ticktockrc")"
    "$TT_FAKE" keydown 29 sleep 100 key 12 sleep 100 keyup 29 sleep 800 # Ctrl and minus
    check ctrl-minus-zooms-back "$before" "$(width)"
    call Snapshot "string:$h/recallzoom.png" >/dev/null
    ;;
icon)
    # The bead shows the app's icon (rule 6.1); the letter only without one.
    id=$(TT_ICON=dialog-information send "Notes" "With an icon" "Body" "$noactions")
    waitmatch Beads "*:$id:*" 20
    checkmatch has-the-icon "*,*" "$(call ItemCenter string:app-icon)"
    call Snapshot "string:$h/icon.png" >/dev/null
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications \
        -m org.freedesktop.Notifications.CloseNotification "$id" >/dev/null
    waitmatch State "" 20
    id=$(TT_ICON=no-such-icon-anywhere send "Notes" "No icon" "Body" "$noactions")
    waitmatch Beads "*:$id:*" 20
    check letter-without-one "" "$(call ItemCenter string:app-icon)"
    # A line icon is white on the app's color, as the letter is. call-start is
    # one of Ember's glyphs, whose file is black.
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications \
        -m org.freedesktop.Notifications.CloseNotification "$id" >/dev/null
    waitmatch State "" 20
    id=$(TT_ICON=call-start send "Phone" "A line icon" "Body" "$noactions")
    waitmatch Beads "*:$id:*" 20
    sleep 1 # arrived, and drawn
    call Snapshot "string:$h/line-icon.png" >/dev/null
    glyph tt-call && edgecheck line-icon-white "$h/line-icon.png" "$(call ItemRect string:app-icon)" ink 20
    # A warning too: Breeze's orange sign vanished on its own orange.
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications \
        -m org.freedesktop.Notifications.CloseNotification "$id" >/dev/null
    waitmatch State "" 20
    id=$(TT_ICON=dialog-warning send "System" "Low disk space" "Body" "$noactions")
    waitmatch Beads "*:$id:*" 20
    sleep 1
    call Snapshot "string:$h/warning.png" >/dev/null
    glyph tt-warning && edgecheck warning-white "$h/warning.png" "$(call ItemRect string:app-icon)" ink 20
    # NT-32: the app's own image (the image-path hint; a snapshot is a PNG
    # to hand) shows as the expanded pill's preview.
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications \
        -m org.freedesktop.Notifications.CloseNotification "$id" >/dev/null
    waitmatch State "" 20
    id=$(send "Shot" "Screenshot" "saved" "$noactions" "{\"image-path\": <\"$h/icon.png\">}" 0)
    waitmatch Beads "*:$id:*" 20
    p=$(call ItemCenter string:pill); "$TT_FAKE" move "$(xof "$p")" "$(yof "$p")" sleep 900
    pv=$(call ItemRect string:preview); info "preview $pv"
    check preview-shown yes "$([ -n "$pv" ] && [ "$(echo "$pv" | cut -d, -f4)" -gt 8 ] && echo yes || echo no)"
    ;;
stall)
    # A Timepiece that stops answering must not stall the notifications:
    # the host asks it without blocking, and keeps its last place while it
    # does not answer (the fallback is only for a Timepiece that is gone).
    # The Timepiece moves to the top first, so a fallback would show.
    if [ -n "$TT_TIMEPIECE" ] && [ -n "$(tprop RecallRect)" ]; then
        tp=$(dbus-send --session --print-reply=literal --dest=org.freedesktop.DBus / org.freedesktop.DBus.GetConnectionUnixProcessID \
            string:org.ticktock.Timepiece 2>/dev/null | awk '{print $2}')
        info "timepiece pid $tp"
        tcall SetDefaultPlacement string:top-center >/dev/null
        waitmatch Anchor "top *" 30
        kill -STOP "$tp"
        sleep 1
        t0=$(date +%s%N)
        id=$(send "Chat" "Ann" "While The Timepiece is stopped" "$noactions")
        waitmatch Beads "*:$id:*" 20
        t1=$(date +%s%N)
        checkmatch arrives-while-it-stalls "*:$id:*" "$(prop Beads)"
        checkmatch keeps-its-place "top *" "$(prop Anchor)"
        check answers-at-once yes "$([ $(( (t1 - t0) / 1000000 )) -lt 1500 ] && echo yes || echo no)"
        info "arrived in $(( (t1 - t0) / 1000000 )) ms"
        kill -CONT "$tp"
        sleep 1
        checkmatch still-there "top *" "$(prop Anchor)"
    else
        info "no Timepiece: nothing to stall"
    fi
    ;;
screens)
    # Two outputs. With no Timepiece, the primary one; then as if The
    # Timepiece reported the second, and a name not here.
    first=$(prop Screen); info "screens: on $first"
    checkmatch starts-on-a-screen "?*" "$first"
    second=$( [ "$first" = Virtual-0 ] && echo Virtual-1 || echo Virtual-0 )
    call FollowScreen "string:$second" >/dev/null; sleep 0.5
    check follows-to-the-second "$second" "$(prop Screen)"
    id=$(send "Tester" "Over here" "on the second screen")
    waitmatch Beads "*:$id:*" 20
    check shows-there "boolean true" "$(prop Mapped)"
    checkmatch arrives-there "$id:Tester:showing" "$(prop State)"
    call FollowScreen "string:Nowhere-9" >/dev/null; sleep 0.5
    check unknown-name-goes-to-the-primary "$first" "$(prop Screen)"
    check still-shown "boolean true" "$(prop Mapped)"
    ;;
follow)
    # The pills follow The Timepiece when it dodges (maintainer, 2026-12-13),
    # in its time: to its bead when a window leaves it no room, back when the
    # room is there again, and to the other output when it goes there (a
    # change of Plasma's primary output, tick-tock-timepiece#151), entering
    # again there rather than sliding across.
    if [ -z "$TT_TIMEPIECE" ]; then
        info "no Timepiece here: follow not run"
    else
        cxy() { call ItemCenter string:bead; } # the one bead as drawn, "x,y"
        dockx() { prop Anchor | sed 's/.*dock=//' | cut -d, -f1; }
        tcx() { tprop ClockRect | awk -F, '{ printf "%d,%d", $1 + $3 / 2, $2 + $4 / 2 }'; }
        twait() { i=0; while [ "$i" -lt "${2:-100}" ] && [ "$(tprop Presence)" != "$1" ]; do sleep 0.1; i=$((i + 1)); done; }
        watch() { # name: bead centers every 0.1 s for 2.5 s and until it has
            # stood still for half a second (a busy machine draws a move
            # slower than its time), then the frames the host drew of the move
            path=""; k=0; still=0; last=""
            while [ "$k" -lt 25 ] || { [ "$still" -lt 5 ] && [ "$k" -lt 100 ]; }; do
                at=$(cxy); path="$path $at"
                if [ "$at" = "$last" ]; then still=$((still + 1)); else still=0; last=$at; fi
                sleep 0.1; k=$((k + 1))
            done
            info "$1: path$path"
            path="$path $(sed -n 's/.* moved: //p' "$h/app.log" | tail -n 1 | tr ' ' '\n' | sed 's/.*://' | tr '\n' ' ')"
        }
        near() { # name want got (x,y): within 3 px
            check "$1" yes "$(printf '%s %s\n' "$2" "$3" | awk '{ split($1, a, ","); split($2, b, ","); d = (a[1] - b[1]) ^ 2 + (a[2] - b[2]) ^ 2; print (d <= 9) ? "yes" : "no" }')"
            info "$1: want $2 got $3"
        }
        between() { # name from to path: some sample strictly between from and to (x)
            check "$1" yes "$(echo "$4" | tr ' ' '\n' | awk -F, -v a="${2%,*}" -v b="${3%,*}" 'NF == 2 { lo = a < b ? a : b; hi = a < b ? b : a; if ($1 > lo + 2 && $1 < hi - 2) m = 1 } END { print m ? "yes" : "no" }')"
        }
        one_place() { # name x: the input region is one rect, around x
            region=$(prop InputRegion)
            check "$1" yes "$(echo "$region" | awk -F'[,;]' -v x="$2" 'NF == 4 && $1 <= x && x <= $1 + $3 { print "yes"; exit } { print "no"; exit }')"
            info "$1: input $region"
        }
        "$TT_FAKE" move 20 20 sleep 200
        wait_placed
        id=$(send "Follow" "Stays" "follows The Timepiece")
        waitmatch Beads "*:$id:*" 20; sleep 1
        start=$(cxy); info "placed: bead $start, timepiece $(tcx) $(tprop Presence)"
        told=$(($(wc -l <"$h/app.log") + 1)) # its moves from here on
        "$TT_TESTWIN" Cover >"$h/window.log" 2>&1 &
        win=$!
        twait bead
        watch to-the-bead; p1="$path"
        bead=$(tcx); now=$(cxy)
        # Docked on the bead itself, its bead row over it.
        check follows-to-the-bead yes "$(awk -v a="${bead%,*}" -v b="$(dockx)" -v c="${now%,*}" 'BEGIN { print (a - b <= 3 && b - a <= 3 && c - b <= 3 && b - c <= 3) ? "yes" : "no" }')"
        info "follows-to-the-bead: timepiece bead $bead, dock $(dockx), our bead $now"
        between slides-from-where-it-was "$start" "$now" "$p1"
        one_place nothing-left-behind "${now%,*}"
        kill "$win"
        twait placed
        watch back-placed; p2="$path"
        back=$(cxy)
        near follows-back "$start" "$back"
        between slides-back "$now" "$back" "$p2"
        one_place nothing-left-at-the-bead "${back%,*}"
        # In lockstep: from The Timepiece's change (its log) to the first
        # frame of the pills' move (ours), in ms, for each move; there and
        # back twice more, so the middle one counts and not a hitch. On its
        # signal (tick-tock-timepiece#158) that is at most three frames: its
        # announcement waits for one, ours is drawn in the next, and one more
        # for the way between. Frames as long as this run really drew them (a
        # slow machine's are longer), at least 20 ms; but never 100 ms,
        # which a reading twice a second takes and a slow machine does not.
        for n in 2 3; do
            "$TT_TESTWIN" Cover >>"$h/window.log" 2>&1 &
            win=$!
            twait bead; sleep 1
            kill "$win"
            twait placed; sleep 1.5
        done
        sed 's/^/T /' "$h/timepiece.log" >"$h/moves.log"; tail -n "+$told" "$h/app.log" | sed 's/^/N /' >>"$h/moves.log"
        lags=$(awk '
            function ms(t,  p) { split(t, p, /[:.]/); return ((p[1] * 60 + p[2]) * 60 + p[3]) * 1000 + p[4] }
            $1 == "T" && $4 == "presence" { n++; at[n] = ms($2); to[n] = $5 " " $6 }
            $1 == "N" && /follows The Timepiece:/ {
                best = -1
                for (i = 1; i <= n; i++) { d = ms($2) - at[i]; if (to[i] == $7 " " $8 && d >= 0 && (best < 0 || d < best)) best = d }
                if (best >= 0) printf "%d%s ", best, ($NF == "(announced)" ? "" : "r")
            }' "$h/moves.log")
        info "lockstep: ms behind The Timepiece, per move: $lags(r: from a reading, not its signal)"
        if [ -z "$(tprop MoveMs)" ]; then
            info "The Timepiece does not announce its moves (older than tick-tock-timepiece#158): lockstep not checked"
        else
            check moves-on-its-signal yes "$(echo "$lags" | awk '{ print (NF >= 2 && $0 !~ /r/) ? "yes" : "no" }')"
            frame=$(awk -v want=frame -f "$(dirname "$0")/moves.awk" "$h/moves.log")
            late=$(echo "$lags" | tr -d r | tr ' ' '\n' | grep . | sort -n | awk '{ a[NR] = $1 } END { print NR ? a[int((NR + 1) / 2)] : 999 }')
            info "lockstep: the middle one $late ms, this run's frames $frame ms"
            check starts-within-three-frames yes "$(awk -v late="$late" -v f="$frame" 'BEGIN { if (f < 20) f = 20; print (late <= 3 * f && late < 100) ? "yes" : "no" }')"
        fi
        if ! command -v kscreen-doctor >/dev/null 2>&1; then
            info "no kscreen-doctor here: the move between outputs not run"
        else
            before=$(tprop Screen); other=$( [ "$before" = Virtual-1 ] && echo Virtual-0 || echo Virtual-1 )
            kscreen-doctor -o 2>&1 | sed 's/\x1b\[[0-9;]*m//g' >"$h/outputs-before.txt"
            # Another size there (1.25), so another spot too.
            kscreen-doctor "output.$other.scale.1.25" >"$h/kscreen.log" 2>&1
            sleep 1
            kscreen-doctor "output.$other.priority.1" >>"$h/kscreen.log" 2>&1
            sleep 1
            [ "$(tprop Screen)" = "$before" ] && kscreen-doctor "output.$other.primary" >>"$h/kscreen.log" 2>&1
            kscreen-doctor -o 2>&1 | sed 's/\x1b\[[0-9;]*m//g' >"$h/outputs-after.txt"
            i=0; while [ "$i" -lt 50 ] && [ "$(tprop Screen)" = "$before" ]; do sleep 0.1; i=$((i + 1)); done
            if [ "$(tprop Screen)" = "$before" ]; then
                info "The Timepiece stayed on $before (one older than tick-tock-timepiece#151): the move between outputs not checked"
            else
                watch other-output; p3="$path"
                check follows-to-the-other-output "$(tprop Screen)" "$(prop Screen)"
                dock=$(prop Anchor | sed 's/.*dock=//')
                check over-the-recall-button-there "${dock%,*}" "$(cxy | cut -d, -f1)"
                # A new surface there, the pill at its spot at once: never
                # drawn between the old spot and the new one.
                there=$(cxy); info "other-output: from ${back%,*} to ${there%,*}"
                check another-spot-there yes "$([ "${there%,*}" != "${back%,*}" ] && echo yes || echo no)"
                check no-slide-across "" "$(echo "$p3" | tr ' ' '\n' | grep . | awk -F, -v a="${back%,*}" -v b="${there%,*}" '($1 - a) ^ 2 > 9 && ($1 - b) ^ 2 > 9 { printf "%s ", $0 }')"
                check shown-there "boolean true" "$(prop Mapped)"
            fi
        fi
    fi
    ;;
recallbuttons)
    # Clear all and Do not disturb (maintainer, 2026-12-16): "always the row
    # closest to the notification recall button", with highlight and press.
    CLEAR=string:recall-clearAll; DND=string:recall-dnd
    rect() { call ItemRect "$1"; }
    state() { call RecallButton "$1"; }
    yes_if() { check "$1" yes "$(awk "BEGIN { print ($2) ? \"yes\" : \"no: $2\" }")"; }
    # The nearest row's edge toward the buttons, and theirs toward the rows:
    # nothing between them and the recall button but them.
    nearest() { # name
        a=$(prop Anchor); ry=$(echo "$a" | sed 's/.*dock=//' | cut -d, -f2)
        b=$(rect $DND); by=$(echo "$b" | awk -F, '{ print $2 + $4 / 2 }')
        rows=$(prop RecallList | tr '|' '\n' | grep . | cut -d: -f3 | cut -d, -f2)
        bad=$(for y in $rows; do echo "$y"; done | awk -v b="$by" -v r="$ry" 'function d(v) { return v < 0 ? -v : v } d($1 - r) <= d(b - r) { printf "%s ", $1 }')
        check "$1" "" "$bad"
    }
    if [ -n "$TT_TIMEPIECE" ] && [ -n "$(tprop RecallRect)" ]; then
        wait_placed
        for many in 0 3 20; do
            [ "$many" = 0 ] || { i=$(prop Waiting | sed 's/int32 //'); while [ "$i" -lt "$many" ]; do i=$((i + 1)); send "App$i" "n$i" "b" >/dev/null; done; sleep 4; }
            for place in bottom-center bottom-left bottom-right top-center top-left top-right left-top left-bottom right-top right-bottom; do
                tcall SetDefaultPlacement "string:$place" >/dev/null; sleep 0.2; wait_placed
                call ToggleRecall >/dev/null; sleep 0.3
                nearest "$many-rows-$place"
                eval "was=\${at_$(echo "$place" | tr - _):-}"; now=$(rect $CLEAR)/$(rect $DND)
                if [ -z "$was" ]; then eval "at_$(echo "$place" | tr - _)=\$now"; info "$place: $now, recall $(tprop RecallRect)"
                else check "$many-rows-same-place-$place" "$was" "$now"; fi
                call ToggleRecall >/dev/null; sleep 0.1
            done
        done
        tcall SetDefaultPlacement string:bottom-center >/dev/null; sleep 0.3; wait_placed
    else
        info "no Timepiece with RecallRect here: the ten placements not run"
        i=0; while [ "$i" -lt 20 ]; do i=$((i + 1)); send "App$i" "n$i" "b" >/dev/null; done; sleep 4
    fi
    call ToggleRecall >/dev/null; sleep 0.6
    c=$(call ItemCenter $CLEAR); d=$(call ItemCenter $DND); still=$(rect $CLEAR)
    # At rest, aimed by the mouse, pressed, slid off: canceled.
    checkmatch at-rest "0.00 0.00 0.00" "$(state $CLEAR)"
    "$TT_FAKE" move "$(xof "$c")" "$(yof "$c")" sleep 600
    checkmatch aimed-by-the-mouse "aimed 1.00 0.00 0.00" "$(state $CLEAR)"
    # Looked at while it is held: a run of the fake input lets go as it ends.
    "$TT_FAKE" move "$(($(xof "$c") + 1))" "$(yof "$c")" sleep 100 down left sleep 900 move 20 20 sleep 400 up left sleep 100 &
    sleep 0.7; pressed=$(state $CLEAR); sleep 0.6; off=$(state $CLEAR); wait $!; sleep 0.2
    checkmatch pressed-by-the-mouse "*pressed *1.00 1.00 0.00" "$pressed"
    checkmatch slid-off "0.00 0.00 0.00" "$off"
    check sliding-off-cancels "boolean true" "$(prop RecallOpen)"
    checkmatch and-clears-nothing "int32 20" "$(prop Waiting)"
    check at-the-same-place "$still" "$(rect $CLEAR)"
    # A finger: pressed at once, and nothing stays lit after it.
    # (The pause: with no held device the app heard of the touch screen only as
    # the fake device appeared.)
    "$TT_FAKE" sleep 300 touch "$(xof "$d")" "$(yof "$d")" sleep 800 lift sleep 100 &
    sleep 0.8; pressed=$(state $DND); wait $!; sleep 0.2
    checkmatch pressed-by-a-finger "*pressed *" "$pressed"
    check a-tap-turns-it-on "boolean true" "$(prop DoNotDisturb)"
    sleep 1
    checkmatch on-and-not-aimed "on 0.00 0.00 0.00" "$(state $DND)"
    # Changed from elsewhere: it turns over too.
    call SetDoNotDisturb boolean:false >/dev/null
    turns=""; i=0; while [ "$i" -lt 12 ]; do turns="$turns $(state $DND | awk '{ print $NF }')"; sleep 0.02; i=$((i + 1)); done
    info "turning:$turns"
    checkmatch turns-over-from-elsewhere yes "$(echo "$turns" | tr ' ' '\n' | awk '$1 > 0 && $1 < 1 { m = 1 } END { print m ? "yes" : "no" }')"
    # The keys (Tab 15, Enter 28, Space 57, Esc 1): first from the button.
    "$TT_FAKE" key 15 sleep 500
    checkmatch tab-aims-the-first "aimed focused 1.00 *" "$(state $CLEAR)"
    "$TT_FAKE" key 15 sleep 500
    checkmatch tab-aims-the-next "aimed focused 1.00 *" "$(state $DND)"
    "$TT_FAKE" keydown 57 sleep 800 keyup 57 sleep 100 &
    sleep 0.5; pressed=$(state $DND); wait $!; sleep 0.2
    checkmatch space-presses "*pressed *" "$pressed"
    check space-turns-it-on "boolean true" "$(prop DoNotDisturb)"
    call SetDoNotDisturb boolean:false >/dev/null
    "$TT_FAKE" key 15 sleep 300
    # By its state, not by how far the highlight has faded.
    check tab-goes-on-to-the-list "" "$(state $DND | grep -oE 'aimed|focused' | tr '\n' ' ')"
    "$TT_FAKE" key 103 sleep 300
    check the-list-has-the-keys "int32 1" "$(call RecallScrollRows)"
    # Scrolled and with a row expanded: the buttons stay clear, at their place.
    row=$(prop RecallList | tr '|' '\n' | sed -n 2p | cut -d: -f3)
    "$TT_FAKE" move "$(xof "$row")" "$(yof "$row")" sleep 900
    e=$(prop ExpandedPill); info "expanded: $e; the buttons $(rect $CLEAR)"
    check clear-of-an-expanded-row yes "$(echo "$e;$still" | awk -F'[,;]' 'NF < 8 { print "yes"; exit } { print ($2 + $4 <= $6 + 0.5 || $2 >= $6 + $8 - 0.5) ? "yes" : "no" }')"
    check scrolled-at-the-same-place "$still" "$(rect $CLEAR)"
    # Clear all: cleared at once, the press shows, the rows leave in turn.
    "$TT_FAKE" move "$(xof "$c")" "$(yof "$c")" sleep 300 click left
    waitmatch Waiting "int32 0" 5 # the click may be on its way yet
    check cleared-at-once "int32 0" "$(prop Waiting)"
    check closed-at-once "boolean false" "$(prop RecallOpen)"
    # Anywhere above 0: a slow machine may already show it in full.
    now=$(state $CLEAR); info "the press: $now"
    yes_if the-press-shows "$(echo "$now" | awk '{ print $(NF - 1) + 0 }') > 0"
    check lets-go-of-the-pointer "0,0,1,1" "$(prop InputRegion)"
    i=0; while [ "$i" -lt 40 ] && [ "$(prop Mapped)" = "boolean true" ]; do sleep 0.1; i=$((i + 1)); done
    info "gone after $i tenths of a second"
    yes_if gone-quickly "$i < 20"
    # Nothing to clear: dimmed, and a click on it does nothing, not even close.
    call ToggleRecall >/dev/null; sleep 0.5
    checkmatch dimmed-when-empty "dimmed *" "$(state $CLEAR)"
    "$TT_FAKE" move "$(($(xof "$c") + 1))" "$(yof "$c")" sleep 200 click left sleep 300
    check a-click-on-it-does-nothing "boolean true" "$(prop RecallOpen)"
    "$TT_FAKE" key 15 sleep 400
    checkmatch the-keys-skip-it "*focused*" "$(state $DND)"
    "$TT_FAKE" key 1 sleep 300
    check esc-still-closes "boolean false" "$(prop RecallOpen)"
    ;;
recallslide)
    # The motion studies "A notification arrives while the list is open" and
    # "A notification changes its text", at ten times the standard: 2.8 s and 1.8 s.
    drawn() { call RowsDrawn; }
    # What a row (or its text) was at, sample after sample.
    of() { tr ' ' '\n' <"$h/samples" | grep "^$1:" | cut -d: -f"$2" | tr '\n' ' '; }
    sample() { # seconds
        : >"$h/samples"; t0=$(date +%s%N)
        while [ $((($(date +%s%N) - t0) / 100000000)) -lt $(($1 * 10)) ]; do drawn >>"$h/samples"; echo >>"$h/samples"; sleep 0.05; done
        sed 's/^ *//' "$h/samples" | grep . >"$h/samples-$2"
    }
    # First, last, how many places between them, and whether it ever went back.
    path() { echo "$1" | awk '{ n = 0; back = "no"; up = $NF < $1
        for (i = 2; i <= NF; i++) { if ($i != $(i - 1)) n++; if (up ? $i > $(i - 1) : $i < $(i - 1)) back = "yes" }
        print $1, $NF, (n > 4 ? "many" : n), "back=" back }'; }
    # Where the model has each row: what must be drawn when nothing moves.
    placed() { prop RecallList | tr '|' '\n' | awk -F: '{ split($3, c, ","); printf "%s%s:%s", (NR > 1 ? " " : ""), $2, c[2] }'; }
    at_rest() { drawn | tr ' ' '\n' | awk -F: '{ printf "%s%s:%s", (NR > 1 ? " " : ""), $1, $2 }'; }
    replace() { # id, app, summary, body
        gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.Notify \
            "$2" "$1" "" "$3" "$4" "$noactions" "$nohints" "int32 -1" >/dev/null
    }
    i=0; while [ "$i" -lt 20 ]; do i=$((i + 1)); last=$(send "App$i" "n$i" "b"); done
    sleep 1
    call ToggleRecall >/dev/null; sleep 4
    check opened-at-rest "$(placed)" "$(at_rest)"
    many=$(placed | wc -w)
    before=$(placed); second=$(echo "$before" | cut -d' ' -f2 | cut -d: -f1); edge=$(echo "$before" | awk '{ print $NF }' | cut -d: -f1)
    y1=$(echo "$before" | cut -d' ' -f1 | cut -d: -f2); y2=$(echo "$before" | cut -d' ' -f2 | cut -d: -f2); y3=$(echo "$before" | cut -d' ' -f3 | cut -d: -f2)
    info "rows: $before"
    new=$(send "New" "new" "b"); sample 4 new
    info "the newest until now: $(of "$last" 2); the next: $(of "$second" 2)"
    info "the new one: $(of "$new" 2); its opacity: $(of "$new" 3); pushed out: $(of "$edge" 2), $(of "$edge" 3)"
    checkmatch newest-makes-room "* $y2 many back=no" "$(path "$(of "$last" 2)")"
    checkmatch the-next-too "* $y3 many back=no" "$(path "$(of "$second" 2)")"
    check it-starts-near-its-place yes "$(of "$last" 2 | awk -v a="$y1" -v b="$y2" '{ d = ($1 - a) / (b - a); print (d >= 0 && d < 0.9 ? "yes" : "no: " d) }')"
    checkmatch the-new-one-fades-in "0.* 1.00 many back=no" "$(path "$(of "$new" 3)")"
    checkmatch the-new-one-moves-in "* $y1 many back=no" "$(path "$(of "$new" 2)")"
    # The last one, cut off already, leaves past the edge, then is gone.
    checkmatch pushed-out-in-sight "* many back=no" "$(path "$(of "$edge" 2)")"
    check as-many-rows "$many" "$(placed | wc -w)"
    check at-rest-again "$(placed)" "$(at_rest)"
    # The scroll moves at once.
    call ScrollRecall int32:3 >/dev/null
    check scroll-follows-at-once "$(placed)" "$(at_rest)"
    # A newcomer while the list is scrolled: a row comes in past the near edge.
    hid=$(placed | cut -d' ' -f1 | cut -d: -f1); hid=$((hid + 1))
    unseen=$(send "Unseen" "unseen" "b"); sample 4 scrolled
    info "from past the near edge: $(of "$hid" 2)"
    checkmatch comes-in-from-the-near-edge "* $y1 many back=no" "$(path "$(of "$hid" 2)")"
    check from-one-row-past-it yes "$(of "$hid" 2 | awk -v a="$y1" -v b="$y2" '{ d = ($1 - a) / (a - b); print (d > 0 && d <= 1 ? "yes" : "no: " d) }')"
    check at-rest-scrolled "$(placed)" "$(at_rest)"
    call ScrollRecall int32:-3 >/dev/null
    check scroll-back-at-once "$(placed)" "$(at_rest)"
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.CloseNotification "$unseen" >/dev/null
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.CloseNotification "$last" >/dev/null
    # Gaps close by sliding now (e2e case gapslide); at rest afterwards.
    sleep 3.5
    check gaps-closed "$(placed)" "$(at_rest)"
    # Replaced in its place: its words fade in, and it stays where it is.
    replace "$new" New "30 of 40" "b"; sample 3 replaced
    info "its text: $(of "$new" 4)"
    checkmatch replaced-text-fades "0.* 1.00 many back=no" "$(path "$(of "$new" 4)")"
    check replaced-stays "$y1 $y1 0 back=no" "$(path "$(of "$new" 2)")"
    check the-others-keep-theirs "1.00 1.00 0 back=no" "$(path "$(of "$second" 4)")"
    # Again and again: one fade a second at most, so no fade starts over here.
    replace "$new" New "31 of 40" "b"; sleep 0.3; replace "$new" New "32 of 40" "b"; sleep 0.3; replace "$new" New "33 of 40" "b"; sample 3 often
    info "replaced three times: $(of "$new" 4)"
    check one-fade-a-second yes "$(of "$new" 4 | awk '{ print ($1 > 0.45 && $NF == 1 ? "yes" : "no: from " $1 " to " $NF) }')"
    # An older one replaced goes to the newest place, past the others.
    third=$(placed | cut -d' ' -f3 | cut -d: -f1)
    replace "$third" "App18" "n18" "again"; sample 4 older
    info "replaced from the third place: $(of "$third" 2); pushed by it: $(of "$new" 2)"
    checkmatch it-goes-to-the-newest "* $y1 many back=no" "$(path "$(of "$third" 2)")"
    checkmatch pushing-the-others "* $y2 many back=no" "$(path "$(of "$new" 2)")"
    check at-rest-after-all "$(placed)" "$(at_rest)"
    call ToggleRecall >/dev/null
    # On screen: the arc fills from where it was as the words fade in, and
    # then runs down again.
    sleep 1; id=$(send Mail "10 of 40" "b"); sleep 10
    replace "$id" Mail "30 of 40" "b"; sample 4 arc
    info "its text: $(of "$id" 4); its arc: $(of "$id" 5)"
    checkmatch words-on-screen-fade "0.* 1.00 many back=no" "$(path "$(of "$id" 4)")"
    check arc-fills-and-runs-down "yes" "$(of "$id" 5 | awk '{ top = 1; for (i = 2; i <= NF; i++) if ($i > $top) top = i
        print ($1 < 0.97 && top > 4 && $top > 0.95 && $NF < $top ? "yes" : "no: from " $1 " to " $top " after " top " samples, then " $NF) }')"
    ;;
gapslide)
    # A row that leaves the open list (dismissed, closed by its app,
    # snoozed) fades where it was while the others close its gap by
    # sliding, as the list makes room for a newcomer (maintainer,
    # 2026-12-17), at ten times the standard: 2.8 s.
    drawn() { call RowsDrawn; }
    of() { tr ' ' '\n' <"$h/samples" | grep "^$1:" | cut -d: -f"$2" | tr '\n' ' '; }
    sample() { # seconds name
        : >"$h/samples"; t0=$(date +%s%N)
        while [ $((($(date +%s%N) - t0) / 100000000)) -lt $(($1 * 10)) ]; do drawn >>"$h/samples"; echo >>"$h/samples"; sleep 0.05; done
        sed 's/^ *//' "$h/samples" | grep . >"$h/samples-$2"
    }
    path() { echo "$1" | awk '{ n = 0; back = "no"; up = $NF < $1
        for (i = 2; i <= NF; i++) { if ($i != $(i - 1)) n++; if (up ? $i > $(i - 1) : $i < $(i - 1)) back = "yes" }
        print $1, $NF, (n > 4 ? "many" : n), "back=" back }'; }
    placed() { prop RecallList | tr '|' '\n' | awk -F: '{ split($3, c, ","); printf "%s%s:%s", (NR > 1 ? " " : ""), $2, c[2] }'; }
    at_rest() { drawn | tr ' ' '\n' | awk -F: '{ printf "%s%s:%s", (NR > 1 ? " " : ""), $1, $2 }'; }
    nth() { placed | cut -d' ' -f"$1" | cut -d: -f"$2"; } # row, 1 id or 2 y
    frames() { call Glasses >/dev/null; sleep "$1"; call Glasses | cut -d' ' -f1; }
    # Within this far of the way from a to b at the first sample (0 there).
    started() { echo "$1" | awk -v a="$2" -v b="$3" '{ d = ($1 - a) / (b - a); print (d >= 0 && d < 0.9 ? "yes" : "no: " d) }'; }
    # Once nothing is drawn for 0.25 s (at most 3 s): what moved has settled.
    settles() { tries=0; while [ "$tries" -lt 12 ]; do [ "$(frames 0.25)" = 0 ] && echo yes && return; tries=$((tries + 1)); done; echo "no: still drawing 3 s later"; }
    # The last sample once the slide has settled, so its end is read there
    # and not at a fixed time: on a busy machine a slide may end late.
    settled() { # name
        check "$1-settles" yes "$(settles)"
        drawn >>"$h/samples"; echo >>"$h/samples"; sed 's/^ *//' "$h/samples" | grep . >"$h/samples-$1"
    }
    i=0; while [ "$i" -lt 20 ]; do i=$((i + 1)); send "App$i" "n$i" "b" >/dev/null; done
    sleep 1
    call ToggleRecall >/dev/null; sleep 4
    check opened-at-rest "$(placed)" "$(at_rest)"
    many=$(placed | wc -w)
    info "rows: $(placed)"
    y1=$(nth 1 2); y2=$(nth 2 2); y3=$(nth 3 2); y4=$(nth 4 2)
    first=$(nth 1 1); gone=$(nth 2 1); third=$(nth 3 1); fourth=$(nth 4 1)
    # The notification pie's Dismiss, pulled on the second row (rule 2.14).
    bead=$(prop RecallList | tr '|' '\n' | grep "^r$gone:" | cut -d: -f3)
    "$TT_FAKE" move "$(($(xof "$bead") + 2))" "$(($(yof "$bead") + 2))" sleep 100 move "$(xof "$bead")" "$(yof "$bead")" sleep 150 click right sleep 800
    check pie-on-the-row notification "$(prop OpenPie)"
    at=$(call SliceCenter string:Dismiss); pr=$(prop ExpandedPill); info "Dismiss at $at, the pill at $pr"
    hx=$(echo "$pr" | awk -F, '{ printf "%d", $1 + $3 / 2 }')
    hy=$(echo "$pr" | awk -F, -v y="$(yof "$at")" '{ printf "%d", (y < $2 + $4 / 2 ? $2 : $2 + $4) }')
    ax=$(xof "$at"); ay=$(yof "$at"); dx=$((ax - hx)); dy=$((ay - hy))
    "$TT_FAKE" move $((ax + 2)) $((ay + 2)) sleep 100 move "$ax" "$ay" sleep 200 down left sleep 150 \
        move $((hx + dx * 3 / 2)) $((hy + dy * 3 / 2)) sleep 80 move $((hx + dx * 2)) $((hy + dy * 2)) sleep 80 \
        move $((hx + dx * 5 / 2)) $((hy + dy * 5 / 2)) sleep 80 move $((hx + dx * 3)) $((hy + dy * 3)) sleep 300 up left sleep 20
    sample 4 pulled
    check dismissed "dismiss:$gone" "$(prop LastAction)"
    info "the newest: $(of "$first" 2); the third: $(of "$third" 2); the fourth: $(of "$fourth" 2)"
    check the-newest-stays "$y1 $y1 0 back=no" "$(path "$(of "$first" 2)")"
    # It fades where it was, and is then gone.
    info "the dismissed one: $(of "$gone" 2); its opacity: $(of "$gone" 3)"
    check it-stays-in-place "$y2 $y2 0 back=no" "$(path "$(of "$gone" 2)")"
    checkmatch it-fades-out "* 0.0* many back=no" "$(path "$(of "$gone" 3)")"
    checkmatch the-third-closes-the-gap "* $y2 many back=no" "$(path "$(of "$third" 2)")"
    checkmatch the-fourth-too "* $y3 many back=no" "$(path "$(of "$fourth" 2)")"
    check from-its-place "yes" "$(started "$(of "$third" 2)" "$y3" "$y2")"
    check one-less "$((many))" "$(placed | wc -w)"
    check at-rest "$(placed)" "$(at_rest)"
    # The rows are at rest, but the pie's own close (the theme's, also ten
    # times as long here: about 4 s from the release) may still be drawing
    # its last frames: it once ran into the second counted below. Once that
    # is over too, nothing runs.
    check the-pie-closes-too yes "$(settles)"
    check nothing-runs-after "0" "$(frames 1)"
    # Two more quickly, the second while the first still slides: one row
    # comes down two places, from where it is, and never goes back.
    two=$(nth 2 1); three=$(nth 3 1); five=$(nth 5 1); y5=$(nth 5 2)
    call DismissForTests "uint32:$two" >/dev/null; sleep 0.5; call DismissForTests "uint32:$three" >/dev/null
    sample 5 quickly
    info "from the fifth place: $(of "$five" 2)"
    checkmatch two-places-in-one-go "* $y3 many back=no" "$(path "$(of "$five" 2)")"
    check from-the-fifth "yes" "$(started "$(of "$five" 2)" "$y5" "$y3")"
    check at-rest-again "$(placed)" "$(at_rest)"
    # Its app closing one, and a snooze: the same way.
    gapof() { # name id: the row $2 left from the second place
        info "$1: it $(of "$2" 2), its opacity $(of "$2" 3); the next $(of "$next" 2)"
        check "$1-stays-in-place" "$y2 $y2 0 back=no" "$(path "$(of "$2" 2)")"
        checkmatch "$1-fades-out" "* 0.0* many back=no" "$(path "$(of "$2" 3)")"
        checkmatch "$1-gap-closes" "* $y2 many back=no" "$(path "$(of "$next" 2)")"
        check "$1-at-rest" "$(placed)" "$(at_rest)"
    }
    y2=$(nth 2 2); two=$(nth 2 1); next=$(nth 3 1)
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.CloseNotification "$two" >/dev/null
    sample 4 closed; settled closed; gapof closed "$two"
    y2=$(nth 2 2); two=$(nth 2 1); next=$(nth 3 1)
    call SnoozeForTests "uint32:$two" string:10min >/dev/null
    sample 4 snoozed; settled snoozed; gapof snoozed "$two"
    checkmatch snoozed-waits "*$two:*:snoozed*" "$(prop State)"
    # Scrolled to the oldest, the oldest goes: the list can't go past its
    # end, so the newer ones go one place the other way.
    call ScrollRecall int32:100 >/dev/null; sleep 0.3
    n=$(placed | wc -w); oldest=$(nth "$n" 1); yo=$(nth "$n" 2); next=$(nth $((n - 1)) 1); yn=$(nth $((n - 1)) 2)
    info "scrolled to the end: $(placed)"
    call DismissForTests "uint32:$oldest" >/dev/null
    sample 4 oldest
    info "the next oldest: $(of "$next" 2)"
    checkmatch the-newer-ones-move "* $yo many back=no" "$(path "$(of "$next" 2)")"
    check from-the-next-place "yes" "$(started "$(of "$next" 2)" "$yn" "$yo")"
    check at-rest-at-the-end "$(placed)" "$(at_rest)"
    # The last row: nothing is left to move, and nothing runs. (Its app
    # closing one goes at once, as before.)
    prop State | tr '|' '\n' | cut -d: -f1 | while read -r id; do
        gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.CloseNotification "$id" >/dev/null
    done
    sleep 0.3
    last=$(send "Last" "last" "b"); sleep 3.5
    check one-row-left "$last" "$(prop State | cut -d: -f1)"
    check it-is-drawn "$(placed)" "$(at_rest)"
    call DismissForTests "uint32:$last" >/dev/null; sample 4 last
    info "the last one's opacity: $(of "$last" 3)"
    checkmatch the-last-fades-out "* 0.0* many back=no" "$(path "$(of "$last" 3)")"
    check none-left "" "$(prop RecallList)"
    check recall-stays-open "boolean true" "$(prop RecallOpen)"
    check nothing-runs-at-the-end "0" "$(frames 1)"
    ;;
followbead)
    # The pills follow The Timepiece by what it announces alone
    # (tick-tock-timepiece#160): no reading while nothing happens; the bead
    # dragged along its edge and let go, and flicked (rule 4.23: it coasts,
    # OutQuad, in its own time); The Timepiece gone and back.
    if [ -z "$TT_TIMEPIECE" ]; then
        info "no Timepiece here: followbead not run"
    else
        cxy() { call ItemCenter string:bead; } # the one bead as drawn, "x,y"
        dockx() { prop Anchor | sed 's/.*dock=//' | cut -d, -f1; }
        tcx() { tprop ClockRect | awk -F, '{ printf "%d,%d", $1 + $3 / 2, $2 + $4 / 2 }'; }
        ms() { tprop MoveMs | sed 's/.* //'; }
        near() { # name want got (x): within 3 px
            check "$1" yes "$([ -n "$2" ] && [ -n "$3" ] && [ $(($2 - $3)) -le 3 ] && [ $(($3 - $2)) -le 3 ] && echo yes || echo "no: want $2 got $3")"
        }
        last_move() { grep 'follows The Timepiece:' "$h/app.log" | tail -n 1; }
        dbus-monitor --session "type=method_call,path=/Timepiece,member=GetAll" >"$h/reads.log" 2>&1 &
        reads() { grep -c 'member=GetAll' "$h/reads.log"; }
        "$TT_FAKE" move 20 20 sleep 200
        wait_placed
        id=$(send "Follow" "Stays" "follows The Timepiece")
        waitmatch Beads "*:$id:*" 20; sleep 1
        n=$(reads); sleep 3; n=$(($(reads) - n)); info "read $n times in 3 s"
        if [ -z "$(tprop MoveMs)" ]; then
            check keeps-reading-an-older-one yes "$([ "$n" -ge 4 ] && echo yes || echo no)"
            info "The Timepiece does not announce its moves (older than tick-tock-timepiece#158): the rest not run"
        else
            check not-read-while-nothing-happens 0 "$n"
            # An open recall list stays put while The Timepiece folds (LW-10);
            # closed, the pills go to the bead.
            before=$(dockx)
            call ToggleRecall >/dev/null; sleep 0.5
            "$TT_TESTWIN" Cover >"$h/window.log" 2>&1 &
            i=0; while [ "$i" -lt 100 ] && [ "$(tprop Presence)" != bead ]; do sleep 0.1; i=$((i + 1)); done
            sleep 1
            check open-recall-stays "$before" "$(dockx)"
            call ToggleRecall >/dev/null; sleep 1
            c=$(tcx); near closed-it-goes-to-the-bead "${c%,*}" "$(dockx)"
            # Dragged along its edge and let go still.
            c=$(tcx); x=${c%,*}; y=${c#*,}
            steps=""; i=1
            while [ "$i" -le 10 ]; do steps="$steps move $((x - 12 * i)) $y sleep 30"; i=$((i + 1)); done
            "$TT_FAKE" move "$x" "$y" sleep 150 down left sleep 100 $steps sleep 200 up left sleep 1000
            c=$(tcx); info "dragged: from $x to ${c%,*}, our bead $(cxy), $(last_move)"
            near the-bead-was-dragged "$((x - 120))" "${c%,*}"
            b=$(cxy); near follows-the-dragged-bead "${c%,*}" "${b%,*}"
            checkmatch dragged-in-its-time "* $(ms) ms InOutCubic (announced)" "$(last_move)"
            # Flicked. On a busy machine the pointer can stand still for a
            # moment before the button goes up, and The Timepiece rightly
            # takes that for a drop. So its next release is given a speed
            # (tick-tock-timepiece#161); an older one does not know the call,
            # and there it is tried again from where it is.
            try=0
            while [ "$try" -lt 4 ]; do
                try=$((try + 1))
                x=${c%,*}; y=${c#*,}; from=${b%,*}
                steps=""; i=1
                while [ "$i" -le 12 ]; do steps="$steps move $((x - 14 * i)) $y sleep 10"; i=$((i + 1)); done
                tcall SetReleaseVelocity double:-1400 double:0 >/dev/null
                "$TT_FAKE" move "$x" "$y" sleep 150 down left sleep 100 $steps up left sleep 1500
                c=$(tcx); b=$(cxy)
                case "$(tprop MoveEasing)" in *OutQuad*) break ;; esac
            done
            info "flicked (try $try): from $x to ${c%,*}, our bead from $from to $b, $(last_move)"
            check the-bead-coasted yes "$([ "${c%,*}" -lt $((x - 190)) ] && echo yes || echo no)"
            near follows-the-flicked-bead "${c%,*}" "${b%,*}"
            checkmatch flicked-in-its-time "* $(ms) ms OutQuad (announced)" "$(last_move)"
            coast=$(awk -v want=curve -v ms="$(ms)" -v to="${b%,*}" -f "$(dirname "$0")/moves.awk" "$h/app.log")
            info "coast: frames, mean distance from OutQuad, from InOutCubic: $coast"
            check coasts-as-it-does yes "$(echo "$coast" | awk '{ print ($1 >= 4 && $2 < 0.05 && $2 < $3 / 2) ? "yes" : "no" }')"
            # Gone: the fallback at once. Back: its place, and no reading again.
            was=$(prop Anchor); n=$(reads)
            kill "$tppid"; i=0
            while [ "$i" -lt 30 ] && [ "$(prop Anchor)" = "$was" ]; do sleep 0.1; i=$((i + 1)); done
            gone=$(prop Anchor); info "gone: $gone (after $i tenths of a second)"
            check gone-falls-back yes "$([ "$gone" != "$was" ] && echo yes || echo no)"
            start_timepiece; sleep 3; wait_placed
            info "back: $(prop Anchor)"
            checkmatch back-at-its-place "*clock=$(tprop ClockRect) *" "$(prop Anchor)"
            check read-once-it-is-back yes "$([ "$(reads)" -gt "$n" ] && echo yes || echo no)"
            n=$(reads); sleep 2
            check then-not-again 0 "$(($(reads) - n))"
        fi
    fi
    ;;
scales)
    # The workstation's layout: a 1.0 output at 0,72 and a 1.25 one beside
    # it (kscreen-doctor). Each move to the other output is a new surface,
    # drawn at that output's scale: 1.25 there (wp_fractional_scale_v1), and
    # 1 again back on the first (a reused surface kept 1.25 and was scaled
    # down, unevenly).
    if ! command -v kscreen-doctor >/dev/null 2>&1; then
        info "no kscreen-doctor here: scales not set, case not run"
    else
        kscreen-doctor output.Virtual-0.scale.1 output.Virtual-0.position.0,72 output.Virtual-1.scale.1.25 output.Virtual-1.position.1280,0 >"$h/kscreen.log" 2>&1
        sleep 2
        kscreen-doctor -o 2>&1 | sed 's/\x1b\[[0-9;]*m//g' >"$h/outputs.txt"
        if ! grep -q "Scale: 1.25" "$h/outputs.txt"; then
            info "kscreen-doctor could not set the scales: case not run ($(tr '\n' ' ' <"$h/kscreen.log"))"
        else
            n=0
            for step in "Virtual-0 1" "Virtual-1 1.25" "Virtual-0 1" "Virtual-1 1.25"; do
                n=$((n + 1)); out=${step% *}; scale=${step#* }
                call FollowScreen "string:$out" >/dev/null; sleep 0.3
                id=$(send "Tester" "Step $n" "on $out")
                waitmatch Beads "*:$id:*" 20
                waitmatch Scale "$scale $out" 40
                check "step-$n-$out-at-$scale" "$scale $out" "$(prop Scale)"
                waitmatch State "*$id:Tester:docked*" 60
            done
        fi
    fi
    ;;
sound)
    # Apps defer to the theme's sound: the server advertises "sound" (open
    # point 28, decided), and suppress-sound still means silence.
    caps=$(gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.GetCapabilities)
    checkmatch sound-capability "*'sound'*" "$caps"
    id=$(send "Quiet" "Hush" "no sound" "$noactions" "@a{sv} {'suppress-sound': <true>}")
    waitmatch Beads "*:$id:*" 20
    check suppressed-is-silent "" "$(prop LastSound)"
    id=$(send "Loud" "Hello" "a sound")
    waitmatch Beads "*:$id:*" 20
    checkmatch theme-sound-plays "notificationArrive *" "$(prop LastSound)"
    check not-silent-otherwise yes "$(prop LastSound | grep -qv silent && echo yes || echo "no: $(prop LastSound)")"
    # Over a fullscreen app (The Timepiece says it is behind one) only an
    # incoming call sounds (rule 1.18; maintainer, 2026-12-17).
    if [ -n "$TT_TIMEPIECE" ]; then
        "$TT_TESTWIN" Cover --fullscreen >"$h/window.log" 2>&1 & win=$!
        i=0; while [ "$i" -lt 50 ] && [ "$(tprop Presence)" != behind ]; do sleep 0.1; i=$((i + 1)); done
        check behind-a-full-screen-window behind "$(tprop Presence)"
        sleep 0.5
        id=$(send "Chat" "Hello" "over a game")
        waitmatch Beads "*:$id:*" 20
        check silent-over-full-screen "notificationArrive silent" "$(prop LastSound)"
        cid=$(send "Phone" "Incoming call" "Carol" '["accept","Answer","reject","Decline"]' '{"category": <"call.incoming">, "urgency": <byte 2>}' 0)
        waitmatch Beads "*:$cid:*" 20
        checkmatch a-call-still-sounds "notificationArrive [am]*" "$(prop LastSound)"
        kill "$win"; i=0; while [ "$i" -lt 50 ] && [ "$(tprop Presence)" = behind ]; do sleep 0.1; i=$((i + 1)); done
        sleep 0.3
        id=$(send "Chat" "Again" "after the game")
        waitmatch Beads "*:$id:*" 20
        check sounds-again-after "yes" "$(prop LastSound | grep -qv silent && echo yes || echo "no: $(prop LastSound)")"
    else
        info "no Timepiece here: the fullscreen part not run"
    fi
    ;;
kdeconnect)
    # KDE Connect's phone calls are incoming calls (maintainer, 2026-12-17).
    # kdeconnectd sends them as KDE Connect's notifyrc event callReceived
    # (kdeconnect-kde, plugins/telephony): no call category, never expiring,
    # one action while it rings, "Mute Call" (key "1"), which mutes the
    # phone's ringtone. Played here as kdeconnectd sends it.
    kdc() { # event summary body [actions] [timeout]
        send "KDE Connect" "$2" "$3" "${4:-$noactions}" \
            "{'desktop-entry': <'org.kde.kdeconnect.daemon'>, 'x-kde-appname': <'kdeconnect'>, 'x-kde-eventId': <'$1'>}" "${5:--1}"
    }
    drawn() { call RowsDrawn | tr ' ' '\n' | cut -d: -f1 | tr '\n' ' ' | sed 's/ $//'; }
    cid=$(kdc callReceived "Phone" "Incoming call from Carol" '["1","Mute Call"]' 0)
    waitmatch Beads "*:$cid:*" 20
    checkmatch kdeconnect-call-is-a-call "*:$cid:*:call:1:*" "$(prop Beads)"
    sleep 4
    # Its app is the desktop entry where KDE Connect is installed, else its
    # name (the server keeps only a desktop entry it knows).
    checkmatch kdeconnect-call-has-no-countdown "*$cid:*:showing*" "$(prop State)"
    check no-answer-button "" "$(call ItemCenter string:call-accept)"
    call Snapshot "string:$h/kdeconnect-call.png" >/dev/null
    m=$(call ItemCenter string:call-1); info "Mute at $m"
    check mute-button-shown yes "$([ -n "$m" ] && echo yes || echo no)"
    pill=$(call ItemCenter string:pill)
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 300 move "$(xof "$m")" "$(yof "$m")" sleep 150 click left sleep 600
    check muted "action:$cid:1" "$(prop LastAction)"
    checkmatch kdeconnect-gets-mute "*ActionInvoked*uint32 $cid*\"1\"*" "$(signals | tr '\n' ' ')"
    "$TT_FAKE" move 20 20 sleep 200
    # Its other notifications are not calls: a missed call, a phone app's.
    mid=$(kdc missedCall "Phone" "Missed call from Carol")
    waitmatch Beads "*:$mid*" 20
    checkmatch missed-call-is-plain "*:$mid*:plain:*" "$(prop Beads)"
    oid=$(kdc notification "Chat" "Hello from the phone")
    waitmatch Beads "*:$oid*" 20
    checkmatch kdeconnect-notification-is-plain "*:$oid*:plain:*" "$(prop Beads)"
    # A native call, for the look beside it (shots).
    nid=$(send "Phone" "Incoming call" "Carol" '["accept","Answer","reject","Decline"]' '{"category": <"call.incoming">, "urgency": <byte 2>}' 0)
    waitmatch Beads "*:$nid:*" 20; sleep 1
    call Snapshot "string:$h/native-call.png" >/dev/null
    call ClearAll >/dev/null; sleep 1
    # Over a fullscreen app (The Timepiece says it is behind one) only an
    # incoming call breaks through, its sound and its bead and pill; an
    # ordinary KDE Connect notification stays quiet and out of sight.
    if [ -n "$TT_TIMEPIECE" ]; then
        "$TT_TESTWIN" Cover --fullscreen >"$h/window.log" 2>&1 & win=$!
        i=0; while [ "$i" -lt 50 ] && [ "$(tprop Presence)" != behind ]; do sleep 0.1; i=$((i + 1)); done
        check behind-a-full-screen-window behind "$(tprop Presence)"
        sleep 0.5
        oid=$(kdc notification "Chat" "Over a game")
        waitmatch Beads "*:$oid*" 20; sleep 0.5
        check notification-silent-over-full-screen "notificationArrive silent" "$(prop LastSound)"
        check notification-not-drawn-over-it "" "$(drawn)"
        check surface-stays-below top "$(prop Layer)"
        cid=$(kdc callReceived "Phone" "Incoming call from Carol" '["1","Mute Call"]' 0)
        waitmatch Beads "*:$cid:*" 20
        checkmatch kdeconnect-call-sounds-over-it "notificationArrive [am]*" "$(prop LastSound)"
        waitmatch Layer overlay 20
        check kdeconnect-call-above-it overlay "$(prop Layer)"
        sleep 1
        check only-the-call-drawn "$cid" "$(drawn)"
        checkmatch the-call-takes-the-pointer "?*" "$(prop InputRegion)"
        call Snapshot "string:$h/kdeconnect-call-over-fullscreen.png" >/dev/null
        # Answered on the phone ("talking"): kdeconnectd closes it.
        gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications \
            -m org.freedesktop.Notifications.CloseNotification "$cid" >/dev/null
        waitmatch Layer top 20
        check below-again-once-it-ends top "$(prop Layer)"
        check nothing-drawn-again "" "$(drawn)"
        # A native call breaks through the same way.
        nid=$(send "Phone" "Incoming call" "Carol" '["accept","Answer","reject","Decline"]' '{"category": <"call.incoming">, "urgency": <byte 2>}' 0)
        waitmatch Layer overlay 20
        check native-call-above-it overlay "$(prop Layer)"
        check only-the-native-call-drawn "$nid" "$(drawn)"
        kill "$win"; i=0; while [ "$i" -lt 50 ] && [ "$(tprop Presence)" = behind ]; do sleep 0.1; i=$((i + 1)); done
        sleep 0.5
        checkmatch the-call-drawn-after "*$nid*" "$(drawn)"
    else
        info "no Timepiece here: the fullscreen part not run"
    fi
    ;;
speed)
    # The shell's animation speed. It starts as AllEffects=slower in
    # ticktockrc: read as it is, or, in the whole shell, as tick-tock-themes
    # copied it into Plasma's key at its start (2 either way).
    check slower-from-settings "double 2" "$(prop MotionScale)"
    check notifications-follow-all "double 2" "$(prop NotificationScale)"
    # Their own keys win over the global speed.
    printf '[Animation]\nAllEffects=slower\n\n[Notifications]\nHideDelay=3\nNotificationSpeed=fast\nRecallSpeed=off\n' >"$XDG_CONFIG_HOME/ticktockrc"
    sleep 1
    checkmatch own-notification-speed "double 0.666*" "$(prop NotificationScale)"
    check own-recall-speed "double 0" "$(prop RecallScale)"
    check pies-keep-all-effects "double 2" "$(prop MotionScale)"
    # Changed to off, live: in Plasma's key (plasma_speed), which wins over
    # the AllEffects still in the file.
    printf '[Animation]\nAllEffects=slower\n\n[Notifications]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/ticktockrc"
    plasma_speed 0
    waitmatch MotionScale "double 0" 30
    check off-when-changed "double 0" "$(prop MotionScale)"
    check own-keys-gone-follow-again "double 0" "$(prop NotificationScale)"
    checkmatch never-written "*AllEffects=slower*" "$(tr '\n' ' ' <"$XDG_CONFIG_HOME/ticktockrc")"
    # Plasma's animation speed (kdeglobals [KDE] AnimationDurationFactor,
    # shared with the plain Plasma session) wins over AllEffects, live.
    plasma_speed 0.5
    waitmatch MotionScale "double 0.5" 30
    check plasma-speed-wins "double 0.5" "$(prop MotionScale)"
    check notifications-follow-plasma "double 0.5" "$(prop NotificationScale)"
    # Once tick-tock-themes copied it (MovedToPlasma), AllEffects is ignored:
    # with Plasma's key gone (its slider back at 1x) it is standard.
    printf '[Animation]\nAllEffects=off\nMovedToPlasma=true\n\n[Notifications]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/ticktockrc"
    plasma_speed --delete
    waitmatch MotionScale "double 1" 30
    check moved-all-effects-ignored "double 1" "$(prop MotionScale)"
    # Before the move (no marker, no Plasma key) a changed AllEffects is read
    # live. In the whole shell tick-tock-themes may copy it into Plasma's key
    # meanwhile, which gives the same 2.
    printf '[Animation]\nAllEffects=slower\n\n[Notifications]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/ticktockrc"
    waitmatch MotionScale "double 2" 30
    check all-effects-before-the-move "double 2" "$(prop MotionScale)"
    checkmatch kdeglobals-never-written "no" "$(grep -q MovedToPlasma "$XDG_CONFIG_HOME/kdeglobals" && echo yes || echo no)"
    ;;
migrate)
    # Only the old tick-tock-notificationsrc: copied into ticktockrc once.
    check old-hide-delay-read "int32 7000" "$(prop HideDelay)"
    checkmatch copied-into-ticktockrc "*HideDelay=7*" "$(tr '\n' ' ' <"$XDG_CONFIG_HOME/ticktockrc")"
    checkmatch per-app-rule-copied "*Applications*Quiet*Mute=true*" "$(tr '\n' ' ' <"$XDG_CONFIG_HOME/ticktockrc")"
    id=$(send "Quiet" "Hush" "muted")
    sleep 0.5
    check muted-app-straight-to-recall "int32 1" "$(prop Waiting)"
    # And from there to Plasma's own settings, once, marked; nothing deleted.
    pn="$XDG_CONFIG_HOME/plasmanotifyrc"
    checkmatch hide-delay-copied-to-plasma "*PopupTimeout=7000*" "$(tr '\n' ' ' <"$pn")"
    checkmatch mute-copied-to-plasma "*Applications*Quiet*ShowPopups=false*" "$(tr '\n' ' ' <"$pn")"
    checkmatch marked-moved "*MovedToPlasma=true*" "$(tr '\n' ' ' <"$XDG_CONFIG_HOME/ticktockrc")"
    call SetDoNotDisturb boolean:true >/dev/null; sleep 0.3
    checkmatch dnd-written-to-plasma "*DoNotDisturb*Until=*" "$(tr '\n' ' ' <"$pn")"
    # Nothing writes a copy of Plasma's settings to ticktockrc.
    checkmatch dnd-not-written-to-ticktockrc "no" "$(grep -q '^DoNotDisturb=' "$XDG_CONFIG_HOME/ticktockrc" && echo yes || echo no)"
    call SetDoNotDisturb boolean:false >/dev/null; sleep 0.3
    checkmatch dnd-off-in-plasma "no" "$(grep -q '^Until=' "$pn" && echo yes || echo no)"
    # Plasma's own Do not disturb (its applet's, here a timed one) is this one.
    kwriteconfig6 --file plasmanotifyrc --group DoNotDisturb --key Until "$(date -d '+1 hour' '+%Y,%-m,%-d,%-H,%-M,%-S')" --notify
    waitmatch DoNotDisturb "boolean true" 30
    check plasmas-dnd-is-on "boolean true" "$(prop DoNotDisturb)"
    kwriteconfig6 --file plasmanotifyrc --group DoNotDisturb --key Until --delete --notify
    waitmatch DoNotDisturb "boolean false" 70
    check plasmas-dnd-turned-off "boolean false" "$(prop DoNotDisturb)"
    ;;
overflow)
    # More than fit: the beads are capped (the oldest fold early), recall
    # scrolls and keeps Clear all and Do not disturb on screen.
    i=1
    while [ "$i" -le 24 ]; do send "App$i" "n$i" "b" >/dev/null; i=$((i + 1)); done
    sleep 0.5
    beads=$(prop Beads | tr '|' '\n' | grep -v ':docking:' | grep -c .)
    info "beads showing: $beads"
    checkmatch beads-capped "yes" "$([ "$beads" -ge 1 ] && [ "$beads" -lt 24 ] && echo yes || echo "no ($beads)")"
    top=$(prop Beads | tr '|' '\n' | grep -v ':docking:' | cut -d: -f3 | cut -d, -f2 | sort -n | head -1)
    checkmatch beads-on-screen "yes" "$([ "${top:-0}" -ge 0 ] && echo yes || echo "no ($top)")"
    call ToggleRecall >/dev/null; sleep 0.5
    older=$(prop RecallOlder | sed 's/int32 //')
    info "recall rows: $(prop RecallList | tr '|' '\n' | grep -c .), older: $older"
    checkmatch recall-has-more "yes" "$([ "$older" -gt 0 ] && echo yes || echo "no ($older)")"
    cy=$(call ItemRect string:recall-clearAll | cut -d, -f2)
    checkmatch controls-on-screen "yes" "$([ -n "$cy" ] && [ "$cy" -ge 0 ] && echo yes || echo "no ($cy)")"
    call ScrollRecall int32:100 >/dev/null; sleep 0.3
    check scrolled-to-the-oldest "int32 0" "$(prop RecallOlder)"
    checkmatch oldest-in-view "*r1:1:*" "$(prop RecallList)"
    cy=$(call ItemRect string:recall-clearAll | cut -d, -f2)
    checkmatch controls-still-on-screen "yes" "$([ -n "$cy" ] && [ "$cy" -ge 0 ] && echo yes || echo "no ($cy)")"
    # One continuous list, scrolled by each input's own gesture (open point
    # 26): keys (Home 102, Up 103), the wheel, a drag.
    "$TT_FAKE" key 102 sleep 300
    check home-back-to-the-newest "double 0" "$(prop RecallOffset)"
    checkmatch more-count-shown "*,*,*,*" "$(call ItemRect string:recall-more)"
    more=$(call ItemRect string:recall-more | cut -d, -f2)
    row=$(prop RecallList | cut -d'|' -f2 | cut -d: -f3); info "a row at $row, the count at y $more"
    "$TT_FAKE" move "$(xof "$row")" "$(yof "$row")" sleep 150 scroll -15 sleep 300
    off=$(prop RecallOffset | sed 's/double //'); info "after one notch: $off"
    checkmatch wheel-scrolls-older "yes" "$(awk -v o="$off" 'BEGIN { print (o > 0 ? "yes" : "no (" o ")") }')"
    "$TT_FAKE" key 102 sleep 300
    "$TT_FAKE" key 103 sleep 300
    check up-key-scrolls-a-row "int32 1" "$(call RecallScrollRows)"
    "$TT_FAKE" key 102 sleep 300
    "$TT_FAKE" move "$(xof "$row")" "$(yof "$row")" sleep 150 down left sleep 100 \
        move "$(xof "$row")" "$(( $(yof "$row") + 40 ))" sleep 50 move "$(xof "$row")" "$(( $(yof "$row") + 70 ))" sleep 100 up left sleep 300
    off=$(prop RecallOffset | sed 's/double //'); info "after a 70 px drag: $off"
    checkmatch drag-scrolls-continuously "yes" "$(awk -v o="$off" 'BEGIN { print (o > 20 && o < 120 ? "yes" : "no (" o ")") }')"
    check still-open-after-drag "boolean true" "$(prop RecallOpen)"
    # Keys the matrix has no list row for reach the layer: Esc closes recall.
    "$TT_FAKE" key 1 sleep 400
    check esc-closes-recall "boolean false" "$(prop RecallOpen)"
    ;;
dnd)
    dbus-monitor --session "type=signal,interface=org.ticktock.Notifications,member=DoNotDisturbChanged" >"$h/dnd.log" 2>&1 &
    sleep 0.3
    call SetDoNotDisturb boolean:true >/dev/null; sleep 0.3
    call SetDoNotDisturb boolean:true >/dev/null; sleep 0.3
    call SetDoNotDisturb boolean:false >/dev/null; sleep 0.5
    check dnd-off-again "boolean false" "$(prop DoNotDisturb)"
    sig=$(grep -A1 'member=DoNotDisturbChanged' "$h/dnd.log" | grep -o 'boolean [a-z]*' | tr '\n' ' ')
    check dnd-signal-once-per-change "boolean true boolean false " "$sig"
    # Only calls and critical ones show in Do not disturb, as in Plasma. One
    # that only asks never to expire (timeout 0, as Plasma's own "Widget
    # Removed") goes to recall with the rest: let through, it stayed on
    # screen with no countdown (reported 2026-12-13).
    call SetDoNotDisturb boolean:true >/dev/null; sleep 0.3
    id=$(send "Plasma" "Widget Removed" "never expires" "$noactions" "$nohints" 0); sleep 0.5
    checkmatch never-expiring-is-quiet "*$id:Plasma:docked*" "$(prop State)"
    id=$(send "Alarm" "Critical" "urgent" "$noactions" "@a{sv} {'urgency': <byte 2>}"); sleep 0.5
    checkmatch critical-still-shows "*$id:Alarm:showing*" "$(prop State)"
    call SetDoNotDisturb boolean:false >/dev/null; sleep 0.3
    call ClearAll >/dev/null; sleep 0.3
    # Do not disturb hours: on within them, off outside, the switch untouched.
    hours() { printf '[Notifications]\nHideDelay=3\nDoNotDisturbHours=%s-%s\n' "$(date -d "$1" +%H:%M)" "$(date -d "$2" +%H:%M)" >"$XDG_CONFIG_HOME/ticktockrc"; sleep 1; }
    hours '-1 hour' '+1 hour'
    waitmatch DoNotDisturb "boolean true" 80
    check on-within-the-hours "boolean true" "$(prop DoNotDisturb)"
    checkmatch switch-not-written "no" "$(grep -q '^DoNotDisturb=true' "$XDG_CONFIG_HOME/ticktockrc" && echo yes || echo no)"
    call SetDoNotDisturb boolean:false >/dev/null; sleep 6
    check off-by-hand-stays-off "boolean false" "$(prop DoNotDisturb)"
    hours '+2 hours' '+3 hours'
    waitmatch DoNotDisturb "boolean false" 80
    check off-outside-the-hours "boolean false" "$(prop DoNotDisturb)"
    hours '-2 hours' '+2 hours'
    waitmatch DoNotDisturb "boolean true" 80
    check new-hours-apply "boolean true" "$(prop DoNotDisturb)"
    hours '+2 hours' '+3 hours'
    waitmatch DoNotDisturb "boolean false" 80
    check off-again "boolean false" "$(prop DoNotDisturb)"
    # NT-34: an app's inhibition (Inhibit) is Do not disturb while it lasts.
    call SetDoNotDisturb boolean:false >/dev/null
    "$TT_JOB" --inhibit --hold 3000 >"$h/inhibit.log" 2>&1 &
    sleep 0.8
    check inhibited-is-dnd "boolean true" "$(prop DoNotDisturb)"
    q=$(send Quiet "During a call" "b")
    sleep 0.5
    checkmatch inhibited-goes-to-recall "*$q:Quiet:docked*" "$(prop State)"
    sleep 3
    check uninhibited "boolean false" "$(prop DoNotDisturb)"
    # NT-42: the recall button turns it on, and a second click turns it off.
    printf '[Notifications]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/ticktockrc"; sleep 1
    call SetDoNotDisturb boolean:false >/dev/null
    for k in 1 2; do send "R$k" "t$k" "b" >/dev/null; done; sleep 4
    call ToggleRecall >/dev/null; sleep 0.6
    d=$(call ItemCenter string:recall-dnd); info "dnd button at $d"
    "$TT_FAKE" move "$(xof "$d")" "$(yof "$d")" sleep 200 click left sleep 800
    check button-turns-it-on "boolean true" "$(prop DoNotDisturb)"
    # A click from a new fake-input run, with no motion first, reaches no
    # surface (shell#93: the second click here was lost, even 1.5 s later),
    # so the pointer moves onto the button again: one pixel off, then back.
    "$TT_FAKE" move "$(($(xof "$d") + 1))" "$(yof "$d")" sleep 100 move "$(xof "$d")" "$(yof "$d")" sleep 200 click left sleep 800
    check button-turns-it-off "boolean false" "$(prop DoNotDisturb)"
    ;;
unheard)
    # A settings change nobody is told of still counts: kwriteconfig6
    # --notify can exit before its signal leaves for the bus
    # (tick-tock-table#117), and here the host watches nothing at all. It
    # rereads ticktockrc where it decides: as a notification arrives, and
    # with the 5 s hours poll.
    rc="$XDG_CONFIG_HOME/ticktockrc"
    printf '[Notifications]\nHideDelay=3\nDoNotDisturb=true\n' >"$rc"
    a=$(send Unheard "Written just now" "b"); sleep 0.5
    check reread-on-arrival "boolean true" "$(prop DoNotDisturb)"
    checkmatch quiet-goes-to-recall "*$a:Unheard:docked*" "$(prop State)"
    printf '[Notifications]\nHideDelay=3\n' >"$rc"
    waitmatch DoNotDisturb "boolean false" 100
    check reread-on-the-poll "boolean false" "$(prop DoNotDisturb)"
    b=$(send Heard "Shown again" "b"); sleep 0.5
    checkmatch shows-again "*$b:Heard:showing*" "$(prop State)"
    check rereads-logged 2 "$(grep -c 'no notification heard' "$h/app.log")"
    ;;
onepie)
    # One pie at a time across the session (tick-tock-pie-engine#35): a pie
    # opened in another process (The Timepiece's home fan) closes the
    # notification pie, which runs nothing.
    if [ -z "$TT_TIMEPIECE" ] || [ -z "$(tcall OpenFan string:none)" ]; then
        info "no Timepiece with OpenFan: skipped"
    else
        id=$(send "Chat" "Ann" "Lunch?")
        waitmatch Beads "*:$id:*" 20
        pill=$(call ItemCenter string:pill)
        "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 150 click right sleep 600
        check notification-pie-open "boolean true" "$(prop PieOpen)"
        before=$(prop LastAction)
        "$TT_FAKE" move 5 5 sleep 100
        check home-opens "boolean true" "$(tcall OpenFan string:home)"
        sleep 0.6
        check timepiece-pie-open "boolean true" "$(tprop PieOpen)"
        check notification-pie-closed "boolean false" "$(prop PieOpen)"
        check ran-nothing "$before" "$(prop LastAction)"
        checkmatch still-there "*$id:Chat:showing*" "$(prop State)"
        # Its arc runs again (the pie's hold is released): it folds.
        waitmatch State "*$id:Chat:docked*" 60
        checkmatch arc-runs-again "*$id:Chat:docked*" "$(prop State)"
    fi
    ;;
layout)
    # The person's arrangement (ticktockrc [Layouts] notification, written by
    # System Settings) applies without a restart.
    send "Chat" "Ann" "Lunch?" >/dev/null
    waitmatch Beads "*:1:*" 20
    printf '[Notifications]\nHideDelay=3\n\n[Layouts]\nnotification=item:dismiss,empty,item:copy\n' >"$XDG_CONFIG_HOME/ticktockrc"
    sleep 1
    pill=$(call ItemCenter string:pill)
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 150 click right sleep 600
    check arranged "Dismiss| (dim)|Copy" "$(prop Slices)"
    "$TT_FAKE" key 1 sleep 500
    ;;
history)
    send "Chat" "Ann" "One" >/dev/null; send "Mail" "Invoice" "Two" >/dev/null; send "Chat" "Bob" "Three" >/dev/null
    sleep 0.5
    check opens "boolean true" "$(call OpenHistory)"
    check which-pie history "$(prop OpenPie)"
    check zoom-key history "$(prop PieZoomKey)"
    check one-slice-per-app "Chat|Mail" "$(prop Slices)"
    call Snapshot "string:$h/history.png" >/dev/null
    focused "first Esc"
    "$TT_FAKE" key 1 sleep 500
    check esc-closes "boolean false" "$(prop PieOpen)"
    # With nothing else showing, a closed pie leaves nothing mapped (a pie
    # closed from outside, one pie at a time, does the same).
    waitmatch Beads "" 60
    check all-docked "" "$(prop Beads)"
    said=$(wc -l <"$h/app.log")
    check opens-again "boolean true" "$(call OpenHistory)"
    check mapped-for-the-pie "boolean true" "$(prop Mapped)"
    # The second Esc was lost on Ubuntu runners now and then (shell#106: the
    # pie stayed open, the surface mapped), as a second fake-input click was
    # in shell#93; never on the Dell, even loaded. Esc is proven above, so
    # here, after waiting for focus, a lost key is said and sent once more.
    focused "second Esc"
    # Seen twice on Ubuntu runners (shell#106, shell#118), never in about
    # 1,300 openings elsewhere: mapped, wanting the keyboard, and not given it
    # in 5 s. Then this is what was said about it.
    if [ "$(prop HasKeyboard)" != "boolean true" ]; then
        sed -n "$((said + 1)),\$p" "$h/app.log" | tr -d '\000' | grep -aE "wl_keyboard|layer_s|xdg_activation|wl_surface[#@][0-9]+\.(attach|commit|enter|leave|destroy)|create_surface" \
            | head -60 | while IFS= read -r l; do info "wayland: $l"; done
    fi
    "$TT_FAKE" key 1 sleep 500
    if ! waitmatch PieOpen "boolean false" 10; then
        info "second Esc: pie still open (keyboard $(prop HasKeyboard), wants $(prop WantsKeyboard), mapped $(prop Mapped)); Esc again"
        "$TT_FAKE" key 1 sleep 500
    fi
    check closed-again "boolean false" "$(prop PieOpen)"
    check unmapped-after-the-pie "boolean false" "$(prop Mapped)"
    ;;
reopen)
    # A pie opened again right after one closed, with KWin's keyboard leave
    # for the closed surface coming only after the new one is shown (as on a
    # busy runner: history, shell#106, #118, #156). KWin is held (SIGSTOP)
    # while The Timepiece's fan closes the history pie (one pie at a time)
    # and the history pie opens again; then KWin goes on. The pie must have
    # the keyboard, keep it, and close on Esc, every time (eight rounds; with the window
    # kept across the hide, three runs of five lost the keyboard twice).
    kw=$(pgrep -x kwin_wayland | head -1)
    if [ -z "$TT_TIMEPIECE" ] || [ -z "$kw" ] || [ -z "$(tcall OpenFan string:none)" ]; then
        info "no Timepiece with OpenFan, or no KWin to hold: skipped"
    else
        send "Chat" "Ann" "One" >/dev/null; send "Mail" "Invoice" "Two" >/dev/null
        sleep 0.5
        n=0
        while [ "$n" -lt 8 ]; do
            n=$((n + 1))
            call OpenHistory >/dev/null
            focused "open $n"
            kill -STOP "$kw"
            timeout 10 dbus-send --session --print-reply --dest=org.ticktock.Timepiece /Timepiece org.ticktock.Timepiece.OpenFan string:home >/dev/null 2>&1 &
            fan=$!
            sleep 0.4
            timeout 10 dbus-send --session --print-reply --dest=org.ticktock.Notifications /Notifications org.ticktock.Notifications.OpenHistory >/dev/null 2>&1 &
            again=$!
            sleep 0.4
            kill -CONT "$kw"
            wait "$fan" "$again"
            check "round-$n-open-again" "boolean true" "$(prop PieOpen)"
            focused "open again $n"
            sleep 1 # a lost activation shows only after KWin's leave and enter
            check "round-$n-keeps-the-keyboard" "boolean true" "$(prop HasKeyboard)"
            "$TT_FAKE" key 1 sleep 400
            waitmatch PieOpen "boolean false" 20
            check "round-$n-esc-closes" "boolean false" "$(prop PieOpen)"
            sleep 0.5
        done
    fi
    ;;
crash)
    # 7.2: SIGSEGV leaves no notification server unless KCrash restarts it.
    # It must be back within 15 s (a loaded runner; about a second on an idle
    # machine), the server again on the bus, the recall
    # list kept (runtime directory), and take one real notification.
    pid=$(owner)
    [ -n "$pid" ] || info "no pid for the app"
    send Tester "Before" "the crash" >/dev/null
    waitmatch Waiting "int32 1" 80
    check docked-before "int32 1" "$(prop Waiting)"
    # Without DrKonqi KCrash does not restart a run that crashes within some
    # seconds of starting: let it live 11 s.
    sleep 11
    nocore_before "$pid"
    call CrashForTests
    await_restart "$pid"
    info "restart took $restart_tenths tenths of a second"
    check restarted-in-time "yes" "$([ "$restart_tenths" -le 150 ] && [ -n "$np" ] && echo yes || echo no)"
    check new-process "yes" "$([ -n "$np" ] && [ "$np" != "$pid" ] && echo yes || echo no)"
    waitname org.freedesktop.Notifications
    check recall-kept "int32 1" "$(prop Waiting)"
    id=$(send Tester "After" "the restart")
    waitmatch State "$id:Tester:showing*" 50
    checkmatch works-again "$id:Tester:showing*" "$(prop State)"
    check server-on-the-bus "yes" "$(gdbus call --session -d org.freedesktop.DBus -o /org/freedesktop/DBus -m org.freedesktop.DBus.NameHasOwner org.freedesktop.Notifications | grep -q true && echo yes || echo no)"
    nocore_after
    ;;
crashloop)
    # The loop guard: three restarts within a minute, then the next crash
    # stays down.
    n=0
    pid=$(owner)
    while [ "$n" -lt 3 ]; do
        sleep 11 # as in crash
        nocore_before "$pid"
        call CrashForTests
        await_restart "$pid"
        n=$((n + 1))
        check "restart-$n" "yes" "$([ -n "$np" ] && [ "$np" != "$pid" ] && echo yes || echo no)"
        pid="$np"
    done
    sleep 11
    nocore_before "$pid"
    call CrashForTests
    # Down for as long as a restart is allowed to take above (60 s would make
    # the case too long; 20 s is past every restart measured, 5 s at load 12).
    i=0; back=""
    while [ "$i" -lt 100 ]; do
        sleep 0.2; i=$((i + 1))
        o=$(owner) && { back=$o; break; }
    done
    check stays-down "none" "${back:-none}"
    checkmatch guard-logged "*not restarting*" "$(cat "$h/app.log")"
    nocore_after
    ;;
outputs)
    # An output going while a burst arrives (a resume on two monitors: a DP
    # output vanished and came back within a second, and a burst of queued
    # notifications followed). Qt moves the window to the remaining screen
    # by itself, but the layer surface stays made for the gone output and
    # KWin closes it: it is made again there at once, with nothing new
    # arriving; it takes the burst while an output goes; and it lives
    # through outputs going and coming in quick turns.
    if ! command -v kscreen-doctor >/dev/null 2>&1; then
        info "no kscreen-doctor here: case not run"
    else
        out() { kscreen-doctor "output.Virtual-1.$1" >>"$h/kscreen.log" 2>&1; }
        inlist() { prop State | tr '|' '\n' | grep -c "^$1:"; }
        pid=$(owner)
        call FollowScreen string:Virtual-1 >/dev/null; sleep 0.5
        check on-the-second Virtual-1 "$(prop Screen)"
        # A pill shows (the hide delay is 60 s here), so the surface is up.
        id=$(send "Tester" "First" "before the output goes")
        waitmatch Mapped "boolean true" 30
        check up-for-the-first "boolean true" "$(prop Mapped)"
        out disable
        waitmatch Screen Virtual-0 30
        check moves-to-the-remaining Virtual-0 "$(prop Screen)"
        waitmatch Mapped "boolean true" 30
        check up-again-by-itself "boolean true" "$(prop Mapped)"
        checkmatch still-showing "*$id:Tester:showing*" "$(prop State)"
        out enable; sleep 1
        call FollowScreen string:Virtual-1 >/dev/null; sleep 0.5 # as The Timepiece back there would
        check back-on-the-second Virtual-1 "$(prop Screen)"
        # Twenty at once, sent as the output goes.
        : >"$h/burst.ids"; senders=""
        out disable & senders="$!"
        n=0
        while [ "$n" -lt 20 ]; do
            n=$((n + 1)); send "Burst$((n % 4))" "Burst $n" "one of twenty" >>"$h/burst.ids" & senders="$senders $!"
        done
        wait $senders
        check twenty-answered 20 "$(grep -c '^[0-9][0-9]*$' "$h/burst.ids")"
        missing=0
        for b in $(cat "$h/burst.ids"); do
            i=0; while [ "$i" -lt 50 ] && [ "$(inlist "$b")" != 1 ]; do sleep 0.1; i=$((i + 1)); done
            [ "$(inlist "$b")" = 1 ] || missing=$((missing + 1))
        done
        check all-twenty-taken 0 "$missing"
        check same-process-after-the-burst "$pid" "$(owner)"
        waitmatch Screen Virtual-0 30
        check on-the-remaining-after-the-burst Virtual-0 "$(prop Screen)"
        check shown-after-the-burst "boolean true" "$(prop Mapped)"
        # Going and coming in quick turns, a notification between.
        senders=""
        for k in 1 2 3; do
            out enable; call FollowScreen string:Virtual-1 >/dev/null
            send "Flap" "Turn $k" "while outputs change" >/dev/null & senders="$senders $!"
            out disable
        done
        wait $senders
        out enable; sleep 1
        call FollowScreen string:Virtual-1 >/dev/null; sleep 0.5
        id=$(send "Tester" "Last" "after the turns")
        waitmatch State "*$id:Tester:*" 50
        checkmatch takes-one-after-the-turns "*$id:Tester:*" "$(prop State)"
        check same-process-at-the-end "$pid" "$(owner)"
        check on-the-second-at-the-end Virtual-1 "$(prop Screen)"
        check shown-at-the-end "boolean true" "$(prop Mapped)"
        check no-protocol-error 0 "$(grep -c 'Protocol error\|invalid global\|Wayland connection' "$h/app.log")"
    fi
    ;;
locked)
    # Under the lock screen nothing of the surface can be seen, so it is not
    # up at all: a surface that is up is drawn on, and with the screens off
    # a frame can hold the render thread, and the main thread with it, until
    # the unlock (seen on an NVIDIA desktop, 2026-12-24). Notifications
    # are still taken at once, run down and wait in recall; after the unlock
    # the surface comes up again for what shows. (With everything docked it
    # is not up anyway.)
    id=$(send "Tester" "Before" "the lock")
    waitmatch Mapped "boolean true" 30
    check up-while-a-pill-shows "boolean true" "$(prop Mapped)"
    "$TT_JOB" --lock --hold 9000 >>"$h/job.log" 2>&1 & lock=$!
    waitmatch Mapped "boolean false" 20
    check down-when-the-lock-comes "boolean false" "$(prop Mapped)"
    checkmatch still-showing-then "*$id:Tester:showing*" "$(prop State)"
    t0=$(date +%s%N); ids=""
    for n in 1 2 3; do ids="$ids $(send "Chat" "Locked $n" "under the lock")"; done
    t1=$(date +%s%N)
    info "three taken in $(( (t1 - t0) / 1000000 )) ms under the lock"
    check taken-at-once yes "$([ $(( (t1 - t0) / 1000000 )) -lt 3000 ] && echo yes || echo no)"
    for b in $ids; do checkmatch "in-the-list-$b" "*$b:Chat:*" "$(prop State)"; done
    sleep 0.5
    check not-up-while-locked "boolean false" "$(prop Mapped)"
    waitmatch Waiting "int32 4" 80
    check run-down-while-locked "int32 4" "$(prop Waiting)"
    wait "$lock"
    id=$(send "Tester" "After" "the unlock")
    waitmatch Mapped "boolean true" 30
    check up-after-the-unlock "boolean true" "$(prop Mapped)"
    waitmatch State "*$id:Tester:showing*" 50
    checkmatch shows-after-the-unlock "*$id:Tester:showing*" "$(prop State)"
    ;;
screensoff)
    # The screens turned off without the lock screen (power saving with
    # locking off; kscreen-doctor --dpms, KWin's org_kde_kwin_dpms): KWin
    # keeps the outputs and presents nothing on them. Nothing of the surface
    # can be seen there, so it is not up, as under the lock screen
    # (docs/status/2026-12-25-screens-off-unlocked.md); notifications are
    # still taken at once, run down and wait, and the server keeps reading
    # its bus and Wayland events. An output going and coming while they are
    # off (a monitor that sleeps drops off DisplayPort) and a wait after it;
    # one screen off and the other on; up again once they are on.
    # TICKTOCK_TEST_SCREENSOFF_WAIT=310 waits past KWin's 300 s for a
    # removed output (run-e2e.sh gives the session the time).
    if ! command -v kscreen-doctor >/dev/null 2>&1; then
        info "no kscreen-doctor here: case not run"
    else
        dpms() { timeout 20 kscreen-doctor --dpms "$@" >>"$h/kscreen.log" 2>&1; }
        out() { timeout 20 kscreen-doctor "output.Virtual-1.$1" >>"$h/kscreen.log" 2>&1; }
        modes() { timeout 20 kscreen-doctor --dpms show 2>&1 | sed -n 's/^dpms mode for screen \(.*\): \(.*\)$/\1=\2/p' | sort | tr '\n' ' ' | sed 's/ $//'; }
        # KWin turns them off a moment after kscreen-doctor returns: it fades
        # them for its kscreen effect's 250 ms first, and input in that time
        # keeps them on. Once, in the shell's CI (round 46, Ubuntu 26.10), the
        # first "off" never took: KWin still said on, and the server had heard
        # no change at all (docs/status/2026-12-27-e2e-screensoff-ask-again.md).
        # KWin turns them off, not this component, and the case checks how the
        # server behaves once KWin says they are off; so a request that did not
        # take is asked again, at most twice, said in an info line with what
        # the server heard by then.
        dpmsto() { # want (a pattern), kscreen-doctor's dpms arguments or "Virtual-1 off"
            want="$1"; shift
            ask=0
            while :; do
                case "$1" in Virtual-*) "$TT_DPMS" "$@" >>"$h/kscreen.log" 2>&1 ;; *) dpms "$@" ;; esac
                k=0; while [ "$k" -lt 50 ]; do case "$(modes)" in $want) echo "$(modes)"; return ;; esac; sleep 0.1; k=$((k + 1)); done
                ask=$((ask + 1))
                [ "$ask" -lt 3 ] || break
                info "dpms $*: KWin still says $(modes) after 5 s (the server heard: $(prop ScreenPower)); asked again"
            done
            echo "$(modes)"
        }
        # The server's main thread answering: the longest of ten property
        # reads a tenth of a second apart, in ms.
        answers() {
            worst=0; k=0
            while [ "$k" -lt 10 ]; do
                a=$(date +%s%N); prop Mapped >/dev/null; b=$(date +%s%N)
                d=$(( (b - a) / 1000000 )); [ "$d" -gt "$worst" ] && worst=$d
                sleep 0.1; k=$((k + 1))
            done
            echo "$worst"
        }
        lively() { # name
            w=$(answers); info "$1: slowest answer $w ms"
            check "$1" yes "$([ "$w" -lt 1500 ] && echo yes || echo "no ($w ms)")"
        }
        pid=$(owner)
        call FollowScreen string:Virtual-1 >/dev/null; sleep 0.5
        check on-the-second Virtual-1 "$(prop Screen)"
        id=$(send "Tester" "Before" "the screens go off")
        waitmatch Mapped "boolean true" 30
        check up-while-a-pill-shows "boolean true" "$(prop Mapped)"
        # Both off.
        check both-off "Virtual-0=off Virtual-1=off" "$(dpmsto "Virtual-0=off Virtual-1=off" off)"
        info "the server heard: $(prop ScreenPower)"
        waitmatch Mapped "boolean false" 30
        check down-when-the-screens-go-off "boolean false" "$(prop Mapped)"
        checkmatch still-showing-then "*$id:Tester:showing*" "$(prop State)"
        t0=$(date +%s%N); ids=""
        for n in 1 2 3; do ids="$ids $(send "Chat" "Off $n" "with the screens off")"; done
        t1=$(date +%s%N)
        info "three taken in $(( (t1 - t0) / 1000000 )) ms with the screens off"
        check taken-at-once yes "$([ $(( (t1 - t0) / 1000000 )) -lt 3000 ] && echo yes || echo no)"
        for b in $ids; do checkmatch "in-the-list-$b" "*$b:Chat:*" "$(prop State)"; done
        lively answers-while-off
        check not-up-while-off "boolean false" "$(prop Mapped)"
        # An output going and coming while they are off, and a wait.
        out disable
        id2=$(send "Chat" "Gone" "an output went")
        waitmatch Screen Virtual-0 30
        check moves-to-the-remaining Virtual-0 "$(prop Screen)"
        sleep "${TICKTOCK_TEST_SCREENSOFF_WAIT:-5}"
        # An output enabled again turns them all on (KWin); off again.
        out enable; sleep 1
        check off-again "Virtual-0=off Virtual-1=off" "$(dpmsto "Virtual-0=off Virtual-1=off" off)"
        call FollowScreen string:Virtual-1 >/dev/null; sleep 0.5
        lively answers-after-the-output-came
        checkmatch took-the-one-meanwhile "*$id2:Chat:*" "$(prop State)"
        check not-up-after-the-output-came "boolean false" "$(prop Mapped)"
        check same-process-while-off "$pid" "$(owner)"
        # On again: a new one shows.
        check both-on "Virtual-0=on Virtual-1=on" "$(dpmsto "Virtual-0=on Virtual-1=on" on)"
        id=$(send "Tester" "After" "the screens came on")
        waitmatch Mapped "boolean true" 30
        check up-when-they-come-on "boolean true" "$(prop Mapped)"
        waitmatch State "*$id:Tester:showing*" 50
        checkmatch shows-when-they-come-on "*$id:Tester:showing*" "$(prop State)"
        # Only the screen the surface is on asked to go off (KWin 6.6 and
        # 6.7 turn them all off then; the other one staying on would change
        # nothing): not up; up again when it comes on.
        m=$(dpmsto "*Virtual-1=off*" Virtual-1 off); info "one asked to go off: $m"
        checkmatch its-screen-off "*Virtual-1=off*" "$m"
        info "the server heard: $(prop ScreenPower)"
        waitmatch Mapped "boolean false" 30
        check down-when-its-screen-goes-off "boolean false" "$(prop Mapped)"
        id=$(send "Tester" "One" "its screen is off")
        sleep 0.5
        check not-up-while-its-screen-is-off "boolean false" "$(prop Mapped)"
        lively answers-while-one-is-off
        check all-on-again "Virtual-0=on Virtual-1=on" "$(dpmsto "Virtual-0=on Virtual-1=on" on)"
        waitmatch Mapped "boolean true" 30
        check up-when-its-screen-comes-on "boolean true" "$(prop Mapped)"
        check same-process-at-the-end "$pid" "$(owner)"
        check no-protocol-error 0 "$(grep -c 'Protocol error\|invalid global\|Wayland connection' "$h/app.log")"
    fi
    ;;
handover)
    # Another program held org.freedesktop.Notifications as the server
    # started (one that took it while the server was down after a crash):
    # the server takes the name as soon as it is free, and works.
    me=$(dbus-send --session --print-reply=literal --dest=org.freedesktop.DBus / org.freedesktop.DBus.GetConnectionUnixProcessID \
        string:org.ticktock.Notifications 2>/dev/null | awk '{ print $NF }')
    checkmatch started-without-it "*taken when it goes*" "$(cat "$h/app.log")"
    check held-by-the-other "$holder" "$(owner)"
    wait "$holder"
    i=0; while [ "$i" -lt 50 ] && [ "$(owner)" != "$me" ]; do sleep 0.1; i=$((i + 1)); done
    check taken-when-free "$me" "$(owner)"
    id=$(send "Tester" "Hello" "after the handover")
    waitmatch State "*$id:Tester:showing*" 50
    checkmatch works-after-the-handover "*$id:Tester:showing*" "$(prop State)"
    ;;
privacy)
    # Nothing a notification says reaches the log, with the server's own
    # categories at debug level (start): not its app's name, summary or
    # body, nor a replacement's, nor a job's title or file names. The id is
    # logged, so the check is not empty. Made-up words only.
    mark=ttprivatemark
    id=$(send "Appname$mark" "Summary$mark" "Body$mark with <b>markup</b>")
    waitmatch Beads "*:$id:*" 20
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.Notify \
        "Appname$mark" "$id" "" "Replaced$mark" "Body2$mark" "$noactions" "$nohints" "int32 -1" >/dev/null
    rid=$(send "Appname$mark" "Second$mark" "Body3$mark" "$noactions" "@a{sv} {'desktop-entry': <'org.ticktock.e2e.nothere'>}")
    "$TT_JOB" org.kde.dolphin "Title$mark" 10 40 --from "/tmp/From$mark" --to "/tmp/To$mark" --hold 1500 >>"$h/job.log" 2>&1
    sleep 1
    check arrival-logged 1 "$(grep -c "arrived $id\( \|\$\)" "$h/app.log")"
    check second-logged 1 "$(grep -c "arrived $rid\( \|\$\)" "$h/app.log")"
    check job-logged yes "$(grep -q ' job [0-9][0-9]*' "$h/app.log" && echo yes || echo no)"
    check nothing-said-in-the-log 0 "$(grep -c "$mark" "$h/app.log")"
    ;;
fold)
    # NT-06: the pill is seen folding into its bead (rule 6.3), at ten times
    # the standard motion (3.2 s of fold). Its width is sampled from arrival
    # until the bead has docked and the pill is gone (25 s at most): after its
    # widest, it must be seen drawn and narrower (shell#93: at ten times the
    # motion it may start folding before it has fully opened, and a slow
    # runner never read the same width twice).
    id=$(send Tester "Fold" "into the bead")
    waitmatch Beads "*:$id:*" 30
    widths=""; docked=""; t0=$(date +%s)
    while [ $(($(date +%s) - t0)) -lt 25 ]; do
        w=$(call ItemRect string:pill | cut -d, -f3)
        widths="$widths ${w:--}"
        case "$(prop State)" in *"$id:Tester:docked"*) docked=yes ;; esac
        [ -n "$docked" ] && [ -z "$w" ] && break
        sleep 0.1
    done
    info "docked: ${docked:-no}; pill widths:$widths"
    check pill-seen-folding yes "$(echo "$widths" | awk '{ max = 0; at = 0
        for (i = 1; i <= NF; i++) if ($i != "-" && $i + 0 > max) { max = $i + 0; at = i }
        seen = "no"
        for (i = at + 1; i <= NF; i++) if ($i != "-" && $i + 0 > 2 && $i + 0 < max) seen = "yes"
        print (max > 20 ? seen : "no") }')"
    ;;
replykeys)
    # NT-07: after a reply in recall the keys are recall's again (Esc closes
    # it); a reply field whose notification goes lets the keyboard go. The
    # reply field opens from the pill's Reply button.
    replyfield() { call ItemCenter string:replyInput; }
    # From elsewhere first: a pill under a pointer that never moved is not hovered.
    openreply() { p=$(call ItemCenter string:pill); "$TT_FAKE" move 100 100 sleep 150 move "$(xof "$p")" "$(yof "$p")" sleep 600
        rb=$(call ItemCenter string:quick-reply); info "Reply at $rb"
        "$TT_FAKE" move "$(xof "$rb")" "$(yof "$rb")" sleep 150 click left sleep 700; }
    call SetDoNotDisturb boolean:true >/dev/null
    id=$(send Chat Ann "In recall" '["inline-reply","Reply"]' "$nohints" 0)
    call SetDoNotDisturb boolean:false >/dev/null
    waitmatch Waiting "int32 1" 30
    call ToggleRecall >/dev/null; sleep 0.6
    openreply
    check reply-field-open yes "$([ -n "$(replyfield)" ] && echo yes || echo no)"
    "$TT_FAKE" key 28 sleep 400
    check reply-field-closed yes "$([ -z "$(replyfield)" ] && echo yes || echo no)"
    check recall-still-open "boolean true" "$(prop RecallOpen)"
    "$TT_FAKE" key 1 sleep 500
    check esc-closes-recall-after-reply "boolean false" "$(prop RecallOpen)"
    id2=$(send Chat Bob "Showing" '["inline-reply","Reply"]' "$nohints" 0)
    waitmatch Beads "*:$id2:*" 30
    openreply
    check reply-field-open-2 yes "$([ -n "$(replyfield)" ] && echo yes || echo no)"
    check keyboard-while-replying "boolean true" "$(prop WantsKeyboard)"
    gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.CloseNotification "$id2" >/dev/null
    "$TT_FAKE" move 100 100 sleep 600
    check keyboard-let-go "boolean false" "$(prop WantsKeyboard)"
    # LW-71: a reply typed in recall by the pointer (Reply, o, k, Enter):
    # then Esc closes recall, and so does a click outside the list.
    # A fresh notification each time: one already replied to offers no
    # Reply button again.
    closeit() { gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.CloseNotification "$1" >/dev/null 2>&1; }
    closeit "$id"
    for how in esc click; do
        call SetDoNotDisturb boolean:true >/dev/null
        rid=$(send Chat Cy "Reply by $how" '["inline-reply","Reply"]' "$nohints" 0)
        call SetDoNotDisturb boolean:false >/dev/null
        sleep 0.5
        call ToggleRecall >/dev/null; sleep 0.6
        check "recall-open-$how" "boolean true" "$(prop RecallOpen)"
        openreply
        "$TT_FAKE" key 24 key 37 sleep 200 key 28 sleep 800
        check "typed-reply-$how" "reply:$rid:ok" "$(prop LastAction)"
        if [ "$how" = esc ]; then
            "$TT_FAKE" key 1 sleep 500
        else
            "$TT_FAKE" move 100 100 sleep 200 click left sleep 500
        fi
        check "recall-closed-by-$how-after-reply" "boolean false" "$(prop RecallOpen)"
        closeit "$rid"
    done
    ;;
second)
    # NT-11: a second copy exits and leaves the running one's bookkeeping alone.
    # Once the first one's own start is written down.
    i=0; while [ "$i" -lt 100 ] && [ ! -e "$XDG_RUNTIME_DIR/tick-tock/notifications.recall" ]; do sleep 0.1; i=$((i + 1)); done
    first=$(owner)
    before=$(ls -l --time-style=+%s.%N "$XDG_RUNTIME_DIR/tick-tock/" 2>/dev/null | md5sum)
    QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_NOTIFICATIONS_COMMIT_STATE=1 timeout 20 "$TT_APP" --motion 0 >"$h/second.log" 2>&1
    code=$?
    check second-exits "1" "$code"
    check first-still-serves "$first" "$(owner)"
    check bookkeeping-untouched "$before" "$(ls -l --time-style=+%s.%N "$XDG_RUNTIME_DIR/tick-tock/" 2>/dev/null | md5sum)"
    ;;
holdpick)
    # NT-38 (rule 6.5, press and hold): one stroke. Press and hold the pill,
    # the pie opens under the held button, aim at Copy, let go: Copy is
    # chosen. The stroke is one fake-input run (a held button would be let
    # go when its client goes), in the background so the pie can be read
    # while the button is still down.
    slice() { pr=$(call ItemRect string:pill); ax=$(echo "$pr" | awk -F, '{ printf "%d", $1 + $3 / 2 }'); ay=$(yof "$pr")
        echo "$1" | awk -v ax="$ax" -v ay="$ay" '{ t=(180-($1+0.5)*22.5)*3.14159265/180; printf "%d %d", ax+120*cos(t), ay-120*sin(t) }'; }
    id=$(send Chat Ann "Hold me" '["default","Open"]' "$nohints" 0)
    waitmatch Beads "*:$id:*" 20
    p=$(call ItemCenter string:pill); px=$(xof "$p"); py=$(yof "$p")
    "$TT_FAKE" move "$px" "$py" sleep 800
    set -- $(slice 0); sx=$1; sy=$2; info "pill at $p, Copy at $sx,$sy"
    "$TT_FAKE" move "$px" "$py" sleep 100 down left sleep 1500 \
        move $(((px + sx) / 2)) $(((py + sy) / 2)) sleep 150 move "$sx" "$sy" sleep 1200 up left sleep 100 &
    stroke=$!
    sleep 1.2
    check pie-open-while-held "boolean true" "$(prop PieOpen)"
    sleep 1.4
    check still-held-over-copy "boolean true" "$(prop PieOpen)"
    wait "$stroke"; sleep 0.7
    check held-release-chooses "copy:$id" "$(prop LastAction)"
    check pie-closed-after-release "boolean false" "$(prop PieOpen)"
    ;;
touchrings)
    # The notification pie with a PC handheld's rows of the input matrix
    # (run-e2e.sh sets them): a finger's submenu is a child ring. (KWin's fake
    # pointer reaches Qt as a touchpad, which has rings there too: the mouse's
    # node chain is tick-tock-input's and the other surfaces' tests'.)
    id=$(send Chat Ann "Rings" '["default","Open","yes","Yes","no","No"]' '{"desktop-entry": <"org.kde.dolphin">}' 0)
    waitmatch Beads "*:$id:*" 20
    sleep 1
    p=$(call ItemCenter string:pill); px=$(xof "$p"); py=$(yof "$p")
    # In a ring Yes and No are beside each other, 24 degrees apart (about 90
    # px); in a pie of two and its way back they are across it (about 190).
    shape() {
        echo "$(call SliceCenter string:Yes) $(call SliceCenter string:No)" | tr ',' ' ' | awk '{
            d = sqrt(($1 - $3) ^ 2 + ($2 - $4) ^ 2); printf "%s (%d)", d < 130 ? "ring" : "chain", d }'
    }
    waitslices() { i=0; while [ "$i" -lt 30 ] && [ "$(prop Slices)" != "$1" ]; do sleep 0.1; i=$((i + 1)); done; sleep 0.3; }
    shut() { i=0; while [ "$i" -lt 5 ] && [ "$(prop PieOpen)" = "boolean true" ]; do "$TT_FAKE" key 1 sleep 300; i=$((i + 1)); done; }
    for n in 1 2; do # in one stroke: the pie's own input layer never sees it
        "$TT_FAKE" sleep 300 touch "$px" "$py" sleep 1200 lift sleep 300 # where the slice is
        at=$(call SliceCenter "string:App actions")
        shut
        "$TT_FAKE" sleep 300 touch "$px" "$py" sleep 1200 touchmove $(((px + $(xof "$at")) / 2)) $(((py + $(yof "$at")) / 2)) sleep 100 \
            touchmove "$(xof "$at")" "$(yof "$at")" sleep 300 lift sleep 100
        waitslices "Yes|No"
        check "the-strokes-slices-$n" "Yes|No" "$(prop Slices)"
        checkmatch "the-strokes-submenu-is-a-ring-$n" "ring*" "$(shape)"
        [ "$n" = 1 ] && shut
    done
    at=$(call SliceCenter string:Yes)
    "$TT_FAKE" sleep 100 touch "$(xof "$at")" "$(yof "$at")" sleep 80 lift sleep 500
    check a-tap-in-the-ring-chooses "action:$id:yes" "$(prop LastAction)"
    shut
    ;;
touchhold)
    # The shared press and hold (500 ms within 12 px) on a pill, by a finger:
    # a stroke as `holdpick`; a tap opens the notification; neither when it
    # moves, or with a second finger. Each stroke is one fake-input run.
    slice() { pr=$(call ItemRect string:pill); ax=$(echo "$pr" | awk -F, '{ printf "%d", $1 + $3 / 2 }'); ay=$(yof "$pr")
        echo "$1" | awk -v ax="$ax" -v ay="$ay" '{ t=(180-($1+0.5)*22.5)*3.14159265/180; printf "%d %d", ax+120*cos(t), ay-120*sin(t) }'; }
    id=$(send Chat Ann "Hold me" '["default","Open"]' "$nohints" 0)
    waitmatch Beads "*:$id:*" 20
    sleep 1
    p=$(call ItemCenter string:pill); px=$(xof "$p"); py=$(yof "$p")
    set -- $(slice 0); sx=$1; sy=$2; info "pill at $p, Copy at $sx,$sy"
    none=$(prop LastAction)
    # Moved 14 px: no pie; lifted off the pill, no tap either.
    "$TT_FAKE" sleep 300 touch "$px" "$py" sleep 100 touchmove $((px + 14)) "$py" sleep 1400 touchmove "$sx" "$sy" sleep 100 lift sleep 100 &
    stroke=$!
    sleep 1.5; check no-pie-after-moving "boolean false" "$(prop PieOpen)"
    wait "$stroke"; sleep 0.5
    check and-no-tap "$none" "$(prop LastAction)"
    # A second finger before the hold: neither pie nor tap.
    "$TT_FAKE" sleep 300 touch "$px" "$py" sleep 100 touch2 $((px + 20)) "$py" sleep 1400 lift2 sleep 50 lift sleep 100 &
    stroke=$!
    sleep 1.5; check no-pie-with-two-fingers "boolean false" "$(prop PieOpen)"
    wait "$stroke"; sleep 0.5
    check two-fingers-tap-nothing "$none $id" "$(prop LastAction) $(prop Beads | grep -o ":$id:" | tr -d : | head -1)"
    # One after it, on Copy: the pie stays, and neither finger chooses.
    "$TT_FAKE" sleep 300 touch "$px" "$py" sleep 1500 touch2 "$sx" "$sy" sleep 100 lift2 sleep 100 touchmove "$sx" "$sy" sleep 100 lift sleep 100
    sleep 0.5
    check second-finger-chooses-nothing "$none boolean true" "$(prop LastAction) $(prop PieOpen)"
    "$TT_FAKE" key 1 sleep 600
    check pie-closed "boolean false" "$(prop PieOpen)"
    # Hold (not quite still, as no finger is), slide, lift.
    "$TT_FAKE" sleep 300 touch "$px" "$py" sleep 100 touchmove $((px + 5)) "$py" sleep 1400 \
        touchmove $(((px + sx) / 2)) $(((py + sy) / 2)) sleep 100 touchmove "$sx" "$sy" sleep 300 lift sleep 100 &
    stroke=$!
    sleep 1.5; check pie-open-while-held "boolean true" "$(prop PieOpen)"
    wait "$stroke"; sleep 0.7
    check held-release-chooses "copy:$id" "$(prop LastAction)"
    check pie-closed-after-release "boolean false" "$(prop PieOpen)"
    # A tap: opened, no pie.
    "$TT_FAKE" sleep 300 touch "$px" "$py" sleep 80 lift sleep 100
    sleep 0.7
    check tap-opens "boolean false" "$(prop PieOpen)"
    checkmatch tap-told-the-app "*ActionInvoked*uint32 $id*\"default\"*" "$(signals | tr '\n' ' ')"
    ;;
slices)
    # Every slice of the notification pie does what it says (audit walk
    # rows N04-N15). Each slice is aimed at by its label, wherever the pie
    # engine lays it out (shell#87: the engine's new layout moved them, and
    # fixed angles missed); submenus are walked by the keys.
    closeit() { gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.CloseNotification "$1" >/dev/null 2>&1; }
    openpie() { p=$(call ItemCenter string:pill); "$TT_FAKE" move "$(xof "$p")" "$(yof "$p")" sleep 150 click right sleep 700; }
    pick() { at=$(call SliceCenter "string:$1"); info "$1 at '$at' of $(prop Slices)"
        if [ -z "$at" ]; then echo "check pick-$1 FAIL no slice '$1' in '$(prop Slices)'" >>"$r"; return; fi
        "$TT_FAKE" move "$(xof "$at")" "$(yof "$at")" sleep 200 click left sleep 700; }
    shut() { [ "$(prop PieOpen)" = "boolean true" ] && "$TT_FAKE" key 1 sleep 300 key 1 sleep 300; true; }
    id=$(send Chat Ann "Slices" '["default","Open","yes","Yes","no","No"]' '{"desktop-entry": <"org.kde.dolphin">}' 0)
    waitmatch Beads "*:$id:*" 20
    openpie; pick Copy; check copy "copy:$id" "$(prop LastAction)"; shut
    openpie; pick "App actions"; check app-actions-ring "Yes|No" "$(prop Slices)"
    "$TT_FAKE" key 106 sleep 300 key 28 sleep 700
    check app-action "action:$id:yes" "$(prop LastAction)"; shut
    checkmatch app-told-yes "*ActionInvoked*uint32 $id*\"yes\"*" "$(signals | tr '\n' ' ')"
    id=$(send Chat Ann "Settings" '["default","Open"]' '{"desktop-entry": <"org.ticktock.e2e">}' 0)
    waitmatch Beads "*:$id:*" 20
    openpie; pick Settings; check settings "settings:$id" "$(prop LastAction)"; shut
    sleep 1
    # Plasma's own Notifications page, at the app's rules: the hide delay, Do
    # not disturb and an app's popups are Plasma's settings (2026-12-25). In
    # System Settings, or kcmshell6 where System Settings is not installed;
    # never Tick-Tock Notifications, which links to it.
    kcm=$(pgrep -af "(systemsettings|kcmshell6) kcm_" | head -1); info "settings opened: $kcm"
    checkmatch settings-is-plasmas "* kcm_notifications --args --desktop-entry org.ticktock.e2e*" "$kcm"
    if command -v systemsettings >/dev/null 2>&1; then
        checkmatch settings-in-system-settings "*systemsettings *" "$kcm"
    fi
    pkill -f "(systemsettings|kcmshell6) kcm_" 2>/dev/null; sleep 0.5
    openpie; pick Open; check open "open:$id" "$(prop LastAction)"; shut
    id=$(send Muter M "Mute me" "$noactions" "$nohints" 0)
    waitmatch Beads "*:$id:*" 20
    openpie; pick "Mute app"; check mute "mute:Muter" "$(prop LastAction)"; shut
    id2=$(send Muter M2 "after the mute" "$noactions" "$nohints" 0); sleep 0.5
    checkmatch muted-goes-to-recall "*$id2:Muter:docked*" "$(prop State)"
    closeit "$id"; closeit "$id2"
    n=0
    for choice in 10min 1hour tonight tomorrow; do
        n=$((n + 1))
        id=$(send Chat Ann "Snooze $choice" "$noactions" "$nohints" 0)
        waitmatch Beads "*:$id:*" 20
        openpie; pick Snooze
        k=""; i=0; while [ "$i" -lt "$n" ]; do k="$k key 106 sleep 200"; i=$((i + 1)); done
        "$TT_FAKE" $k key 28 sleep 700
        check "snooze-$choice" "snooze:$id:$choice" "$(prop LastAction)"; shut
        closeit "$id"
    done
    ;;
a11y)
    # 7.1: the pill and the recall list through AT-SPI (needs python-gobject).
    if ! python3 -c 'import gi; gi.require_version("Atspi", "2.0")' 2>/dev/null; then
        info "no python-gobject/Atspi here: a11y not walked"
    else
        python3 "$(dirname "$0")/atspi-notifications.py" \
            --send "gdbus call --session -d org.freedesktop.Notifications -o /org/freedesktop/Notifications -m org.freedesktop.Notifications.Notify Tester 0 '' Hello 'World text' '@as []' '@a{sv} {}' 'int32 -1'" \
            --recall "dbus-send --session --print-reply --dest=org.ticktock.Notifications /Notifications org.ticktock.Notifications.ToggleRecall" >"$h/atspi-walk.log" 2>&1
        # Since 12-06: an expanded group's members open their notification,
        # so each is a button named sender: line (NT-31); a download's
        # description ends in its percent, as the pill shows it (NT-22).
        # The download first: a bead arriving later would move the group's
        # bead from under the pointer.
        call ToggleRecall >/dev/null; sleep 0.6
        "$TT_JOB" org.kde.dolphin "Copying photos" 20 60 --hold 8000 >"$h/job.log" 2>&1 &
        waitmatch Beads "*download:1:0.6*" 30
        g1=$(send "Post" "Sam" "Three"); g2=$(send "Post" "Ben" "Four")
        waitmatch Beads "*:$g2+$g1:*" 20
        b=$(prop Beads | tr '|' '\n' | grep ":$g2+$g1:" | cut -d: -f3); "$TT_FAKE" move "$(xof "$b")" "$(yof "$b")" sleep 900
        info "expanded: $(prop ExpandedPill); group members $(call ItemRect string:groupMembers)"
        python3 "$(dirname "$0")/atspi-notifications.py" --walk --button "Ben: Four" --button "Sam: Three" \
            --described "Copying photos=60%" >>"$h/atspi-walk.log" 2>&1
        "$TT_FAKE" move 20 20 sleep 300
        grep -E "^(ok|FAIL)" "$h/atspi-walk.log" | while IFS= read -r l; do
            case "$l" in ok*) echo "check a11y ok ${l#ok }" >>"$r" ;; *) echo "check a11y FAIL ${l#FAIL }" >>"$r" ;; esac
        done
    fi
    ;;
transfers)
    # The water in a transfer's bead (maintainer, 2026-12-16): a download
    # fills, an upload starts full and drains while its percentage counts up,
    # the wave runs the other way, and it draws only while the job runs and
    # the bead can be seen.
    "$TT_FAKE" move 20 20 sleep 200
    here=file:///data/me/Downloads; there=sftp://server/data
    glass() { call Glasses | cut -d' ' -f2- | tr ';' '\n' | grep "^$1 " | head -1; } # upload|download
    phase() { glass "$1" | cut -d' ' -f4; }
    frames() { call Glasses >/dev/null; sleep "$1"; call Glasses | cut -d' ' -f1; } # in that many seconds
    way() { # name which want: which way the wave goes, by five steps
        a=$(phase "$2"); w=""; i=0
        while [ "$i" -lt 5 ]; do sleep 0.1; b=$(phase "$2"); w="$w$(awk "BEGIN { d = $b - $a; print (d > 3 || d < 0 && d > -3) ? \"-\" : d == 0 ? \"0\" : \"+\" }")"; a=$b; i=$((i + 1)); done
        check "$1" "$3" "$w"
    }
    jobs=""
    job() { app="$1"; shift; "$TT_JOB" "$app" "$@" >>"$h/job.log" 2>&1 & jobpid=$!; jobs="$jobs $jobpid"; }
    quiet() { # name: no frames in a second, once what was moving has settled
        sleep 1; check "$1" 0 "$(frames 1)"
    }
    clear() { # the jobs end, and Clear all takes their beads
        kill $jobs 2>/dev/null; wait $jobs 2>/dev/null; jobs=""; sleep 0.3
        call ToggleRecall >/dev/null; sleep 0.8
        c=$(call ItemCenter string:recall-clearAll); "$TT_FAKE" move "$(xof "$c")" "$(yof "$c")" sleep 200 click left sleep 2500 move 20 20 sleep 200
        check "$1-cleared" "" "$(prop State)"
    }

    job org.kde.dolphin "Copying" 20 60 --from "$there/a" --to "$here" --hold 60000
    waitmatch Beads "*download:1:0.6*" 40; sleep 1
    info "download: $(glass download)"
    case "$(glass download)" in *" plain "*)
        # Built without Qt Shader Tools: flat and still, at the right level.
        info "no shader here: only the flat water is checked"
        checkmatch flat-download "download 0.60 flat * 60%" "$(glass download)"
        quiet no-frames-without-the-shader
        job org.kde.ark "Sending" 20 60 --from /data/me/a --to "$there" --hold 60000
        sleep 3
        checkmatch flat-upload "upload 0.40 flat * 60%" "$(glass upload)"
        kill $jobs; echo done >>"$r"; exit 0 ;;
    esac
    checkmatch a-download-fills "download 0.60 moving * 60%" "$(glass download)"
    checkmatch by-the-shader "* shader *" "$(glass download)"
    way its-wave download "+++++"
    n=$(frames 2); info "one bead: $n frames in 2 s"
    check one-slow-clock yes "$([ "$n" -ge 20 ] && [ "$n" -le 66 ] && echo yes || echo "no ($n)")"
    call Snapshot "string:$h/download.png" >/dev/null
    # A second one from another app keeps the same clock.
    job org.kde.ark "Sending" 20 60 --from /data/me/a --to "$there" --hold 60000
    sleep 3
    info "upload: $(glass upload)"
    checkmatch an-upload-drains "upload 0.40 moving * 60%" "$(glass upload)"
    way the-other-way upload "-----"
    n=$(frames 2); info "two beads: $n frames in 2 s"
    check still-one-clock yes "$([ "$n" -ge 20 ] && [ "$n" -le 66 ] && echo yes || echo "no ($n)")"
    call Snapshot "string:$h/both.png" >/dev/null
    # Recall shows them too, and only the rows move then.
    call ToggleRecall >/dev/null; sleep 1.2
    check in-recall 2 "$(call Glasses | cut -d' ' -f2- | tr ';' '\n' | grep -c moving)"
    call ToggleRecall >/dev/null; sleep 0.5
    # Out of sight, they wait: the lock screen, and a full-screen window (The
    # Timepiece says it is behind one).
    "$TT_JOB" --lock --hold 4000 >>"$h/job.log" 2>&1 & lock=$!
    quiet no-frames-while-locked; wait "$lock"
    n=$(frames 1); check moves-once-unlocked yes "$([ "$n" -ge 10 ] && echo yes || echo "no ($n)")"
    if [ -n "$TT_TIMEPIECE" ]; then
        was=$(prop Beads)
        "$TT_TESTWIN" Cover --fullscreen >"$h/window.log" 2>&1 & win=$!
        i=0; while [ "$i" -lt 50 ] && [ "$(tprop Presence)" != behind ]; do sleep 0.1; i=$((i + 1)); done
        check behind-it behind "$(tprop Presence)"
        quiet no-frames-under-a-full-screen-window
        check beads-stay-put-behind-it "$was" "$(prop Beads)"
        kill "$win"; i=0; while [ "$i" -lt 50 ] && [ "$(tprop Presence)" = behind ]; do sleep 0.1; i=$((i + 1)); done; sleep 1
        n=$(frames 1); check moves-again yes "$([ "$n" -ge 10 ] && echo yes || echo "no ($n)")"
        check and-after-it "$was" "$(prop Beads)"
    fi
    # Animations off: flat and still, and back. Plasma's key (plasma_speed),
    # as the Animations page sets it; the frames are counted once the host
    # has it.
    plasma_speed 0
    waitmatch MotionScale "double 0" 30
    check off-heard "double 0" "$(prop MotionScale)"
    quiet no-frames-with-animations-off
    checkmatch flat-with-animations-off "download 0.60 flat *" "$(glass download)"
    plasma_speed --delete
    waitmatch MotionScale "double 1" 30; sleep 1
    checkmatch moving-again "download 0.60 moving *" "$(glass download)"
    clear both

    # Told by KDE Connect's own way of saying it, and paused.
    job org.kde.kdeconnect.daemon "Sending to a phone" 10 30 pause --file photo.jpg --hold 60000
    waitmatch Beads "*download:1:0.3*" 40; quiet no-frames-while-paused
    checkmatch a-paused-upload "upload 0.70 still * 30%" "$(glass upload)"
    a=$(phase upload); sleep 0.3; check its-wave-waits "$a" "$(phase upload)"
    clear phone
    job org.kde.dolphin "Copying" 10 30 pause 40 resume --from "$there/a" --to "$here" --hold 60000
    waitmatch Beads "*download:1:0.4*" 40; sleep 1
    checkmatch resumed "download 0.40 moving *" "$(glass download)"
    clear resumed
    # Not told: a download. Both ends of the way are flat.
    job org.kde.dolphin "Something" 0 50 100 --hold 60000
    waitmatch Beads "*download:1:1*" 40; quiet no-frames-when-full
    checkmatch untold-is-a-download "download 1.00 flat * 100%" "$(glass download)"
    clear untold
    # Ended (the job stopped with an error at 60 percent): still.
    job org.kde.dolphin "Copying" 20 60 --from /data/me/a --to "$there" --hold 500
    wait "$jobpid"; quiet no-frames-once-it-ended
    info "ended: $(glass upload)"
    clear ended
    # A countdown ring beside moving water: one clock draws both, so there
    # are no more frames than for the water alone, and the ring does run down.
    printf '[Notifications]\nHideDelay=60\n' >"$XDG_CONFIG_HOME/ticktockrc"; sleep 1
    job org.kde.dolphin "Copying" 20 60 --from "$there/a" --to "$here" --hold 60000
    waitmatch Beads "*download:1:0.6*" 40; sleep 1
    arc() { call RowsDrawn | cut -d: -f5 | cut -d' ' -f1; }
    a=$(arc); n=$(frames 2); b=$(arc); info "ring and water: $n frames in 2 s, the ring from $a to $b"
    check a-ring-and-water-one-clock yes "$([ "$n" -ge 20 ] && [ "$n" -le 66 ] && echo yes || echo "no ($n)")"
    check the-ring-runs-down yes "$(awk "BEGIN { print ($b < $a && $b > 0) ? \"yes\" : \"no\" }")"
    # The job waits, its ring goes on by its own timer.
    clear ring
    job org.kde.dolphin "Copying" 20 60 pause --from "$there/a" --to "$here" --hold 60000
    waitmatch Beads "*download:1:0.6*" 40; sleep 1
    a=$(arc); n=$(frames 2); b=$(arc); info "ring alone: $n frames in 2 s, from $a to $b"
    check the-ring-alone yes "$([ "$n" -ge 10 ] && [ "$n" -le 46 ] && awk "BEGIN { exit !($b < $a) }" && echo yes || echo "no ($n, $a, $b)")"
    ;;
bead)
    # The Timepiece folded to its bead (a maximized window leaves it no
    # room, rule 4.18): it has no recall button then, and the pills follow it
    # to the bead (the follow case). They still run down and dock in the hide
    # delay: while a bead, after the bead opened and folded again, and with
    # the pointer resting on the bead (reported 2026-12-13 as a notification
    # stuck in that state; the stuck one was Plasma's never-expiring "Widget
    # Removed" in Do not disturb, checked in the dnd case).
    if [ -z "$TT_TIMEPIECE" ]; then
        info "no Timepiece here: bead not run"
    else
        twait() { i=0; while [ "$i" -lt "${2:-100}" ] && [ "$(tprop Presence)" != "$1" ]; do sleep 0.1; i=$((i + 1)); done; }
        phase_of() { prop State | tr '|' '\n' | grep "^$1:" | cut -d: -f3; }
        docks() { # name id: showing at first, docked within 6 s (3 s hide delay)
            sleep 0.5
            check "$1-shows" showing "$(phase_of "$2")"
            i=0; while [ "$i" -lt 60 ] && [ "$(phase_of "$2")" != docked ]; do sleep 0.1; i=$((i + 1)); done
            info "$1: docked $(( i + 5 )) tenths after it arrived"
            check "$1-docks" docked "$(phase_of "$2")"
        }
        "$TT_FAKE" move 20 20 sleep 200
        "$TT_TESTWIN" Cover >"$h/window.log" 2>&1 &
        win=$!
        twait bead
        check folded-to-a-bead bead "$(tprop Presence)"
        info "bead: clock $(tprop ClockRect) recall '$(tprop RecallRect)'; anchor $(prop Anchor)"
        docks while-a-bead "$(send "Bead" "One" "while a bead")"
        c=$(tprop ClockRect); bx=$(echo "$c" | awk -F, '{ printf "%d", $1 + $3 / 2 }'); by=$(echo "$c" | awk -F, '{ printf "%d", $2 + $4 / 2 }')
        "$TT_FAKE" move "$bx" "$by" sleep 300
        docks pointer-on-the-bead "$(send "Bead" "Two" "pointer on the bead")"
        "$TT_FAKE" move "$bx" "$by" sleep 200 click left sleep 800 move 20 20 sleep 200
        check bead-opened open-bead "$(tprop Presence)"
        docks while-open "$(send "Bead" "Three" "the bead open")"
        twait bead 300
        check folded-again bead "$(tprop Presence)"
        docks after-it-opened "$(send "Bead" "Four" "after it opened")"
        kill "$win"
    fi
    ;;
links)
    # A link in a body (the server offers body-hyperlinks): on the dark pill
    # in the theme's link color, readable at WCAG AA (4.5:1 against the pill)
    # and told from the plain text by its underline (or 3:1 against it).
    id=$(send "Mail" "Receipts" 'Your <a href="https://ticktock.invalid/receipt">receipt for order 1024</a> is ready.' "$noactions")
    waitmatch Beads "*:$id:*" 20
    pill=$(call ItemCenter string:pill)
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 1500
    body=$(call ItemRect string:body); info "body at $body"
    checkmatch body-shown "*,*,*,*" "$body"
    call Snapshot "string:$h/links.png" >/dev/null
    if command -v python3 >/dev/null; then
        seen=$(python3 "$(dirname "$0")/linkcheck.py" "$h/links.png" "$body" 2>>"$h/linkcheck.log"); info "link: $seen"
        val() { echo "$seen" | tr ' ' '\n' | sed -n "s/^$1=//p"; }
        checkmatch link-drawn "#*" "$(val link)"
        check link-readable yes "$(awk -v c="$(val contrast)" 'BEGIN { print (c + 0 >= 4.5) ? "yes" : "no" }')"
        check link-told-from-text yes "$(awk -v u="$(val underline)" -v t="$(val vstext)" 'BEGIN { print (u + 0 >= 12 || t + 0 >= 3) ? "yes" : "no" }')"
    else
        info "no python3: the link's color not checked"
    fi
    ;;
esac
echo done >>"$r"
exit 0
