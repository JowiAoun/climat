// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
// Path generation for the temperature curve.
//
// Paths are emitted as SVG path strings and handed to a single PathSvg element,
// because QML's declarative path elements cannot be produced by a Repeater.
.pragma library

function clamp(v, lo, hi) { return v < lo ? lo : (v > hi ? hi : v); }

function n(v) { return Math.round(v * 100) / 100; }

function reverse(pts) {
    var out = [];
    for (var i = pts.length - 1; i >= 0; --i)
        out.push(pts[i]);
    return out;
}

// Catmull-Rom spline as cubic Béziers, one per pair of points: from `a` to `d`,
// by way of `b` and `c`.
//
// Control-point y is clamped to the span of its own segment, which makes the
// curve effectively monotone between samples. That matters here: an unclamped
// spline overshoots on a flat-then-rising series and invents a dip the forecast
// does not contain. A weather chart must not draw data that isn't there.
function segments(pts) {
    var out = [];
    for (var i = 0; i < pts.length - 1; ++i) {
        var p0 = pts[i > 0 ? i - 1 : 0];
        var p1 = pts[i];
        var p2 = pts[i + 1];
        var p3 = pts[i + 2 < pts.length ? i + 2 : i + 1];

        var lo = Math.min(p1.y, p2.y);
        var hi = Math.max(p1.y, p2.y);

        out.push({
            a: p1,
            b: { x: p1.x + (p2.x - p0.x) / 6, y: clamp(p1.y + (p2.y - p0.y) / 6, lo, hi) },
            c: { x: p2.x - (p3.x - p1.x) / 6, y: clamp(p2.y - (p3.y - p1.y) / 6, lo, hi) },
            d: p2
        });
    }
    return out;
}

function _point(p) { return " " + n(p.x) + " " + n(p.y); }

function smooth(pts, startCmd) {
    if (!pts || pts.length === 0)
        return "";

    var d = (startCmd || "M") + _point(pts[0]);
    var curve = segments(pts);
    for (var i = 0; i < curve.length; ++i)
        d += " C" + _point(curve[i].b) + _point(curve[i].c) + _point(curve[i].d);
    return d;
}

// Closed area between the curve and the value-axis baseline.
function areaPath(pts, baselineY) {
    if (!pts || pts.length < 2)
        return "";
    return smooth(pts, "M")
         + " L " + n(pts[pts.length - 1].x) + " " + n(baselineY)
         + " L " + n(pts[0].x) + " " + n(baselineY)
         + " Z";
}

// The direction from one point to another, one unit long.
function _heading(from, to) {
    var dx = to.x - from.x, dy = to.y - from.y;
    var length = Math.sqrt(dx * dx + dy * dy);
    return length > 0 ? { x: dx / length, y: dy / length } : { x: 1, y: 0 };
}

// A point of the curve, moved `by` to the left of the way it is going.
//
// Two segments can arrive at a point and leave it in different directions. It
// moves along the middle of the two then, and a little further, so that the line
// keeps its width around the corner.
function _moved(p, arriving, leaving, by) {
    var middle = _heading({ x: 0, y: 0 },
                          { x: arriving.x + leaving.x, y: arriving.y + leaving.y });
    var reach = by / Math.max(0.7, middle.x * leaving.x + middle.y * leaving.y);
    return { x: p.x + middle.y * reach, y: p.y - middle.x * reach };
}

// The whole curve, moved the same way.
function _beside(curve, by) {
    var headings = curve.map(function (s) {
        return { start: _heading(s.a, s.b), end: _heading(s.c, s.d) };
    });

    return curve.map(function (s, i) {
        var h = headings[i];
        var before = i > 0 ? headings[i - 1].end : h.start;
        var after = i + 1 < curve.length ? headings[i + 1].start : h.end;
        return {
            a: _moved(s.a, before, h.start, by),
            b: _moved(s.b, h.start, h.start, by),
            c: _moved(s.c, h.end, h.end, by),
            d: _moved(s.d, h.end, after, by)
        };
    });
}

// ShapePath can gradient-fill but not gradient-stroke, so the line is drawn as a
// thin closed ribbon around the curve and filled with the same gradient.
//
// Its two sides are square to the direction of the curve. Straight above and
// below it, a steep climb would come out as a hair.
function ribbonPath(pts, halfWidth) {
    if (!pts || pts.length < 2)
        return "";

    var curve = segments(pts);
    var near = _beside(curve, halfWidth);
    var far = _beside(curve, -halfWidth);

    var d = "M" + _point(near[0].a);
    for (var i = 0; i < near.length; ++i)
        d += " C" + _point(near[i].b) + _point(near[i].c) + _point(near[i].d);

    d += " L" + _point(far[far.length - 1].d);
    for (i = far.length - 1; i >= 0; --i)
        d += " C" + _point(far[i].c) + _point(far[i].b) + _point(far[i].a);
    return d + " Z";
}

// Horizontal value-axis gridlines, one subpath per tick.
function gridPath(width, ticks, yFn) {
    var d = "";
    for (var i = 0; i < ticks.length; ++i) {
        var y = n(yFn(ticks[i]));
        d += " M 0 " + y + " L " + n(width) + " " + y;
    }
    return d.trim();
}

// Faint vertical guides at every label position.
function guidePath(indices, height, xFn) {
    var d = "";
    for (var i = 0; i < indices.length; ++i) {
        var x = n(xFn(indices[i]));
        d += " M " + x + " 0 L " + x + " " + n(height);
    }
    return d.trim();
}

// Diagonal hatch fill, used for "this is the past, there is no forecast here".
function hatchPath(width, height, spacing, slope) {
    if (width <= 0 || height <= 0 || spacing <= 0)
        return "";
    var d = "";
    var run = height * slope;
    for (var x = -run; x < width + spacing; x += spacing)
        d += " M " + n(x) + " " + n(height) + " L " + n(x + run) + " 0";
    return d.trim();
}

