// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// The place picker: what the location bar's chevron opens.
//
// Three things, in the order somebody reaches for them:
//
//   search        type a name, get places
//   saved         the places already kept, with the home marker on one of them
//   use my location
//
// Search is first because a picker is opened to go somewhere new. It stays put
// while the list under it scrolls, and so does the last row. The list is the
// saved places until something is typed and the answers after that, never both:
// the two together were taller than a phone and ran off the bottom of it.
//
// "Use my location" is last because it is the one row that can fail for reasons
// that are nothing to do with the weather, and an error belongs where it can be
// read.
//
// Up, Down and Enter work from the search field, so a place can be found and
// opened without leaving the keyboard.
//
// ---- it is a sheet over the page, not a screen ------------------------------
//
// Choosing a place is a detour and not a destination: you come back to the page
// you were on, looking at somewhere else. A pushed screen would make it a
// journey with a back button, and on the desktop there is nothing to push it
// onto. So it is a scrim and a panel, dismissed by the scrim, by Escape, and by
// choosing something.
//
// ---- motion -----------------------------------------------------------------
//
// The panel fades and the scrim fades with it, and nothing slides. §10.6 wants
// a component legible at rest position zero, and a list of place names sliding
// up under a search field the reader is about to type into is a list they
// cannot read and a field they cannot aim at. `Theme.motion.view` because this
// is one view arriving over another, which is the token's whole job.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes

