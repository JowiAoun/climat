// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The two things a chart's path has to get right: it never draws a value the
// forecast does not have, and its line is as wide on a climb as on the flat.
import QtQuick
import QtTest
import "qrc:/qt/qml/Climat/chartmath.js" as ChartMath

TestCase {
    name: "ChartMath"

    // Clear at one hour and overcast at the next, with flat stretches around it.
    readonly property var climb: [
        { x: 0, y: 150 }, { x: 50, y: 150 }, { x: 100, y: 146 },
        { x: 150, y: 14 }, { x: 200, y: 0 }, { x: 250, y: 0 }
    ]

    function numbers(path) {
        return path.match(/-?[\d.]+/g).map(Number)
    }

    // The cubics in a path, as [x0, y0, x1, y1, x2, y2, x3, y3].
    function cubics(path) {
        var out = [], at = [0, 0]
        path.match(/[MLC][^MLCZ]*/g).forEach(function (command) {
            var values = numbers(command)
            if (command[0] === "C")
                out.push(at.concat(values))
            at = values.slice(-2)
        })
        return out
    }

    function pointOn(cubic, t) {
        var u = 1 - t
        var share = [u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t]
        var x = 0, y = 0
        for (var i = 0; i < 4; ++i) {
            x += share[i] * cubic[i * 2]
            y += share[i] * cubic[i * 2 + 1]
        }
        return { x: x, y: y }
    }

    function test_theCurveStaysBetweenItsHours() {
        var curve = cubics(ChartMath.smooth(climb, "M"))
        compare(curve.length, climb.length - 1)

        for (var i = 0; i < curve.length; ++i) {
            var low = Math.min(climb[i].y, climb[i + 1].y)
            var high = Math.max(climb[i].y, climb[i + 1].y)
            for (var t = 0; t <= 1; t += 0.05) {
                var y = pointOn(curve[i], t).y
                verify(y >= low - 0.02 && y <= high + 0.02,
                       "hour " + i + " reaches " + y + ", outside " + low + " to " + high)
            }
        }
    }

    // The ribbon goes out along one side of the curve and back along the other,
    // so segment `i` out faces segment `i` from the end.
    function test_theLineIsAsWideOnAClimb() {
        var sides = cubics(ChartMath.ribbonPath(climb, 1.2))
        var hours = climb.length - 1
        compare(sides.length, hours * 2)

        for (var i = 0; i < hours; ++i) {
            for (var t = 0; t <= 1; t += 0.1) {
                var here = pointOn(sides[i], t)
                var nearest = Infinity
                for (var j = 0; j < hours; ++j) {
                    for (var s = 0; s <= 1; s += 0.01) {
                        var there = pointOn(sides[hours + j], s)
                        nearest = Math.min(nearest, Math.hypot(here.x - there.x, here.y - there.y))
                    }
                }
                verify(nearest > 2.1 && nearest < 2.7,
                       "hour " + i + " at " + t.toFixed(1) + " is " + nearest.toFixed(2) + " px wide")
            }
        }
    }

    function test_aSinglePointIsNoLine() {
        compare(ChartMath.ribbonPath([{ x: 0, y: 0 }], 1), "")
        compare(ChartMath.ribbonPath([], 1), "")
        compare(ChartMath.areaPath([{ x: 0, y: 0 }], 10), "")
    }
}
