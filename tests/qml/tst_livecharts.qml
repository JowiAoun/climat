// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The hourly chart and the hourly list of every metric, open while the units and
// the clock change. FollowsSettings.qml says what is checked and why.
import Climat

FollowsSettings {
    name: "LiveCharts"

    rows: Metrics.list.map(function(metric) {
        return {
            tag: metric.id,
            type: "HourlyOverview",
            stage: { w: 1000, h: 430 },
            variants: [{ metricId: metric.id }, { metricId: metric.id, listView: true }]
        }
    })
}