Item {
    id: root

    // Not `visible`: the panel animates its own opacity and a hard toggle would
    // cut the fade off at both ends.
    property bool open: false

    signal dismissed()

    readonly property bool asking: field.text.trim().length >= 2
    readonly property int  rowCount: asking ? Engine.search.count : Engine.places.count

    // The row the arrow keys are on. The first answer, or the place on screen.
    property int cursor: -1

    anchors.fill: parent
    visible: opacity > 0
    opacity: open ? 1 : 0
    enabled: open

    Behavior on opacity {
        NumberAnimation { duration: Theme.motion.view; easing.type: Easing.OutCubic }
    }

    onOpenChanged: {
        if (open) {
            root.cursor = -1
            field.forceActiveFocus()
        } else {
            // Cleared on the way out rather than on the way in, so that
            // reopening does not flash the previous query for a frame before
            // emptying it.
            field.text = ""
            Engine.search.query = ""
            problem.reason = ""
        }
    }

    function step(by) {
        if (root.rowCount <= 0)
            return
        root.cursor = Math.max(0, Math.min(root.rowCount - 1, root.cursor + by))
        var top = root.cursor * root.rowHeight
        if (top < list.contentY)
            list.contentY = top
        else if (top + root.rowHeight > list.contentY + list.height)
            list.contentY = top + root.rowHeight - list.height
    }

    function choose(row) {
        if (root.asking)
            Engine.chooseSearchResult(row)
        else
            Engine.selectPlace(row)
        root.dismissed()
    }

    readonly property real rowHeight: 48

    Keys.onEscapePressed: root.dismissed()

    Connections {
        target: Engine
        function onLocationFailed(reason) { problem.reason = reason }
    }

    Connections {
        target: Engine.search
        function onCountChanged() { root.cursor = root.asking && Engine.search.count > 0 ? 0 : -1 }
    }

    // ---- the scrim ---------------------------------------------------------
    Rectangle {
        anchors.fill: parent
        color: Theme.overlay.scrim
        // An item and not a handler: two TapHandlers one over the other both fire,
        // so a tap on the panel would close the sheet as well.
        MouseArea {
            anchors.fill: parent
            onClicked: root.dismissed()
            onWheel: (wheel) => wheel.accepted = true
        }
    }

    // ---- one row, saved or found --------------------------------------------
    component PlaceRow: Item {
        id: row

        required property string label
        required property string country
        property bool   current: false
        property bool   marked: false

        // What the marks at the end of the row take off the names.
        property real endRoom: 0

        signal chosen()

        width: list.width
        height: root.rowHeight

        Rectangle {
            anchors.fill: parent
            anchors.topMargin: 1
            anchors.bottomMargin: 1
            radius: Theme.metric.controlRadius
            color: rowTarget.hovered || row.marked ? Theme.surface.raised : "transparent"
            Behavior on color {
                ColorAnimation { duration: Theme.motion.tint; easing.type: Easing.OutCubic }
            }
        }

        // The row as far as its marks. They have targets of their own, and a tap
        // on one must not open the place as well.
        Item {
            id: names
            width: parent.width - row.endRoom
            height: parent.height
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter
            x: 10
            width: names.width - 20
            spacing: 2
            Text {
                width: parent.width
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: row.label
                color: row.current ? Theme.accent.fill : Theme.ink.primary
                font.pixelSize: Theme.type.status
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                textFormat: Text.PlainText
                visible: text !== ""
                text: row.country
                color: Theme.ink.muted
                font.pixelSize: Theme.type.label
            }
        }

        TouchTarget {
            id: rowTarget
            area: names
            label: row.country === "" ? row.label : row.label + ", " + row.country
            onTapped: row.chosen()
        }
    }

    // ---- the panel ---------------------------------------------------------
    Rectangle {
        id: panel

        readonly property real most: root.height - 64 - WindowInsets.top - WindowInsets.bottom
        readonly property real around: head.height + foot.height + 28

        width: Math.min(parent.width - 32, 420)
        height: Math.min(most, around + list.contentHeight)
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        // Below the status bar on a phone that draws this window under it.
        anchors.topMargin: WindowInsets.top + Math.min(72, parent.height * 0.08)
        radius: Theme.metric.cardRadius

        // OPAQUE, which is a deliberate exception to §10.1's rule that a
        // surface is a wash over the page gradient. Every other surface in
        // Climat sits on the background; this one sits on top of the hero card
        // and the chart, and a 7% white wash over those reads as a smear rather
        // than as a panel - the place names come out interleaved with the
        // temperature behind them. A sheet is the one thing that has to hide
        // what it covers.
        color: Theme.page.bg
        border.width: 1
        border.color: Theme.line.card

        // The panel swallows taps so that hitting it does not dismiss through
        // the scrim underneath.
        MouseArea {
            anchors.fill: parent
            onWheel: (wheel) => wheel.accepted = true
        }

        // ---- search --------------------------------------------------------
        Column {
            id: head
            x: 16
            y: 14
            width: parent.width - 32
            spacing: 10

            Rectangle {
                width: parent.width
                height: Theme.metric.hitMin
                radius: Theme.metric.controlRadius
                color: Theme.surface.raised
                border.width: 1
                border.color: field.activeFocus ? Theme.line.control : Theme.line.grid

                Behavior on border.color {
                    ColorAnimation { duration: Theme.motion.tint; easing.type: Easing.OutCubic }
                }

                TextInput {
                    id: field
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    verticalAlignment: Text.AlignVCenter
                    color: Theme.ink.primary
                    font.pixelSize: Theme.type.status
                    selectByMouse: true
                    clip: true
                    activeFocusOnTab: true
                    inputMethodHints: Qt.ImhNoPredictiveText

                    Accessible.role: Accessible.EditableText
                    Accessible.name: placeholder.text

                    // The debounce is PlaceSearchModel's, not this field's -
                    // 250 ms, and it belongs there because the model is what
                    // knows a request is about to be made. Assigning on every
                    // keystroke is correct: the model decides when to send.
                    onTextChanged: Engine.search.query = text
                    onAccepted: {
                        if (root.cursor >= 0 && root.cursor < root.rowCount)
                            root.choose(root.cursor)
                        else
                            Engine.search.searchNow()
                    }
                    Keys.onDownPressed: root.step(1)
                    Keys.onUpPressed: root.step(-1)

                    Text {
                        id: placeholder
                        visible: field.text === ""
                        text: qsTr("Search for a town or city")
                        color: Theme.ink.dim
                        font.pixelSize: Theme.type.status
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }

            // What became of the search. Silence reads as a request still in
            // flight, and a failure that reads as "no such place" has the reader
            // retype a word they spelled correctly the first time.
            Text {
                width: parent.width
                visible: root.asking && Engine.search.count === 0
                text: Engine.search.searching ? qsTr("Searching")
                    : Engine.search.errorMessage !== ""
                        ? qsTr("The search could not be reached. Check your connection and try again.")
                        : qsTr("No places match “%1”.").arg(field.text.trim())
                textFormat: Text.PlainText
                color: Theme.ink.muted
                font.pixelSize: Theme.type.body
                wrapMode: Text.WordWrap
            }
        }

        // ---- the list ------------------------------------------------------
        Flickable {
            id: list
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            anchors.top: head.bottom
            anchors.topMargin: 8
            anchors.bottom: foot.top
            clip: true
            // The home marks are Shapes, which `clip` does not bound (§10.8).
            layer.enabled: contentHeight > height
            contentWidth: width
            contentHeight: rows.height
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: rows
                width: parent.width

                Repeater {
                    model: root.asking ? Engine.search : null

                    delegate: PlaceRow {
                        required property int index

                        marked: index === root.cursor
                        onChosen: root.choose(index)
                    }
                }

                Repeater {
                    model: root.asking ? null : Engine.places

                    delegate: PlaceRow {
                        id: saved
                        required property int index
                        required property bool isHome

                        current: index === Engine.places.currentIndex
                        marked: index === root.cursor
                        endRoom: marks.width
                        onChosen: root.choose(index)

                        Row {
                            id: marks
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter

                            // On every row and not only on the one that is home:
                            // a marker that appears only where it is already set
                            // is a marker nobody can use to move it.
                            Item {
                                width: Theme.metric.hitMin
                                height: Theme.metric.hitMin

                                Shape {
                                    anchors.centerIn: parent
                                    width: 14
                                    height: 14
                                    preferredRendererType: Shape.CurveRenderer
                                    ShapePath {
                                        fillColor: saved.isHome ? Theme.ink.primary
                                                                : Theme.line.control
                                        Behavior on fillColor {
                                            ColorAnimation { duration: Theme.motion.tint; easing.type: Easing.OutCubic }
                                        }
                                        strokeColor: "transparent"
                                        PathSvg {
                                            path: "M 7 2.4 L 12.8 7.6 L 11.3 7.6 L 11.3 12.4 "
                                                + "L 8.4 12.4 L 8.4 9.3 L 5.6 9.3 L 5.6 12.4 "
                                                + "L 2.7 12.4 L 2.7 7.6 L 1.2 7.6 Z"
                                        }
                                    }
                                }

                                TouchTarget {
                                    label: qsTr("Home: %1").arg(saved.label)
                                    role: Accessible.CheckBox
                                    checked: saved.isHome
                                    onTapped: Engine.toggleHome(saved.index)
                                }
                            }

                            Item {
                                width: Theme.metric.hitMin
                                height: Theme.metric.hitMin

                                Shape {
                                    anchors.centerIn: parent
                                    width: 10
                                    height: 10
                                    preferredRendererType: Shape.CurveRenderer
                                    ShapePath {
                                        fillColor: "transparent"
                                        strokeColor: remove.hovered ? Theme.ink.primary
                                                                    : Theme.ink.dim
                                        strokeWidth: 1.5
                                        capStyle: ShapePath.RoundCap
                                        PathSvg { path: "M 1 1 L 9 9 M 9 1 L 1 9" }
                                    }
                                }

                                TouchTarget {
                                    id: remove
                                    label: qsTr("Remove %1").arg(saved.label)
                                    onTapped: Engine.removePlace(saved.index)
                                }
                            }
                        }
                    }
                }
            }
        }

        ScrollThumb {
            view: list
            anchors.top: list.top
            anchors.bottom: list.bottom
            anchors.right: parent.right
            anchors.rightMargin: 3
        }

        // ---- use my location -----------------------------------------------
        //
        // Shown even where it cannot work, dimmed, with the reason under it.
        // Hiding it would leave a reader wondering whether Climat has the
        // feature at all.
        Column {
            id: foot
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            bottomPadding: 10

            Rectangle {
                width: parent.width
                height: 1
                color: Theme.line.gridWeak
            }

            Item {
                width: parent.width
                height: root.rowHeight

                Text {
                    text: qsTr("Use my location")
                    color: Engine.locationAvailable() ? Theme.ink.primary : Theme.ink.dim
                    font.pixelSize: Theme.type.status
                    anchors.verticalCenter: parent.verticalCenter
                }

                TouchTarget {
                    enabled: Engine.locationAvailable()
                    label: qsTr("Use my location")
                    onTapped: {
                        problem.reason = ""
                        Engine.useMyLocation()
                    }
                }
            }

            Text {
                id: problem
                property string reason: ""

                width: parent.width
                visible: text !== ""
                bottomPadding: 6
                text: Engine.locationAvailable()
                          ? reason
                          : qsTr("This system has no location service Climat can use.")
                color: Theme.ink.muted
                font.pixelSize: Theme.type.label
                wrapMode: Text.WordWrap
            }
        }
    }
}
