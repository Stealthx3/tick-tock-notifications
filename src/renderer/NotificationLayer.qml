// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Every notification on screen: the beads and pills that are showing or
// docking, the recall list (rule 6.6) with Clear all and Do not disturb, the
// notification pie (rule 6.5) and the history pie (rule 6.7). It fills the
// surface it is given; the host makes the surface take the pointer only where
// `hitRects()` says, or everywhere while `fullInput`.
//
// PLACEHOLDER LOOK (milestone M4): see BeadPill.qml. The pies use
// tick-tock-pie-engine's PieController and PieView (org.ticktock.pieengine,
// loaded at run time) with the active theme's look, and take their input
// through tick-tock-input's PieInputArea.

import QtQuick
import org.ticktock.controls
import org.ticktock.input
import org.ticktock.pieengine
import org.ticktock.themes

Item {
    id: root

    required property NotificationCenter center
    /// Effects speed: 1 is the default half-speed look; 0 turns animation off.
    property real motionScale: 1
    /// The beads' and pills' own speed, and the recall list's; both follow
    /// motionScale unless the host sets them. The pies keep motionScale.
    property real notificationScale: motionScale
    property real recallScale: motionScale
    onNotificationScaleChanged: center.motionScale = notificationScale
    Component.onCompleted: {
        center.motionScale = notificationScale
        readRecallZoom()
    }

    readonly property alias pie: pie
    /// The pie has closed and its look is still playing the close (and the
    /// selection's rim flash), or a control is folding away: the surface stays
    /// up until then (pie engine docs/looks.md, "Closing"). False again is
    /// PieView's closeFinished, or a new summon. Older engines have neither.
    readonly property bool pieClosing: pieView.closing === true || !!controls.closing
    /// The pie's pointer goes through this, for pull past the rim (rule 2.14).
    readonly property alias controls: controls
    /// The amber of the arcs.
    /// PLACEHOLDER until tick-tock-themes has the token (NT-21).
    readonly property color amber: "#f2a516"
    /// Which pie is open: "", "notification" or "history".
    property string openPie: ""
    /// The notification whose pie is open (its arc waits, rule 6.2).
    property int pieFor: 0
    /// The shared press and hold (the gesture vocabulary), for the pills. An
    /// input module from before matrix format 16 has no GestureValues.
    readonly property int pressHoldMs: typeof GestureValues === "undefined" ? 500 : GestureValues.pressHoldMs
    readonly property real pressHoldDistance: typeof GestureValues === "undefined" ? 12 : GestureValues.pressHoldDistance
    readonly property bool severalFingers: fingers.several
    /// The pill area whose held press opened the pie and goes on as its stroke.
    property Item stroke: null
    /// That press is over with nothing chosen. A second finger is kept off the
    /// pie (strokeGuard) until one of the two is up.
    function strokeLost(area) {
        if (stroke !== area)
            return
        controls.pointerCancelled()
        if (!fingers.several)
            stroke = null
    }
    /// The notification whose reply field is open.
    property int replyingTo: 0
    // Recall takes the keyboard on demand too: Esc closes it, and the arrow,
    // Page, Home and End keys scroll it.
    readonly property bool wantsKeyboard: pie.open || replyingTo > 0 || center.recallOpen
    /// The whole surface takes the pointer: a pie is open (targets reach the
    /// screen edge, rule 1.12) or recall is open (a click elsewhere closes it).
    readonly property bool fullInput: pie.open || center.recallOpen

    /// The pills expanded or still receding, the latest last. Over everything
    /// else; the host puts the surface above other surfaces meanwhile
    /// (maintainer, 2026-12-04).
    property var raisedPills: []
    readonly property Item expandedPill: raisedPills.length > 0 ? raisedPills[raisedPills.length - 1] : null
    readonly property bool pillExpanded: raisedPills.length > 0
    function setRaised(item, on) {
        const others = raisedPills.filter(p => p !== item)
        raisedPills = on ? others.concat([item]) : others
        regionChanged()
    }
    /// Over a fullscreen app only an incoming call breaks through, its sound
    /// and its bead and pill; everything else stays quiet (maintainer,
    /// 2026-12-17). The host sets `behindFullscreen` while The Timepiece says
    /// it is behind a fullscreen window; the other beads are hidden then, and
    /// while a call rings (`callOverFullscreen`) the host puts the surface on
    /// the overlay layer, above that window.
    property bool behindFullscreen: false
    property var ringing: []
    function setRinging(item, on) {
        if (ringing.includes(item) !== on)
            ringing = on ? ringing.concat([item]) : ringing.filter(p => p !== item)
    }
    readonly property bool callOverFullscreen: behindFullscreen && ringing.length > 0
    onBehindFullscreenChanged: regionChanged()
    /// Where it takes the pointer, and what of it is drawn (tests).
    function expandedRect() { return expandedPill ? expandedPill.hitRect : Qt.rect(0, 0, 0, 0) }
    function expandedShown() { return expandedPill ? expandedPill.shownPillRect() : Qt.rect(0, 0, 0, 0) }

    // ---- The water's surface in the transfers' beads (TransferGlass.qml) -------
    /// The host clears this while nothing of the surface can be seen: the
    /// screen is locked, or a full-screen window covers it.
    property bool surfaceShown: true
    /// The glasses whose surface moves now. One clock steps them together,
    /// 30 times a second whatever the screen's rate: the wave goes about a
    /// quarter of a pixel up or down between two steps, and every step
    /// draws this whole surface again (docs/status/2026-12-16-transfer-beads.md).
    property var waving: []
    function setWaving(glass, on) {
        if (waving.includes(glass) !== on)
            waving = on ? waving.concat([glass]) : waving.filter(g => g !== glass)
    }
    property real waveTime: 0
    property int waveStep: 33
    // The countdown rings go by the same clock while it runs: two clocks
    // would draw the surface for each (50 times a second instead of 30).
    Binding { target: root.center; property: "steppedOutside"; value: waterClock.running }
    Timer {
        id: waterClock
        interval: root.waveStep
        repeat: true
        running: root.waving.length > 0 && root.surfaceShown
        property real last: 0
        onRunningChanged: last = Date.now()
        // After a wait (a busy moment, a suspend) it goes on from where it was.
        onTriggered: {
            const now = Date.now()
            root.waveTime += Math.max(0, Math.min(100, now - last))
            last = now
            root.center.frame()
        }
    }

    /// Something that takes the pointer moved or changed size.
    signal regionChanged()
    /// Following The Timepiece (maintainer, 2026-12-13: the pills follow it
    /// when it dodges): while `followMs` is above 0, a move of the beads and
    /// pills takes that long, The Timepiece's own move (the host sets it with
    /// each new place and clears it afterwards). On another output they do
    /// not slide across: -1 puts them at the new spot at once, and
    /// `reentered` makes each enter again there.
    property int followMs: 0
    /// That move's easing, The Timepiece's own.
    property int followEasing: Easing.InOutCubic
    signal reentered()
    /// A choice made in one of its pies (for the host's log and tests).
    signal activated(string pieName, var path, string actionType, var args)

    // Recall's zoom, remembered like a pie's under `recall` and applied live,
    // a change from another process too (pie engine docs/zoom.md).
    function readRecallZoom() { root.center.recallZoom = RememberedZoom.zoomFor("recall") }
    Connections {
        target: RememberedZoom
        function onChanged() { root.readRecallZoom() }
    }
    // A newcomer in the open list: its rows make room; a dismissed row: they
    // close its gap (BeadPill.slideIn).
    Binding { target: root.center; property: "recallSlideMs"; value: Math.round(280 * root.recallScale) }
    /// A row of recall is expanded: the list is not cut at its far edge.
    readonly property bool recallLifted: raisedPills.some(p => p.inRecall)
    // The rows that fit: beads are capped and recall scrolls (2026-12-01).
    Binding { target: root.center; property: "screenSize"; value: Qt.size(root.width, root.height) }

    onReplyingToChanged: {
        regionChanged()
        // The reply is sent or let go: the keys go back to recall when it is
        // open (Esc closes it, the arrows scroll), else to the layer (NT-07).
        // Later, once recallInput is enabled again (LW-71).
        if (replyingTo === 0)
            Qt.callLater(root.keysAfterReply)
    }
    function keysAfterReply() {
        if (replyingTo !== 0 || pie.open)
            return
        (recallShown ? recallInput : root).forceActiveFocus()
    }
    onFullInputChanged: regionChanged()

    Connections {
        target: root.center
        function onReplyFieldRequested(id) { root.replyingTo = id }
        // Its notification went (the app closed it, or it was dismissed):
        // no reply field is left to hold the keyboard (NT-07).
        function onChanged() {
            if (root.replyingTo > 0 && Object.keys(root.center.notification(root.replyingTo)).length === 0)
                root.replyingTo = 0
        }
        // The theme's notification sounds (rule 1.18): arriving as a bead
        // and pill, and folding to the recall button (Ember has no fold
        // sound yet: it stays silent).
        // Apps defer to these (the server advertises "sound"; open point 28,
        // decided), except one that asks for no sound at all.
        function onArrived(id) {
            const n = root.center.notification(id)
            // An incoming call sounds over a fullscreen app too, where every
            // other sound stops (rule 1.18; maintainer, 2026-12-17).
            if (!root.center.silent(id))
                (n && n.kind === "call" ? callSounds : sounds).play("notificationArrive")
            // Every arrival is announced, a bead's later ones too (NT-16).
            if (n && n.title !== undefined)
                root.Accessible.announce((n.appName || n.app) + ": " + n.title, Accessible.Polite)
        }
        function onFolded(id) { if (!root.center.silent(id)) sounds.play("notificationFold") }
    }

    /// The last sound played, or that would have played (tests): "event
    /// audible|muted|silent" ("silent": Do not disturb, or behind a
    /// fullscreen app; "muted": no audio output here).
    property string lastSound: ""
    function noteSound(player, event, audible) {
        lastSound = event + " " + (player.silent ? "silent" : audible ? "audible" : "muted")
    }
    FeedbackSounds {
        id: sounds
        theme: ActiveTheme.theme
        // Do not disturb mutes them (rule 1.18), and so does a fullscreen
        // app (SoundGate). The volume and per-sound levels are the shared
        // [Sound] settings, which FeedbackSounds reads.
        muted: root.center.doNotDisturb
        onPlayed: (event, url, volume, audible) => root.noteSound(sounds, event, audible)
    }
    FeedbackSounds {
        id: callSounds
        theme: ActiveTheme.theme
        muted: root.center.doNotDisturb
        // overFullscreen is tick-tock-themes' (round 32); older themes have
        // no such property, and the call is silent there as before.
        Component.onCompleted: if ("overFullscreen" in callSounds) callSounds.overFullscreen = true
        onPlayed: (event, url, volume, audible) => root.noteSound(callSounds, event, audible)
    }

    /// The rectangles that take the pointer when not `fullInput`.
    function hitRects() {
        const out = []
        for (const rep of [beadRepeater, recallRepeater]) {
            for (let i = 0; i < rep.count; ++i) {
                const it = rep.itemAt(i)
                if (it && it.visible && it.opacity > 0 && !it.docking && it.leaving < 0 && it.gone !== true)
                    out.push(it.hitRect)
            }
        }
        return out
    }

    // ---- The pies ---------------------------------------------------------------
    // zoomKey: the pie's remembered zoom, an accessibility setting kept per
    // pie (tick-tock-pie-engine docs/zoom.md). Empty: the menu root's id.
    // By a finger (`touch`) it opens in the touch screen's mode in the input
    // matrix: child rings on a PC handheld, a node chain elsewhere and with an
    // input module that does not say. The input layer changes it when another
    // input goes on with the pie.
    function summonFan(json, x, y, spanStart, held, zoomKey, touch) {
        let mode = touch === true && typeof pieInput.modeFor === "function" ? pieInput.modeFor("touch-screen") : -1
        if (mode === PieController.ChildRing) {
            // The press stays with the pill, so the input layer does not see
            // the finger: the pie is told here. And a mouse left alone under
            // it says nothing until it moves.
            pie.input = "touch"
            if (typeof pieInput.openedByKey === "function")
                pieInput.openedByKey()
        } else {
            mode = PieController.NodeChain
        }
        if (typeof pie.summonFanJson === "function")
            return pie.summonFanJson(json, x, y, PieController.EdgeFan, spanStart, false, -1,
                                     mode, false, held, zoomKey || "")
        // FALLBACK for an engine without the anchored fan: a pie at the point.
        return pie.summonJson(json, x, y, mode, false, held, zoomKey || "")
    }
    /// A finger is on the surface, for a press that is being handled.
    readonly property bool fingerDown: touching.active

    /// Rule 6.5: a fan on the top edge of the notification's pill, its hub
    /// naming the sender; the arc waits while it is open. Where pills grow
    /// down (the top edge), on the bottom edge, facing down. `touch`: by a finger.
    function openNotificationPie(id, item, held, touch) {
        if (pie.open)
            pie.dismiss()
        const at = item.pieAnchor()
        pieFor = id
        openPie = "notification"
        center.hold(id, true)
        if (!summonFan(center.notificationMenu(id), at.x, at.y, center.pillGrowth > 0 ? 90 : 270, held, "notification", touch)) {
            console.warn("notifications: the notification pie was refused:", pie.lastError)
            closePieState()
            return false
        }
        return true
    }

    /// Rule 6.7: from the recall button, one slice per app.
    function openHistory() {
        if (pie.open)
            pie.dismiss()
        if (center.recall.count === 0 && center.beads.count === 0 && center.waitingCount === 0)
            return false
        openPie = "history"
        const at = center.dockPoint
        if (!summonFan(center.historyMenu(), at.x, at.y, center.fanStart, false, "history")) {
            console.warn("notifications: the history pie was refused:", pie.lastError)
            closePieState()
            return false
        }
        return true
    }

    function closePieState() {
        if (pieFor > 0)
            center.hold(pieFor, false)
        stroke = null
        pieFor = 0
        openPie = ""
    }

    PieController {
        id: pie
        screen: Qt.rect(0, 0, root.width, root.height)
        onActivated: (path, actionType, args) => {
            root.activated(root.openPie, path, actionType, args)
            root.center.choose(actionType, args)
        }
        onClosed: root.closePieState()
    }

    ControlHost {
        id: controls
        pie: pie
    }

    // ---- Beads and pills ----------------------------------------------------------
    Repeater {
        id: beadRepeater
        model: root.center.beads
        delegate: BeadPill {
            host: root
            // While recall is open the list shows them all (rule 6.6).
            // Behind a fullscreen app only a call is seen (callOverFullscreen).
            visible: (!root.center.recallOpen || docking) && (!root.behindFullscreen || isCall)
        }
    }

    // ---- Recall (rule 6.6) ----------------------------------------------------------
    // A click anywhere else closes recall; the Timepiece's recall button
    // stays outside this surface's input, so clicking it again closes too.
    MouseArea {
        anchors.fill: parent
        enabled: root.center.recallOpen && !pie.open
        z: -1
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: root.center.recallOpen = false
    }

    /// Recall's scroll gestures, one per input (open point 26, decided
    /// 2026-12-01), from tick-tock-input's matrix (format 7, `when: list`,
    /// `scroll-list`): the wheel, a touchpad's two-finger scroll, the keys
    /// and a controller come through `recallInput`; drags through the
    /// DragHandler below (the matrix's drag rows describe it). "Older" is
    /// toward the list's far end: up the screen on the bottom edge.
    readonly property bool olderUp: center.pillGrowth < 0
    readonly property real olderSign: olderUp ? 1 : -1
    function scrollRecallBy(amount, unit) {
        switch (unit) {
        case "rows": center.scrollRecall(Math.round(amount)); break
        case "pixels": center.scrollRecallBy(amount); break
        case "pages": center.scrollRecall(Math.round(amount) * Math.max(1, center.recallFit - 1)); break
        case "ends":
            if (amount < 0)
                center.recallOffset = 0
            else
                center.scrollRecall(1000000)
            break
        }
    }
    // Opening reads the file again, as a pie's summon does.
    Connections {
        target: root.center
        function onChanged() {
            if (root.center.recallOpen !== root.zoomRead) {
                root.zoomRead = root.center.recallOpen
                if (root.zoomRead) {
                    RememberedZoom.reload()
                    root.readRecallZoom()
                }
            }
        }
    }
    property bool zoomRead: false
    // Recall takes the keys while it is open; they go back to the layer when
    // it closes (Esc and keys with no list row reach the layer either way).
    readonly property bool recallShown: center.recallOpen
    onRecallShownChanged: {
        if (recallShown)
            recallInput.forceActiveFocus()
        else if (!pie.open && replyingTo === 0)
            root.forceActiveFocus() // from the list or its buttons
    }

    // The rows show inside the band and are cut off at its edges (the cut
    // row is faded). The inner item keeps the rows in surface coordinates.
    Item {
        id: recallViewport
        objectName: "recallViewport"
        visible: root.center.recallOpen || root.center.clearing
        // Under the history pie, faded back: the pie is read over it (NT-26).
        opacity: root.openPie === "history" ? 0.25 : 1
        // An expanded row is not cut at the band's far edge: it may reach to
        // the screen's. At the near edge every row ends, always: Clear all
        // and Do not disturb are there. Cleared, the rows leave past it.
        readonly property bool lifted: root.recallLifted
        readonly property rect band: root.center.recallBand
        clip: !root.center.clearing
        z: lifted ? 3 : 0
        x: band.x
        y: lifted && root.olderUp ? 0 : band.y
        width: Math.min(root.width, band.width)
        height: !lifted ? band.height : root.olderUp ? band.y + band.height : root.height - band.y

        Item {
            x: -recallViewport.x
            y: -recallViewport.y
            width: root.width
            height: root.height
            Repeater {
                id: recallRepeater
                model: root.center.recall
                delegate: BeadPill {
                    host: root
                    inRecall: true
                }
            }
        }

        // A touch or pen drag (and a mouse drag) moves the list with the
        // finger; a tap still reaches the row.
        DragHandler {
            id: recallDrag
            target: null
            xAxis.enabled: false
            grabPermissions: PointerHandler.CanTakeOverFromItems
            property real from: 0
            onActiveChanged: if (active) from = root.center.recallOffset
            onTranslationChanged: if (active) root.center.recallOffset = from + root.olderSign * translation.y
        }
        // Over the list (takes no presses, touches or hover: the rows and
        // the drag get them). Not while a pie is open: the pie has the keys.
        PieInputArea {
            id: recallInput
            objectName: "recallInput"
            anchors.fill: parent
            z: 10
            overList: root.center.recallOpen && !pie.open && root.replyingTo === 0
            // Off while a reply field is open in recall: its presses must
            // reach the field, not be swallowed here (input IN-5).
            enabled: overList
            listOlderUp: root.olderUp
            // To the buttons: Tab, or an arrow toward them from the newest.
            Keys.onPressed: (event) => {
                const toButtons = root.olderUp ? Qt.Key_Down : Qt.Key_Up
                if (event.key === Qt.Key_Tab || (event.key === toButtons && event.modifiers === Qt.NoModifier && root.center.recallOffset <= 0))
                    recallControls.focusFirst()
                else if (event.key === Qt.Key_Backtab)
                    recallControls.focusLast()
                else
                    return
                event.accepted = true
            }
            onListScrollRequested: (amount, unit) => root.scrollRecallBy(amount, unit)
        }
        // An input module older than tick-tock-input#33 has no list zoom.
        Connections {
            target: recallInput
            ignoreUnknownSignals: true
            function onListZoomRequested(delta) { RememberedZoom.zoomBy("recall", delta) }
        }
        // A list takes no touches in the input area: a pinch on it is
        // reported there, so the matrix and the settings still decide.
        PinchHandler {
            target: null
            acceptedDevices: PointerDevice.TouchScreen
            property real last: 1
            onActiveChanged: last = 1
            onActiveScaleChanged: {
                if (!active || typeof recallInput.touchPinch !== "function")
                    return
                recallInput.touchPinch(activeScale / last - 1)
                last = activeScale
            }
        }
    }

    // Clear all and Do not disturb: the row nearest the recall button, on
    // every edge, and always at the same place: not the list's length, its
    // scroll or an expanded row moves or covers them (maintainer, 2026-12-16:
    // "always the row closest to the notification recall button").
    // Fixed positions, not a Row: positioners lay out only when a frame is drawn.
    function activateRecallControl(id) {
        if (id === "more") {
            // The next page of older rows.
            center.scrollRecall(Math.max(1, center.recallFit - 1))
        } else if (id === "clearAll") {
            sounds.play("select", "notifications")
            clearRecall()
        } else {
            // Heard while it is off: before it goes on, after it goes off.
            if (!center.doNotDisturb)
                sounds.play("flip", "notifications")
            center.doNotDisturb = !center.doNotDisturb
            if (!center.doNotDisturb)
                sounds.play("flipOff" in ActiveTheme.theme.sounds ? "flipOff" : "flip", "notifications")
        }
    }

    // Clear all, from the list: everything is cleared and the surface lets
    // go of the pointer and the keys at once; what is still drawn is the
    // press, then the rows leaving for the recall button one after the other,
    // the newest last, however many in the same short time.
    // GUESS: 280 ms a row and 240 ms between the first and the last (no
    // study times the desktop's Clear all).
    readonly property int leavePause: clearButton.flashMs
    readonly property int leaveMs: 280 * recallScale
    readonly property real leaveStagger: Math.min(40, 240 / Math.max(1, center.recall.count - 1)) * recallScale
    readonly property real lastLeaves: leavePause + leaveStagger * Math.max(0, center.recall.count - 1)
    /// How long ago it was pressed: the rows and the buttons go by this.
    property real leaveTime: 0
    NumberAnimation {
        target: root
        property: "leaveTime"
        running: root.center.clearing && root.recallScale > 0
        from: 0
        to: root.lastLeaves + root.leaveMs
        duration: to
        onFinished: root.center.leavingDone()
    }
    function clearRecall() {
        leaveTime = 0
        // The animation says when they have left (a busy machine plays it
        // slower than its time); the center's own time is only the latest.
        center.clearRecall(recallScale > 0 ? 5 * (leavePause + (240 + 280) * recallScale) : leavePause)
    }

    Item {
        id: recallControls
        objectName: "recallControls"
        visible: root.center.recallOpen || root.center.clearing
        enabled: root.center.recallOpen && !pie.open
        // Under the history pie, faded back with the list (NT-26). The rows
        // gone, the buttons go too.
        opacity: root.openPie === "history" ? 0.25 : !root.center.clearing || root.recallScale <= 0 ? 1
            : 1 - Math.max(0, Math.min(1, (root.leaveTime - root.lastLeaves) / root.leaveMs)) // with the last row
        // Between the two, and on one that is dimmed, a click does nothing:
        // not even close recall, as one beside the list does.
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton }
        // The rows pass behind them on their way to the recall button.
        z: 1
        readonly property real u: root.center.uiScale
        // Each button as wide as its label needs (a translation may be
        // longer), at least the plate's width (NT-20).
        readonly property real labelSize: Math.round(Math.max(11, 15 * u / root.center.zoom) * root.center.zoom)
        TextMetrics { id: clearMetrics; text: clearButton.label; font.pixelSize: recallControls.labelSize }
        TextMetrics { id: dndMetrics; text: dndButton.label; font.pixelSize: recallControls.labelSize }
        readonly property real clearW: Math.round(Math.max(126 * u, clearMetrics.width + 28 * u))
        readonly property real dndW: Math.round(Math.max(184 * u, dndMetrics.width + 28 * u))
        readonly property real spacing: Math.round(10 * u)
        width: clearW + spacing + dndW
        height: Math.round(36 * u)
        // Along the pills, from the beads' column; whole pixels, on screen.
        function along(width, at) {
            const x = root.center.pillSide < 0 ? at + root.center.beadSize / 2 - width : at - root.center.beadSize / 2
            return Math.round(Math.max(4, Math.min(root.width - width - 4, x)))
        }
        x: along(width, root.center.recallControlsAt.x)
        y: Math.round(root.center.recallControlsAt.y - height / 2)
        readonly property bool hovered: clearButton.hovered || dndButton.hovered

        // The keyboard: first from the recall button, Tab goes Clear all, Do
        // not disturb, then the list; Left and Right go between the two, and
        // an arrow toward the list goes to it.
        function focusFirst() { (clearButton.dimmed ? dndButton : clearButton).forceActiveFocus(Qt.TabFocusReason) }
        function focusLast() { dndButton.forceActiveFocus(Qt.BacktabFocusReason) }
        Keys.onPressed: (event) => {
            const toList = root.olderUp ? Qt.Key_Up : Qt.Key_Down
            if (event.key === Qt.Key_Right || (event.key === Qt.Key_Tab && clearButton.activeFocus)) {
                dndButton.forceActiveFocus(Qt.TabFocusReason)
            } else if (event.key === Qt.Key_Left || (event.key === Qt.Key_Backtab && dndButton.activeFocus)) {
                if (clearButton.dimmed) {
                    if (event.key === Qt.Key_Backtab)
                        recallInput.forceActiveFocus()
                } else {
                    clearButton.forceActiveFocus(Qt.TabFocusReason)
                }
            } else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab || event.key === toList) {
                recallInput.forceActiveFocus()
            } else {
                return
            }
            event.accepted = true
        }

        RecallButton {
            id: clearButton
            objectName: "recall-clearAll"
            width: recallControls.clearW
            height: recallControls.height
            label: qsTr("Clear all")
            // While its own press shows, it is not dimmed yet.
            dimmed: root.center.recall.count === 0 && !root.center.clearing && !flashing
            // The last row went while the keyboard was here.
            onDimmedChanged: if (dimmed && activeFocus) dndButton.forceActiveFocus(Qt.TabFocusReason)
            elsewhere: dndButton.hovered
            motionScale: root.motionScale
            labelSize: recallControls.labelSize
            u: recallControls.u
            onActivated: root.activateRecallControl("clearAll")
        }
        RecallButton {
            id: dndButton
            objectName: "recall-dnd"
            x: recallControls.clearW + recallControls.spacing
            width: recallControls.dndW
            height: recallControls.height
            label: qsTr("Do not disturb")
            checkable: true
            on: root.center.doNotDisturb
            elsewhere: clearButton.hovered
            motionScale: root.motionScale
            labelSize: recallControls.labelSize
            u: recallControls.u
            onActivated: root.activateRecallControl("dnd")
        }
        onXChanged: root.regionChanged()
        onYChanged: root.regionChanged()
    }
    // "N more" (open point 26), past the far end, where the list goes on.
    RecallButton {
        id: moreButton
        objectName: "recall-more"
        visible: root.center.recallOpen && root.center.recallOlder > 0
        enabled: !pie.open
        opacity: recallViewport.opacity
        width: Math.round(90 * recallControls.u)
        height: recallControls.height
        x: recallControls.along(width, root.center.recallMoreAt.x)
        y: Math.round(root.center.recallMoreAt.y - height / 2)
        plain: true
        label: qsTr("%1 more").arg(root.center.recallOlder)
        spoken: qsTr("%1 older").arg(root.center.recallOlder)
        motionScale: root.motionScale
        labelSize: recallControls.labelSize
        u: recallControls.u
        onActivated: root.activateRecallControl("more")
    }
    /// Tests: a button's states, "aimed pressed on 1.00 1.00 0.00" (the
    /// words that hold; then how far the aim, the press and the turn are).
    function recallButtonState(name) {
        const b = { "recall-clearAll": clearButton, "recall-dnd": dndButton, "recall-more": moreButton }[name]
        if (!b || !b.visible)
            return ""
        return (b.aimed ? "aimed " : "") + (b.pressed ? "pressed " : "") + (b.on ? "on " : "") + (b.dimmed ? "dimmed " : "")
            + (b.activeFocus ? "focused " : "") + b.aim.toFixed(2) + " " + b.press.toFixed(2) + " " + b.turn.toFixed(2)
    }

    /// Tests: each row as it is drawn now, the open list's or the beads'
    /// (those hidden, behind a fullscreen app, left out):
    /// "id:y:opacity:the text's opacity:how full the arc is", y being the bead's center.
    function rowsDrawn() {
        const out = []
        const rep = center.recallOpen ? recallRepeater : beadRepeater
        for (let i = 0; i < rep.count; ++i) {
            const it = rep.itemAt(i)
            if (it && it.visible)
                out.push(it.nid + ":" + Math.round(it.mapToItem(root, 0, 0).y) + ":" + it.opacity.toFixed(2) + ":" + it.textShown.toFixed(2) + ":" + it.arcShown.toFixed(3))
        }
        return out.join(" ")
    }

    /// Tests: each transfer's glass: "upload|download level moving|still|flat
    /// phase shader|plain percentage", one per bead that can be seen.
    function glassStates() {
        const out = []
        for (const rep of [beadRepeater, recallRepeater]) {
            for (let i = 0; i < rep.count; ++i) {
                const g = rep.itemAt(i)?.glass
                if (g && g.visible)
                    out.push([g.upload ? "upload" : "download", g.level.toFixed(2), g.moving && root.surfaceShown ? "moving" : g.amplitude > 0 ? "still" : "flat",
                              g.phase.toFixed(3), g.usable ? "shader" : "plain", rep.itemAt(i).timeShown].join(" "))
            }
        }
        return out.join(";")
    }

    // The pie sits above the pills (its fan rests on the pill's top edge).
    PieView {
        id: pieView
        anchors.fill: parent
        controller: pie
        look: ActiveTheme.look
        motionScale: root.motionScale
        z: 5
    }

    // A slice being pulled past the rim, over the pie.
    ControlLayer {
        anchors.fill: parent
        host: controls
        motionScale: root.motionScale
        z: 5.5
    }

    // While a pie is open, tick-tock-input's PieInputArea takes every input
    // over the whole surface (pointer, touch, pen, keys, the wheel, a
    // controller) through the matrix rows and drives the pie (rule 1.11).
    // A press-and-hold stroke that opened the pie from a pill stays with
    // that pill until it is released, which forwards it (BeadPill.qml).
    PieInputArea {
        id: pieInput
        objectName: "pieInput"
        anchors.fill: parent
        z: 6
        enabled: pie.open
        visible: pie.open
        controller: controls
    }
    // During such a stroke another finger must not choose from the pie.
    MultiPointTouchArea {
        id: strokeGuard
        anchors.fill: parent
        z: 7
        mouseEnabled: false
        enabled: visible
        visible: pie.open && root.stroke !== null
    }
    Fingers {
        id: fingers
        onSeveralChanged: if (!several && root.stroke && !root.stroke.holding) root.stroke = null
    }
    // Over everything and before it, as Fingers, and takes nothing. An item of
    // its own: a third handler on that one would follow a third finger.
    Item {
        anchors.fill: parent
        z: 10001
        PointHandler {
            id: touching
            acceptedDevices: PointerDevice.TouchScreen
        }
    }
    // The keys follow what is open: the pie, else an open reply field keeps
    // its own, else recall's list, else the layer.
    readonly property bool pieShown: pie.open
    onPieShownChanged: {
        if (pieShown)
            pieInput.forceActiveFocus()
        else if (replyingTo > 0)
            return
        else if (recallShown)
            recallInput.forceActiveFocus()
        else if (pieInput.activeFocus)
            root.forceActiveFocus()
    }

    Keys.onEscapePressed: {
        if (pie.open)
            pie.back()
        else if (replyingTo > 0)
            replyingTo = 0
        else if (center.recallOpen)
            center.recallOpen = false
    }
}
