// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A button of the recall list: Clear all, Do not disturb (rule 6.6) and the
// "N more" count. Its states are the shell's own (maintainer, 2026-12-16:
// "give them highlight, and click/tap animations"), in the theme's timings:
// - aimed (a pointer or a pen over it, or the keyboard on it): it fills with
//   the accent and its edge thickens (aimFill, aimDrain), as the controls'
//   Back and More (tick-tock-controls ControlBack);
// - pressed (mouse, touch, pen, Enter, Space): it dips and flashes
//   (selectFlash). It acts as it is let go; sliding off first cancels;
// - on: filled, as a flip slice, and it turns over like one when that
//   changes (`flip`, rule 2.12), whoever changed it. Aimed, only its edge
//   and size change then, as a flip slice is only outlined.
// With motionScale 0 (reduced motion) only the colors change.
//
// PLACEHOLDER look: tick-tock-themes owns it.

import QtQuick
import org.ticktock.themes

Item {
    id: button

    property string label
    /// What a screen reader says, where it is not the label.
    property string spoken: label
    property bool checkable: false
    property bool on: false
    /// The "N more" count: read as text, never focused.
    property bool plain: false
    /// Nothing to do now: drawn dimmed, and it takes nothing.
    property bool dimmed: false
    property real motionScale: 1
    property real labelSize: 15
    /// What its lengths are multiplied by (the layer's uiScale).
    property real u: 1
    /// Another button has the pointer: the keyboard's aim steps back.
    property bool elsewhere: false

    signal activated()

    readonly property bool hovered: hover.hovered && !slidOff
    /// Held and slid off it. Qt Quick tells no hover while an item holds the
    /// pointer, so the hover handler still says hovered; it would say so
    /// after the press too, until the pointer moves again.
    property bool slidOff: false
    readonly property bool aimed: !dimmed && enabled && (hovered || (activeFocus && !elsewhere))
    /// Held down on it, by a pointer or a key.
    readonly property bool pressed: !dimmed && enabled && (area.containsPress || keyHeld)
    /// The press stays in sight this long after a quick tap.
    property bool flashing: false
    readonly property int flashMs: Math.max(100, msOf("selectFlash", 180))

    enabled: !dimmed
    activeFocusOnTab: !plain
    Accessible.role: plain ? Accessible.StaticText : Accessible.Button
    Accessible.name: spoken
    Accessible.ignored: !visible
    Accessible.checkable: checkable
    Accessible.checked: on
    Accessible.focusable: !plain
    Accessible.onPressAction: if (!plain && !dimmed) act()

    function act() {
        flashing = true
        flashDone.restart()
        activated()
    }
    Timer { id: flashDone; interval: button.flashMs; onTriggered: button.flashing = false }

    // ---- Input. On the button's own place, which never moves or shrinks: a
    // press near its edge does not slip off as the drawing dips.
    HoverHandler {
        id: hover
        // A finger on a touch screen does not hover: it presses. Told by the
        // device, not by the pointer type: Qt's Wayland platform gives a
        // seat's mouse events with its touchpad device (pointer type Finger)
        // when the seat had a pointer as the app started, as every real
        // session has, and the mouse would never aim the button.
        acceptedDevices: PointerDevice.AllDevices & ~PointerDevice.TouchScreen
        onHoveredChanged: if (!hovered) button.slidOff = false
        onPointChanged: if (!area.pressed) button.slidOff = false // moved again
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: button.act()
        onContainsPressChanged: button.slidOff = pressed && !containsPress
    }
    // Enter and Space act as they are let go, as Enter on a pie.
    property bool keyHeld: false
    readonly property var pressKeys: [Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space, Qt.Key_Select]
    Keys.onPressed: (event) => {
        if (pressKeys.indexOf(event.key) < 0)
            return
        if (!event.isAutoRepeat)
            keyHeld = true
        event.accepted = true
    }
    Keys.onReleased: (event) => {
        if (pressKeys.indexOf(event.key) < 0)
            return
        event.accepted = true
        if (event.isAutoRepeat || !keyHeld)
            return
        keyHeld = false
        act()
    }
    onActiveFocusChanged: if (!activeFocus) keyHeld = false

    // ---- Drawing ----------------------------------------------------------------
    readonly property var tones: ActiveTheme.theme.colors
    readonly property var timing: ActiveTheme.theme.animation
    readonly property color accent: tones.accent ?? themePalette.highlight
    readonly property color flashTone: tones.flash ?? themePalette.highlight
    readonly property bool moves: motionScale > 0
    /// How well one color reads on another: 1 to 21, as WCAG counts it.
    function contrast(a, b) {
        const part = v => v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        const light = c => 0.2126 * part(c.r) + 0.7152 * part(c.g) + 0.0722 * part(c.b) + 0.05
        const x = light(a), y = light(b)
        return Math.max(x, y) / Math.min(x, y)
    }
    function msOf(token, fallback) { return (timing?.[token]?.duration ?? fallback) * motionScale }

    property real aim: aimed ? 1 : 0
    Behavior on aim {
        enabled: button.moves
        NumberAnimation { duration: button.aimed ? button.msOf("aimFill", 120) : button.msOf("aimDrain", 180); easing.type: Easing.OutCubic }
    }
    property real press: pressed || flashing ? 1 : 0
    Behavior on press {
        enabled: button.moves
        NumberAnimation { duration: button.msOf("selectFlash", 180) / 2; easing.type: Easing.OutCubic }
    }
    /// The state drawn: it changes as the card is edge on.
    property bool shownOn: false
    Component.onCompleted: shownOn = on
    /// 0 to 1 through a turn, as ThemedLook's flip slice.
    property real turn: 0
    onOnChanged: {
        if (moves && msOf("flip", 360) > 0 && visible) {
            flip.restart()
        } else {
            flip.stop()
            turn = 0
            shownOn = on
        }
    }
    SequentialAnimation {
        id: flip
        NumberAnimation { target: button; property: "turn"; from: 0; to: 0.5; duration: button.msOf("flip", 360) / 2; easing.type: Easing.InSine }
        ScriptAction { script: button.shownOn = button.on }
        NumberAnimation { target: button; property: "turn"; from: 0.5; to: 1; duration: button.msOf("flip", 360) / 2; easing.type: Easing.OutSine }
        PropertyAction { target: button; property: "turn"; value: 0 }
    }

    ThemePalette { id: themePalette }
    Rectangle {
        id: face
        objectName: button.objectName + "-face"
        anchors.fill: parent
        antialiasing: true
        radius: height / 2
        opacity: button.dimmed ? ActiveTheme.theme.shape.dimmedOpacity ?? 0.35 : 1
        // The fill: the accent's tint where it is off; on, it stays the
        // theme's lit fill, and aiming only outlines it.
        readonly property color rest: button.shownOn ? themePalette.accentFill : Qt.tint(themePalette.button, Qt.alpha(button.accent, 0.3 * button.aim))
        // Brighter than Back's flash (0.45), which has a glyph and no text: a
        // middling fill is hard to read with a light label and a dark one.
        color: Qt.tint(rest, Qt.alpha(button.flashTone, 0.7 * button.press))
        border.color: button.shownOn ? Qt.tint(themePalette.accentFill, Qt.alpha(button.flashTone, button.aim))
                                     : Qt.tint(themePalette.mid, Qt.alpha(button.accent, button.aim))
        border.width: 1 + button.aim
        // As much larger and smaller as Back is, by its height: a wide
        // button would otherwise grow into its neighbor.
        readonly property real grow: button.moves ? (0.08 * button.aim - 0.1 * button.press) * height : 0
        transform: [
            Scale {
                origin.x: face.width / 2; origin.y: face.height / 2
                xScale: 1 + face.grow / Math.max(1, face.width)
                yScale: 1 + face.grow / Math.max(1, face.height)
            },
            // About its long center line, as a card.
            Rotation {
                origin.x: face.width / 2; origin.y: face.height / 2
                axis { x: 1; y: 0; z: 0 }
                angle: button.turn < 0.5 ? button.turn * 180 : (button.turn - 1) * 180
            }
        ]
        Text {
            anchors.centerIn: parent
            Accessible.ignored: true
            text: button.label
            font.pixelSize: button.labelSize
            elide: Text.ElideRight
            width: Math.min(implicitWidth, parent.width - 12 * button.u)
            objectName: button.objectName + "-label"
            // The theme's label, or the one for its lit fills: whichever
            // reads better on the fill as it is now.
            readonly property color lit: button.tones.accentLabel ?? themePalette.highlightedText
            color: button.contrast(lit, face.color) > button.contrast(themePalette.buttonText, face.color) ? lit : themePalette.buttonText
        }
    }
}
