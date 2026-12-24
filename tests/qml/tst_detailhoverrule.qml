// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// One card in the details grid moves when a pointer is over it, and twelve do
// not. All thirteen come back to the pixel when it leaves.
//
// The twelve that must *not* move are the half that rots. A grid where one card
// answers a pointer and the others do not looks uneven, and the fix somebody
// reaches for is to give the others something to do. DetailCard.qml's hover
// block says why not, and this is where ignoring it fails with a name attached.
//
// The cards stand side by side and are hovered together, so the waiting is done
// once for all of them.
import QtQuick
import QtTest
import Climat

TestCase {
    id: testCase
    name: "DetailHoverRule"
    when: windowShown

    // See tst_detailhover.qml: a TestCase nobody can see is never drawn.
    visible: true

    readonly property int columns: 5
    readonly property int stepX: Theme.metric.detailCardWidth + 20
    readonly property int stepY: Theme.metric.detailCardHeight + 20
    width: columns * stepX
    height: Math.ceil(grid.length / columns) * stepY

    Rectangle {
        anchors.fill: parent
        color: Theme.page.bg
    }

    // The whole grid, in WeatherDetails.qml's order.
    readonly property var grid: [
        { type: "DetailTemperatureCard",   moves: false },
        { type: "DetailFeelsLikeCard",     moves: false },
        { type: "DetailCloudCoverCard",    moves: false },
        { type: "DetailPrecipitationCard", moves: false },
        { type: "DetailWindCard",          moves: true  },
        { type: "DetailHumidityCard",      moves: false },
        { type: "DetailUvCard",            moves: false },
        { type: "DetailAirQualityCard",    moves: false },
        { type: "DetailVisibilityCard",    moves: false },
        { type: "DetailPressureCard",      moves: false },
        { type: "DetailSunCard",           moves: false },
        { type: "DetailMoonCard",          moves: false },
        { type: "DetailMoonPhaseCard",     moves: false }
    ]

    // Straight onto the TestCase, because grabImage() cuts an item out of the
    // window by the item's own x and y.
    function build(row, i) {
        var component = Qt.createComponent("Climat", row.type)
        verify(component !== null && component.status !== Component.Error,
               row.type + " does not build: "
               + (component === null ? "no such type" : component.errorString()))
        var card = createTemporaryObject(component, testCase, {
            x: (i % testCase.columns) * testCase.stepX,
            y: Math.floor(i / testCase.columns) * testCase.stepY,
            width: Theme.metric.detailCardWidth,
            height: Theme.metric.detailCardHeight
        })
        verify(card !== null, row.type + ": createObject returned null")
        return card
    }

    function test_theGridHasThirteenCardsAndOneThatMoves() {
        // WeatherDetails.qml's Repeater is the other end of the first number. A
        // card added there and not here is never asked whether it moves.
        compare(testCase.grid.length, 13)
        compare(testCase.grid.filter(function(row) { return row.moves }).length, 1,
                "a second card has been given a hover gesture. That is a design "
                + "decision and it belongs in DetailCard.qml's hover block first, "
                + "with the argument for why the still card was silent.")
    }

    // `hoverPhase` is written rather than the pointer moved, and deliberately:
    // it drives the gesture without touching anything else, so a difference
    // between two grabs is the visualisation and nothing but.
    //
    // The wedge crosses the dial in `driftPeriod`, which is 2.6 s at a dead calm
    // and less as the wind gets up. A third of the slowest crossing is far enough
    // along to have moved and not so far as to have wrapped.
    function test_hoverMovesTheRightCardsAndLeavingRestoresThem() {
        var cards = testCase.grid.map(build)
        function pictures() { return cards.map(function(card) { return grabImage(card) }) }
        function hover(phase) { cards.forEach(function(card) { card.hoverPhase = phase }) }
        function all(check) { return function() { return cards.every(check) } }

        // Past the reveal, which is a one-shot on a timer and would otherwise be
        // the thing moving between two grabs.
        tryVerify(all(function(card) { return card.reveal === 1 }), 5000)
        wait(50)

        verify(all(function(card) { return !card.hovered && card.hoverPhase === 0 })(),
               "a card is hovered before anybody pointed at it")
        var rest = pictures()

        hover(1)
        wait(900)
        var stirred = pictures()

        hover(0)
        tryVerify(all(function(card) { return card.hoverPhase === 0 }), 5000)
        wait(50)
        var settled = pictures()

        var wrong = []
        testCase.grid.forEach(function(row, i) {
            var moved = !stirred[i].equals(rest[i])
            if (row.moves && !moved)
                wrong.push(row.type + " drew the same card a third of a crossing in: "
                           + "check that `driftBy` is multiplied into the path and "
                           + "by `hoverPhase`")
            if (!row.moves && moved)
                wrong.push(row.type + " moved on hover: DetailCard.qml's hover block "
                           + "says why it should not")
            if (!settled[i].equals(rest[i]))
                wrong.push(row.type + " did not come back: it has a gesture that "
                           + "`hoverPhase` does not reach")
        })
        compare(wrong.join("; "), "")
    }
}
