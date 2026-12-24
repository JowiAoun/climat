// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// A raindrop built from rectangles rather than a Shape.
//
// Qt Quick Shapes escape ancestor clipping, and this glyph lives inside a
// horizontally scrolling Flickable - as a Shape, the droplet of the first
// off-screen bucket drew outside the card entirely. A circle plus a rotated
// square clips like everything else.
//
// The square stands on the centre of the circle, on one corner, and its side is
// the circle's radius. Two of its sides then leave the circle exactly along its
// edge, which is what makes the two one shape.
import QtQuick

Item {
    id: root

    property real glyphSize: 11
    property color fillColor: Theme.glyph.droplet

    // As wide as the height leaves room for, with the tip on top.
    readonly property real bodyRadius: glyphSize / (1 + Math.SQRT2)

    implicitWidth: bodyRadius * 2
    implicitHeight: glyphSize
    width: implicitWidth
    height: implicitHeight

    Rectangle {                       // the tip
        width: root.bodyRadius
        height: width
        x: (root.width - width) / 2
        y: root.height - root.bodyRadius * (1 + Math.SQRT1_2) - height / 2
        rotation: 45
        antialiasing: true
        color: root.fillColor
    }

    Rectangle {                       // the body
        width: root.bodyRadius * 2
        height: width
        radius: root.bodyRadius
        x: (root.width - width) / 2
        y: root.height - height
        color: root.fillColor
    }
}