// Sample a colour ramp at normalised axis position p (0 = axis top, 1 = bottom).
// Bars need one flat colour per value, so they cannot use the gradient path and
// interpolate here instead. Ramp entries are "#aarrggbb".
function sampleRamp(stops, p) {
    if (!stops || stops.length === 0)
        return "#ffffffff";
    p = clamp(p, 0, 1);
    if (p <= stops[0].p)
        return stops[0].c;
    if (p >= stops[stops.length - 1].p)
        return stops[stops.length - 1].c;

    for (var i = 0; i < stops.length - 1; ++i) {
        var a = stops[i], b = stops[i + 1];
        if (p >= a.p && p <= b.p) {
            var t = (b.p - a.p) === 0 ? 0 : (p - a.p) / (b.p - a.p);
            return _mixHex(a.c, b.c, t);
        }
    }
    return stops[stops.length - 1].c;
}

function _mixHex(ca, cb, t) {
    var a = _parseHex(ca), b = _parseHex(cb);
    var out = "#";
    for (var i = 0; i < 4; ++i) {
        var v = Math.round(a[i] + (b[i] - a[i]) * t);
        out += (v < 16 ? "0" : "") + v.toString(16);
    }
    return out;
}

// "#aarrggbb" or "#rrggbb" -> [a, r, g, b]
function _parseHex(c) {
    var s = c.charAt(0) === "#" ? c.substring(1) : c;
    if (s.length === 6)
        s = "ff" + s;
    return [parseInt(s.substr(0, 2), 16), parseInt(s.substr(2, 2), 16),
            parseInt(s.substr(4, 2), 16), parseInt(s.substr(6, 2), 16)];
}

// Lit limb of the moon, centred on (cx, cy). `illum` is the illuminated
// fraction - 0.5 half, above it gibbous, below it crescent - and `waxing` is
// which side of the disc that fraction is on.
// The drawn stretches of a broken compass ring, intersected with a span.
//
// A compass ring is four quadrant arcs with a gap at each cardinal for the
// letter that sits in it. Anything painted *on* that ring - the wind card's
// gust band - has to be broken in the same four places, so it is those same
// four arcs cut down to whatever span it covers. Asking one function for both
// is what stops the two from ever disagreeing: `compassSpans(0, 360, gap)` is
// the ring itself.
//
// Returns {from, to} pairs in degrees, in order, possibly none at all. The
// quadrant list runs one either side of the four that are drawn, so a span that
// wraps past north is clipped by north's gap like any other.
//
// It replaces a version that took the span's two ends and pushed each one clear
// of any gap it had landed in. That can only ever move an end, and a span whose
// *centre* is in a gap has both ends outside it and nothing to push - so a wind
// blowing from within `gapHalf` of a cardinal drew its band straight through the
// letter. A quarter of the compass is inside a gap, so that was not a corner.
function compassSpans(a0, a1, gapHalf) {
    var out = [];
    for (var k = -1; k <= 4; ++k) {
        var s = Math.max(a0, k * 90 + gapHalf);
        var e = Math.min(a1, (k + 1) * 90 - gapHalf);
        if (e > s)
            out.push({ from: s, to: e });
    }
    return out;
}

function moonPath(cx, cy, r, illum, waxing) {
    var k = clamp(illum, 0.03, 0.97);
    var rx = n(r * Math.abs(2 * k - 1));

    // WHICH LIMB IS LIT, which the fraction alone cannot say: a waxing and a
    // waning gibbous are the same number and mirror images of each other, so a
    // disc drawn from `illum` alone is backwards for half of every month.
    //
    // Waxing is lit on the right and waning on the left. That is the northern
    // hemisphere's sky and it is deliberately not made a setting: south of the
    // equator both are mirrored, and a preference nobody finds is worse than a
    // convention stated plainly. This is the same simplification every major
    // weather app ships.
    //
    var rightLit = (waxing === undefined) ? true : !!waxing;

    // Mirroring the figure across the vertical through cx is one flag on each
    // arc: an SVG sweep flag IS which way the arc bends, so flipping both is
    // the reflection and nothing else has to move.
    var outer = rightLit ? 1 : 0;
    var inner = ((k > 0.5) === rightLit) ? 1 : 0;   // gibbous bulges away from the lit side
    return "M " + n(cx) + " " + n(cy - r)
         + " A " + n(r) + " " + n(r) + " 0 0 " + outer + " " + n(cx) + " " + n(cy + r)
         + " A " + rx + " " + n(r) + " 0 0 " + inner + " " + n(cx) + " " + n(cy - r)
         + " Z";
}

// The moon that means "night": a disc with a smaller disc cut out of its upper
// right. moonPath() draws a phase, and a phase is close to half a disc for
// about half of every month.
function crescentPath(cx, cy, r) {
    var cut = r * 0.82;           // the radius of the disc taken out
    var away = r * 0.52;          // how far its centre is from the moon's
    var toward = Math.PI / 4;     // up and to the right

    // Where the two circles cross, measured from the line between their centres.
    var half = Math.acos((r * r + away * away - cut * cut) / (2 * r * away));

    function horn(angle) {
        return n(cx + r * Math.cos(angle)) + " " + n(cy - r * Math.sin(angle));
    }
    var innerIsLong = r * Math.cos(half) > away ? 1 : 0;

    return "M " + horn(toward + half)
         + " A " + n(r) + " " + n(r) + " 0 1 0 " + horn(toward - half)
         + " A " + n(cut) + " " + n(cut) + " 0 " + innerIsLong + " 1 " + horn(toward + half)
         + " Z";
}
