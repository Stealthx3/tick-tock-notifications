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
    /// The amber of the arcs and the switched-on Do not disturb button.
    /// PLACEHOLDER until tick-tock-themes has the token (NT-21).
    readonly property color amber: "#f2a516"
    /// Which pie is open: "", "notification" or "history".
    property string openPie: ""
    /// The notification whose pie is open (its arc waits, rule 6.2).
    property int pieFor: 0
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
    /// Where it takes the pointer, and what of it is drawn (tests).
    function expandedRect() { return expandedPill ? expandedPill.hitRect : Qt.rect(0, 0, 0, 0) }
    function expandedShown() { return expandedPill ? expandedPill.shownPillRect() : Qt.rect(0, 0, 0, 0) }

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
            if (!root.center.silent(id))
                sounds.play("notificationArrive")
            // Every arrival is announced, a bead's later ones too (NT-16).
            const n = root.center.notification(id)
            if (n && n.title !== undefined)
                root.Accessible.announce((n.appName || n.app) + ": " + n.title, Accessible.Polite)
        }
        function onFolded(id) { if (!root.center.silent(id)) sounds.play("notificationFold") }
    }

    /// The last sound played, or that would have played (tests): "event
    /// audible|muted|silent".
    property string lastSound: ""
    FeedbackSounds {
        id: sounds
        theme: ActiveTheme.theme
        // Do not disturb mutes them (rule 1.18). The volume and per-sound
        // levels are the shared [Sound] settings, which FeedbackSounds reads.
        muted: root.center.doNotDisturb
        onPlayed: (event, url, volume, audible) => root.lastSound = event + " " + (audible ? "audible" : "muted")
    }

    /// The rectangles that take the pointer when not `fullInput`.
    function hitRects() {
        const out = []
        for (const rep of [beadRepeater, recallRepeater]) {
            for (let i = 0; i < rep.count; ++i) {
                const it = rep.itemAt(i)
                if (it && it.visible && it.opacity > 0 && !it.docking)
                    out.push(it.hitRect)
            }
        }
        return out
    }

    // ---- The pies ---------------------------------------------------------------
    // zoomKey: the pie's remembered zoom, an accessibility setting kept per
    // pie (tick-tock-pie-engine docs/zoom.md). Empty: the menu root's id.
    function summonFan(json, x, y, spanStart, held, zoomKey) {
        if (typeof pie.summonFanJson === "function")
            return pie.summonFanJson(json, x, y, PieController.EdgeFan, spanStart, false, -1,
                                     PieController.NodeChain, false, held, zoomKey || "")
        // FALLBACK for an engine without the anchored fan: a pie at the point.
        return pie.summonJson(json, x, y, PieController.NodeChain, false, held, zoomKey || "")
    }

    /// Rule 6.5: a fan on the top edge of the notification's pill, its hub
    /// naming the sender; the arc waits while it is open. Where pills grow
    /// down (the top edge), on the bottom edge, facing down.
    function openNotificationPie(id, item, held) {
        if (pie.open)
            pie.dismiss()
        const at = item.pieAnchor()
        pieFor = id
        openPie = "notification"
        center.hold(id, true)
        if (!summonFan(center.notificationMenu(id), at.x, at.y, center.pillGrowth > 0 ? 90 : 270, held, "notification")) {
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
            visible: !root.center.recallOpen || docking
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
        else if (recallInput.activeFocus)
            root.forceActiveFocus()
    }

    // The rows show inside the band and are cut off at its edges (the cut
    // row is faded). The inner item keeps the rows in surface coordinates.
    Item {
        id: recallViewport
        objectName: "recallViewport"
        visible: root.center.recallOpen
        // Under the history pie, faded back: the pie is read over it (NT-26).
        opacity: root.openPie === "history" ? 0.25 : 1
        // An expanded row is not cut at the band's edge and lies over Clear
        // all and Do not disturb.
        readonly property bool lifted: root.raisedPills.some(p => p.inRecall)
        clip: !lifted
        z: lifted ? 3 : 0
        x: root.center.recallBand.x
        y: root.center.recallBand.y
        width: Math.min(root.width, root.center.recallBand.width)
        height: root.center.recallBand.height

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

    // Clear all and Do not disturb. GUESS: at the far end of the list, past
    // the oldest (the case study puts them "beneath" the list; no plate
    // places them for every edge).
    // Fixed positions, not a Row: positioners lay out only when a frame is drawn.
    // The recall list's buttons (a click, or the accessibility press).
    function activateRecallControl(id) {
        if (id === "more") {
            // The next page of older rows.
            center.scrollRecall(Math.max(1, center.recallFit - 1))
        } else if (id === "clearAll") {
            center.clearAll()
            center.recallOpen = false
        } else {
            center.doNotDisturb = !center.doNotDisturb
        }
    }

    Item {
        id: recallControls
        objectName: "recallControls"
        visible: root.center.recallOpen
        // Clear all, the "N more" count beside it (open point 26), Do not disturb.
        readonly property real u: root.center.uiScale
        // Each button as wide as its label needs (a translation may be
        // longer), at least the plate's width (NT-20).
        readonly property real labelSize: Math.round(Math.max(11, 15 * u / root.center.zoom) * root.center.zoom)
        TextMetrics { id: clearMetrics; text: qsTr("Clear all"); font.pixelSize: recallControls.labelSize }
        TextMetrics { id: dndMetrics; text: qsTr("Do not disturb"); font.pixelSize: recallControls.labelSize }
        readonly property real clearW: Math.max(126 * u, clearMetrics.width + 28 * u)
        readonly property real moreW: 90 * u
        readonly property real dndW: Math.max(184 * u, dndMetrics.width + 28 * u)
        readonly property real spacing: 10 * u
        width: clearW + spacing + (root.center.recallOlder > 0 ? moreW + spacing : 0) + dndW
        height: Math.round(36 * u)
        // Past the band's far edge (the center keeps it on screen).
        readonly property real slotX: root.center.recallControlsAt.x
        x: root.center.pillSide < 0 ? slotX - width + root.center.beadSize / 2 : slotX - root.center.beadSize / 2
        y: root.center.recallControlsAt.y - height / 2

        ThemePalette { id: themePalette }
        Repeater {
            model: [
                { id: "clearAll", label: qsTr("Clear all"), at: 0, w: 126 },
                { id: "more", label: "", at: 136, w: 90 },
                { id: "dnd", label: qsTr("Do not disturb"), at: 236, w: 184 }
            ]
            delegate: Rectangle {
                required property var modelData
                required property int index
                objectName: "recall-" + modelData.id
                antialiasing: true
                Accessible.role: modelData.id === "more" ? Accessible.StaticText : Accessible.Button
                Accessible.name: modelData.id === "more" ? qsTr("%1 older").arg(root.center.recallOlder) : modelData.label
                Accessible.ignored: !visible
                Accessible.checkable: modelData.id === "dnd"
                Accessible.checked: on
                Accessible.onPressAction: if (modelData.id !== "more") root.activateRecallControl(modelData.id)
                readonly property bool on: modelData.id === "dnd" && root.center.doNotDisturb
                // Beside each other (plate nt-recall) until the "N more" count
                // needs its place between them.
                x: modelData.id === "clearAll" ? 0
                    : modelData.id === "more" ? recallControls.clearW + recallControls.spacing
                    : recallControls.clearW + recallControls.spacing + (root.center.recallOlder > 0 ? recallControls.moreW + recallControls.spacing : 0)
                width: modelData.id === "clearAll" ? recallControls.clearW : modelData.id === "more" ? recallControls.moreW : recallControls.dndW
                visible: modelData.id !== "more" || root.center.recallOlder > 0
                height: recallControls.height
                radius: height / 2
                color: on ? root.amber : themePalette.button
                border.color: themePalette.mid
                Text { id: label; anchors.centerIn: parent; Accessible.ignored: true; text: parent.modelData.id === "more" ? qsTr("%1 more").arg(root.center.recallOlder) : parent.modelData.label; font.pixelSize: recallControls.labelSize; elide: Text.ElideRight; width: Math.min(implicitWidth, parent.width - 12 * recallControls.u); color: themePalette.buttonText }
                MouseArea {
                    anchors.fill: parent
                    onClicked: root.activateRecallControl(parent.modelData.id)
                }
            }
        }
        onXChanged: root.regionChanged()
        onYChanged: root.regionChanged()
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
