// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// Units and measurements: the two presets, then the five preferences they are
// a shortcut for.
//
// ---- why both halves are on the screen ----------------------------------------
//
// docs/04-architecture.md §4.10 and app/settings.h are emphatic that units in
// this app are per quantity and that there is no metric/imperial switch: people
// want °C with mph, or inHg with mm, and an app offering two bundles cannot
// express either. That is right, and on its own it produces a settings screen
// where a reader who wants Fahrenheit has to change five rows and know that
// inHg goes with miles.
//
// So both. The presets write the five at once and the five rows underneath are
// still the truth - change one and the preset reads "custom", which is a state
// the radio draws by filling neither dot. Nothing here can express a preference
// the per-quantity model cannot hold, and nothing is unreachable.
//
// ---- the lists are Units', not this file's ------------------------------------
//
// `Units.systemChoices()` and `Units.choicesFor()` both come from C++, and both
// exist so that what a reader can pick and what the program can convert are one
// list. A hardcoded °F here would be a unit this screen offers and nothing
// downstream understands.
//
// `Bound` because the preset rows are a Repeater delegate whose radio dot reads
// the delegate's own model role from inside a Component - a scope of its own,
// where an unqualified lookup is what stops qmlcachegen compiling the binding
// ahead of time.
pragma ComponentBehavior: Bound

import QtQuick

PrefGroup {
    id: root

    title: qsTr("Units & measurements")

    // A dot rather than a check: a radio in a group of two mutually exclusive
    // options, which is what this is, and a check mark would say the two could
    // both be on. Drawn with two Rectangles instead of a Shape because it is a
    // circle inside a circle - a Shape here would be a scene-graph node and an
    // offscreen pass to draw eleven pixels.
    component RadioDot: Item {
        id: dot

        property bool selected: false

        // Implicit as well as actual, because PrefRow measures the slot's item
        // by its implicit size - a Loader whose item states only `width` reports
        // zero, and the title then starts underneath the dot.
        implicitWidth: 18
        implicitHeight: 18
        width: implicitWidth
        height: implicitHeight

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: dot.selected ? Theme.accent.fill : "transparent"
            border.width: dot.selected ? 0 : 1
            border.color: Theme.line.control

            Behavior on color {
                ColorAnimation { duration: Theme.motion.tint; easing.type: Easing.OutCubic }
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: 7
            height: 7
            radius: width / 2
            visible: dot.selected
            color: Theme.accent.ink
        }
    }

    // ---- the two presets ----------------------------------------------------
    Repeater {
        model: Units.systemChoices()

        delegate: PrefRow {
            id: preset
            required property var modelData

            title: preset.modelData.label
            subtitle: preset.modelData.blurb
            leading: RadioDot { selected: Units.system === preset.modelData.id }
            onActivated: Units.applySystem(preset.modelData.id)
        }
    }

    // ---- the five, individually ---------------------------------------------
    //
    // Every choice is on the row. The value on its own looked like a label, and
    // nothing said a tap would change it or what it would change to.
    component UnitRow: PrefRow {
        id: unitRow

        required property int quantity
        property string current
        signal picked(string id)

        interactive: false
        control: PrefSegment {
            label: unitRow.title
            options: Units.choicesFor(unitRow.quantity)
            currentId: unitRow.current
            onSelected: function (id) { unitRow.picked(id) }
        }
    }

    UnitRow {
        title: qsTr("Temperature")
        quantity: Units.Temperature
        current: Settings.temperatureUnit
        onPicked: function (id) { Settings.temperatureUnit = id }
    }

    UnitRow {
        title: qsTr("Wind")
        quantity: Units.Wind
        current: Settings.windUnit
        onPicked: function (id) { Settings.windUnit = id }
    }

    UnitRow {
        title: qsTr("Pressure")
        quantity: Units.Pressure
        current: Settings.pressureUnit
        onPicked: function (id) { Settings.pressureUnit = id }
    }

    UnitRow {
        title: qsTr("Precipitation")
        quantity: Units.Precipitation
        current: Settings.precipitationUnit
        onPicked: function (id) { Settings.precipitationUnit = id }
    }

    UnitRow {
        title: qsTr("Visibility")
        quantity: Units.Visibility
        current: Settings.visibilityUnit
        onPicked: function (id) { Settings.visibilityUnit = id }
    }
}
