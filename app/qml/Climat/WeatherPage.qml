// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// The weather page: every component the prototype has, in one scrolling column.
//
//   location bar          where this is for
//   current conditions    the headline
//   hourly                metric tabs → day strip → chart or list
//   weather details       twelve cards, one per measurable
//
// The order is the reference's, and it is an argument rather than a habit: the
// page answers "what is it doing right now", then "what will it do today", then
// "tell me about one thing in particular". Each section is a narrower question
// than the one above it.
//
// Sections are separated by space alone - no rules, no wrapper panels. A panel
// around a section would be a wash containing washes, which is the one thing
// §10.1 says never to build: the cards inside it would come out at 0.135 and
// read as a lighter patch. Contrast against the page is what defines a surface
// here, so a section that is not itself a surface has to be pure layout.
//
// ---- motion -----------------------------------------------------------------
// The shell animates one thing: the scroll thumb's colour. That is the whole
// budget, and the reason is that the page is not short of movement - it is a
// container for four sections that each already move. The tab bar tints, the day
// strip slides its selection, the chart crossfades to the list and blends its
// feels-like series, the details grid arrives as a twelve-card wave. Motion
// added at the shell level does not join that; it competes with it, and it does
// so across the reader's whole viewport rather than inside one card.
//
// So the section-by-section entrance on load is rejected, and not only because
// §10.6 forbids a component that is unreadable until its animation finishes.
// Staggering four sections in means the headline - the one thing the app was
// opened to read - is the thing being withheld, and the wave the details grid
// already runs would then be a wave inside a wave.
import QtQuick
import QtQuick.Window

