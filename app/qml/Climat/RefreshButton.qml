// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// Ask for the forecast again. Turns while an answer is on its way.
import QtQuick
import QtQuick.Shapes

Item {
    id: root

    property real glyphSize: 16

    implicitWidth: glyphSize
    implicitHeight: glyphSize
    width: implicitWidth
    height: implicitHeight

    Shape {
        id: glyph
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        readonly property real u: root.glyphSize / 16
        readonly property color tint: target.hovered ? Theme.ink.primary : Theme.ink.muted

        ShapePath {
            fillColor: "transparent"
            strokeColor: glyph.tint
            strokeWidth: 1.6 * glyph.u
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: 8 * glyph.u
                centerY: 8 * glyph.u
                radiusX: 5.4 * glyph.u
                radiusY: 5.4 * glyph.u
                startAngle: -40
                sweepAngle: -290
            }
        }

        ShapePath {
            fillColor: glyph.tint
            strokeColor: "transparent"
            startX: 14.6 * glyph.u
            startY: 1.9 * glyph.u
            PathLine { x: 14.6 * glyph.u; y: 7.2 * glyph.u }
            PathLine { x: 9.3 * glyph.u; y: 7.2 * glyph.u }
            PathLine { x: 14.6 * glyph.u; y: 1.9 * glyph.u }
        }

        // Held still for a reader who asked for less motion, and for a capture.
        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 900
            loops: Animation.Infinite
            running: Engine.loading && !Theme.stillness && !AppOptions.capturing
            onStopped: glyph.rotation = 0
        }
    }

    TouchTarget {
        id: target
        label: qsTr("Refresh")
        radius: 14
        onTapped: Engine.refresh()
    }
}
