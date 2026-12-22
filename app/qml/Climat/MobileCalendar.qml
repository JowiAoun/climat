// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// The forecast laid out on a calendar, one column a weekday.
//
// Only the weeks that have a forecast in them. A forecast reaches about two
// weeks, so a whole month is mostly days nothing is known about: on the 31st it
// was thirty of them, and the one with numbers was at the bottom of the screen.
//
// A seventh of a phone is 47 px, which fits a date, a condition, a high and a
// low when they stack. The weekday goes to the head of the column, where a
// calendar has it.
//
// Today is marked with a border and an accent date, not a lighter fill. A
// raised wash inside the card's own would composite to 0.165 - the stacked
// surface §10.1 exists to prevent - and this is the case its note about
// borders allows for: nothing else will do.
pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: root

    // This month's days unless the page hands it the next month's, and the
    // month they belong to.
    property var days: Data.monthDays
    property var month: Data.month

    readonly property int  weekStart: Qt.locale().firstDayOfWeek
    readonly property real cellWidth: Math.floor(width / 7)
    readonly property real cellHeight: 100
    readonly property real headHeight: 24

    // Blank cells up to the first of the month, then the days, with the weeks
    // nobody forecast dropped.
    readonly property var cells: {
        var all = []
        for (var i = (root.month.firstWeekday - root.weekStart + 7) % 7; i > 0; --i)
            all.push(null)
        all = all.concat(root.days)

        var out = []
        for (var at = 0; at < all.length; at += 7) {
            var week = all.slice(at, at + 7)
            if (week.some(function (day) { return day !== null && day.known }))
                out = out.concat(week)
        }
        return out
    }

    implicitHeight: headHeight + Math.ceil(cells.length / 7) * cellHeight
    height: implicitHeight

    Row {
        Repeater {
            model: 7

            delegate: Text {
                required property int index

                width: root.cellWidth
                horizontalAlignment: Text.AlignHCenter
                text: Qt.locale().standaloneDayName((root.weekStart + index) % 7, Locale.ShortFormat)
                color: Theme.ink.muted
                font.pixelSize: Theme.type.axis
            }
        }
    }

    Grid {
        y: root.headHeight
        columns: 7

        Repeater {
            model: root.cells

            delegate: Item {
                id: cell
                required property var modelData

                readonly property bool isDay: modelData !== null && modelData !== undefined
                readonly property bool known: isDay && modelData.known
                readonly property bool isToday: isDay && modelData.isToday

                width: root.cellWidth
                height: root.cellHeight

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 1
                    radius: Theme.metric.controlRadius
                    color: "transparent"
                    border.width: cell.isToday ? 1 : 0
                    border.color: Theme.accent.fill
                }

                Column {
                    visible: cell.isDay
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 7
                    spacing: 3

                    Text {
                        text: cell.isDay ? String(cell.modelData.date) : ""
                        color: cell.isToday ? Theme.accent.fill
                             : cell.known   ? Theme.ink.primary : Theme.ink.dim
                        font.pixelSize: Theme.type.status
                        font.bold: cell.known
                        anchors.horizontalCenter: parent.horizontalCenter
                    }

                    WeatherGlyph {
                        visible: cell.known
                        kind: cell.known ? cell.modelData.icon : ""
                        glyphSize: 26
                        anchors.horizontalCenter: parent.horizontalCenter
                    }

                    Text {
                        visible: cell.known
                        text: cell.known ? Units.formatDisplay(Units.Temperature, cell.modelData.high) : ""
                        color: Theme.ink.primary
                        font.pixelSize: Theme.type.label
                        font.bold: true
                        anchors.horizontalCenter: parent.horizontalCenter
                    }

                    Text {
                        visible: cell.known
                        text: cell.known ? Units.formatDisplay(Units.Temperature, cell.modelData.low) : ""
                        color: Theme.ink.muted
                        font.pixelSize: Theme.type.label
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                }
            }
        }
    }
}
