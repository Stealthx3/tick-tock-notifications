// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A file transfer's bead: glass with water in the app's color (rule 6.8, the
// motion study "A call and a download", the study "Transfer beads" of
// 2026-12-16). A download fills from below. An upload starts full and drains
// as the file leaves, its wave running the other way. The surface moves
// gently. No shine on the glass (the maintainer, 2026-12-16).
//
// The water is one shader whose only moving part is a number (water.frag).
// The layer steps that number for every glass at once, and only while one
// says it is `moving`. Without Qt Shader Tools at build time, or with the
// software renderer, the water is a flat and still circle segment.

import QtQuick
import QtQuick.Shapes

Item {
    id: glass

    /// How far the job has got, 0 to 1; below 0 it has not said.
    required property real progress
    required property bool upload
    required property color color
    /// The job runs, the bead can be seen and animations are on.
    required property bool active
    /// The wave's own time in ms, as shown.
    required property real time
    /// Reduced motion, or animations off: flat.
    required property bool flat

    readonly property real r: width / 2
    readonly property real done: Math.max(0, Math.min(1, progress))
    /// How full the glass is.
    readonly property real level: progress < 0 ? 0 : upload ? 1 - done : done
    readonly property bool usable: ModuleInfo.shaders && GraphicsInfo.api !== GraphicsInfo.Software && !failed
    property bool failed: false
    /// The wave's height, in radii: 3.5 px at a 34 px radius, at most a tenth
    /// of the radius; none when all but empty or full.
    readonly property real amplitude: !usable || flat || level <= 0.01 || level >= 0.99 ? 0 : Math.min(3.5 / 34, 0.1)
    /// It needs new frames.
    readonly property bool moving: active && visible && amplitude > 0
    // A wave passes in about 1.6 s (the study: a radian every 260 ms).
    readonly property real phase: (upload ? -1 : 1) * (time / 260) % (2 * Math.PI)

    Loader {
        anchors.fill: parent
        active: glass.level > 0
        sourceComponent: glass.usable ? water : still
    }
    Component {
        id: water
        Item {
            ShaderEffect {
                // Room for the edge's anti-aliasing.
                anchors.fill: parent
                anchors.margins: -1
                readonly property real reach: width / 2 / glass.r
                readonly property real px: 1 / (glass.r * Screen.devicePixelRatio)
                readonly property real surface: 1 - 2 * glass.level
                readonly property real amplitude: glass.amplitude
                readonly property real phase: glass.phase
                readonly property color color: glass.color
                fragmentShader: "qrc:/ticktock-notifications/shaders/water.frag.qsb"
                onStatusChanged: if (status === ShaderEffect.Error) glass.failed = true
            }
        }
    }
    Component {
        id: still
        // The circle's own segment below the level (a curve, so its edge is
        // anti-aliased; no clip).
        Item {
            // Half the angle the segment spans, seen from the middle.
            readonly property real half: Math.acos(1 - 2 * glass.level)
            id: segment
            Rectangle {
                anchors.fill: parent
                antialiasing: true
                radius: width / 2
                color: glass.color
                visible: glass.level >= 0.999
            }
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                visible: glass.level < 0.999
                ShapePath {
                    strokeWidth: -1
                    fillColor: glass.color
                    startX: glass.r + glass.r * Math.sin(segment.half)
                    startY: glass.r + glass.r * Math.cos(segment.half)
                    PathArc {
                        x: glass.r - glass.r * Math.sin(segment.half)
                        y: glass.r + glass.r * Math.cos(segment.half)
                        radiusX: glass.r
                        radiusY: glass.r
                        useLargeArc: glass.level > 0.5
                        direction: PathArc.Clockwise
                    }
                }
            }
        }
    }
}
