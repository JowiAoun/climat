// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// The mark beside a severe-weather alert. A different SHAPE per grade, not one
// shape in five colours.
//
// docs/04-architecture.md §4.10 forbids colour-only encoding, and a warning is
// the worst possible place to break that rule: about one man in twelve cannot
// separate the red from the amber, and those two are the difference between
// "stay indoors" and "it will be hot". So the grade is carried three times over
// - this shape, the colour, and the word beside it - and any one of the three
// is enough on its own.
//
//   extreme   a solid octagon. The stop sign.
//   severe    a solid triangle. The hazard triangle every road sign uses.
//   moderate  the same triangle, hollow: a caution rather than a hazard.
//   minor     a disc with an "i" in it: information.
//   unknown   a ring. The issuer declined to grade, and a mark that guessed at
//             one would be inventing what they withheld.
import QtQuick
import QtQuick.Shapes

Item {
    id: root

    // "extreme", "severe", "moderate", "minor", "unknown". Anything else falls
    // through to the unknown mark, which is the honest answer to a grade this
    // component has never heard of.
    property string severity: "unknown"

    property real glyphSize: 18
    property color fillColor: Theme.severity[root.severity]
                              ? Theme.severity[root.severity].glyph
                              : Theme.severity.unknown.glyph

    readonly property bool triangular: severity === "severe" || severity === "moderate"
    readonly property bool solid: severity === "extreme" || severity === "severe"
                                  || severity === "minor"

    implicitWidth: glyphSize
    implicitHeight: glyphSize
    width: implicitWidth
    height: implicitHeight

    // Every number in the paths is a fraction of the glyph.
    function at(x, y) {
        return " " + (x * glyphSize).toFixed(2) + " " + (y * glyphSize).toFixed(2)
    }

    readonly property string outline: {
        if (severity === "extreme") {
            var corners = []
            for (var i = 0; i < 8; ++i) {
                var angle = (i + 0.5) * Math.PI / 4
                corners.push(at(0.5 + 0.43 * Math.cos(angle), 0.5 + 0.43 * Math.sin(angle)))
            }
            return "M" + corners.join(" L") + " Z"
        }
        if (triangular)
            return "M" + at(0.5, 0.12) + " L" + at(0.93, 0.86) + " L" + at(0.07, 0.86) + " Z"
        return "M" + at(0.09, 0.5) + " A" + at(0.41, 0.41) + " 0 1 1" + at(0.91, 0.5)
             + " A" + at(0.41, 0.41) + " 0 1 1" + at(0.09, 0.5) + " Z"
    }

    // A bar and a dot: "!" in a warning, and turned over it is an "i".
    readonly property string mark: {
        function barAndDot(top, bottom, dot) {
            return "M" + at(0.5, top) + " L" + at(0.5, bottom)
                 + " M" + at(0.5, dot) + " L" + at(0.5, dot + 0.01)
        }
        if (severity === "extreme")
            return barAndDot(0.27, 0.54, 0.73)
        if (triangular)
            return barAndDot(0.40, 0.58, 0.72)
        return severity === "minor" ? barAndDot(0.48, 0.73, 0.28) : ""
    }

    Shape {
        width: root.glyphSize
        height: root.glyphSize
        anchors.centerIn: parent
        preferredRendererType: Shape.CurveRenderer

        // Only for the pictures: see §10.8 on Shapes that are out of view.
        layer.enabled: GraphicsInfo.api === GraphicsInfo.Software

        // The line around a solid shape is what rounds its corners.
        ShapePath {
            fillColor: root.solid ? root.fillColor : "transparent"
            strokeColor: root.fillColor
            strokeWidth: root.glyphSize * 0.11
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.outline }
        }

        // On a solid shape this is the colour of the page, as if cut out of it. A
        // real hole would show the banner's own wash and whatever the sky is
        // doing behind that.
        ShapePath {
            fillColor: "transparent"
            strokeColor: root.solid ? Theme.page.bg : root.fillColor
            strokeWidth: root.glyphSize * 0.11
            capStyle: ShapePath.RoundCap
            PathSvg { path: root.mark }
        }
    }
}
