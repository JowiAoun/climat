// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The place picker, worked from the keyboard and by a finger, and the empty
// state that opens it.
import QtQuick
import QtTest
import Climat

TestCase {
    id: testCase
    name: "PlacePicker"
    when: windowShown
    // A TestCase is hidden unless told otherwise, and a control that is not on
    // screen is rightly out of the Tab order.
    visible: true
    width: 800
    height: 700

    Component { id: pickerComponent; PlacePicker { } }
    Component { id: emptyComponent; EmptyState { width: 390; height: 600 } }
    Component { id: calendarComponent; MobileCalendar { width: 334 } }
    Component { id: targetComponent; Item { width: 60; height: 44; property alias target: t; TouchTarget { id: t; label: "Go" } } }

    SignalSpy { id: spy }

    // Every TouchTarget under `item` that a reader can get at.
    function targets(item, out) {
        for (var i = 0; i < item.children.length; ++i) {
            var child = item.children[i]
            if (!child.visible)
                continue
            if (child.minSize !== undefined && child.label !== undefined && child.enabled)
                out.push(child)
            targets(child, out)
        }
        return out
    }

    function named(item, label) {
        return targets(item, []).filter(function (t) { return t.label.indexOf(label) === 0 })
    }

    function test_enterOnASavedPlaceOpensItAndCloses() {
        verify(Engine.places.count > 0)
        var picker = createTemporaryObject(pickerComponent, testCase)
        picker.open = true
        spy.target = picker
        spy.signalName = "dismissed"
        spy.clear()

        // Nothing is marked until an arrow is pressed, so Enter alone does not
        // open a place the reader never pointed at.
        compare(picker.cursor, -1)
        keyClick(Qt.Key_Return)
        compare(spy.count, 0)

        keyClick(Qt.Key_Down)
        compare(picker.cursor, 0)
        keyClick(Qt.Key_Up)
        compare(picker.cursor, 0, "the cursor stops at the top")
        keyClick(Qt.Key_Return)
        compare(spy.count, 1)
    }

    function test_escapeCloses() {
        var picker = createTemporaryObject(pickerComponent, testCase)
        picker.open = true
        spy.target = picker
        spy.signalName = "dismissed"
        spy.clear()
        keyClick(Qt.Key_Escape)
        compare(spy.count, 1)
    }

    function test_theListStaysInsideTheWindow() {
        var picker = createTemporaryObject(pickerComponent, testCase)
        picker.open = true
        for (var i = 0; i < picker.children.length; ++i)
            if (picker.children[i].most !== undefined)
                verify(picker.children[i].y + picker.children[i].height <= picker.height)
    }

    // The home mark and the remove mark sit on the row. A tap on either must
    // not open the place too.
    function test_theMarksAreNotTheRow() {
        var picker = createTemporaryObject(pickerComponent, testCase)
        picker.open = true
        tryCompare(picker, "opacity", 1)
        spy.target = picker
        spy.signalName = "dismissed"
        spy.clear()

        var home = named(picker, "Home: ")
        compare(home.length, Engine.places.count)
        compare(named(picker, "Remove ").length, Engine.places.count)

        mouseClick(home[0], home[0].width / 2, home[0].height / 2)
        compare(spy.count, 0, "the row was opened by its home mark")
        mouseClick(home[0], home[0].width / 2, home[0].height / 2)
        compare(spy.count, 0)
    }

    function test_onlyTheScrimClosesASheet_data() {
        return [{ tag: "PlacePicker" }, { tag: "PreferencesSheet" }]
    }
    function test_onlyTheScrimClosesASheet(data) {
        var component = Qt.createComponent("Climat", data.tag)
        var item = createTemporaryObject(component, testCase, { width: 800, height: 700 })
        item.open = true
        tryCompare(item, "opacity", 1)
        spy.target = item
        spy.signalName = "dismissed"
        spy.clear()

        mouseClick(item, 400, 62)
        compare(spy.count, 0, "a tap on the panel closed it")
        mouseClick(item, 20, 690)
        compare(spy.count, 1, "a tap outside should close it")
    }

    function test_theTargetAnswersTheKeyboard() {
        var item = createTemporaryObject(targetComponent, testCase)
        spy.target = item.target
        spy.signalName = "tapped"
        spy.clear()
        compare(item.target.activeFocusOnTab, true)

        mouseClick(item, 30, 22)
        compare(spy.count, 1)
        verify(!item.target.activeFocus, "a tap must not leave a focus ring behind")

        item.target.forceActiveFocus()
        keyClick(Qt.Key_Space)
        keyClick(Qt.Key_Return)
        compare(spy.count, 3)
    }

    // Every control says what it is. A name missing here is a control a screen
    // reader announces as "button".
    function test_everyControlHasAName_data() {
        return [{ tag: "desktop", type: "WeatherPage", w: 1340, h: 860 },
                { tag: "phone", type: "MobileShell", w: 390, h: 844 },
                { tag: "preferences", type: "PreferencesSheet", w: 800, h: 860 }]
    }
    function test_everyControlHasAName(data) {
        var component = Qt.createComponent("Climat", data.type)
        var item = createTemporaryObject(component, testCase, { width: data.w, height: data.h })
        verify(item !== null, component.errorString())
        if (item.open !== undefined) {
            item.open = true
            tryCompare(item, "opacity", 1)
        }
        wait(0)
        var all = targets(item, [])
        verify(all.length > 3, "only " + all.length + " targets found")
        for (var i = 0; i < all.length; ++i)
            verify(all[i].label !== "" || !all[i].activeFocusOnTab,
                   "a target in " + all[i].parent + " has no name")
    }

    function test_theCalendarKeepsOnlyWeeksWithAForecast() {
        var calendar = createTemporaryObject(calendarComponent, testCase)
        verify(calendar.cells.length > 0)
        for (var at = 0; at < calendar.cells.length; at += 7)
            verify(calendar.cells.slice(at, at + 7).some(function (day) {
                return day !== null && day.known
            }), "week " + at / 7 + " has nothing in it")

        // A day sits under its own weekday: 31 July 2026 is a Friday.
        var row = calendar.cells.findIndex(function (day) { return day !== null && day.isToday })
        compare((calendar.weekStart + row) % 7, 5)
    }

    function test_theEmptyStateBuilds() {
        var empty = createTemporaryObject(emptyComponent, testCase)
        verify(empty !== null)
        verify(empty.implicitHeight > 0)
    }
}