Item {
    id: root

    // Forwarded so --metric / --day / --list still reach the control that owns
    // the state, now that the page is between them and Main.
    property alias metricId: tabs.currentId
    property alias listView: tabs.listView
    property alias dayIndex: dayStrip.currentIndex
    property alias feelsLike: chart.feelsLike
    property alias animated: chart.animated

    property alias contentY: scroll.contentY

    // Same name as the mobile shell's, so `--poke picker=1` reaches whichever
    // one is loaded without knowing which it is.
    property alias pickerOpen: picker.open

    // `--poke prefs=1`. The mobile shell has no property of this name and that
    // is deliberate rather than an omission - the phone shows the same
    // preferences inline on its Me tab, which `--tab me` already reaches, and a
    // property here that silently did nothing there would be worse than the
    // warning ScreenshotController prints.
    property alias prefsOpen: prefs.open

    // A real flick, not an assignment. Setting `contentY` goes through
    // QQuickFlickable::setContentY(), which calls movementEnding() - so `moving`
    // never becomes true and the scroll thumb's recolour, the only animation
    // this shell has, could not be filmed at all. Driven by `--poke flick=`.
    function flickBy(velocity) { scroll.flick(0, velocity) }
    readonly property real maxContentY: Math.max(0, scroll.contentHeight - scroll.height)

    readonly property real margin: Theme.metric.pageMargin

    // A content page, not a canvas. Past about this width the slug row's cells
    // and the grid's trailing gap grow without anything being easier to read,
    // so the column stops and centres instead.
    readonly property real maxContentWidth: 1320

    // ---- the alert banner ---------------------------------------------------
    //
    // A sibling of the Flickable, above it, and NOT the first child of the
    // column below - which is where it would naturally go and where it would be
    // wrong. The column scrolls, so a warning placed in it is a warning that
    // leaves the screen the moment the reader looks at the chart. The Flickable
    // also sets `layer.enabled: true`, and a banner inside that layer would be
    // composited with everything else the page draws.
    //
    // It takes space here rather than floating, unlike the phone's: the desktop
    // page has no full-bleed backdrop of its own to leave a strip above, and a
    // banner overlaying the location bar would cover the name of the place the
    // warning is about.
    AlertBanner {
        id: banner
        x: Math.round((root.width - width) / 2)
        width: Math.min(root.width - root.margin * 2, root.maxContentWidth)
        y: visible ? root.margin : 0
        onOpened: sheet.open = true
    }

    Flickable {
        id: scroll
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.top: banner.visible ? banner.bottom : parent.top

        // clip bounds the rectangles; the layer bounds the Shapes, which ignore
        // ancestor clipping entirely - every chart on this page draws with one,
        // and without the layer they paint straight over the sections above and
        // below as it scrolls. See docs/10-design-system.md §10.8.
        clip: true
        layer.enabled: true

        contentWidth: width
        contentHeight: column.height + root.margin * 2
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            y: root.margin
            x: Math.round((scroll.width - width) / 2)
            width: Math.min(scroll.width - root.margin * 2, root.maxContentWidth)
            spacing: Theme.metric.sectionGap

            // ---- where -----------------------------------------------------
            // The name and the card it names are one thing, so they sit closer
            // together than two sections do.
            Column {
                width: parent.width
                spacing: 14

                // The bar and the preferences gear share a row: one names the
                // place the page is about, the other opens the settings for the
                // app around it. Opposite ends of the same line, because they
                // are the two things on this page that are not weather.
                //
                // The Item takes the bar's own height and no more, so the row is
                // laid out exactly as it was before the gear existed - both
                // children overflow it by 9 px into the section gap that is
                // already there, which is the arrangement LocationBar's header
                // describes and defends.
                Item {
                    width: parent.width
                    height: locationBar.height

                    LocationBar {
                        id: locationBar
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        disclosed: picker.open
                        onChangeRequested: picker.open = !picker.open
                        onHomeToggled: Engine.toggleHome(Engine.places.currentIndex)
                        maximumWidth: parent.width - prefsButton.width - refresh.width - 40
                    }

                    RefreshButton {
                        id: refresh
                        visible: Engine.hasPlace
                        anchors.right: prefsButton.left
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    Item {
                        id: prefsButton
                        width: Theme.metric.hitMin
                        height: Theme.metric.hitMin
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter

                        GearGlyph {
                            anchors.centerIn: parent
                            glyphSize: 18
                            tint: prefsTarget.hovered ? Theme.ink.primary : Theme.ink.muted
                        }

                        TouchTarget {
                            id: prefsTarget
                            label: qsTr("Preferences")
                            onTapped: prefs.open = !prefs.open
                        }
                    }
                }

                CurrentConditions {
                    width: parent.width
                    visible: Engine.hasData
                }
            }

            // ---- nothing to show yet ---------------------------------------
            EmptyState {
                visible: !Engine.hasData
                width: parent.width
                height: Math.max(implicitHeight,
                                 scroll.height - locationBar.height - root.margin * 4)
                onPickerRequested: picker.open = true
            }

            // ---- hourly ----------------------------------------------------
            // Not a Column: the day strip and the chart card have to abut with
            // no gap at all, because the selected day card is a tab growing out
            // of the panel below it. One spacing value cannot be both 16 and 0.
            Item {
                visible: Engine.hasData
                width: parent.width
                implicitHeight: tabs.height + 16 + dayStrip.height + chart.height
                height: implicitHeight

                MetricTabBar {
                    id: tabs
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                }

                DayStrip {
                    id: dayStrip
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: tabs.bottom
                    anchors.topMargin: 16
                }

                // Declared after the day strip on purpose: it paints over the
                // junction, which is what makes the selected card and the panel
                // read as one surface.
                HourlyOverview {
                    id: chart
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: dayStrip.bottom
                    metricId: tabs.currentId
                    listView: tabs.listView

                    // The two corners the strip above can be standing on. Only
                    // this shell merges the two cards, so only this shell says
                    // so - the phone's week strip is a row of pills with a gap
                    // under it and nothing to join.
                    tabCoverLeft: dayStrip.leftCover
                    tabCoverRight: dayStrip.rightCover
                }
            }

            // ---- details ---------------------------------------------------
            WeatherDetails {
                id: details
                visible: Engine.hasData
                width: parent.width
            }
        }
    }

    // The picker is a sheet over the whole page, so it is a sibling of the
    // Flickable rather than a child of the column the bar sits in - a panel
    // inside a scrolling column would scroll away from the chevron that opened
    // it.
    // The keys go to the sheet while one is up and come back after it.
    readonly property bool covered: picker.open || sheet.open || prefs.open
    onCoveredChanged: if (!covered) root.forceActiveFocus()

    PlacePicker {
        id: picker
        onDismissed: open = false
    }

    AlertSheet {
        id: sheet
        onDismissed: open = false
    }

    PreferencesSheet {
        id: prefs
        onDismissed: open = false
    }

    // The sequence every desktop application has bound to preferences for thirty
    // years. Written out rather than taken from StandardKey.Preferences, which
    // Qt maps to nothing at all on Windows and Linux - it is a macOS-only
    // binding, so the shortcut would exist on the one platform this app does not
    // ship.
    Shortcut {
        sequence: "Ctrl+,"
        onActivated: prefs.open = !prefs.open
    }

    Shortcut {
        sequences: ["F5", "Ctrl+R"]
        onActivated: Engine.refresh()
    }

    Shortcut {
        sequence: "Ctrl+F"
        onActivated: picker.open = true
    }

    // ---- the page keys -------------------------------------------------------
    focus: true
    Keys.onPressed: (event) => {
        var page = scroll.height * 0.85
        switch (event.key) {
        case Qt.Key_Down:     root.scrollBy(80); break
        case Qt.Key_Up:       root.scrollBy(-80); break
        case Qt.Key_PageDown: root.scrollBy(page); break
        case Qt.Key_PageUp:   root.scrollBy(-page); break
        case Qt.Key_Space:    root.scrollBy(event.modifiers & Qt.ShiftModifier ? -page : page); break
        case Qt.Key_Home:     root.scrollBy(-scroll.contentHeight); break
        case Qt.Key_End:      root.scrollBy(scroll.contentHeight); break
        default: return
        }
        event.accepted = true
    }

    function scrollBy(distance) {
        var from = keyScroll.running ? keyScroll.to : scroll.contentY
        keyScroll.to = Math.max(0, Math.min(root.maxContentY, from + distance))
        keyScroll.restart()
    }

    NumberAnimation {
        id: keyScroll
        target: scroll
        property: "contentY"
        duration: Theme.motion.move
        easing.type: Easing.OutCubic
    }

    // Tab can put the focus on a control that is off the screen.
    Connections {
        target: root.Window.window
        function onActiveFocusItemChanged() {
            var item = root.Window.window.activeFocusItem
            if (item === null || root.covered || !root.isOnPage(item))
                return
            var top = item.mapToItem(column, 0, 0).y + column.y
            if (top < scroll.contentY + 8)
                root.scrollBy(top - scroll.contentY - 40)
            else if (top + item.height > scroll.contentY + scroll.height - 8)
                root.scrollBy(top + item.height - scroll.contentY - scroll.height + 40)
        }
    }

    function isOnPage(item) {
        for (var at = item; at !== null; at = at.parent)
            if (at === column)
                return true
        return false
    }

    // ---- the scroll thumb --------------------------------------------------
    ScrollThumb {
        view: scroll
        anchors.right: parent.right
        anchors.rightMargin: 5
        anchors.top: scroll.top
        anchors.bottom: parent.bottom
        anchors.topMargin: root.margin
        anchors.bottomMargin: root.margin
        enabled: !root.covered
    }
}
