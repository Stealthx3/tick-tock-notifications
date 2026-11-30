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
waitmatch() { # property pattern [tenths of a second]
    i=0
    while [ "$i" -lt "${3:-50}" ]; do
        case "$(prop "$1")" in $2) return 0 ;; esac
        sleep 0.1; i=$((i + 1))
    done
    return 1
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
        "$1" 0 "" "$2" "$3" "${4:-$noactions}" "${5:-$nohints}" "int32 ${6:--1}" | sed -E 's/^\(uint32 ([0-9]+),\)$/\1/'
}

start() {
    # The hide delay comes from settings (shell settings list).
    printf '[General]\nHideDelay=3\n' >"$XDG_CONFIG_HOME/tick-tock-notificationsrc"
    if [ -n "$TT_TIMEPIECE" ]; then
        QML_IMPORT_PATH="$TT_QMLPATH" QT_FORCE_STDERR_LOGGING=1 TICKTOCK_TIMEPIECE_COMMIT_STATE=1 \
            "$TT_TIMEPIECE" --motion 0 >"$h/timepiece.log" 2>&1 &
        waitname org.ticktock.Timepiece
    fi
    QML_IMPORT_PATH="$TT_QMLPATH" QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="org.ticktock.notifications.*.debug=true" \
        TICKTOCK_NOTIFICATIONS_COMMIT_STATE=1 "$TT_APP" --motion 0 >"$h/app.log" 2>&1 &
    waitname org.ticktock.Notifications
    waitname org.freedesktop.Notifications
    sleep 1
    dbus-monitor --session "type=signal,interface=org.freedesktop.Notifications" >"$h/signals.log" 2>&1 &
    sleep 0.3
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
    bead=$(prop Beads); info "beads=$bead"
    dock=$(prop Anchor | sed 's/.*dock=//')
    check over-the-recall-button "$(xof "$dock")" "$(echo "$bead" | cut -d: -f3 | cut -d, -f1)"
    checkmatch input-on-the-pill "*,*,*,*" "$(prop InputRegion)"
    call Snapshot "string:$h/arrive.png" >/dev/null
    sleep 2
    checkmatch still-running-at-2s "$id:Tester:showing" "$(prop State)"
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
    id=$(send "Chat" "Ann" "Lunch?" '["yes","Yes","no","No"]')
    waitmatch Beads "*:$id:*" 20
    pill=$(call ItemCenter string:pill); info "pill at $pill"
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 150 click right sleep 600
    check pie-open "boolean true" "$(prop PieOpen)"
    check which-pie notification "$(prop OpenPie)"
    check one-layout "Copy|Settings(dim)|App actions|Open(dim)|Reply(dim)|Snooze|Mute app|Dismiss" "$(prop Slices)"
    call Snapshot "string:$h/pie.png" >/dev/null
    sleep 3.5
    checkmatch arc-waits-while-open "$id:Chat:showing" "$(prop State)"
    "$TT_FAKE" key 1 sleep 500
    check esc-closes "boolean false" "$(prop PieOpen)"
    # Dismiss, at the far right of the fan on the pill's top edge.
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 150 click right sleep 600
    ax=$(xof "$pill"); ay=$(( $(yof "$pill") - 20 ))
    "$TT_FAKE" move $((ax + 118)) $((ay - 23)) sleep 200 click left sleep 600
    check dismissed "dismiss:$id" "$(prop LastAction)"
    check gone "" "$(prop State)"
    sleep 0.3
    checkmatch app-told "*NotificationClosed*uint32 $id*uint32 2*" "$(signals | tr '\n' ' ')"
    ;;
quickreply)
    id=$(send "Chat" "Ann" "Lunch?" '["yes","Yes","no","No"]')
    waitmatch Beads "*:$id:*" 20
    pill=$(call ItemCenter string:pill)
    "$TT_FAKE" move "$(xof "$pill")" "$(yof "$pill")" sleep 4000
    checkmatch hover-holds-the-arc "$id:Chat:showing" "$(prop State)"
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
    ans=$(call ItemCenter string:call-accept); info "Answer at $ans"
    "$TT_FAKE" move "$(xof "$ans")" "$(yof "$ans")" sleep 150 click left sleep 600
    check answered "action:$cid:accept" "$(prop LastAction)"
    checkmatch app-gets-answer "*ActionInvoked*uint32 $cid*\"accept\"*" "$(signals | tr '\n' ' ')"
    # A group: two from one app share a bead with a count.
    g1=$(send "Mail" "Invoice" "One"); g2=$(send "Mail" "Receipt" "Two")
    waitmatch Beads "*:$g2+$g1:*" 20
    checkmatch one-bead-two "*:$g2+$g1:*:plain:2:*" "$(prop Beads)"
    # An app timeout (1.5 s, under the 3 s hide delay): its arc runs 1.5 s,
    # then it expires: the app hears "expired" (reason 1) and it stays in recall.
    eid=$(send "Kettle" "Tea" "Ready" '["ok","OK"]' "$nohints" 1500)
    sleep 2.5
    checkmatch expired-docks "*$eid:Kettle:docked*" "$(prop State)"
    checkmatch app-hears-expired "*NotificationClosed*uint32 $eid*uint32 1*" "$(signals | tr '\n' ' ')"
    checkmatch expired-stays "*$eid*" "$(prop RecallList)"
    # A download: the job's progress reaches its bead.
    "$TT_JOB" org.kde.dolphin "Copying photos" 20 60 --hold 3000 >"$h/job.log" 2>&1 &
    waitmatch Beads "*download:1:0.6*" 30
    checkmatch download-fills "*download:1:0.6*" "$(prop Beads)"
    call Snapshot "string:$h/kinds.png" >/dev/null
    ;;
history)
    send "Chat" "Ann" "One" >/dev/null; send "Mail" "Invoice" "Two" >/dev/null; send "Chat" "Bob" "Three" >/dev/null
    sleep 0.5
    check opens "boolean true" "$(call OpenHistory)"
    check which-pie history "$(prop OpenPie)"
    check one-slice-per-app "Chat|Mail" "$(prop Slices)"
    call Snapshot "string:$h/history.png" >/dev/null
    "$TT_FAKE" key 1 sleep 500
    check esc-closes "boolean false" "$(prop PieOpen)"
    ;;
esac
echo done >>"$r"
exit 0
