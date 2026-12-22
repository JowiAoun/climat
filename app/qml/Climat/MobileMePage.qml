// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// Me: preferences, places, where the data comes from.
//
// The reference has no screenshot of this tab and the nav bar has a slot for it,
// so this is the one screen here that is a proposal rather than a rebuild.
//
// It used to end with a line saying "nothing on this screen is wired up", and
// listed three things as not built: the unit switch that re-renders every
// screen, the place picker LocationBar's chevron would open, and the provider
// chooser. The first two are here. The third is not, and is deliberately not
// listed as missing any more - a provider chooser is a feature for somebody who
// already knows which model they prefer, and the fallback chain means the app
// answers that question for everybody else.
//
// ---- the preferences here are the same objects the desktop opens ------------
// `PrefGeneral` and `PrefUnits` are two files in this module, and the desktop's
// PreferencesSheet puts the same two on a sheet. Not a copy: this screen used to
// carry its own Appearance and Units cards, written here, and the moment the
// desktop needed settings at all that would have been two screens to keep in
// step - with the phone's the one people would have kept editing, because it is
// the one anybody could reach.
//
// They are two components rather than one for this page's benefit: MobilePage
// lays its children out in a Flow, so on a tablet two half-width cards sit side
// by side and one tall card could only ever be a column.
//
// Everything downstream - the hero, the chart axis, the hourly list, the day
// strip - is bound to the same Units singleton, so the whole app changes on the
// tap.
//
// ---- the data sources card is GENERATED -------------------------------------
// docs/08-risks.md R12 is "a new provider gets added without its credit", and
// its mitigation is that this card comes out of the provider registry. It does:
// `Engine.sources` is ProviderRegistry::attributions(), and the registry
// REFUSES to hold a provider whose Attribution is incomplete - an uncredited
// provider is not added, and never added means its data cannot reach this
// screen either.
//
// So there is nothing to keep in step here. Registering MET Norway put MET
// Norway on this card; registering the fixture provider put the recording on
// it, saying which afternoon it is.
pragma ComponentBehavior: Bound

import QtQuick

MobilePage {
    id: root

    signal pickerRequested()
    property bool pickerOpen: false

    Text {
        width: root.spanWidth(2)
        text: qsTr("Me")
        color: Theme.ink.primary
        font.pixelSize: Theme.type.sectionTitle
        font.bold: true
    }

    PrefGeneral { width: root.spanWidth(1) }

    PrefUnits { width: root.spanWidth(1) }

    PrefGroup {
        width: root.spanWidth(1)
        title: qsTr("Places")

        Repeater {
            model: Engine.places

            delegate: PrefRow {
                id: place
                required property int index
                required property string label
                required property bool isHome

                title: label
                control: Row {
                    spacing: 10
                    Text {
                        text: place.isHome ? qsTr("Home") : ""
                        visible: text !== ""
                        color: Theme.ink.muted
                        font.pixelSize: Theme.type.status
                    }
                    Text {
                        text: "\u2713"
                        visible: place.index === Engine.places.currentIndex
                        color: Theme.accent.fill
                        font.pixelSize: Theme.type.status
                        font.bold: true
                    }
                }
                onActivated: Engine.selectPlace(index)
            }
        }

        PrefRow {
            title: qsTr("Add or remove a place")
            onActivated: root.pickerRequested()
        }
    }

    PrefGroup {
        width: root.spanWidth(1)
        title: qsTr("Data sources")

        Item {
            width: parent.width
            implicitHeight: sources.implicitHeight + 24
            height: implicitHeight

            SourcesList {
                id: sources
                x: 16
                y: 12
                width: parent.width - 32
            }
        }
    }

    PrefAbout { width: root.spanWidth(1) }

    // What this run is doing, said outright. Under `--fixture` every time on
    // screen is a recorded afternoon's, and a reviewer holding a screenshot
    // deserves to be told that by the screenshot rather than by the command
    // that produced it.
    Text {
        width: root.spanWidth(2)
        visible: Engine.fixtureMode
        text: qsTr("Showing the recorded “%1” fixture at its frozen clock. "
                 + "No network request was made for this forecast.").arg(Engine.fixtureName)
        color: Theme.ink.dim
        font.pixelSize: Theme.type.body
        wrapMode: Text.WordWrap
    }
}
