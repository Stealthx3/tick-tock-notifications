// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// One notification on screen: a round bead with the app's icon on the app's
// color, beside a pill with the title, one line of text and the time (rule
// 6.1). The amber arc around the bead runs down like a clock hand (6.2); when
// it runs out the pill folds into the bead and the bead docks on the recall
// button (6.3). Hovering expands the pill away from the screen edge (up on
// the bottom edge, down on the top edge; center.pillGrowth): the full message, a
// preview, up to three quick replies (6.4). The kinds share the shape (6.8): a
// reminder shows the event time, a download fills the bead like glass, a call
// has a full pulsing ring with Answer and Decline, and several from one app
// share a bead with a count.
//
// PLACEHOLDER LOOK (milestone M4): plain shapes in the system palette, a
// letter when the app has no icon, a color made from the app's key. The look
// belongs to tick-tock-themes; do not design here. The amber's shade is a
// placeholder too, and so is how the countdown is drawn (decision log
// "Countdown color: amber everywhere, or the app's own color" is open).
//
// The delegate sits at its bead's center (cx, cy); everything else is drawn
// around that point.

import QtQuick
import QtQuick.Shapes
import org.ticktock.themes

Item {
    id: bp

    required property var host // NotificationLayer
    required property string key
    required property int nid
    required property var ids
    required property int count
    required property int slot
    required property string appName
    required property string letter
    required property var appIcon // a freedesktop icon name, or empty
    required property string color
    required property string title
    required property string text
    required property var body
    required property string time
    required property string kind
    required property real progress
    required property bool running
    required property bool docking
    required property real cx
    required property real cy
    required property var expired
    required property var hasReply
    required property var image
    /// In recall: how much of the row is cut off at the band's edge (0 to
    /// 1). A cut-off row is faded: the list goes on (open point 26).
    required property real cut
    property bool inRecall: false

    readonly property var center: host.center
    readonly property real bead: center.beadSize
    readonly property real pillLen: center.pillLength
    readonly property real thick: center.pillThickness
    readonly property int side: center.pillSide
    readonly property int grow: center.pillGrowth // +1 down, -1 up
    readonly property real ms: inRecall ? host.recallScale : host.notificationScale
    readonly property bool isCall: kind === "call"
    readonly property bool hovered: hover.hovered
    readonly property bool replying: host.replyingTo === nid && nid > 0
    readonly property bool expanded: (hovered || replying || host.pieFor === nid) && !docking && !landing
    property bool landing: false
    readonly property var quick: center.quickReplies(nid)

    // Where it stands: its slot, or the recall button once it lands.
    x: landing ? center.dockPoint.x : cx
    y: landing ? center.dockPoint.y : cy
    z: expanded ? 3 : 1
    // Recall rows follow the scroll directly.
    Behavior on x { enabled: bp.ms > 0 && !bp.inRecall; NumberAnimation { duration: 320 * bp.ms; easing.type: Easing.InOutCubic } }
    Behavior on y { enabled: bp.ms > 0 && !bp.inRecall; NumberAnimation { duration: 320 * bp.ms; easing.type: Easing.InOutCubic } }
    // PLACEHOLDER fade for a cut-off row (tick-tock-themes owns the look).
    opacity: landing ? 0 : (cut > 0.001 ? 0.45 : 1)
    Behavior on opacity { enabled: bp.ms > 0; NumberAnimation { duration: 320 * bp.ms } }

    // The fold, then the dock (GUESS timings, notificationcenter.cpp).
    onDockingChanged: if (docking) foldTimer.restart()
    Timer {
        id: foldTimer
        interval: Math.max(1, 320 * bp.ms)
        onTriggered: bp.landing = true
    }

    /// What takes the pointer: the bead and the pill, as it is drawn now.
    readonly property rect hitRect: {
        const p = pill.mapToItem(bp.host, 0, 0)
        const b = beadItem.mapToItem(bp.host, 0, 0)
        const x0 = Math.min(p.x, b.x), y0 = Math.min(p.y, b.y)
        const x1 = Math.max(p.x + pill.width, b.x + beadItem.width)
        const y1 = Math.max(p.y + pill.height, b.y + beadItem.height)
        return Qt.rect(x0, y0, x1 - x0, y1 - y0)
    }
    onHitRectChanged: host.regionChanged()
    Component.onCompleted: host.regionChanged()
    Component.onDestruction: {
        if (heldId > 0)
            center.hold(heldId, false)
        host.regionChanged()
    }

    // Hovering or aiming holds the arc (rule 6.2).
    property int heldId: 0
    function setHeld(on) {
        if (on && heldId === 0 && !inRecall) {
            heldId = nid
            center.hold(nid, true)
        } else if (!on && heldId > 0) {
            center.hold(heldId, false)
            heldId = 0
        }
    }
    onHoveredChanged: setHeld(hovered)

    ThemePalette { id: themePalette }
    readonly property color amber: "#f2a516" // PLACEHOLDER shade

    // ---- Pointer ----------------------------------------------------------------
    // First, so the pill's own buttons (quick replies, Answer and Decline)
    // sit above it and take their clicks.
    // The delegate itself has no size: hovering is measured over the bead
    // and the pill as drawn, expanded or not. On top of everything (it takes
    // no clicks), so the buttons inside do not take the hover from it.
    Item {
        z: 10
        x: Math.min(pill.x, beadItem.x)
        y: Math.min(pill.y, beadItem.y)
        width: bp.pillLen + bp.bead
        height: Math.max(pill.y + pill.height, beadItem.y + beadItem.height) - y
        HoverHandler { id: hover; enabled: !bp.docking }
    }
    MouseArea {
        // Covers the bead and the pill's first line (the quick replies and
        // the reply field take their own clicks). The first line stays on the
        // bead's row whichever way the pill grows.
        x: Math.min(pill.x, beadItem.x)
        y: -bp.thick / 2
        width: bp.pillLen + bp.bead
        height: bp.thick
        enabled: !bp.docking
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        pressAndHoldInterval: 500 // GUESS: the press-and-hold time
        onClicked: (mouse) => {
            if (mouse.button === Qt.RightButton)
                bp.host.openNotificationPie(bp.nid, bp, false) // rule 6.5
            else if (!bp.host.pie.open)
                bp.center.open(bp.nid) // a click opens it (interpretation)
        }
        onPressAndHold: (mouse) => {
            if (mouse.button === Qt.LeftButton)
                bp.host.openNotificationPie(bp.nid, bp, true) // press and hold (rule 6.5)
        }
        onPositionChanged: (mouse) => {
            if (bp.host.pie.open) {
                const p = mapToItem(bp.host, mouse.x, mouse.y)
                bp.host.pie.pointerMoved(p.x, p.y)
            }
        }
        onReleased: (mouse) => {
            if (bp.host.pie.open && mouse.button === Qt.LeftButton) {
                const p = mapToItem(bp.host, mouse.x, mouse.y)
                bp.host.pie.pointerReleased(p.x, p.y)
            }
        }
    }

    // ---- The pill ------------------------------------------------------------
    Rectangle {
        id: pill
        objectName: "pill"
        readonly property real open: (bp.docking || bp.landing) ? 0 : 1
        width: bp.pillLen * open
        height: bp.expanded ? Math.max(bp.thick, content.implicitHeight + 12) : bp.thick
        // On the side away from the clock (or into the screen). Expanding, it
        // grows away from the screen edge (rule 6.4; maintainer's decision
        // 2026-11-30). The first line stays on the bead's row, so nothing
        // moves under the pointer: growing down, the rest stacks below it;
        // growing up, the same rows stack above it, mirrored, and the first
        // line is the pill's last.
        x: bp.side < 0 ? -bp.bead / 2 - width : bp.bead / 2
        y: bp.grow > 0 ? -bp.thick / 2 : bp.thick / 2 - height
        radius: bp.thick / 2
        color: themePalette.window
        border.color: themePalette.mid
        opacity: open > 0 ? 0.96 : 0
        clip: true
        Behavior on width { enabled: bp.ms > 0; NumberAnimation { duration: 320 * bp.ms; easing.type: Easing.InCubic } }
        Behavior on height { enabled: bp.ms > 0; NumberAnimation { duration: 160 * bp.ms } }

        // Laid out with anchors and explicit sizes, not positioners: those lay
        // out only when a frame is drawn, and a nested KWin with no render
        // device never draws a second one (docs/status.md, lab limitation).
        Item {
            id: content
            x: bp.side < 0 ? 16 : 12
            // Growing up, held to the pill's bottom, so the first line stays
            // put while the pill's height animates.
            y: bp.grow > 0 ? 4 : pill.height - implicitHeight - 4
            width: bp.pillLen - 28
            // Everything below (or, growing up, above) the first line.
            readonly property real restHeight: bodyText.height + preview.height + progressText.height
                + replies.height + replyField.height
            implicitHeight: firstLine.height + restHeight

            // Title, one line of text and the time.
            Item {
                id: firstLine
                y: bp.grow > 0 ? 0 : content.restHeight
                width: parent.width
                height: bp.thick - 8
                Text {
                    id: titleText
                    width: parent.width - timeText.width - 8
                    y: bp.expanded ? (parent.height - height) / 2 : (parent.height - height - lineText.height) / 2
                    text: bp.title
                    font.bold: true
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    color: themePalette.windowText
                }
                Text {
                    id: lineText
                    anchors.top: titleText.bottom
                    width: titleText.width
                    text: bp.text
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    color: themePalette.windowText
                    visible: !bp.expanded
                }
                Text {
                    id: timeText
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: bp.time
                    font.pixelSize: 10
                    color: themePalette.placeholderText
                }
            }

            // Expanded: the full message, a preview, up to three quick replies.
            Item {
                id: bodyText
                anchors.top: bp.grow > 0 ? firstLine.bottom : parent.top
                width: parent.width
                visible: bp.expanded
                height: visible ? bodyLabel.implicitHeight + 4 : 0
                Text {
                    id: bodyLabel
                    width: parent.width
                    text: bp.body !== undefined && bp.body !== null && bp.body !== "" ? bp.body : bp.text
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: themePalette.windowText
                }
            }
            Image {
                id: preview
                anchors.top: bodyText.bottom
                visible: bp.expanded && source != ""
                source: bp.image !== undefined && bp.image !== null ? bp.image : ""
                width: parent.width
                height: visible ? Math.min(120, implicitHeight * width / Math.max(1, implicitWidth)) + 4 : 0
                fillMode: Image.PreserveAspectFit
                asynchronous: true
            }
            // A download's progress in words (the glass is in the bead).
            Text {
                id: progressText
                anchors.top: preview.bottom
                visible: bp.expanded && bp.kind === "download" && bp.progress >= 0
                height: visible ? implicitHeight + 4 : 0
                text: Math.round(bp.progress * 100) + " %" + (bp.running ? "" : " · done")
                font.pixelSize: 10
                color: themePalette.placeholderText
            }
            Item {
                id: replies
                objectName: "quickReplies"
                anchors.top: progressText.bottom
                visible: bp.expanded && bp.quick.length > 0 && !bp.replying && !bp.isCall
                width: parent.width
                height: visible ? 26 : 0
                Repeater {
                    model: bp.quick
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        objectName: "quick-" + modelData.key
                        x: index * 90
                        width: 84
                        height: 22
                        radius: 11
                        color: themePalette.button
                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 8
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: parent.modelData.label
                            font.pixelSize: 10
                            color: themePalette.buttonText
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                if (parent.modelData.key === "reply")
                                    bp.host.replyingTo = bp.nid
                                else
                                    bp.center.invoke(bp.nid, parent.modelData.key)
                            }
                        }
                    }
                }
            }
            // Reply: KDE's inline reply, typed here.
            Rectangle {
                id: replyField
                anchors.top: replies.bottom
                visible: bp.replying
                width: parent.width
                height: visible ? 24 : 0
                radius: 12
                color: themePalette.base
                border.color: themePalette.highlight
                TextInput {
                    id: replyInput
                    objectName: "replyInput"
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: TextInput.AlignVCenter
                    font.pixelSize: 11
                    color: themePalette.text
                    focus: bp.replying
                    onVisibleChanged: if (visible) forceActiveFocus()
                    onAccepted: {
                        if (text.length > 0)
                            bp.center.reply(bp.nid, text)
                        text = ""
                        bp.host.replyingTo = 0
                    }
                    Keys.onEscapePressed: { text = ""; bp.host.replyingTo = 0 }
                }
            }
        }

        // A call: Answer and Decline in the pill (rule 6.8). Interpretation:
        // the app's first two actions, in its order.
        Repeater {
            model: bp.isCall ? bp.quick.filter(q => q.key !== "reply").slice(0, 2) : []
            delegate: Rectangle {
                required property var modelData
                required property int index
                objectName: "call-" + modelData.key
                visible: !bp.docking
                x: pill.width - 10 - (2 - index) * 64 - (1 - index) * 6
                // On the first line, wherever the pill grew.
                y: (bp.grow > 0 ? 0 : pill.height - bp.thick) + (bp.thick - 22) / 2
                width: 64; height: 22; radius: 11
                color: index === 0 ? "#3aa655" : "#d0453a" // PLACEHOLDER colors
                Text { anchors.centerIn: parent; text: parent.modelData.label; color: "white"; font.pixelSize: 10 }
                MouseArea { anchors.fill: parent; onClicked: bp.center.invoke(bp.nid, parent.modelData.key) }
            }
        }
    }

    // ---- The bead -------------------------------------------------------------
    Item {
        id: beadItem
        objectName: "bead"
        width: bp.bead
        height: bp.bead
        x: -width / 2
        y: -height / 2
        scale: bp.landing ? 0.5 : 1
        Behavior on scale { enabled: bp.ms > 0; NumberAnimation { duration: 320 * bp.ms } }

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: bp.kind === "download" ? Qt.rgba(0, 0, 0, 0.25) : bp.color
            border.color: themePalette.mid
        }
        // A download's progress fills the bead like glass filling with water,
        // in the app's color (rule 6.8, motion brief).
        Canvas {
            id: glass
            anchors.fill: parent
            visible: bp.kind === "download" && bp.progress >= 0
            property real level: bp.progress
            onLevelChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                ctx.beginPath()
                ctx.arc(width / 2, height / 2, width / 2 - 1, 0, 2 * Math.PI)
                ctx.clip()
                ctx.fillStyle = bp.color
                const h = height * Math.max(0, Math.min(1, level))
                ctx.fillRect(0, height - h, width, h)
            }
        }
        // The app's icon (rule 6.1), full color; the letter when the icon
        // theme has none. PLACEHOLDER size: no document sets it.
        ThemeIcon {
            id: appIconItem
            objectName: "app-icon"
            anchors.centerIn: parent
            width: Math.round(parent.width * 0.6)
            height: width
            name: bp.appIcon || ""
            visible: valid
        }
        Text {
            anchors.centerIn: parent
            visible: !appIconItem.valid
            text: bp.letter
            font.pixelSize: 16
            font.bold: true
            color: "white"
        }

        // The amber arc: it runs down clockwise, like a clock hand (rule 6.2).
        // A call's ring is full and pulses (rule 6.8). In recall, no timer.
        Shape {
            id: arc
            objectName: "arc"
            anchors.fill: parent
            anchors.margins: -4
            visible: !bp.inRecall && !bp.docking
            readonly property real f: bp.center.fraction(bp.nid, bp.center.clock)
            ShapePath {
                strokeColor: bp.amber
                strokeWidth: 3
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: arc.width / 2
                    centerY: arc.height / 2
                    radiusX: arc.width / 2 - 2
                    radiusY: arc.height / 2 - 2
                    startAngle: -90 + 360 * (1 - arc.f)
                    sweepAngle: 360 * arc.f
                }
            }
        }
        Rectangle {
            id: pulse
            visible: bp.isCall && !bp.docking && bp.ms > 0
            anchors.centerIn: parent
            width: parent.width + 8
            height: width
            radius: width / 2
            color: "transparent"
            border.color: bp.amber
            border.width: 2
            // GUESS: once every 500 ms authored, 1 s shown (motion guesses, notifkinds).
            SequentialAnimation on scale {
                running: pulse.visible
                loops: Animation.Infinite
                NumberAnimation { from: 1; to: 1.35; duration: 1000 * bp.ms }
            }
            SequentialAnimation on opacity {
                running: pulse.visible
                loops: Animation.Infinite
                NumberAnimation { from: 0.9; to: 0; duration: 1000 * bp.ms }
            }
        }
        // Several from one app share a bead with a count (rule 6.8).
        Rectangle {
            objectName: "count"
            visible: bp.count > 1
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: -4
            width: 16; height: 16; radius: 8
            color: bp.amber
            Text { anchors.centerIn: parent; text: bp.count; font.pixelSize: 9; font.bold: true; color: "black" }
        }
    }

    /// The point where its pie's fan sits (rule 6.5): the pill's top edge,
    /// or its bottom edge when the pill grows down from the top screen edge,
    /// so the fan faces away from the edge too.
    function pieAnchor() {
        return pill.mapToItem(host, pill.width / 2, grow > 0 ? pill.height : 0)
    }
}
