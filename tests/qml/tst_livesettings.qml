// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Every component in the gallery's catalogue, open while the units and the clock
// change. FollowsSettings.qml says what is checked and why.
import "qrc:/qt/qml/Climat/Gallery/gallery.js" as Catalogue

FollowsSettings {
    name: "LiveSettings"

    rows: {
        var out = []
        Catalogue.groups.forEach(function(group) {
            group.items.forEach(function(item) {
                // The hourly chart is in tst_livecharts.qml, once for each metric.
                if (!item.file || item.file === "HourlyOverview.qml")
                    return
                out.push({
                    tag: item.name,
                    type: item.file.replace(/\.qml$/, ""),
                    stage: item.stage ? item.stage : { w: 0, h: 0 },
                    variants: (item.variants ? item.variants : [{}])
                        .map(function(variant) { return variant.props ? variant.props : {} })
                })
            })
        })
        return out
    }
}
