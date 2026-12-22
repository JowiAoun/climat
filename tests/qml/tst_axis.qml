// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The hourly chart's value axis, and the one thing it must never do.
//
// Nine of the eleven metrics carry a fixed min/max, and that is deliberate: an
// axis that means the same thing every time you look at it is what lets a
// reader compare Tuesday with Friday, where an auto axis makes a flat day look
// dramatic. What those numbers are not is a *clip*. Each was written down as
// the range the weather usually sits in, and weather leaves it - and when it
// did, the curve was drawn past the last gridline and out of the card.
//
// That shipped. Toronto's visibility runs to 64 km against an axis that stopped
// at 25, so two thirds of the afternoon was drawn above the plot box. It was
// not the only one exposed, and it could not have been caught by the fifty
// golden images because none of them photographs the visibility chart.
//
// So the guarantee is asserted here instead, on the arithmetic, for every
// metric in the registry and for data well outside each one's comfortable
// range: **the axis contains the data.** Every metric, both ends, always.
import QtQuick
import QtTest
import Climat

TestCase {
    id: testCase
    name: "Axis"

    // A property, not a call: `list` is Q_PROPERTY(QVariantList list READ list).
    readonly property var metrics: Metrics.list

    function initTestCase() {
        Units.applySystem("metric")
    }

    function test_theRegistryIsLoaded() {
        verify(testCase.metrics.length >= 10,
               "only " + testCase.metrics.length + " metrics - is Metrics reachable?")
    }

    // Values that leave the metric's declared range by a long way, which is what
    // a heatwave, a deep low or a very clear afternoon look like.
    //
    // Never below the floor for an auto-scaled metric. Precipitation is the only
    // one, its floor is zero, and there is no such thing as negative rainfall -
    // so an axis that will not go under zero for it is right rather than
    // clipping, and asking it to would be testing a reading no provider can
    // send. Its ceiling is tested like every other.
    function outsideValues(m) {
        var span = Math.max(1, m.max - m.min)
        var below = m.autoScale === true ? m.min : m.min - span * 0.7
        return [below, m.min + span * 0.3, m.max + span * 1.4,
                m.max + span * 0.2, m.min + span * 0.5]
    }

    function minOf(vals) {
        var v = vals[0]
        for (var i = 1; i < vals.length; ++i) if (vals[i] < v) v = vals[i]
        return v
    }

    function maxOf(vals) {
        var v = vals[0]
        for (var i = 1; i < vals.length; ++i) if (vals[i] > v) v = vals[i]
        return v
    }

    function rows() {
        var out = []
        for (var i = 0; i < testCase.metrics.length; ++i)
            out.push({ tag: testCase.metrics[i].id, m: testCase.metrics[i] })
        return out
    }

    // ---- the guarantee -----------------------------------------------------

    function test_noMetricCanClipItsData_data() { return rows() }

    function test_noMetricCanClipItsData(row) {
        var m = row.m
        var vals = outsideValues(m)
        var lo = Metrics.axisMin(m, vals)
        var hi = Metrics.axisMax(m, vals)

        verify(lo <= minOf(vals) + 1e-9,
               row.tag + ": the data reaches " + minOf(vals).toFixed(1)
               + " and the axis floor is " + lo.toFixed(1)
               + ". Everything below the floor is drawn under the plot box.")

        verify(hi >= maxOf(vals) - 1e-9,
               row.tag + ": the data reaches " + maxOf(vals).toFixed(1)
               + " and the axis ceiling is " + hi.toFixed(1)
               + ". Everything above the ceiling is drawn over the plot box - "
               + "which is the visibility chart's 64 km against a 25 km axis, "
               + "the defect this file exists for.")
    }

    // Giving way is for data that needs it. A chart whose hours all sit inside
    // the declared range must draw the declared range, or the fixed axis has
    // quietly become an auto one and Tuesday stops being comparable with Friday.
    function test_anAxisThatIsNotPushedDoesNotMove_data() { return rows() }

    function test_anAxisThatIsNotPushedDoesNotMove(row) {
        var m = row.m
        if (m.autoScale === true)
            return   // precipitation asked for the opposite; see the registry.

        var span = m.max - m.min
        var inside = [m.min + span * 0.1, m.min + span * 0.5, m.max - span * 0.1]

        compare(Metrics.axisMin(m, inside), m.min,
                row.tag + "'s floor moved for data that fits inside it")
        compare(Metrics.axisMax(m, inside), m.max,
                row.tag + "'s ceiling moved for data that fits inside it")
    }

    // An axis with no reading on it at all - every hour absent, which is what a
    // provider gap looks like - must not collapse or run away.
    function test_anEmptySeriesLeavesTheDeclaredAxis_data() { return rows() }

    function test_anEmptySeriesLeavesTheDeclaredAxis(row) {
        var m = row.m
        if (m.autoScale === true)
            return

        compare(Metrics.axisMin(m, []), m.min, row.tag + " moved its floor for no data")
        compare(Metrics.axisMax(m, []), m.max, row.tag + " moved its ceiling for no data")

        var allNaN = [NaN, NaN, NaN]
        compare(Metrics.axisMin(m, allNaN), m.min, row.tag + " moved its floor for NaN")
        compare(Metrics.axisMax(m, allNaN), m.max, row.tag + " moved its ceiling for NaN")
    }

    // ---- the sliding window -------------------------------------------------

    // A January week used to be drawn on an axis that still reached 40 at the
    // top, which left the curve lying along the bottom of the box.
    function test_aColdWeekMovesTheTemperatureAxis_data() {
        return [
            { tag: "deep cold",       vals: [-25, -4],  lo: -30, hi: 10 },
            { tag: "just below zero", vals: [-1, 12],   lo: -10, hi: 30 },
            { tag: "a wide spring",   vals: [-1, 39],   lo: -10, hi: 40 },
            { tag: "wider than both", vals: [-12, 44],  lo: -20, hi: 50 },
            { tag: "a heatwave",      vals: [24, 43],   lo: 10,  hi: 50 },
            { tag: "summer",          vals: [12, 31],   lo: 0,   hi: 40 }
        ]
    }

    function test_aColdWeekMovesTheTemperatureAxis(row) {
        var ids = ["overview", "feels"]
        for (var i = 0; i < ids.length; ++i) {
            var m = Metrics.byId(ids[i])
            compare(Metrics.axisMin(m, row.vals), row.lo, ids[i] + "'s floor")
            compare(Metrics.axisMax(m, row.vals), row.hi, ids[i] + "'s ceiling")
        }
    }

    // Zero wind is a real zero. A gale stretches that axis and leaves the calm
    // end on it.
    function test_onlyTemperatureSlides() {
        for (var i = 0; i < testCase.metrics.length; ++i) {
            var m = testCase.metrics[i]
            compare(m.slides === true, m.series === "temperature" || m.series === "apparent",
                    m.id)
        }
        var wind = Metrics.byId("wind")
        compare(Metrics.axisMin(wind, [5, 75]), 0)
        compare(Metrics.axisMax(wind, [5, 75]), 80)
    }

    // ---- the gridlines -----------------------------------------------------

    // An axis that gave way must be labelled over the whole of what it now
    // shows. Growing the range and leaving the ticks where they were is the same
    // defect one step out: a stretch of plot with no scale against it.
    function test_ticksSpanWhateverTheAxisEndedUpBeing_data() { return rows() }

    function test_ticksSpanWhateverTheAxisEndedUpBeing(row) {
        var m = row.m
        var vals = outsideValues(m)
        var lo = Metrics.axisMin(m, vals)
        var hi = Metrics.axisMax(m, vals)
        var ticks = Metrics.axisTicks(m, vals)

        verify(ticks.length >= 2, row.tag + " drew " + ticks.length + " gridline(s)")
        compare(ticks[0], lo, row.tag + "'s first gridline is not the axis floor")

        // The last tick sits at or below the ceiling - a range that is not a
        // whole number of steps ends between two of them, which is correct and
        // is why this is not an equality.
        var last = ticks[ticks.length - 1]
        verify(last <= hi + 1e-9, row.tag + "'s last gridline is above the axis")
        verify(hi - last < (hi - lo) / 2,
               row.tag + " labels only up to " + last + " on an axis reaching "
               + hi + " - the top half of the plot has no scale against it.")

        // Eleven gridlines on a 170 px plot is a hatch, not a scale.
        verify(ticks.length <= 10,
               row.tag + " drew " + ticks.length + " gridlines")
    }

    // Evenly spaced, and on numbers a person would have chosen. A range that has
    // given way at both ends carries more labels than the gutter has room for,
    // and the step is doubled to fit - doubling is what keeps 5 going to 10 and
    // 25 to 50 rather than to something nobody writes down.
    function test_gridlinesAreEvenlySpaced_data() { return rows() }

    function test_gridlinesAreEvenlySpaced(row) {
        var m = row.m
        if (m.autoScale === true)
            return

        var ticks = Metrics.axisTicks(m, outsideValues(m))
        if (ticks.length < 3)
            return

        var step = ticks[1] - ticks[0]
        verify(step > 0, row.tag + "'s gridlines do not ascend")
        for (var i = 2; i < ticks.length; ++i)
            verify(Math.abs((ticks[i] - ticks[i - 1]) - step) < 0.01,
                   row.tag + "'s gridlines are unevenly spaced at " + ticks[i])

        var registry = m.step
        var ratio = step / registry
        verify(Math.abs(ratio - Math.round(ratio)) < 0.001
               && Math.round(ratio) === Math.pow(2, Math.round(Math.log(ratio) / Math.log(2))),
               row.tag + "'s gridline step is " + step + " against a declared "
               + registry + " - a widened axis doubles its step and does nothing else.")
    }

    // ---- the overlay -------------------------------------------------------

    // Three metrics draw a second line over the series. Whatever the axis is
    // asked to hold has to include it, or the line goes off the box - which is
    // the same defect as clipping, reached from the other side. The chart passes
    // both series in; this is the half of the contract the registry owns.
    function test_everyOverlayNamesASeriesTheChartCanPlot_data() { return rows() }

    function test_everyOverlayNamesASeriesTheChartCanPlot(row) {
        var m = row.m
        if (m.overlay === undefined)
            return

        verify(m.overlay.length > 0, row.tag + " declares an empty overlay")
        verify(m.overlayLegend !== undefined && m.overlayLegend.length > 0,
               row.tag + " draws a second line and does not name it in the legend")
        verify(m.overlay !== m.series,
               row.tag + " overlays its own series on itself")
    }

    // The temperature pair are one comparison told from both sides, so each has
    // to point at the other. A Feels like chart that does not say what it is
    // unlike is the missing comparison the toggle used to make by swapping the
    // curve - showing one reading at a time and neither of them against
    // anything.
    function test_theTemperaturePairPointAtEachOther() {
        var overview = Metrics.byId("overview")
        var feels = Metrics.byId("feels")

        compare(overview.series, "temperature")
        compare(overview.overlay, "apparent")
        compare(feels.series, "apparent")
        compare(feels.overlay, "temperature")
    }

    // Rain on a scale somebody can count along: 0.5 at a time and never 0.625.
    function test_theRainAxisCountsInRoundSteps_data() {
        return [{ tag: "drizzle", most: 0.3 }, { tag: "shower", most: 2.2 },
                { tag: "rain", most: 9 }, { tag: "inches", most: 0.04 },
                { tag: "more inches", most: 0.21 }, { tag: "two", most: 1.7 }]
    }
    function test_theRainAxisCountsInRoundSteps(row) {
        var rain = Metrics.byId("precipitation")
        compare(rain.autoScale, true)
        var ticks = Metrics.axisTicks(rain, [0, row.most])
        compare(ticks[0], 0)
        verify(ticks[ticks.length - 1] >= row.most)

        // 1, 2 or 5 and nothing after it but zeros.
        var digits = String(ticks[1]).replace(/[0.]/g, "")
        verify(["1", "2", "5"].indexOf(digits) >= 0, "steps of " + ticks[1])
    }
}
