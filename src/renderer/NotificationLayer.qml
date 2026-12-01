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
// loaded at run time) with the engine's placeholder look.

import QtQuick
import org.ticktock.pieengine
import org.ticktock.themes

Item {
    id: root

    required property NotificationCenter center
    /// Effects speed: 1 is the default half-speed look; 0 turns animation off.
    property real motionScale: 1
    onMotionScaleChanged: center.motionScale = motionScale
    Component.onCompleted: center.motionScale = motionScale

    readonly property alias pie: pie
    /// Which pie is open: "", "notification" or "history".
    property string openPie: ""
    /// The notification whose pie is open (its arc waits, rule 6.2).
    property int pieFor: 0
    /// The notification whose reply field is open.
    property int replyingTo: 0
    readonly property bool wantsKeyboard: pie.open || replyingTo > 0
    /// The whole surface takes the pointer: a pie is open (targets reach the
    /// screen edge, rule 1.12) or recall is open (a click elsewhere closes it).
    readonly property bool fullInput: pie.open || center.recallOpen

    /// Something that takes the pointer moved or changed size.
    signal regionChanged()
    /// A choice made in one of its pies (for the host's log and tests).
    signal activated(string pieName, var path, string actionType, var args)

    // The rows that fit: beads are capped and recall scrolls (2026-12-01).
    Binding { target: root.center; property: "screenSize"; value: Qt.size(root.width, root.height) }

    onReplyingToChanged: regionChanged()
    onFullInputChanged: regionChanged()

    Connections {
        target: root.center
        function onReplyFieldRequested(id) { root.replyingTo = id }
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
        // The wheel scrolls the older rows in: toward the far end of the
        // list is older, whichever way the list grows.
        onWheel: (wheel) => {
            const notches = Math.round(wheel.angleDelta.y / 120) || Math.sign(wheel.angleDelta.y)
            root.center.scrollRecall(root.center.pillGrowth < 0 ? notches : -notches)
        }
    }

    Repeater {
        id: recallRepeater
        model: root.center.recall
        delegate: BeadPill {
            host: root
            inRecall: true
        }
    }

    // Clear all and Do not disturb. GUESS: at the far end of the list, past
    // the oldest (the case study puts them "beneath" the list; no plate
    // places them for every edge).
    // Fixed positions, not a Row: positioners lay out only when a frame is drawn.
    Item {
        id: recallControls
        objectName: "recallControls"
        visible: root.center.recallOpen
        width: 228
        height: 26
        readonly property real slotX: root.center.recall.count > 0
            ? root.center.recall.get(root.center.recall.count - 1).cx : root.center.dockPoint.x
        readonly property real slotY: root.center.recall.count > 0
            ? root.center.recall.get(root.center.recall.count - 1).cy : root.center.dockPoint.y
        readonly property real stepY: root.center.edge === "top" || (root.center.edge !== "bottom" && root.center.clockRect.y < root.center.recallRect.y) ? 1 : -1
        x: root.center.pillSide < 0 ? slotX - width + root.center.beadSize / 2 : slotX - root.center.beadSize / 2
        y: slotY + stepY * (root.center.pillThickness + 8) - height / 2

        ThemePalette { id: themePalette }
        Repeater {
            model: [
                { id: "clearAll", label: "Clear all" },
                { id: "dnd", label: "Do not disturb" }
            ]
            delegate: Rectangle {
                required property var modelData
                required property int index
                objectName: "recall-" + modelData.id
                readonly property bool on: modelData.id === "dnd" && root.center.doNotDisturb
                x: index * 98
                width: index === 0 ? 90 : 130
                height: 26
                radius: 13
                color: on ? "#f2a516" : themePalette.button // PLACEHOLDER
                border.color: themePalette.mid
                Text { id: label; anchors.centerIn: parent; text: parent.modelData.label; font.pixelSize: 11; color: themePalette.buttonText }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        if (parent.modelData.id === "clearAll") {
                            root.center.clearAll()
                            root.center.recallOpen = false
                        } else {
                            root.center.doNotDisturb = !root.center.doNotDisturb
                        }
                    }
                }
            }
        }
        onXChanged: root.regionChanged()
        onYChanged: root.regionChanged()
    }

    // The pie sits above the pills (its fan rests on the pill's top edge).
    PieView {
        anchors.fill: parent
        controller: pie
        look: ActiveTheme.look
        motionScale: root.motionScale
        z: 5
    }

    // While a pie is open the whole surface hands the pointer to the engine.
    // PLACEHOLDER: straight into the engine's pointer intents until it is
    // routed through tick-tock-input's PieInputArea.
    MouseArea {
        anchors.fill: parent
        z: 6
        enabled: pie.open
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPositionChanged: (mouse) => pie.pointerMoved(mouse.x, mouse.y)
        onPressed: (mouse) => {
            if (mouse.button === Qt.RightButton) { pie.back(); return }
            pie.pointerPressed(mouse.x, mouse.y)
        }
        onReleased: (mouse) => { if (mouse.button === Qt.LeftButton && pie.open) pie.pointerReleased(mouse.x, mouse.y) }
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
