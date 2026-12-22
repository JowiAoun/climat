// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// What both shells show when there is no forecast to draw.
//
// Three different reasons, and each one has its own way out: no place chosen
// yet, a forecast on its way, and a forecast that did not come. The page used to
// draw all of its cards empty instead, which looks the same as broken.
import QtQuick

Item {
    id: root

    signal pickerRequested()

    readonly property bool failed: Engine.hasPlace && !Engine.loading && Engine.problem !== ""

    implicitHeight: words.height

    // Switching between saved places passes through here for as long as the cache
    // takes to answer. The words wait a moment so that is not a flash of them.
    property bool settled: false
    onVisibleChanged: settled = false
    Timer {
        interval: 300
        running: root.visible && !root.settled
        onTriggered: root.settled = true
    }

    component ActionButton: Rectangle {
        id: button

        property string text
        property bool   primary: true

        signal activated()

        width: buttonText.implicitWidth + 40
        height: Theme.metric.hitMin
        radius: height / 2
        color: primary ? Theme.accent.fill
                       : target.hovered ? Theme.surface.raised : Theme.surface.base
        border.width: primary ? 0 : 1
        border.color: Theme.line.control

        Text {
            id: buttonText
            anchors.centerIn: parent
            text: button.text
            color: button.primary ? Theme.accent.ink : Theme.ink.primary
            font.pixelSize: Theme.type.status
            font.bold: button.primary
        }

        TouchTarget {
            id: target
            label: button.text
            radius: button.radius
            onTapped: button.activated()
        }
    }

    Column {
        id: words
        anchors.centerIn: parent
        width: Math.min(parent.width - 40, 380)
        spacing: 12
        opacity: root.settled || !Engine.hasPlace ? 1 : 0

        WeatherGlyph {
            kind: "partly-day"
            glyphSize: 88
            anchors.horizontalCenter: parent.horizontalCenter
        }

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: !Engine.hasPlace ? qsTr("Where would you like the weather for?")
                : root.failed ? qsTr("No forecast for %1").arg(Engine.placeLabel)
                : qsTr("Getting the forecast for %1").arg(Engine.placeLabel)
            color: Theme.ink.primary
            font.pixelSize: Theme.type.sectionTitle
            font.bold: true
        }

        Text {
            width: parent.width
            visible: text !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: !Engine.hasPlace ? qsTr("Search for a town or city, or use your location.")
                : root.failed ? Engine.problem : ""
            color: Theme.ink.muted
            font.pixelSize: Theme.type.body
        }

        Item { width: 1; height: 4 }

        ActionButton {
            visible: !Engine.hasPlace
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Choose a place")
            onActivated: root.pickerRequested()
        }

        ActionButton {
            visible: root.failed
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Try again")
            onActivated: Engine.refresh()
        }

        ActionButton {
            visible: root.failed
            primary: false
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Choose another place")
            onActivated: root.pickerRequested()
        }
    }
}
