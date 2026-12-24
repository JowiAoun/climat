// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Preferences open over the page, so a unit changes while the page is up. Every
// word on it has to follow.
//
// A binding follows the properties it reads. It does not follow a method it
// calls, and `Metrics.byId("wind")` is a method: the chart that used it went on
// saying "km/h" beside a number that had become miles an hour.
//
// So a component is built, the units and the clock are changed under it, and its
// words are compared with those of one built after the change. A word that
// differs is a binding that did not hear.
//
// tst_livesettings.qml gives this the gallery's catalogue, and tst_livecharts.qml
// the chart and the list of every metric. Two files, so they run side by side.
import QtQuick
import QtTest
import Climat

TestCase {
    id: testCase
    when: windowShown

    // Something that is not visible has no visible words.
    visible: true
    width: 1340
    height: 900

    Item {
        id: stage
        anchors.fill: parent
    }

    function choose(system, clock) {
        Units.applySystem(system)
        Settings.clockFormat = clock
    }

    function init()    { choose("metric", "12h") }
    function cleanup() { choose("metric", "12h") }

    // What to build: a tag, a type in the Climat module, the size of the stage it
    // stands on, and the properties of each variant.
    property var rows: []

    function test_everyWordFollowsASetting_data() { return testCase.rows }

    // Bindings run at once. A list builds its delegates a frame later.
    function settle() {
        wait(0)
        waitForPolish(stage.Window.window)
    }

    function build(row, props) {
        var component = Qt.createComponent("Climat", row.type)
        verify(component.status === Component.Ready, component.errorString())
        var instance = component.createObject(stage, props)
        verify(instance !== null, "createObject returned null for " + row.type)
        if (row.stage.w > 0)
            instance.width = row.stage.w
        if (row.stage.h > 0)
            instance.height = row.stage.h
        settle()
        return instance
    }

    // Everything the item says, in no order: a view builds its delegates in
    // whichever order it needs them.
    function words(item, found) {
        if (!item.visible)
            return found
        if (typeof item.text === "string" && item.text !== "" && item.font !== undefined)
            found.push(item.text)
        for (var i = 0; i < item.children.length; ++i)
            words(item.children[i], found)
        return found
    }

    function without(all, some) {
        var rest = some.slice()
        return all.filter(function(word) {
            var at = rest.indexOf(word)
            if (at < 0)
                return true
            rest.splice(at, 1)
            return false
        })
    }

    function test_everyWordFollowsASetting(row) {
        row.variants.forEach(function(props) {
            var open = build(row, props)
            choose("imperial", "24h")
            settle()
            var after = words(open, [])
            open.destroy()

            var fresh = build(row, props)
            var expected = words(fresh, [])
            fresh.destroy()
            choose("metric", "12h")
            settle()

            compare(without(after, expected).join(" | "), without(expected, after).join(" | "),
                    row.type + " " + JSON.stringify(props) + " was open when the units changed. "
                    + "Its words, and those of one opened after")
        })
    }
}
