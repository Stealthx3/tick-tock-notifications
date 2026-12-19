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
    required property var paused // a job set to wait
    required property var upload // a job whose file leaves this computer
    required property bool docking
    required property real cx
    required property real cy
    required property var expired
    required property var hasReply
    required property var image
    /// In recall: how much of the row is cut off at the band's edge (0 to
    /// 1). A cut-off row is faded: the list goes on (open point 26).
    required property real cut
    /// Cleared: its turn to leave for the recall button (0 first), or -1.
    required property int leaving
    /// In recall: it came in while the list was open, and a newcomer pushed
    /// it by `pushed.y` pixels (NotificationCenter.recall).
    required property var fresh
    required property var pushed
    /// In recall: it has left the open list (dismissed, closed by its app,
    /// snoozed) and fades where it is while the others close its gap.
    required property var gone
    property bool inRecall: false

    readonly property var center: host.center
    readonly property real bead: center.beadSize
    readonly property real pillLen: center.pillLength
    // Expanded, the pill is 1.3 times as wide (plates nt-anatomy and
    // nt-expanded: 400 and 520).
    readonly property real fullLen: expanded ? Math.round(pillLen * 1.3) : pillLen
    readonly property real thick: center.pillThickness
    readonly property int side: center.pillSide
    readonly property real u: center.uiScale
    readonly property real gap: px(8) // bead to pill
    // A length given beside an 84 px clock, beside this one.
    function px(v) { return Math.round(v * u) }
    // A text size: its floor holds before recall's zoom.
    function textPx(v, floor) { return Math.round(Math.max(floor, v * u / center.zoom) * center.zoom) }
    // The plate's text sizes; readable beside the smallest clock (GUESS).
    readonly property int titleSize: textPx(20, 12)
    readonly property int bodySize: textPx(17, 11)
    readonly property int smallSize: textPx(15, 10)
    readonly property int grow: center.pillGrowth // +1 down, -1 up
    readonly property real ms: inRecall ? host.recallScale : host.notificationScale
    readonly property bool isCall: kind === "call"
    /// A call's buttons in the pill: the app's first two actions.
    readonly property int callButtons: isCall ? Math.min(2, quick.filter(q => q.key !== "reply").length) : 0
    readonly property bool hovered: hover.hovered
    readonly property bool replying: host.replyingTo === nid && nid > 0
    readonly property bool expanded: (hovered || replying || host.pieFor === nid) && !docking && !landing && leaving < 0
    property bool landing: false
    readonly property var quick: center.quickReplies(nid)

    // Arriving: the bead and pill slide in beside The Timepiece with a full arc
    // (plate nt-lifecycle). Coming back in recall: out of the recall button to
    // its place (shell settings list, "Recall list"). GUESS: 140 ms and 160 ms
    // authored, shown at half speed; no study times either.
    property real entered: 1
    property real fromX: 0
    property real fromY: 0
    NumberAnimation { id: entrance; target: bp; property: "entered"; from: 0; to: 1; easing.type: Easing.OutCubic }
    function enter() {
        if (ms <= 0 || docking)
            return
        if (inRecall) {
            if (host.recallShown && !fresh) {
                if (center.pushingNow() && pushed && pushed.x === center.pushSerial())
                    slideIn(pushed.y) // from past an edge
                return // scrolled into view, not coming back
            }
        }
        if (inRecall && !host.recallShown) {
            fromX = center.dockPoint.x - cx
            fromY = center.dockPoint.y - cy
        } else {
            fromX = 0
            fromY = -grow * px(24)
        }
        entrance.duration = (inRecall && !host.recallShown ? 320 : 280) * ms
        entrance.restart()
    }
    // A newcomer in the open list: the rows it pushes slide to their new
    // places, over whatever the scroll does meanwhile, and with the row it
    // enters as a pill does (motion study "A notification arrives while
    // the list is open", approved 2026-12-16: 280 ms shown). Another one on the
    // way: from where the row is drawn now. A row dismissed from the open
    // list: the others close its gap the same way (maintainer, 2026-12-17).
    property real slid: 0 // px still to go
    NumberAnimation { id: slide; target: bp; property: "slid"; to: 0; duration: bp.center.recallSlideMs; easing.type: Easing.OutCubic }
    function slideIn(by) {
        slide.stop()
        slid -= by
        slide.start()
    }
    // Only for a row that is there already: while one is made, its first
    // value counts as a change too, and it may be an old push.
    property bool made: false
    onPushedChanged: if (made && inRecall && pushed && pushed.y !== 0 && center.recallSlideMs > 0) slideIn(pushed.y)

    // Replaced by its app: the new words come up from a quarter (motion study
    // "A notification changes its text", approved 2026-12-16: 180 ms shown),
    // while the arc fills from where it was. At most once a second, so one
    // that changes all the time stays calm to read.
    property real textShown: 1
    property real lastRewrite: 0
    property real arcWas: 1
    readonly property real arcShown: arc.f + (arcWas - arc.f) * (1 - textShown) / 0.75
    NumberAnimation { id: rewrite; target: bp; property: "textShown"; from: 0.25; to: 1; duration: 180 * bp.ms; easing.type: Easing.OutQuad }
    Connections {
        target: bp.center
        function onRewritten(key, arc) {
            const now = Date.now()
            if (key !== bp.key || bp.ms <= 0 || Math.abs(now - bp.lastRewrite) < 1000)
                return
            bp.lastRewrite = now
            bp.arcWas = arc
            rewrite.restart()
        }
    }
    // Cleared with the whole list (NotificationLayer.clearRecall): after the
    // button's press and its turn, it folds into its bead on the way to the
    // recall button and is gone as it gets there. All of them go by the
    // layer's one clock: pauses of their own would end together where frames
    // come late. Reduced motion: gone at once, only the button's press shows.
    readonly property real leaveU: leaving < 0 ? 0 : ms <= 0 ? 1
        : Math.max(0, Math.min(1, (host.leaveTime - host.leavePause - leaving * host.leaveStagger) / host.leaveMs))
    readonly property bool going: leaveU > 0
    readonly property real departed: leaveU < 0.5 ? 4 * Math.pow(leaveU, 3) : 1 - Math.pow(2 - 2 * leaveU, 3) / 2
    transform: Translate {
        x: bp.fromX * (1 - bp.entered) + (bp.center.dockPoint.x - bp.cx) * bp.departed
        y: bp.slid + bp.fromY * (1 - bp.entered) + (bp.center.dockPoint.y - bp.cy) * bp.departed
    }

    // Where it stands: its slot, or the recall button once it lands.
    // Whole pixels, so 1 px rims stay crisp (NT-18).
    x: Math.round(landing ? center.dockPoint.x : cx)
    y: Math.round(landing ? center.dockPoint.y : cy)
    // Expanded, and until the expansion has fully receded, it lies over
    // everything else here and keeps the pointer (maintainer, 2026-12-04).
    readonly property bool raised: expanded || pill.height > thick + 0.5 || pill.width > pillLen + 0.5
    // Leaving, the older rows pass behind the newer ones.
    // Fading where it was, below the rows that slide into its place, so they
    // stay readable on their way.
    z: gone === true ? 0.5 : expanded ? 3 : raised ? 2 : leaving >= 0 ? leaving / 1000 : 1
    onRaisedChanged: host.setRaised(bp, raised)
    // An incoming call on screen as a bead and pill: it breaks through a
    // fullscreen app (maintainer, 2026-12-17; NotificationLayer.qml).
    readonly property bool ringing: isCall && !inRecall && !docking && !landing && leaving < 0 && gone !== true
    onRingingChanged: host.setRinging(bp, ringing)
    // Recall rows follow the scroll directly.
    // Following The Timepiece's move, in its time and easing.
    readonly property int moveMs: host.followMs > 0 ? host.followMs : 320 * bp.ms
    readonly property int moveEasing: host.followMs > 0 ? host.followEasing : Easing.InOutCubic
    Behavior on x { enabled: bp.ms > 0 && !bp.inRecall && bp.host.followMs >= 0; NumberAnimation { duration: bp.moveMs; easing.type: bp.moveEasing } }
    Behavior on y { enabled: bp.ms > 0 && !bp.inRecall && bp.host.followMs >= 0; NumberAnimation { duration: bp.moveMs; easing.type: bp.moveEasing } }
    Connections {
        target: bp.host
        function onReentered() { bp.enter() }
    }
    // PLACEHOLDER fade for a cut-off row (tick-tock-themes owns the look).
    // Docking, the bead fades on reaching the recall button (motion brief:
    // 320 ms shown), after its 320 ms way there.
    property real faded: 0
    // Left the open list: it fades out as the others slide into its place,
    // in the same time and curve (maintainer, 2026-12-17). Effects off: gone
    // at once (the center then keeps no such row).
    property real goneShown: gone === true ? 0 : 1
    Behavior on goneShown { enabled: bp.made && bp.center.recallSlideMs > 0; NumberAnimation { duration: bp.center.recallSlideMs; easing.type: Easing.OutCubic } }
    property real dim: cut >= 1 && host.recallLifted ? 0 : cut > 0.001 ? 0.45 : 1
    Behavior on dim { enabled: bp.center.recallSliding; NumberAnimation { duration: bp.center.recallSlideMs } }
    opacity: entered * (1 - faded) * dim * goneShown * Math.min(1, 4 * (1 - departed))
    SequentialAnimation {
        id: dockFade
        PauseAnimation { duration: 320 * bp.ms }
        NumberAnimation { target: bp; property: "faded"; to: 1; duration: 320 * bp.ms }
    }
    onLandingChanged: {
        if (!landing)
            return
        if (ms > 0)
            dockFade.start()
        else
            faded = 1
    }

    // The fold, then the dock (GUESS timings, notificationcenter.cpp).
    onDockingChanged: if (docking) foldTimer.restart()
    Timer {
        id: foldTimer
        interval: Math.max(1, 320 * bp.ms)
        onTriggered: bp.landing = true
    }

    // Never past the screen's edge (maintainer, 2026-12-04): a taller or
    // wider pill than its place has room for is shifted inward, still over
    // its own row. GUESS: the margin.
    readonly property real margin: 4
    function inward(from, length, room) {
        return Math.max(margin - from, Math.min(0, room - margin - (from + length)))
    }
    readonly property real shiftX: raised ? inward(x + pill.baseX, pill.width, host.width) : 0
    // In recall the list's near edge ends the room: Clear all and Do not
    // disturb are past it, and an expanded row never covers them (maintainer,
    // 2026-12-16). A row scrolled half behind them comes out whole.
    readonly property real roomTop: inRecall && grow > 0 ? center.recallBand.y : margin
    readonly property real roomBottom: inRecall && grow < 0 ? center.recallBand.y + center.recallBand.height : host.height - margin
    readonly property real shiftY: {
        if (!raised)
            return 0
        const from = y + pill.baseY
        return Math.max(roomTop - from, Math.min(0, roomBottom - (from + pill.height)))
    }

    /// A transfer's glass (TransferGlass.qml), else null.
    readonly property alias glass: glassLoader.item
    readonly property alias timeShown: timeText.text // tests
    /// Another one's expanded pill lies over this bead.
    readonly property bool covered: host.raisedPills.some(p => p !== bp && p.z >= z && p.covers(x, y, bead / 2))
    function covers(atX, atY, half) {
        const left = x + pill.x, top = y + pill.y
        return atX - half >= left && atX + half <= left + pill.width && atY - half >= top && atY + half <= top + pill.height
    }

    /// What takes the pointer: the bead and the pill, as it is drawn now.
    readonly property rect hitRect: {
        // mapToItem alone is not watched: a bead that moves up its column
        // takes its input region along.
        bp.x, bp.y, pill.x, pill.y
        const p = pill.mapToItem(bp.host, 0, 0)
        const b = beadItem.mapToItem(bp.host, 0, 0)
        const x0 = Math.min(p.x, b.x), y0 = Math.min(p.y, b.y)
        const x1 = Math.max(p.x + pill.width, b.x + beadItem.width)
        const y1 = Math.max(p.y + pill.height, b.y + beadItem.height)
        return Qt.rect(x0, y0, x1 - x0, y1 - y0)
    }
    onHitRectChanged: host.regionChanged()

    /// The pill's part that is really drawn: cut by every clipping parent
    /// and by the screen (tests).
    function shownPillRect() {
        let r = pill.mapToItem(host, 0, 0, pill.width, pill.height)
        for (let it = pill.parent; it; it = it.parent) {
            if (!it.clip && it !== host)
                continue
            const c = it.mapToItem(host, 0, 0, it.width, it.height)
            const x0 = Math.max(r.x, c.x), y0 = Math.max(r.y, c.y)
            r = Qt.rect(x0, y0, Math.max(0, Math.min(r.x + r.width, c.x + c.width) - x0),
                        Math.max(0, Math.min(r.y + r.height, c.y + c.height) - y0))
            if (it === host)
                break
        }
        return r
    }
    // Accessibility (docs/accessibility.md): the notification is one item
    // with the app and title as its name and the text as its description; the
    // bead and the text inside are decorative. An arrival is announced
    // politely; a fold, a dock and a fade say nothing.
    Accessible.role: Accessible.StaticText
    Accessible.name: (count > 1 ? qsTr("%1, %2 new").arg(appName).arg(count) : appName) + ": " + title
    // Plain text: the body is styled text, and its tags are not read out (NT-17).
    Accessible.description: (body !== undefined && body !== null && body !== "" ? body.replace(/<[^>]*>/g, "").replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&amp;/g, "&") : text) + ". "
        + (kind === "download" && progress >= 0 ? Math.round(progress * 100) + "%" : time)
    Accessible.ignored: docking || gone === true
    Component.onCompleted: {
        enter()
        made = true
        if (ringing)
            host.setRinging(bp, true)
        host.regionChanged()
        // The arrival is announced by the layer, for every one that arrives
        // (a bead's later ones and replacements too; NT-16).
    }
    Component.onDestruction: {
        host.setRaised(bp, false)
        host.setRinging(bp, false)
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
    readonly property color amber: host.amber // one shade, the layer's (NT-21)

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
        width: pill.width + bp.bead + bp.gap
        height: Math.max(pill.y + pill.height, beadItem.y + beadItem.height) - y
        HoverHandler { id: hover; enabled: !bp.docking && bp.leaving < 0 }
    }
    // Expanded, the pill takes the pointer over its whole area: nothing
    // under it is clicked or hovered. Below the pill's own areas.
    MouseArea {
        x: pill.x
        y: pill.y
        width: pill.width
        height: pill.height
        enabled: bp.raised && bp.gone !== true
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        // Its pie from anywhere on the expanded pill, not only its first line
        // (LW-18): a right click, or a press held.
        pressAndHoldInterval: 500
        onClicked: (mouse) => {
            if (mouse.button === Qt.RightButton)
                bp.host.openNotificationPie(bp.nid, bp, false)
        }
        onPressAndHold: (mouse) => {
            if (mouse.button === Qt.LeftButton)
                bp.host.openNotificationPie(bp.nid, bp, true)
        }
    }
    MouseArea {
        // Covers the bead and the pill's first line (the quick replies and
        // the reply field take their own clicks). The first line stays on the
        // bead's row whichever way the pill grows.
        x: Math.min(pill.x, beadItem.x)
        y: -bp.thick / 2
        width: pill.width + bp.bead + bp.gap
        height: bp.thick
        enabled: !bp.docking && bp.gone !== true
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
                bp.host.controls.pointerMoved(p.x, p.y)
            }
        }
        onReleased: (mouse) => {
            if (bp.host.pie.open && mouse.button === Qt.LeftButton) {
                const p = mapToItem(bp.host, mouse.x, mouse.y)
                bp.host.controls.pointerReleased(p.x, p.y)
            }
        }
    }

    // ---- The pill ------------------------------------------------------------
    Rectangle {
        id: pill
        objectName: "pill"
        antialiasing: true
        readonly property real open: (bp.docking || bp.landing) ? 0 : 1
        width: bp.leaving >= 0 ? bp.pillLen * Math.pow(1 - bp.leaveU, 3) : bp.fullLen * open
        height: bp.expanded ? Math.max(bp.thick, Math.min(content.implicitHeight + bp.px(16), bp.roomBottom - bp.roomTop)) : bp.thick
        // On the side away from the clock (or into the screen). Expanding, it
        // grows away from the screen edge (rule 6.4; maintainer's decision
        // 2026-11-30). The first line stays on the bead's row, so nothing
        // moves under the pointer: growing down, the rest stacks below it;
        // growing up, the same rows stack above it, mirrored, and the first
        // line is the pill's last.
        readonly property real baseX: bp.side < 0 ? -bp.bead / 2 - bp.gap - width : bp.bead / 2 + bp.gap
        readonly property real baseY: bp.grow > 0 ? -bp.thick / 2 : bp.thick / 2 - height
        x: Math.round(baseX + bp.shiftX)
        y: Math.round(baseY + bp.shiftY)
        radius: bp.thick / 2
        color: themePalette.window
        border.color: themePalette.mid
        // Solid while raised: nothing under it shows through. Folding, it
        // stays drawn while its width runs down into the bead (rule 6.3,
        // NT-06), and goes only once there is nothing left of it.
        // Leaving, it fades as it gets narrower than it is tall: no sliver
        // beside the bead.
        opacity: bp.going ? Math.min(0.96, width / bp.thick) : (open > 0 || width > bp.px(2)) ? (bp.raised ? 1 : 0.96) : 0
        clip: true
        Behavior on width { enabled: bp.ms > 0 && bp.leaving < 0; NumberAnimation { duration: 320 * bp.ms; easing.type: Easing.InCubic } }
        Behavior on height { enabled: bp.ms > 0; NumberAnimation { duration: 160 * bp.ms } }

        // Laid out with anchors and explicit sizes, not positioners: those lay
        // out only when a frame is drawn, and a nested KWin with no render
        // device never draws a second one (docs/status.md, lab limitation).
        Item {
            id: content
            x: bp.side < 0 ? bp.px(28) : bp.px(20)
            // Growing up, held to the pill's bottom, so the first line stays
            // put while the pill's height animates.
            y: bp.grow > 0 ? bp.px(8) : pill.height - implicitHeight - bp.px(8)
            // The pill as drawn, so nothing sits past its rounded ends while
            // its width animates (NT-09); a call keeps room for its buttons,
            // expanded too (NT-37).
            width: Math.max(0, pill.width - bp.px(48) - (bp.callButtons > 0 ? bp.px(54 * bp.callButtons + 2) : 0))
            // Everything below (or, growing up, above) the first line.
            readonly property real restHeight: bodyText.height + preview.height + progressText.height
                + replies.height + replyField.height
            implicitHeight: firstLine.height + restHeight

            // Title, one line of text and the time.
            Item {
                id: firstLine
                y: bp.grow > 0 ? 0 : content.restHeight
                width: parent.width
                height: bp.thick - bp.px(16)
                Text {
                    id: titleText
                    opacity: bp.textShown
                    width: parent.width - (timeText.visible ? timeText.width + bp.px(8) : 0)
                    y: bp.expanded ? (parent.height - height) / 2 : Math.max(0, (parent.height - height - lineText.height) / 2)
                    Accessible.ignored: true
                    text: bp.title
                    font.bold: true
                    font.pixelSize: bp.titleSize
                    elide: Text.ElideRight
                    color: themePalette.windowText
                }
                Text {
                    id: lineText
                    opacity: bp.textShown
                    anchors.top: titleText.bottom
                    width: firstLine.width
                    Accessible.ignored: true
                    text: bp.text
                    font.pixelSize: bp.bodySize
                    // One line (plate nt-anatomy: title, one line, time; NT-35):
                    // the whole message is in the expanded pill.
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    color: themePalette.windowText
                    visible: !bp.expanded
                }
                Text {
                    id: timeText
                    anchors.right: parent.right
                    anchors.verticalCenter: titleText.verticalCenter
                    Accessible.ignored: true
                    // A download shows how far it has got where the time usually
                    // is (plate nt-variants; NT-22).
                    text: bp.kind === "download" && bp.progress >= 0 ? Math.round(bp.progress * 100) + "%"
                        : bp.expanded && bp.appName !== bp.title ? bp.appName + " · " + bp.time : bp.time
                    // A call has no time (plate nt-variants; NT-36), and a long
                    // app name never takes the title's room (NT-15).
                    visible: !bp.isCall
                    width: Math.min(implicitWidth, firstLine.width * 0.4)
                    elide: Text.ElideMiddle
                    font.pixelSize: bp.smallSize
                    font.bold: bp.kind === "reminder"
                    color: bp.kind === "reminder" ? bp.amber : themePalette.placeholderText
                }
            }

            // Expanded: the full message, a preview, up to three quick replies.
            Item {
                id: bodyText
                opacity: bp.textShown
                anchors.top: bp.grow > 0 ? firstLine.bottom : parent.top
                width: parent.width
                visible: bp.expanded
                height: visible ? (bp.count > 1 ? members.height : bodyLabel.implicitHeight) + bp.px(6) : 0
                // A group lists its members, newest first: sender, one line,
                // time; a click opens that one (plate nt-variants: "expanding
                // lists them"; NT-31). At most five, then "N more".
                Item {
                    id: members
                    objectName: "groupMembers"
                    visible: bp.count > 1
                    width: parent.width
                    readonly property real rowH: Math.round(bp.bodySize * 1.7)
                    readonly property int shown: Math.min(bp.count, 5)
                    height: visible ? shown * rowH + (bp.count > shown ? rowH : 0) : 0
                    Repeater {
                        model: members.visible ? bp.ids.slice(0, members.shown) : []
                        delegate: Item {
                            required property var modelData
                            required property int index
                            readonly property var n: bp.center.notification(modelData)
                            objectName: "groupMember"
                            y: index * members.rowH
                            width: members.width
                            height: members.rowH
                            Text {
                                id: who
                                width: Math.min(implicitWidth, parent.width * 0.35)
                                anchors.verticalCenter: parent.verticalCenter
                                Accessible.ignored: true
                                text: parent.n.title || ""
                                font.bold: true
                                font.pixelSize: bp.bodySize
                                elide: Text.ElideRight
                                color: themePalette.windowText
                            }
                            Text {
                                anchors.left: who.right
                                anchors.leftMargin: bp.px(8)
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                Accessible.ignored: true
                                text: parent.n.text || ""
                                font.pixelSize: bp.bodySize
                                elide: Text.ElideRight
                                color: themePalette.windowText
                            }
                            // Opens that notification, so a screen reader
                            // reaches it as a button: sender, then the line.
                            Accessible.role: Accessible.Button
                            Accessible.name: (n.title || "") + ": " + (n.text || "")
                            Accessible.onPressAction: bp.center.open(modelData)
                            MouseArea {
                                anchors.fill: parent
                                onClicked: bp.center.open(parent.modelData)
                            }
                        }
                    }
                    Text {
                        visible: bp.count > members.shown
                        y: members.shown * members.rowH
                        height: members.rowH
                        verticalAlignment: Text.AlignVCenter
                        Accessible.ignored: true
                        text: qsTr("%1 more").arg(bp.count - members.shown)
                        font.pixelSize: bp.smallSize
                        color: themePalette.placeholderText
                    }
                }
                Text {
                    id: bodyLabel
                    objectName: "body"
                    visible: bp.count <= 1
                    width: parent.width
                    Accessible.ignored: true
                    text: bp.body !== undefined && bp.body !== null && bp.body !== "" ? bp.body : bp.text
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    maximumLineCount: 20 // GUESS: a very long message is cut
                    elide: Text.ElideRight
                    font.pixelSize: bp.bodySize
                    color: themePalette.windowText
                    // Qt's own is #0000ff whatever the palette says: 2.2:1 here.
                    linkColor: themePalette.link
                }
            }
            Image {
                id: preview
                objectName: "preview"
                anchors.top: bodyText.bottom
                visible: bp.expanded && source != ""
                source: bp.image !== undefined && bp.image !== null ? bp.image : ""
                width: parent.width
                height: visible ? Math.min(bp.px(220), implicitHeight * width / Math.max(1, implicitWidth)) + bp.px(6) : 0
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                smooth: true
                mipmap: true
                // Decoded at the size drawn, not the source's (NT-19).
                sourceSize.width: Math.ceil(width * Screen.devicePixelRatio)
            }
            // A download's progress in words (the glass is in the bead).
            Text {
                id: progressText
                anchors.top: preview.bottom
                visible: bp.expanded && bp.kind === "download" && bp.progress >= 0
                height: visible ? implicitHeight + bp.px(6) : 0
                Accessible.ignored: true
                text: Math.round(bp.progress * 100) + " %" + (bp.running ? "" : " · done")
                font.pixelSize: bp.smallSize
                color: themePalette.placeholderText
            }
            Item {
                id: replies
                objectName: "quickReplies"
                anchors.top: progressText.bottom
                visible: bp.expanded && bp.quick.length > 0 && !bp.replying && !bp.isCall
                width: parent.width
                height: visible ? bp.px(40) : 0
                Repeater {
                    model: bp.quick
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        objectName: "quick-" + modelData.key
                        antialiasing: true
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.label
                        Accessible.onPressAction: modelData.key === "reply" ? bp.host.replyingTo = bp.nid : bp.center.invoke(bp.nid, modelData.key)
                        x: index * (width + bp.px(8))
                        width: Math.floor((replies.width - bp.px(16)) / 3)
                        height: bp.px(34)
                        radius: height / 2
                        color: index === 0 ? bp.amber : themePalette.button
                        border.color: index === 0 ? bp.amber : themePalette.mid
                        Text {
                            anchors.centerIn: parent
                            width: parent.width - bp.px(12)
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            Accessible.ignored: true
                            text: parent.modelData.label
                            font.pixelSize: bp.smallSize
                            font.bold: parent.index === 0
                            color: parent.index === 0 ? "#0e1116" : themePalette.buttonText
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
                antialiasing: true
                anchors.top: replies.bottom
                visible: bp.replying
                width: parent.width
                height: visible ? bp.px(36) : 0
                radius: height / 2
                color: themePalette.base
                border.color: themePalette.highlight
                TextInput {
                    id: replyInput
                    objectName: "replyInput"
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Reply")
                    Accessible.ignored: !visible
                    anchors.fill: parent
                    anchors.leftMargin: bp.px(14)
                    anchors.rightMargin: bp.px(14)
                    verticalAlignment: TextInput.AlignVCenter
                    font.pixelSize: bp.bodySize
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
        // the app's first two actions, in its order. An action that says what
        // it does (`role`, from the host) is drawn as that: KDE Connect's
        // phone call has only "mute", which mutes the phone's ringtone.
        Repeater {
            model: bp.isCall ? bp.quick.filter(q => q.key !== "reply").slice(0, 2) : []
            delegate: Rectangle {
                id: callButton
                required property var modelData
                required property int index
                readonly property string role: modelData.role || (index === 0 ? "answer" : "decline")
                objectName: "call-" + modelData.key
                antialiasing: true
                visible: !bp.docking
                // Round, Decline then Answer (plate nt-variants): Answer is the
                // app's first action, Decline its second.
                x: pill.width - bp.px(12) - (index + 1) * width - index * bp.px(10)
                // On the first line, wherever the pill grew.
                y: (bp.grow > 0 ? 0 : pill.height - bp.thick) + (bp.thick - height) / 2
                width: bp.px(44); height: width; radius: width / 2
                // PLACEHOLDER: the plate's green and red. Mute has no plate
                // (nt-variants draws Answer and Decline only): a neutral grey
                // until tick-tock-themes draws it.
                color: role === "answer" ? "#2f7d57" : role === "decline" ? "#8c2f2f" : "#5a5f66"
                Accessible.role: Accessible.Button
                Accessible.name: modelData.label
                Accessible.onPressAction: bp.center.invoke(bp.nid, modelData.key)
                Text {
                    Accessible.ignored: true
                    anchors.centerIn: parent
                    visible: callButton.role !== "mute"
                    text: callButton.role === "answer" ? "\u2713" : "\u2715" // check, cross
                    color: "white"
                    font.pixelSize: bp.px(20)
                }
                // Mute: a white speaker with a cross, drawn (icon themes draw
                // theirs dark, unreadable on the button). PLACEHOLDER glyph.
                Shape {
                    id: muteGlyph
                    visible: callButton.role === "mute"
                    anchors.centerIn: parent
                    width: bp.px(22); height: width
                    preferredRendererType: Shape.CurveRenderer
                    readonly property real u: width / 22
                    ShapePath {
                        strokeColor: "transparent"
                        fillColor: "white"
                        startX: 2 * muteGlyph.u; startY: 8 * muteGlyph.u
                        PathLine { x: 6 * muteGlyph.u; y: 8 * muteGlyph.u }
                        PathLine { x: 11 * muteGlyph.u; y: 3 * muteGlyph.u }
                        PathLine { x: 11 * muteGlyph.u; y: 19 * muteGlyph.u }
                        PathLine { x: 6 * muteGlyph.u; y: 14 * muteGlyph.u }
                        PathLine { x: 2 * muteGlyph.u; y: 14 * muteGlyph.u }
                    }
                    ShapePath {
                        strokeColor: "white"
                        strokeWidth: Math.max(1.5, 2 * muteGlyph.u)
                        fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        startX: 14 * muteGlyph.u; startY: 8 * muteGlyph.u
                        PathLine { x: 20 * muteGlyph.u; y: 14 * muteGlyph.u }
                        PathMove { x: 20 * muteGlyph.u; y: 8 * muteGlyph.u }
                        PathLine { x: 14 * muteGlyph.u; y: 14 * muteGlyph.u }
                    }
                }
                MouseArea { anchors.fill: parent; onClicked: bp.center.invoke(bp.nid, parent.modelData.key) }
            }
        }
    }

    // ---- The bead -------------------------------------------------------------
    Item {
        id: beadItem
        objectName: "bead"
        Accessible.ignored: true
        width: bp.bead
        height: bp.bead
        x: -Math.round(width / 2)
        y: -Math.round(height / 2)
        scale: bp.landing ? 0.5 : 1
        Behavior on scale { enabled: bp.ms > 0; NumberAnimation { duration: 320 * bp.ms } }

        // Plate nt-recall: a dark ring (74) around the disc (60) in the app's color.
        readonly property real disc: Math.round(bp.bead * 60 / 74)
        Rectangle {
            anchors.fill: parent
            antialiasing: true
            radius: width / 2
            color: themePalette.window
            border.color: themePalette.mid
        }
        Rectangle {
            anchors.centerIn: parent
            antialiasing: true
            width: beadItem.disc
            height: width
            radius: width / 2
            color: bp.kind === "download" ? Qt.rgba(0, 0, 0, 0.25) : bp.color
        }
        // A transfer's progress is the water in its glass (rule 6.8). Its
        // surface moves only while the job runs and the bead can be seen.
        Loader {
            id: glassLoader
            anchors.centerIn: parent
            width: beadItem.disc
            height: width
            active: bp.kind === "download"
            sourceComponent: TransferGlass {
                id: glass
                objectName: "glass"
                progress: bp.progress
                upload: bp.upload === true
                color: bp.color
                flat: bp.ms <= 0
                time: bp.ms > 0 ? bp.host.waveTime / bp.ms : 0
                active: bp.running && bp.paused !== true && bp.ms > 0 && !bp.docking && !bp.landing
                    && bp.leaving < 0 && !bp.covered
                onMovingChanged: bp.host.setWaving(glass, moving)
                Component.onCompleted: if (moving) bp.host.setWaving(glass, true)
                Component.onDestruction: bp.host.setWaving(glass, false)
            }
        }
        // The app's icon (rule 6.1), full color; the letter when the icon
        // theme has none. PLACEHOLDER size: no document sets it.
        ThemeIcon {
            id: appIconItem
            objectName: "app-icon"
            anchors.centerIn: parent
            width: Math.round(beadItem.disc * 0.55)
            height: width
            name: bp.appIcon || ""
            // A line icon is white on the app's color, as the letter is: Ember's
            // own otherwise take the window text color, dark in a light scheme,
            // and any other stays the black of its file (call-start).
            color: "white"
            visible: valid
        }
        Text {
            anchors.centerIn: parent
            visible: !appIconItem.valid
            Accessible.ignored: true
            text: bp.letter
            font.pixelSize: bp.px(32)
            font.bold: true
            color: "white"
        }

        // The amber arc: it runs down clockwise, like a clock hand (rule 6.2).
        // A call's ring is full and pulses (rule 6.8). In recall, no timer.
        Shape {
            id: arc
            objectName: "arc"
            anchors.fill: parent
            // Anti-aliased curves and round caps (dashed while paused needs
            // Qt 6.11's curve renderer; older Qt draws the pause solid).
            preferredRendererType: Shape.CurveRenderer
            visible: !bp.inRecall && !bp.docking
            // Only while drawn: hidden arcs (recall rows, docking) are not
            // worked out on every tick (NT-24).
            readonly property real f: visible ? bp.center.fraction(bp.nid, bp.center.clock) : 0
            ShapePath {
                strokeColor: bp.amber
                strokeWidth: Math.max(2.5, 4.5 * bp.u)
                fillColor: "transparent"
                // Paused (hovered or its pie open): dashed (plate nt-expanded).
                strokeStyle: bp.expanded ? ShapePath.DashLine : ShapePath.SolidLine
                dashPattern: [0.8, 2]
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: arc.width / 2
                    centerY: arc.height / 2
                    radiusX: (arc.width + beadItem.disc) / 4
                    radiusY: radiusX
                    startAngle: -90 + 360 * (1 - bp.arcShown)
                    sweepAngle: 360 * bp.arcShown
                }
            }
        }
        Rectangle {
            id: pulse
            antialiasing: true
            visible: bp.isCall && !bp.docking && bp.ms > 0
            anchors.centerIn: parent
            width: parent.width
            height: width
            radius: width / 2
            color: "transparent"
            border.color: bp.amber
            border.width: Math.max(2, bp.px(3))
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
            antialiasing: true
            visible: bp.count > 1
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: -bp.px(2)
            width: bp.px(28); height: width; radius: width / 2
            color: bp.amber
            Text { Accessible.ignored: true; anchors.centerIn: parent; text: bp.count; font.pixelSize: bp.smallSize; font.bold: true; color: "black" }
        }
    }

    /// The point where its pie's fan sits (rule 6.5): the pill's top edge,
    /// or its bottom edge when the pill grows down from the top screen edge,
    /// so the fan faces away from the edge too.
    function pieAnchor() {
        return pill.mapToItem(host, pill.width / 2, grow > 0 ? pill.height : 0)
    }
}
