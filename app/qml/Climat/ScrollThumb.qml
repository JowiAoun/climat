// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// Where a scrolling view is, and a handle to move it by.
//
//   ScrollThumb { view: scroll }
//
// Drawn rather than imported: the app runs on QtQuick and QtQuick.Shapes alone,
// so there is no ScrollBar to reach for. It never fades out. On a page this
// tall it is the only sign that there is more below, so there is no moment it
// is right to hide.
//
// The size and the position are bound straight through and never eased. A
// readout that trails the page is a readout that is wrong.
import QtQuick

Item {
    id: root

    required property Flickable view

    readonly property real range: Math.max(0, view.contentHeight - view.height)

    // Four pixels to look at, and sixteen to get hold of.
    width: 16
    visible: range > 0

    function moveTo(y) {
        var free = height - thumb.height
        view.contentY = free <= 0 ? 0 : Math.max(0, Math.min(1, y / free)) * range
    }

    Rectangle {
        width: 4
        radius: 2
        height: parent.height
        anchors.right: parent.right
        color: Theme.line.gridWeak
    }

    Rectangle {
        id: thumb
        width: 4
        radius: 2
        anchors.right: parent.right
        height: Math.min(root.height,
                         Math.max(28, root.height * root.view.height
                                      / Math.max(1, root.view.contentHeight)))
        y: (root.height - height) * (root.view.contentY / Math.max(1, root.range))
        color: root.view.moving || grip.pressed || grip.containsMouse ? Theme.ink.muted
                                                                      : Theme.line.track

        Behavior on color {
            ColorAnimation { duration: Theme.motion.tint; easing.type: Easing.OutCubic }
        }
    }

    // A press on the track goes there, and a press on the thumb keeps the
    // distance it was taken hold of at.
    MouseArea {
        id: grip
        property real held: 0

        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        onPressed: (mouse) => {
            var onThumb = mouse.y >= thumb.y && mouse.y <= thumb.y + thumb.height
            held = onThumb ? mouse.y - thumb.y : thumb.height / 2
            root.moveTo(mouse.y - held)
        }
        onPositionChanged: (mouse) => { if (pressed) root.moveTo(mouse.y - held) }
    }
}
