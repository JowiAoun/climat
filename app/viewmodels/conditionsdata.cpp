// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later

#include "conditionsdata.h"

#include "appengine.h"
#include "forecastdata.h"
#include "timeformat.h"
#include "units.h"

#include "libclimat/domain/hourconvention.h"
#include "libclimat/domain/scales.h"
#include "libclimat/domain/timeaxis.h"
#include "libclimat/domain/weathercode.h"

#include <QLocale>
#include <QRegularExpression>
#include <QStringList>
#include <QQmlEngine>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace climat;

namespace {

// Six behind, five ahead. detaildata.js's window, kept because every card's
// sparkline geometry is built around where index 6 falls.
constexpr int kContextBefore = 6;
constexpr int kContextAfter  = 6;

double value(const Reading &reading)
{
    return reading.has_value() ? *reading : qQNaN();
}

double display(const Reading &reading, Units::Quantity quantity)
{
    if (!reading.has_value())
        return qQNaN();
    return Units::instance()->convert(quantity, *reading);
}

int roundedDisplay(const Reading &reading, Units::Quantity quantity)
{
    const double converted = display(reading, quantity);
    return qIsNaN(converted) ? 0 : int(std::lround(converted));
}

// "12:28 PM", or "12:28" for a reader who asked for a 24-hour clock.
QString clockLabel(const QDateTime &instant, const QTimeZone &zone)
{
    if (!instant.isValid())
        return {};
    return TimeFormat::instance()->clock(instant.toTimeZone(zone).time());
}

// A reading or a time set inside a sentence, held together. A card's body wraps,
// and it wrapped "14 km/h" as "14 km/" and "h.", and "9:45 p.m." as "9:45" and
// "p.m.". A no-break space keeps the parts on one line, and a word joiner after
// each slash stops the break a slash allows. The joiner draws nothing: Qt hides
// format characters unless a text option asks to see them.
QString heldTogether(QString reading)
{
    reading.replace(QLatin1Char(' '), QChar(0x00A0));
    reading.replace(QLatin1Char('/'), QStringLiteral("/\u2060"));
    return reading;
}

// "3:00 p.m." - the reference's spelling for a sentence, as distinct from the
// "3:00 PM" a label uses. detaildata.js used both, in the same two places, and
// TimeFormat keeps the distinction because losing it would mean a body sentence
// shouting its meridiem at the reader mid-paragraph.
QString sentenceTime(const QDateTime &instant, const QTimeZone &zone)
{
    if (!instant.isValid())
        return {};
    return heldTogether(TimeFormat::instance()->sentence(instant.toTimeZone(zone).time()));
}

// That spelling ends in a full stop of its own, so a sentence that closes on a
// time, "Clearest around %1.", printed "p.m.." on a 12-hour clock. Dropping the
// template's stop is no fix: a 24-hour clock says "15:00", which needs one. So
// every template keeps its stop and a sentence is passed through here once it is
// built. Exactly two stops become one; an ellipsis is left alone.
QString oneStop(QString sentence)
{
    static const QRegularExpression doubled(QStringLiteral("(?<!\\.)\\.\\.(?!\\.)"));
    return sentence.replace(doubled, QStringLiteral("."));
}

// ---- the published scales ---------------------------------------------------
//
// Each of these is somebody else's table, transcribed. None of them is a
// judgement of ours, and none of them may be adjusted to make a card look
// better balanced.
//
// They used to be defined here, and they moved to libclimat/domain/scales.h the
// day a second thing had to draw weather. A UV dial on the desktop has to put
// the same word under the same number as the card in the app, and the only way
// to guarantee that is for there to be one table. See that header.

using climat::scales::aqiBand;
using climat::scales::beaufortForce;
using climat::scales::beaufortName;
using climat::scales::compassPoint;
using climat::scales::uvBand;
using climat::scales::visibilityBand;

// "8 hours and 42 minutes". Branched and not `%n`, for the reason buildMoonPhase()
// gives: the source language only gets a plural it was given.
QString spokenLength(int minutes)
{
    const int h = minutes / 60;
    const int m = minutes % 60;
    const QString hours   = h == 1 ? ConditionsData::tr("1 hour")
                                   : ConditionsData::tr("%1 hours").arg(h);
    const QString onlyMin = m == 1 ? ConditionsData::tr("1 minute")
                                   : ConditionsData::tr("%1 minutes").arg(m);
    if (h == 0)
        return onlyMin;
    return m == 0 ? hours : ConditionsData::tr("%1 and %2").arg(hours, onlyMin);
}

// ---- what is falling, in words ----------------------------------------------
//
// The weather code says what and the amount says how hard, on the bands precip.js
// draws the same hours with. Snow's are a third of rain's, because the same water
// lies ten times as deep.
//
// The dangerous kinds win over the heavy ones. An hour of freezing rain in an
// evening of snow is the part a reader has to know about.
QString fallingText(const QList<HourlyPoint> &hours)
{
    double byType[int(PrecipitationType::Thunder) + 1] = {};
    double most[int(PrecipitationType::Thunder) + 1]   = {};
    for (const HourlyPoint &hour : hours) {
        const PrecipitationType type = hour.weatherCode ? precipitationTypeFor(*hour.weatherCode)
                                                        : PrecipitationType::None;
        const double mm = hour.precipitation.value_or(0.0);
        byType[int(type)] += mm;
        most[int(type)] = qMax(most[int(type)], mm);
    }
    // An amount whose code names nothing falling is rain, the plainest word.
    byType[int(PrecipitationType::Rain)] += byType[int(PrecipitationType::None)];
    most[int(PrecipitationType::Rain)] = qMax(most[int(PrecipitationType::Rain)],
                                              most[int(PrecipitationType::None)]);

    if (byType[int(PrecipitationType::Hail)] > 0)
        return ConditionsData::tr("Thunderstorms with hail");
    if (byType[int(PrecipitationType::Thunder)] > 0)
        return ConditionsData::tr("Thunderstorms");
    if (byType[int(PrecipitationType::Freezing)] > 0)
        return ConditionsData::tr("Freezing rain");

    PrecipitationType main = PrecipitationType::Rain;
    for (const PrecipitationType type : { PrecipitationType::Drizzle, PrecipitationType::Sleet,
                                          PrecipitationType::Snow }) {
        if (byType[int(type)] > byType[int(main)])
            main = type;
    }

    const double mm = most[int(main)];
    switch (main) {
    case PrecipitationType::Drizzle:
        return ConditionsData::tr("Drizzle");
    case PrecipitationType::Snow:
        return mm >= 2.5   ? ConditionsData::tr("Heavy snow")
               : mm >= 0.8 ? ConditionsData::tr("Snow")
                           : ConditionsData::tr("Light snow");
    case PrecipitationType::Sleet:
        return ConditionsData::tr("Sleet");
    default:
        return mm >= 7.6   ? ConditionsData::tr("Heavy rain")
               : mm >= 2.5 ? ConditionsData::tr("Rain")
                           : ConditionsData::tr("Light rain");
    }
}

// ---- one trip of a body across the sky --------------------------------------
//
// The moon's rise and set are listed by calendar day, and a pass is not one: it
// rises in the evening, sets the next morning, and about once a month skips a
// day altogether. So the days are laid end to end, and the pass is the one the
// moon is on now, or the next one if it is down.
struct SkyPass {
    QDateTime rise;       // invalid when it is before the days we have
    QDateTime set;        // invalid when it is after them
    bool      up    = false;
    bool      known = false;
};

SkyPass moonPass(const QList<DailyPoint> &days, const QDateTime &now)
{
    QList<std::pair<QDateTime, bool>> events;   // when, and whether it is a rise
    for (const DailyPoint &day : days) {
        if (day.moonrise.isValid())
            events.append({ day.moonrise, true });
        if (day.moonset.isValid())
            events.append({ day.moonset, false });
    }
    std::sort(events.begin(), events.end());

    SkyPass pass;
    qsizetype next = 0;
    while (next < events.size() && events.at(next).first <= now)
        ++next;
    if (events.isEmpty())
        return pass;

    pass.known = true;
    pass.up    = next > 0 ? events.at(next - 1).second : !events.at(next).second;
    if (pass.up) {
        if (next > 0)
            pass.rise = events.at(next - 1).first;
        if (next < events.size() && !events.at(next).second)
            pass.set = events.at(next).first;
    } else if (next < events.size()) {
        pass.rise = events.at(next).first;
        if (next + 1 < events.size() && !events.at(next + 1).second)
            pass.set = events.at(next + 1).first;
    }
    return pass;
}

// up | down | steady, from the difference between now and three hours out.
// The badge tracks the *number*; whether that direction is good news is the
// body's job. docs/10-design-system.md §10.5.
QString trendOf(double from, double to, double deadband)
{
    if (qIsNaN(from) || qIsNaN(to))
        return QStringLiteral("steady");
    const double delta = to - from;
    if (delta > deadband)
        return QStringLiteral("up");
    if (delta < -deadband)
        return QStringLiteral("down");
    return QStringLiteral("steady");
}

QString toneFor(bool good, bool caution)
{
    return good ? QStringLiteral("good")
                : (caution ? QStringLiteral("caution") : QStringLiteral("poor"));
}


// ---- absent is not zero, and the screen has to say so ---------------------
//
// libclimat/domain/forecast.h opens with this argument and it lands here: "a
// plain double for a field MET Norway does not carry means the gust row reads
// '0 km/h' during a gale and nothing anywhere goes red." Every block below
// therefore carries a `reading` - the value and its unit, already formatted, or
// an em dash - and every QML file that PRINTS a reading uses that rather than
// gluing `value` to `unit`. The numeric `value` beside it stays, because a bar
// and a colour ramp need something finite to scale against; zero is a harmless
// length and only a harmful sentence.
//
// Seen on screen before it was fixed: MET Norway served as the fallback and the
// hero read "Feels like 0°" on a 28 °C afternoon.
QString readingOf(const Reading &canonical, Units::Quantity quantity)
{
    if (!canonical.has_value())
        return QStringLiteral("\u2014");
    return Units::instance()->format(quantity, *canonical);
}

// The same reading without its unit, for a layout that sets the unit apart.
QString figureOf(const Reading &canonical, Units::Quantity quantity)
{
    if (!canonical.has_value())
        return QStringLiteral("\u2014");
    return Units::printed(display(canonical, quantity), 0);
}

// For a sentence, or a caption that has already said there is nothing to say.
QString noReading() { return ConditionsData::tr("No reading"); }

QVariantMap activity(const QString &name, const QString &status, const QString &tone)
{
    return QVariantMap{ { QStringLiteral("name"), name },
                        { QStringLiteral("status"), status },
                        { QStringLiteral("tone"), tone } };
}

QVariantMap stop(double p, const QString &colour)
{
    return QVariantMap{ { QStringLiteral("p"), p }, { QStringLiteral("c"), colour } };
}

// ---- the shape a block has before there is any weather in it ----------------
//
// Every map below is published through a Q_PROPERTY that QML binds while its
// component is being constructed, and there are starts where construction
// genuinely precedes the data: a first run with a cold cache, a saved place
// whose forecast has expired, a network still opening its socket. A map with no
// keys in it answers `undefined` to every one of those bindings, so `d.status`
// fails to assign to a string, `d.series.length` throws, and the launch prints
// several hundred lines of console before the snapshot lands and it all
// silently resolves.
//
// The fix is not sixty `|| {}` guards in the QML. docs/10-design-system.md keeps
// the components declarative and a model owes its readers a shape, so it is
// these: the same key set the matching build function produces, with every value
// at its nothing. `clear()` installs them, the constructor calls `clear()`, and
// a binding evaluated before the first snapshot reads a defined value of the
// right type instead of a hole.
//
// ---- what "nothing" is, and what it is not ----------------------------------
//
// Empty strings, empty lists, zeroes. Never a plausible reading. A card that
// says 20° for one frame and 31° for the rest has told the reader something
// false, and docs/README.md ranks not fabricating above everything else this app
// does - a brief lie is still the thing that rule is about.
//
// Nor is it the em dash. `readingOf()` answers "-" and that is a different
// sentence: "we asked the provider and it carries no value here". Before the
// first snapshot nobody has asked, and a card has not earned the right to say
// so. Absent, here, is silent.
//
// Three fields are not zero, and each is the vocabulary something downstream
// already reads:
//
//   trend        "none". The word buildSunMoon() already publishes for a
//                reading that is not doing anything, and the one value
//                TrendBadge.qml makes itself invisible on rather than drawing
//                an arrow that points nowhere.
//
//   riseMin, setMin, nowMin
//                minutesFromLocalMidnight()'s own absent value. Zero is not
//                nothing here, it is midnight - DetailSunCard would draw a day
//                that begins and ends at it, with the sun mark sitting on the
//                crossing.
//
//   directionDeg -1, which is exactly what CurrentConditions.qml's
//                `visible: arrow >= 0` tests for. Zero is due north, and a
//                bearing is a claim.
//
// tests/tst_conditionsdata.cpp asserts that each of these key sets equals the
// set the build function produces from a real fixture, because the failure mode
// of this block is a key added to a builder and forgotten here - which is
// invisible until it is several hundred lines of console again.

// minutesFromLocalMidnight()'s "there is no such instant". See timeaxis.h.
constexpr int kNoMinute = std::numeric_limits<int>::min();

QString noTrend() { return QStringLiteral("none"); }

QVariantMap neutralLocation()
{
    return QVariantMap{
        { QStringLiteral("name"), QString() },
        { QStringLiteral("region"), QString() },
        { QStringLiteral("label"), QString() },
        { QStringLiteral("isHome"), false },
    };
}

QVariantMap neutralCurrent()
{
    return QVariantMap{
        { QStringLiteral("conditionKind"), QString() },
        { QStringLiteral("unitLabel"), QString() },
        { QStringLiteral("summary"), QString() },
    };
}

QVariantMap neutralTemperature()
{
    return QVariantMap{
        { QStringLiteral("value"), 0 },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("unit"), QString() },
        { QStringLiteral("series"), QVariantList() },
        { QStringLiteral("high"), 0 },
        { QStringLiteral("low"), 0 },
        { QStringLiteral("peakAt"), QString() },
        { QStringLiteral("lowAt"), QString() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralFeelsLike()
{
    return QVariantMap{
        { QStringLiteral("value"), 0 },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("actual"), 0 },
        { QStringLiteral("unit"), QString() },
        { QStringLiteral("series"), QVariantList() },
        { QStringLiteral("dominantFactor"), QString() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralCloudCover()
{
    return QVariantMap{
        { QStringLiteral("value"), 0 },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("unit"), QString() },
        { QStringLiteral("condition"), QString() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralPrecipitation()
{
    return QVariantMap{
        { QStringLiteral("value"), 0 },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("unit"), QString() },
        { QStringLiteral("window"), QString() },
        { QStringLiteral("scaleMax"), 0.0 },
        { QStringLiteral("series"), QVariantList() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralWind()
{
    return QVariantMap{
        { QStringLiteral("speed"), 0 },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("gust"), 0 },
        { QStringLiteral("speedFigure"), QString() },
        { QStringLiteral("gustFigure"), QString() },
        { QStringLiteral("unit"), QString() },
        { QStringLiteral("scaleMax"), 0 },
        { QStringLiteral("directionDeg"), -1 },
        { QStringLiteral("directionLabel"), QString() },
        { QStringLiteral("beaufort"), 0 },
        { QStringLiteral("beaufortName"), QString() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralHumidity()
{
    return QVariantMap{
        { QStringLiteral("value"), 0 },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("dewReading"), QString() },
        { QStringLiteral("unit"), QString() },
        { QStringLiteral("dewPoint"), 0 },
        { QStringLiteral("dewUnit"), QString() },
        { QStringLiteral("series"), QVariantList() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralUv()
{
    return QVariantMap{
        { QStringLiteral("value"), 0 },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("max"), 0 },
        { QStringLiteral("band"), QString() },
        { QStringLiteral("peakAt"), QString() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralAirQuality()
{
    return QVariantMap{
        { QStringLiteral("value"), 0 },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("max"), 0 },
        { QStringLiteral("band"), QString() },
        { QStringLiteral("pollutant"), QString() },
        { QStringLiteral("pollutantValue"), 0.0 },
        { QStringLiteral("pollutantUnit"), QString() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralVisibility()
{
    return QVariantMap{
        { QStringLiteral("value"), 0 },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("unit"), QString() },
        { QStringLiteral("scaleMax"), 0 },
        { QStringLiteral("band"), QString() },
        { QStringLiteral("peak"), 0 },
        { QStringLiteral("peakAt"), QString() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralPressure()
{
    return QVariantMap{
        // A string, like the built one: buildPressure() formats to the unit's
        // own decimals rather than handing QML a number to round.
        { QStringLiteral("value"), QString() },
        { QStringLiteral("reading"), QString() },
        { QStringLiteral("unit"), QString() },
        { QStringLiteral("at"), QString() },
        { QStringLiteral("series"), QVariantList() },
        { QStringLiteral("min"), 0 },
        { QStringLiteral("max"), 0 },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralSun()
{
    return QVariantMap{
        { QStringLiteral("available"), false },
        { QStringLiteral("riseMin"), kNoMinute },
        { QStringLiteral("setMin"), kNoMinute },
        { QStringLiteral("nowMin"), kNoMinute },
        { QStringLiteral("upMin"), 0 },
        { QStringLiteral("transitMin"), kNoMinute },
        { QStringLiteral("riseLabel"), QString() },
        { QStringLiteral("riseSuffix"), QString() },
        { QStringLiteral("setLabel"), QString() },
        { QStringLiteral("setSuffix"), QString() },
        { QStringLiteral("dayLength"), QString() },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

QVariantMap neutralMoon()
{
    return QVariantMap{
        { QStringLiteral("available"), false },
        { QStringLiteral("riseMin"), kNoMinute },
        { QStringLiteral("setMin"), kNoMinute },
        { QStringLiteral("nowMin"), kNoMinute },
        { QStringLiteral("upMin"), 0 },
        { QStringLiteral("transitMin"), kNoMinute },
        { QStringLiteral("riseLabel"), QString() },
        { QStringLiteral("riseSuffix"), QString() },
        { QStringLiteral("setLabel"), QString() },
        { QStringLiteral("setSuffix"), QString() },
        { QStringLiteral("upLength"), QString() },
        { QStringLiteral("phase"), QString() },
        { QStringLiteral("illumination"), 0.0 },
        { QStringLiteral("waxing"), true },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

// `available` false rather than absent, for the same reason the pollen block
// carries one: MET Norway has no moon product at all, and 0% illuminated is not
// "we were not told" - it is a new moon, which is a reading, and a card is not
// allowed to assert one it does not have.
QVariantMap neutralMoonPhase()
{
    return QVariantMap{
        { QStringLiteral("available"), false },
        { QStringLiteral("illumination"), 0.0 },
        { QStringLiteral("percent"), 0 },
        { QStringLiteral("waxing"), true },
        { QStringLiteral("nextFullLabel"), QString() },
        { QStringLiteral("nextFullDays"), -1 },
        { QStringLiteral("trend"), noTrend() },
        { QStringLiteral("status"), QString() },
        { QStringLiteral("body"), QString() },
    };
}

// `available` false rather than absent, because it is the one field the pollen
// card is gated on and "we do not know yet" and "not a product here" both mean
// the card does not draw. buildPollen() fills the rest in place, so these five
// are what a European coordinate shows between the forecast landing and the air
// quality arriving behind it.
QVariantMap neutralPollen()
{
    return QVariantMap{
        { QStringLiteral("available"), false },
        { QStringLiteral("band"), QString() },
        { QStringLiteral("tone"), QString() },
        { QStringLiteral("main"), QString() },
        { QStringLiteral("items"), QVariantList() },
        { QStringLiteral("body"), QString() },
    };
}

} // namespace

ConditionsData::ConditionsData(QObject *parent)
    : QObject(parent)
{
    // Born with the shape, not with fifteen empty maps. QML binds `Detail.wind`
    // and everything under it while its component is constructed, which on a
    // start with nothing cached happens before any snapshot exists - see the
    // neutral block above for what the alternative sounded like.
    clear();

    const auto rebuild = [this]() {
        if (!m_forecast.isEmpty())
            setSnapshot(m_forecast, m_air, m_now, m_place, m_hasPollen);
    };
    connect(Units::instance(), &Units::changed, this, rebuild);

    // The clock is a preference this class formats with, exactly as the units
    // are: the observation stamp, both sun and moon readings and nine body
    // sentences are strings held in a snapshot, so the format changing has to
    // rebuild it or the switch appears inert until the next fetch.
    connect(TimeFormat::instance(), &TimeFormat::changed, this, rebuild);
}

ConditionsData *ConditionsData::create(QQmlEngine *, QJSEngine *)
{
    ConditionsData *data = AppEngine::instance()->conditionsData();
    QQmlEngine::setObjectOwnership(data, QQmlEngine::CppOwnership);
    return data;
}

void ConditionsData::setPlace(const Place &place)
{
    m_place = place;
    m_location = QVariantMap{
        { QStringLiteral("name"), place.name },
        { QStringLiteral("region"), place.region() },
        { QStringLiteral("label"), place.label() },
        { QStringLiteral("isHome"), place.isHome },
    };
    Q_EMIT changed();
}

void ConditionsData::clear()
{
    m_hours.clear();
    m_hourNow = 0;
    m_from    = 0;
    m_observation = {};
    m_nowIndex = kContextBefore;
    m_observedAt.clear();
    m_observedOn.clear();

    // Reset to the neutral shape rather than emptied. An empty map is a map
    // whose every key is `undefined`, and this function runs at construction and
    // again at the head of every setSnapshot() - which is to say at both of the
    // moments a binding can be evaluated with no weather behind it.
    m_location      = neutralLocation();
    m_current       = neutralCurrent();
    m_temperature   = neutralTemperature();
    m_feelsLike     = neutralFeelsLike();
    m_cloudCover    = neutralCloudCover();
    m_precipitation = neutralPrecipitation();
    m_wind          = neutralWind();
    m_humidity      = neutralHumidity();
    m_uv            = neutralUv();
    m_airQuality    = neutralAirQuality();
    m_visibility    = neutralVisibility();
    m_pressure      = neutralPressure();
    m_sun           = neutralSun();
    m_moon          = neutralMoon();
    m_moonPhase     = neutralMoonPhase();
    m_pollen        = neutralPollen();

    // The one member that needs no neutral shape: a QVariantList is already a
    // JavaScript array, so an empty one answers `.length` with 0 and a Repeater
    // bound to it draws nothing. It is the maps that had holes in them.
    m_activities.clear();
}

void ConditionsData::setSnapshot(const Forecast &forecast, const AirQuality &airQuality,
                                 const QDateTime &now, const Place &place, bool hasPollen)
{
    m_forecast = forecast;
    m_air      = airQuality;
    m_now      = now;

    if (forecast.timeZone.isValid())
        m_zone = forecast.timeZone;
    else if (!place.timezone.isEmpty())
        m_zone = QTimeZone(place.timezone.toUtf8());
    else
        m_zone = QTimeZone::UTC;

    clear();
    setPlace(place);

    if (forecast.isEmpty()) {
        Q_EMIT changed();
        return;
    }

    m_hours = asHourStarting(forecast.hourly);

    buildContext();
    buildTemperature();
    buildFeelsLike();
    buildCloud();
    buildPrecipitation();
    buildWind();
    buildHumidity();
    buildUv();
    buildAirQuality();
    buildVisibility();
    buildPressure();
    buildSunMoon();
    buildPollen(hasPollen);
    buildActivities();
    buildSummary();

    Q_EMIT changed();
}

void ConditionsData::buildContext()
{
    for (int i = 0; i < m_hours.size(); ++i) {
        if (m_hours.at(i).time <= m_now)
            m_hourNow = i;
        else
            break;
    }

    m_from     = qMax(0, m_hourNow - kContextBefore);
    m_nowIndex = m_hourNow - m_from;

    // ---- which reading is "now" -------------------------------------------
    //
    // See the declaration of m_observation. Open-Meteo's `current` block is
    // stamped to the quarter hour, which is why the reference reads 12:28
    // rather than 12:00 - it is a reading and not a slot, and it is the right
    // one to show whenever it is actually current.
    const QDateTime provided = m_forecast.current.time;
    const bool      usable   = provided.isValid() && qAbs(provided.secsTo(m_now)) <= 3600;

    if (usable) {
        m_observation = m_forecast.current;

        // ---- one definition of "now" --------------------------------------
        //
        // The `current` block is the right source for an *instant* - a
        // temperature, a wind, a humidity read at 4:47 rather than on the hour
        // - and the wrong one for anything describing a stretch.
        //
        // `weatherCode` is a stretch. forecast.h says so where it groups the
        // code with the accumulations - it "describes a stretch of weather
        // rather than a moment" - and hourconvention.cpp acts on it: every
        // entry in `m_hours` carries the code for the hour *starting* at its
        // stamp, which is the hour we are standing in. Open-Meteo's `current`
        // block is a separate product on its own convention, and the two
        // disagree often enough to matter: sampled across twelve cities on one
        // afternoon, five of them.
        //
        // When they disagreed the app stated both at once. The card read
        // "Mainly sunny" a few centimetres above a chart whose Now column drew
        // heavy rain, and the sentence under the card announced a rain that had
        // already started - while it was, in fact, raining. Whichever value is
        // nearer the truth, saying both is a defect of ours, and the series the
        // rest of the page is drawn from is the one to keep: the chart, the
        // strip, the precipitation wash and this card's own next-rain clause
        // all come out of `m_hours`.
        //
        // `precipitation` moves with it, for a sharper reason. This struct
        // documents it as the *preceding* hour while `m_hours` has been
        // converted to the hour starting, so reading the two side by side is
        // the exact mistake asHourStarting exists to prevent.
        //
        // Everything else stays: the instants are why the `current` block is
        // preferred in the first place, and they are what makes the reading
        // 4:47's rather than four o'clock's.
        if (m_hourNow < m_hours.size()) {
            const HourlyPoint &standing = m_hours.at(m_hourNow);
            m_observation.weatherCode   = standing.weatherCode;
            m_observation.precipitation = standing.precipitation;
        }
    } else if (m_hourNow < m_hours.size()) {
        // Rebuilt from the hour we are standing in. Field for field rather than
        // by any clever means, because the two structs differ in exactly one
        // way - an HourlyPoint has no dew point on some providers - and a memcpy
        // would not have noticed.
        const HourlyPoint &hour = m_hours.at(m_hourNow);
        m_observation                     = {};
        m_observation.time                = hour.time;
        m_observation.temperature         = hour.temperature;
        m_observation.apparentTemperature = hour.apparentTemperature;
        m_observation.relativeHumidity    = hour.relativeHumidity;
        m_observation.dewPoint            = hour.dewPoint;
        m_observation.precipitation       = hour.precipitation;
        m_observation.windSpeed           = hour.windSpeed;
        m_observation.windGust            = hour.windGust;
        m_observation.windDirection       = hour.windDirection;
        m_observation.pressureMsl         = hour.pressureMsl;
        m_observation.cloudCover          = hour.cloudCover;
        m_observation.visibility          = hour.visibility;
        m_observation.uvIndex             = hour.uvIndex;
        m_observation.weatherCode         = hour.weatherCode;
        m_observation.isDay               = hour.isDay;
    }

    const QDateTime observed = m_observation.time.isValid() ? m_observation.time : m_now;
    m_observedAt = clockLabel(observed, m_zone);
    m_observedOn = QLocale().toString(observed.toTimeZone(m_zone).date(),
                                      QStringLiteral("dddd, d MMMM yyyy"));
}

QVariantList ConditionsData::window(Reading HourlyPoint::*field, int quantity) const
{
    QVariantList out;
    for (int i = m_from; i < qMin(int(m_hours.size()), m_from + kContextBefore + kContextAfter); ++i) {
        const double converted =
            display(m_hours.at(i).*field, static_cast<Units::Quantity>(quantity));
        out.append(qIsNaN(converted) ? QVariant() : QVariant(int(std::lround(converted))));
    }
    return out;
}

DailyPoint ConditionsData::today() const
{
    const QDate date = m_now.toTimeZone(m_zone).date();
    for (const DailyPoint &day : m_forecast.daily) {
        if (day.date == date)
            return day;
    }
    return m_forecast.daily.isEmpty() ? DailyPoint{} : m_forecast.daily.constFirst();
}

// "3:00 p.m.", and "3:00 a.m. tomorrow" once the hour is on another day. A window
// of hours ahead crosses midnight every evening, and "Starts around 2:00 a.m."
// at ten at night leaves the reader to work out which.
QString ConditionsData::spokenTime(const QDateTime &instant) const
{
    const QString time = sentenceTime(instant, m_zone);
    const qint64  days = m_now.toTimeZone(m_zone).date().daysTo(instant.toTimeZone(m_zone).date());
    return days == 1    ? tr("%1 tomorrow").arg(time)
           : days == -1 ? tr("%1 yesterday").arg(time)
                        : time;
}

HourlyPoint ConditionsData::hourAt(int offset) const
{
    return m_hours.value(qBound(0, m_hourNow + offset, qMax(0, int(m_hours.size()) - 1)));
}

// Whether an hour named by its start is behind us.
bool ConditionsData::isOver(const QDateTime &hour) const
{
    return hour.isValid() && hour.addSecs(3600) <= m_now;
}

// ---- temperature -------------------------------------------------------------------

void ConditionsData::buildTemperature()
{
    const CurrentConditions &now = m_observation;
    const DailyPoint         day = today();

    // The hour today's extremes actually fall in, found rather than assumed.
    // "Peaks at 3 p.m." is true in July in Toronto and not in December in
    // Tromsø, and a card that says it anyway is a card nobody can trust about
    // anything else either.
    QDateTime peakAt;
    QDateTime lowAt;
    double    peak = -1e9;
    double    dip  = 1e9;
    for (const HourlyPoint &hour : m_hours) {
        if (hour.time.toTimeZone(m_zone).date() != day.date || !hour.temperature)
            continue;
        if (*hour.temperature > peak) { peak = *hour.temperature; peakAt = hour.time; }
        if (*hour.temperature < dip)  { dip  = *hour.temperature; lowAt  = hour.time; }
    }

    const QString trend = trendOf(value(now.temperature), value(hourAt(3).temperature), 0.5);

    // Each half is in the tense of its own hour. By evening both are over, and
    // "Peaks at 1° around 2:00 p.m." at six o'clock is a forecast of the past.
    QStringList body;
    if (peakAt.isValid() && day.temperatureMax) {
        body.append(oneStop((isOver(peakAt) ? tr("Peaked at %1 around %2.")
                                            : tr("Peaks at %1 around %2."))
                                .arg(readingOf(day.temperatureMax, Units::Quantity::Temperature),
                                     sentenceTime(peakAt, m_zone))));
    }
    if (lowAt.isValid() && day.temperatureMin) {
        body.append(oneStop((isOver(lowAt) ? tr("The low was %1 at %2.")
                                           : tr("The low will be %1 at %2."))
                                .arg(readingOf(day.temperatureMin, Units::Quantity::Temperature),
                                     sentenceTime(lowAt, m_zone))));
    }

    m_temperature = QVariantMap{
        { QStringLiteral("value"), roundedDisplay(now.temperature, Units::Quantity::Temperature) },
        { QStringLiteral("reading"), readingOf(now.temperature, Units::Quantity::Temperature) },
        { QStringLiteral("unit"), Units::instance()->symbol(Units::Quantity::Temperature) },
        { QStringLiteral("series"), window(&HourlyPoint::temperature,
                                           int(Units::Quantity::Temperature)) },
        { QStringLiteral("high"), roundedDisplay(day.temperatureMax, Units::Quantity::Temperature) },
        { QStringLiteral("low"), roundedDisplay(day.temperatureMin, Units::Quantity::Temperature) },
        { QStringLiteral("peakAt"), sentenceTime(peakAt, m_zone) },
        { QStringLiteral("lowAt"), sentenceTime(lowAt, m_zone) },
        { QStringLiteral("trend"), trend },
        { QStringLiteral("status"), !now.temperature                 ? noReading()
                                    : trend == QLatin1String("up")   ? tr("Rising")
                                    : trend == QLatin1String("down") ? tr("Falling")
                                                                     : tr("Steady") },
        { QStringLiteral("body"), body.join(QLatin1Char(' ')) },
    };
}

void ConditionsData::buildFeelsLike()
{
    const CurrentConditions &now = m_observation;

    const bool   measured = now.apparentTemperature && now.temperature;
    const double deltaC   = measured ? *now.apparentTemperature - *now.temperature : 0.0;
    const bool   same     = std::abs(deltaC) < 1;
    const bool   warmer   = deltaC > 0;

    // A cause is named only when its own reading bears it out. Air can feel
    // colder in a dead calm and warmer at midnight, and "because of the wind"
    // over a card reading 0 km/h is an explanation the reader can see is wrong.
    QString factor;
    QString cause;
    if (measured && !same) {
        if (!warmer && now.windSpeed.value_or(0.0) >= 8) {
            factor = QStringLiteral("wind");
            cause  = tr("Feels colder than the actual temperature because of the wind.");
        } else if (!warmer && now.temperature.value_or(0.0) >= 15
                   && now.relativeHumidity.value_or(100.0) < 40) {
            factor = QStringLiteral("dryness");
            cause  = tr("Feels colder than the actual temperature because the air is dry.");
        } else if (!warmer) {
            cause = tr("Feels a little colder than the actual temperature.");
        } else if (now.relativeHumidity.value_or(0.0) >= 60) {
            factor = QStringLiteral("humidity");
            cause  = tr("Feels warmer than the actual temperature because of the humidity.");
        } else if (now.isDay.value_or(false) && now.cloudCover.value_or(100.0) < 70) {
            factor = QStringLiteral("sun");
            cause  = tr("Feels warmer than the actual temperature because of the sunshine.");
        } else {
            cause = tr("Feels a little warmer than the actual temperature.");
        }
    }

    m_feelsLike = QVariantMap{
        { QStringLiteral("value"),
          roundedDisplay(now.apparentTemperature, Units::Quantity::Temperature) },
        { QStringLiteral("reading"),
          readingOf(now.apparentTemperature, Units::Quantity::Temperature) },
        { QStringLiteral("actual"), roundedDisplay(now.temperature, Units::Quantity::Temperature) },
        { QStringLiteral("unit"), Units::instance()->symbol(Units::Quantity::Temperature) },
        { QStringLiteral("series"), window(&HourlyPoint::apparentTemperature,
                                           int(Units::Quantity::Temperature)) },
        { QStringLiteral("dominantFactor"), factor },
        { QStringLiteral("trend"), measured ? trendOf(0, deltaC, 0.5) : noTrend() },
        { QStringLiteral("status"), !measured ? noReading()
                                    : same    ? tr("As it looks")
                                    : warmer  ? tr("Warmer than it is")
                                              : tr("Colder than it is") },
        { QStringLiteral("body"),
          !measured ? QString()
          : same    ? tr("It feels about as warm as the thermometer says.")
                    : cause },
    };
}

void ConditionsData::buildCloud()
{
    const CurrentConditions &now   = m_observation;
    const double             cover = value(now.cloudCover);
    const QString condition = now.weatherCode
        ? climat::conditionText(*now.weatherCode, now.isDay.value_or(true))
        : QStringLiteral("\u2014");

    const QString trend = trendOf(cover, value(hourAt(3).cloudCover), 5);

    m_cloudCover = QVariantMap{
        { QStringLiteral("value"), qIsNaN(cover) ? 0 : int(std::lround(cover)) },
        { QStringLiteral("reading"), readingOf(now.cloudCover, Units::Quantity::Percentage) },
        { QStringLiteral("unit"), QStringLiteral("%") },
        { QStringLiteral("condition"), condition },
        { QStringLiteral("trend"), trend },
        // The cover, in words, and not the weather. "Light drizzle" is what is
        // happening under the cloud and says nothing about how much there is.
        { QStringLiteral("status"), qIsNaN(cover) ? noReading()
                                    : cover < 10  ? tr("Clear")
                                    : cover < 35  ? tr("Mostly clear")
                                    : cover < 65  ? tr("Partly cloudy")
                                    : cover < 90  ? tr("Mostly cloudy")
                                                  : tr("Overcast") },
        { QStringLiteral("body"), qIsNaN(cover) ? QString()
                                  : trend == QLatin1String("up")
                                      ? tr("Clouding over through the next few hours.")
                                  : trend == QLatin1String("down")
                                      ? tr("Clearing through the next few hours.")
                                      : tr("Little change in cloud cover expected.") },
    };
}

// ---- precipitation -----------------------------------------------------------------

void ConditionsData::buildPrecipitation()
{
    const int end = qMin(int(m_hours.size()), m_hourNow + 24);

    // Twenty-four hours from now, summed in millimetres and converted once.
    double totalMm  = 0;
    double snowCm   = 0;
    bool   measured = false;
    for (int i = m_hourNow; i < end; ++i) {
        measured = measured || m_hours.at(i).precipitation.has_value();
        totalMm += m_hours.at(i).precipitation.value_or(0.0);
        snowCm += m_hours.at(i).snowfall.value_or(0.0);
    }

    const Units *units = Units::instance();
    const auto   kind  = Units::Quantity::Precipitation;

    // The hours something falls in, and the first run of them: when it starts
    // and when it stops.
    QList<HourlyPoint> wet;
    int                startsAt = -1;
    int                stopsAt  = -1;
    for (int i = m_hourNow; i < end; ++i) {
        if (m_hours.at(i).precipitation.value_or(0.0) < 0.1) {
            if (startsAt >= 0 && stopsAt < 0)
                stopsAt = i;
            continue;
        }
        if (startsAt < 0)
            startsAt = i;
        wet.append(m_hours.at(i));
    }
    const bool falling = startsAt == m_hourNow && startsAt >= 0;

    QVariantList series;
    for (int i = m_from; i < qMin(int(m_hours.size()), m_from + kContextBefore + kContextAfter); ++i) {
        const Reading probability = m_hours.at(i).precipitationProbability;
        series.append(probability ? int(std::lround(*probability)) : 0);
    }

    QStringList body;
    if (measured && startsAt < 0)
        body.append(tr("Nothing falling in the next 24 hours."));
    else if (falling && stopsAt < 0)
        body.append(tr("Falling through the next 24 hours."));
    else if (falling)
        body.append(oneStop(tr("Falling now, stopping around %1.")
                                .arg(spokenTime(m_hours.at(stopsAt).time))));
    else if (startsAt >= 0)
        body.append(oneStop(tr("Dry now. Starts around %1.")
                                .arg(spokenTime(m_hours.at(startsAt).time))));

    // The depth is the figure a shovel is chosen by, and the millimetres above
    // it are the same snow melted.
    if (snowCm >= 0.5) {
        const bool inches = units->precipitationUnit() == QLatin1String("in");
        const double deep = inches ? snowCm / 2.54 : snowCm;
        body.append(tr("About %1 of snow.")
                        .arg(heldTogether(QStringLiteral("%1 %2")
                                              .arg(Units::printed(deep, deep < 1 ? 1 : 0),
                                                   inches ? QStringLiteral("in")
                                                          : QStringLiteral("cm")))));
    }

    m_precipitation = QVariantMap{
        { QStringLiteral("value"), int(std::lround(units->convert(kind, totalMm))) },
        { QStringLiteral("reading"), measured ? units->format(kind, totalMm)
                                              : QStringLiteral("\u2014") },
        { QStringLiteral("unit"), units->bareSymbol(kind) },
        { QStringLiteral("window"), tr("Next 24 hours") },
        // A thoroughly wet day, in the display unit: the ceiling the card draws
        // the amount against. 25 mm, which is detaildata.js's number and the
        // one its comment argues for.
        { QStringLiteral("scaleMax"), units->convert(kind, 25.0) },
        { QStringLiteral("series"), series },
        { QStringLiteral("trend"), startsAt >= 0 && !falling ? QStringLiteral("up")
                                                             : QStringLiteral("steady") },
        { QStringLiteral("status"), !measured     ? noReading()
                                    : startsAt < 0 ? tr("Dry")
                                                   : fallingText(wet) },
        { QStringLiteral("body"), body.join(QLatin1Char(' ')) },
    };
}

void ConditionsData::buildWind()
{
    const CurrentConditions &now = m_observation;
    const Units             *units = Units::instance();

    const double  kmh   = value(now.windSpeed);
    const int     force = beaufortForce(kmh);
    const double  degrees = value(now.windDirection);

    // Whether there is a wind reading at all, asked once.
    //
    // beaufortForce() is the only function in libclimat/domain/scales.h that
    // returns a number rather than a word, so it has nowhere to put the empty
    // string the others answer NaN with - it returns 0, and beaufortName(0) is
    // "Calm". That made a missing reading indistinguishable from still air:
    // `reading` said "-" and the verdict beside it said Calm, in the same card.
    //
    // ECMWF omits variables at some coordinates (see
    // tests/fixtures/openmeteo/toronto-ecmwf-gaps.json), so this is reachable
    // rather than theoretical. neutralWind() above has always spelled the
    // honest answer - an empty name - and this is what puts the built map back
    // in step with it.
    const bool measured = !qIsNaN(kmh);

    // Only the parts there is a reading for. Still air has no direction, and a
    // gust that is no more than the wind is not one.
    QString body;
    if (measured) {
        const bool from  = force > 0 && !qIsNaN(degrees);
        const bool gusts = now.windGust
            && roundedDisplay(now.windGust, Units::Quantity::Wind)
                   > roundedDisplay(now.windSpeed, Units::Quantity::Wind);
        const QString gust = heldTogether(readingOf(now.windGust, Units::Quantity::Wind));
        body = from && gusts ? tr("%1 from the %2, gusting to %3.")
                                   .arg(beaufortName(force), compassPoint(degrees), gust)
               : from  ? tr("%1 from the %2.").arg(beaufortName(force), compassPoint(degrees))
               : gusts ? tr("%1, gusting to %2.").arg(beaufortName(force), gust)
                       : tr("%1.").arg(beaufortName(force));
    }

    m_wind = QVariantMap{
        { QStringLiteral("speed"), roundedDisplay(now.windSpeed, Units::Quantity::Wind) },
        { QStringLiteral("reading"), readingOf(now.windSpeed, Units::Quantity::Wind) },
        { QStringLiteral("gust"), roundedDisplay(now.windGust, Units::Quantity::Wind) },
        // The card's two figures, which sit beside the unit rather than carry
        // it. `speed` and `gust` above are numbers for the rose, where a missing
        // reading has to be something; here it is a dash, not a calm "0".
        { QStringLiteral("speedFigure"), figureOf(now.windSpeed, Units::Quantity::Wind) },
        { QStringLiteral("gustFigure"), figureOf(now.windGust, Units::Quantity::Wind) },
        { QStringLiteral("unit"), units->bareSymbol(Units::Quantity::Wind) },
        // Beaufort 5 - a fresh breeze, when loose paper starts blowing about.
        // detaildata.js's ceiling, converted rather than re-chosen because it is
        // a wind speed and not an axis.
        { QStringLiteral("scaleMax"), int(std::lround(units->convert(Units::Quantity::Wind, 30.0))) },
        { QStringLiteral("directionDeg"), qIsNaN(degrees) ? 0 : int(std::lround(degrees)) },
        { QStringLiteral("directionLabel"), compassPoint(degrees) },
        { QStringLiteral("beaufort"), force },
        { QStringLiteral("beaufortName"), measured ? beaufortName(force) : QString() },
        { QStringLiteral("trend"),
          trendOf(kmh, value(hourAt(3).windSpeed), 3) },
        // "No reading" rather than an empty status, matching buildAirQuality
        // three cards up: the status line is the one a reader looks at to find
        // out whether the card has anything to say.
        { QStringLiteral("status"), measured ? beaufortName(force) : noReading() },
        { QStringLiteral("body"), body },
    };
}

void ConditionsData::buildHumidity()
{
    const CurrentConditions &now = m_observation;

    // Eight columns, matching the reference's bar array - a shorter window than
    // the twelve every other card draws, and deliberately: this one is bars, and
    // twelve bars at this width are stripes.
    QVariantList series;
    for (int i = m_from; i < qMin(int(m_hours.size()), m_from + 8); ++i) {
        const Reading reading = m_hours.at(i).relativeHumidity;
        series.append(reading ? int(std::lround(*reading)) : 0);
    }

    const double later   = value(hourAt(3).relativeHumidity);
    const double reading = value(now.relativeHumidity);

    // How damp it feels is the dew point's to say. Eighty per cent of almost
    // nothing is still almost nothing: at -22° the air is dry whatever the
    // percentage reads, which is why the status is not taken from it alone.
    const double  dew = value(now.dewPoint);
    const QString feel = qIsNaN(dew)  ? QString()
                         : dew >= 21  ? tr("Muggy, sticky air.")
                         : dew >= 16  ? tr("The air feels sticky.")
                         : dew >= 10  ? tr("The air feels comfortable.")
                         : dew >= 0   ? tr("The air feels fresh.")
                                      : tr("Cold air like this holds little moisture.");

    m_humidity = QVariantMap{
        { QStringLiteral("value"), qIsNaN(reading) ? 0 : int(std::lround(reading)) },
        { QStringLiteral("reading"), readingOf(now.relativeHumidity, Units::Quantity::Percentage) },
        { QStringLiteral("dewReading"), readingOf(now.dewPoint, Units::Quantity::Temperature) },
        { QStringLiteral("unit"), QStringLiteral("%") },
        { QStringLiteral("dewPoint"), roundedDisplay(now.dewPoint, Units::Quantity::Temperature) },
        { QStringLiteral("dewUnit"), Units::instance()->symbol(Units::Quantity::Temperature) },
        { QStringLiteral("series"), series },
        { QStringLiteral("trend"), trendOf(reading, later, 3) },
        { QStringLiteral("status"), qIsNaN(reading)             ? noReading()
                                    : dew < 0 || reading < 40   ? tr("Dry")
                                    : reading < 80              ? tr("Normal")
                                    : dew < 10                  ? tr("Damp")
                                                                : tr("Humid") },
        { QStringLiteral("body"), feel },
    };
}

void ConditionsData::buildUv()
{
    const DailyPoint day  = today();
    const double     nowUv = value(m_observation.uvIndex);
    const double     maxUv = value(day.uvIndexMax);

    QDateTime peakAt;
    double    peak = -1;
    for (const HourlyPoint &hour : m_hours) {
        if (hour.time.toTimeZone(m_zone).date() != day.date || !hour.uvIndex)
            continue;
        if (*hour.uvIndex > peak) { peak = *hour.uvIndex; peakAt = hour.time; }
    }

    // The maximum, in the tense of its own hour.
    const double  most = qIsNaN(maxUv) ? peak : maxUv;
    const QString body =
        !peakAt.isValid() ? tr("No ultraviolet reading for today.")
        : most < 0.5      ? tr("The sun is too low for any UV today.")
        : isOver(peakAt)
            ? oneStop(tr("Today's maximum exposure was %1, at %2.")
                          .arg(uvBand(most).toLower(), sentenceTime(peakAt, m_zone)))
            : oneStop(tr("Today's maximum exposure is %1, expected at %2.")
                          .arg(uvBand(most).toLower(), sentenceTime(peakAt, m_zone)));

    m_uv = QVariantMap{
        { QStringLiteral("value"), qIsNaN(nowUv) ? 0 : int(std::lround(nowUv)) },
        { QStringLiteral("reading"), qIsNaN(nowUv) ? QStringLiteral("\u2014")
                                                    : QString::number(int(std::lround(nowUv))) },
        // 11 is where the WHO scale stops naming levels and starts saying
        // "extreme", which makes it the right ceiling for a bar.
        { QStringLiteral("max"), 11 },
        { QStringLiteral("band"), qIsNaN(nowUv) ? QString() : uvBand(nowUv) },
        { QStringLiteral("peakAt"), sentenceTime(peakAt, m_zone) },
        { QStringLiteral("trend"), trendOf(nowUv, value(hourAt(3).uvIndex), 0.5) },
        { QStringLiteral("status"), qIsNaN(nowUv) ? noReading() : uvBand(nowUv) },
        { QStringLiteral("body"), body },
    };
}

void ConditionsData::buildAirQuality()
{
    const AirQualityPoint &now = m_air.current;

    const double index = now.europeanAqi ? double(*now.europeanAqi) : qQNaN();
    const auto   worst = now.dominantPollutant();

    // Up, because the *index* is rising - which for air quality is the bad
    // direction. The trend tracks the number; the body says whether that is
    // good news. docs/10-design-system.md §10.5.
    double later = qQNaN();
    for (const AirQualityPoint &point : m_air.hourly) {
        if (point.time > m_now.addSecs(3 * 3600) && point.europeanAqi) {
            later = double(*point.europeanAqi);
            break;
        }
    }

    m_airQuality = QVariantMap{
        { QStringLiteral("value"), qIsNaN(index) ? 0 : int(index) },
        // The number as text, because 0 is a perfectly good European AQI and
        // "no air-quality product here" is not it. Every place that PRINTS the
        // index reads this; the numeric `value` above is for the ramps and the
        // bar, which need something finite to scale against.
        { QStringLiteral("reading"), qIsNaN(index) ? QStringLiteral("\u2014")
                                                   : QString::number(int(index)) },
        { QStringLiteral("max"), 100 },
        { QStringLiteral("band"), qIsNaN(index) ? QString() : aqiBand(index) },
        { QStringLiteral("pollutant"),
          worst ? scales::pollutantLabel(pollutantId(*worst)) : QString() },
        { QStringLiteral("pollutantValue"),
          now.dominantConcentration().value_or(0.0) },
        { QStringLiteral("pollutantUnit"),
          worst ? pollutantUnit(*worst) : QString() },
        { QStringLiteral("trend"), trendOf(index, later, 3) },
        { QStringLiteral("status"), qIsNaN(index) ? tr("No reading") : aqiBand(index) },
        // Through pollutantLabel(), like the `pollutant` field six lines up.
        // `pollutantId(...).toUpper()` was a second, private copy of the same
        // table and it produced NITROGEN_DIOXIDE where the field beside it
        // said NO₂ - two spellings of one species, in one card, one of them a
        // machine identifier.
        { QStringLiteral("body"),
          worst ? tr("%1 is the main pollutant right now.")
                      .arg(scales::pollutantLabel(pollutantId(*worst)))
                : tr("No pollutant breakdown available here.") },
    };
}

void ConditionsData::buildVisibility()
{
    const Units *units = Units::instance();
    const double km    = value(m_observation.visibility);
    const double shown = display(m_observation.visibility, Units::Quantity::Visibility);

    QDateTime clearestAt;
    double    best = -1;
    for (int i = m_hourNow; i < qMin(int(m_hours.size()), m_hourNow + 12); ++i) {
        const Reading reading = m_hours.at(i).visibility;
        if (reading && *reading > best) { best = *reading; clearestAt = m_hours.at(i).time; }
    }

    const QString body = !clearestAt.isValid() ? tr("No visibility reading for the hours ahead.")
                         : isOver(clearestAt) || clearestAt <= m_now
                             ? tr("As clear now as it gets in the next 12 hours.")
                             : oneStop(tr("Clearest around %1.").arg(spokenTime(clearestAt)));

    m_visibility = QVariantMap{
        { QStringLiteral("value"), qIsNaN(shown) ? 0 : int(std::lround(shown)) },
        { QStringLiteral("reading"), readingOf(m_observation.visibility, Units::Quantity::Visibility) },
        { QStringLiteral("unit"), units->bareSymbol(Units::Quantity::Visibility) },
        // As far as a public forecast bothers to distinguish: past 20 km the
        // answer is just "you can see".
        { QStringLiteral("scaleMax"),
          int(std::lround(units->convert(Units::Quantity::Visibility, 20.0))) },
        { QStringLiteral("band"), visibilityBand(km) },
        { QStringLiteral("peak"),
          best < 0 ? 0 : int(std::lround(units->convert(Units::Quantity::Visibility, best))) },
        { QStringLiteral("peakAt"), sentenceTime(clearestAt, m_zone) },
        { QStringLiteral("trend"), trendOf(km, value(hourAt(3).visibility), 1) },
        { QStringLiteral("status"), qIsNaN(km) ? noReading() : visibilityBand(km) },
        { QStringLiteral("body"), body },
    };
}

void ConditionsData::buildPressure()
{
    const Units *units = Units::instance();
    const double hpa   = value(m_observation.pressureMsl);
    const double shown = display(m_observation.pressureMsl, Units::Quantity::Pressure);

    const double before = value(hourAt(-3).pressureMsl);
    const double after  = value(hourAt(3).pressureMsl);

    // One dead band for the way it has been going and the way it will go, or the
    // card says "Steady" over "Expected to fall" about a tenth of a hectopascal.
    constexpr double kSteady = 0.7;
    const QString    trend   = trendOf(before, hpa, kSteady);
    const QString    ahead   = trendOf(hpa, after, kSteady);
    const bool       slowly  = std::abs(hpa - before) < 2.0;

    // The line, unrounded: in inches of mercury a whole day of weather fits
    // inside one whole number, and rounded it was drawn as a level line. The
    // box is 995 to 1030 hPa and gives way to a series that leaves it.
    QVariantList series;
    double       floorHpa   = 995.0;
    double       ceilingHpa = 1030.0;
    for (int i = m_from; i < qMin(int(m_hours.size()), m_from + kContextBefore + kContextAfter); ++i) {
        const Reading reading = m_hours.at(i).pressureMsl;
        series.append(reading ? QVariant(units->convert(Units::Quantity::Pressure, *reading))
                              : QVariant());
        floorHpa   = qMin(floorHpa, reading.value_or(floorHpa) - (reading ? 2.0 : 0.0));
        ceilingHpa = qMax(ceilingHpa, reading.value_or(ceilingHpa) + (reading ? 2.0 : 0.0));
    }
    const int     decimals = units->decimals(Units::Quantity::Pressure);

    m_pressure = QVariantMap{
        { QStringLiteral("value"), qIsNaN(shown) ? QString()
                                                 : QString::number(shown, 'f', decimals) },
        { QStringLiteral("reading"), readingOf(m_observation.pressureMsl, Units::Quantity::Pressure) },
        { QStringLiteral("unit"), units->bareSymbol(Units::Quantity::Pressure) },
        { QStringLiteral("at"), tr("%1 (Now)").arg(m_observedAt) },
        { QStringLiteral("series"), series },
        { QStringLiteral("min"), units->convert(Units::Quantity::Pressure, floorHpa) },
        { QStringLiteral("max"), units->convert(Units::Quantity::Pressure, ceilingHpa) },
        { QStringLiteral("trend"), trend },
        { QStringLiteral("status"), qIsNaN(hpa) ? noReading()
                                    : trend == QLatin1String("up")
                                        ? (slowly ? tr("Rising slowly") : tr("Rising"))
                                    : trend == QLatin1String("down")
                                        ? (slowly ? tr("Falling slowly") : tr("Falling"))
                                        : tr("Steady") },
        { QStringLiteral("body"), qIsNaN(hpa) || qIsNaN(after) ? QString()
                                  : ahead == QLatin1String("up")
                                      ? tr("Expected to rise over the next 3 hours.")
                                  : ahead == QLatin1String("down")
                                      ? tr("Expected to fall over the next 3 hours.")
                                      : tr("Expected to hold steady.") },
    };
}

// ---- the sun and the moon -----------------------------------------------------------

void ConditionsData::buildSunMoon()
{
    const DailyPoint day       = today();
    const QDate      reference = m_now.toTimeZone(m_zone).date();

    // Minutes from local midnight, measured from ONE reference date - not from
    // each instant's own midnight. libclimat/domain/timeaxis.h exists for this:
    // above the Arctic circle in summer, sunrise is that day's midnight and
    // sunset is the *next* day's, and an arc measured from two midnights comes
    // out zero minutes long.
    const int riseMin = minutesFromLocalMidnight(day.sunrise, m_zone, reference);
    const int setMin  = minutesFromLocalMidnight(day.sunset, m_zone, reference);
    const int nowMin  = minutesFromLocalMidnight(m_now, m_zone, reference);

    // Whether the sun crosses the horizon at all. Read from the length of the day
    // and never from the two instants: above the polar circle Open-Meteo sends
    // midnight for both, which are perfectly good timestamps of nothing.
    const bool known    = day.sunrise.isValid() && day.sunset.isValid();
    const int  upMin    = day.daylightSeconds ? int(std::lround(*day.daylightSeconds / 60.0))
                          : known             ? qBound(0, setMin - riseMin, 1440)
                                              : 0;
    const bool neverUp  = known && upMin == 0;
    const bool alwaysUp = known && upMin >= 1440;
    const bool crosses  = known && !neverUp && !alwaysUp;

    // Solar noon. Halfway between the crossings where there are two, and from the
    // place's own longitude where there are none; that one ignores the equation
    // of time and can be a quarter of an hour out, on a curve with no figures on it.
    const int offsetMin = m_zone.isValid() ? m_zone.offsetFromUtc(m_now) / 60 : 0;
    const int transit   = crosses
        ? (riseMin + setMin) / 2
        : 720 + offsetMin - int(std::lround(m_forecast.coordinate.longitude * 4.0));

    // Two fields rather than one, because the sun and moon cards draw the suffix
    // smaller and beside the reading - see DetailSunCard.qml. Under a 24-hour
    // clock `suffix` is empty and `hhmm` carries the whole reading, so the card
    // degrades to one field rather than to a stray "PM".
    //
    // The arithmetic that used to be here is in app/viewmodels/timeformat.cpp,
    // together with the note about QLocale's "h" being a 24-hour hour unless the
    // format string also carries AP - which is what produced "20:42 PM" on every
    // sunset after noon the first time this was written.
    const auto hhmm = [&](const QDateTime &instant) {
        return instant.isValid()
                   ? TimeFormat::instance()->clockBare(instant.toTimeZone(m_zone).time())
                   : QString();
    };
    const auto suffix = [&](const QDateTime &instant) {
        return instant.isValid()
                   ? TimeFormat::instance()->meridiem(instant.toTimeZone(m_zone).time())
                   : QString();
    };

    QString sunBody;
    if (!known)
        sunBody = tr("No sunrise or sunset from this forecast.");
    else if (neverUp)
        sunBody = tr("The sun does not rise here today.");
    else if (alwaysUp)
        sunBody = tr("The sun does not set here today.");
    else if (nowMin < riseMin)
        sunBody = oneStop(tr("The sun rises at %1, for %2 of daylight.")
                              .arg(sentenceTime(day.sunrise, m_zone), spokenLength(upMin)));
    else if (nowMin < setMin)
        sunBody = oneStop(tr("The sun is up for %1 today, setting at %2.")
                              .arg(spokenLength(upMin), sentenceTime(day.sunset, m_zone)));
    else
        sunBody = oneStop(tr("The sun was up for %1 today and set at %2.")
                              .arg(spokenLength(upMin), sentenceTime(day.sunset, m_zone)));

    const auto length = [](int minutes) {
        return tr("%1 h %2 min").arg(minutes / 60).arg(minutes % 60);
    };

    m_sun = QVariantMap{
        // Whether there is a path to draw at all.
        { QStringLiteral("available"), known },
        { QStringLiteral("riseMin"), crosses ? riseMin : kNoMinute },
        { QStringLiteral("setMin"), crosses ? setMin : kNoMinute },
        { QStringLiteral("nowMin"), nowMin },
        { QStringLiteral("upMin"), upMin },
        { QStringLiteral("transitMin"), transit },
        { QStringLiteral("riseLabel"), crosses ? hhmm(day.sunrise) : QString() },
        { QStringLiteral("riseSuffix"), crosses ? suffix(day.sunrise) : QString() },
        { QStringLiteral("setLabel"), crosses ? hhmm(day.sunset) : QString() },
        { QStringLiteral("setSuffix"), crosses ? suffix(day.sunset) : QString() },
        { QStringLiteral("dayLength"), !known     ? QString()
                                       : neverUp  ? tr("Down all day")
                                       : alwaysUp ? tr("Up all day")
                                                  : length(upMin) },
        { QStringLiteral("trend"), QStringLiteral("none") },
        { QStringLiteral("status"), !known     ? noReading()
                                    : neverUp  ? tr("Polar night")
                                    : alwaysUp ? tr("Midnight sun")
                                    : nowMin >= riseMin && nowMin < setMin ? tr("Daylight")
                                                                           : tr("Night") },
        { QStringLiteral("body"), sunBody },
    };

    // ---- the moon ---------------------------------------------------------------

    SkyPass       pass     = moonPass(m_forecast.daily, m_now);
    const Reading lit      = moonIllumination(day.moonPhase);

    // Near a pole the next crossing can be a week off. A clock time says today,
    // so a crossing past tomorrow is no crossing at all here.
    const auto near = [&](const QDateTime &when) {
        return when.isValid() && qAbs(reference.daysTo(when.toTimeZone(m_zone).date())) <= 1;
    };
    if (!near(pass.rise))
        pass.rise = {};
    if (!near(pass.set))
        pass.set = {};
    const bool    moonAlwaysUp = pass.up && !pass.set.isValid();
    const bool    moonAlwaysDown = pass.known && !pass.up && !pass.rise.isValid();
    const int     moonRise = minutesFromLocalMidnight(pass.rise, m_zone, reference);
    const int     moonSet  = minutesFromLocalMidnight(pass.set, m_zone, reference);
    const bool    whole    = pass.rise.isValid() && pass.set.isValid();
    const int     moonUp   = moonAlwaysUp ? 1440
                           : whole ? int(pass.rise.secsTo(pass.set) / 60) : 0;
    const bool    arcs     = whole && moonUp < 1440;
    // With no crossing to centre on, the phase says when the moon is highest: a
    // new moon at noon with the sun, a full one at midnight.
    const int     moonHigh = arcs ? (moonRise + moonSet) / 2
                                  : int(std::fmod(720.0 + day.moonPhase.value_or(0.0) * 1440.0,
                                                  1440.0));

    QStringList moonBody;
    if (lit)
        moonBody.append(tr("The moon is %1% illuminated.").arg(int(std::lround(*lit * 100))));
    if (moonAlwaysUp)
        moonBody.append(tr("It is up all day."));
    else if (moonAlwaysDown)
        moonBody.append(tr("It does not rise today."));
    else if (pass.up)
        moonBody.append(oneStop(tr("It is up now and sets at %1.").arg(spokenTime(pass.set))));
    else if (pass.known)
        moonBody.append(oneStop(tr("It rises at %1.").arg(spokenTime(pass.rise))));
    else if (lit)
        moonBody.append(tr("No moonrise or moonset in this forecast."));
    else
        moonBody.append(tr("This forecast has no moon times."));

    const QString phase = day.moonPhase
        ? ForecastData::moonPhaseLabel(moonPhaseName(day.moonPhase)) : QString();

    m_moon = QVariantMap{
        { QStringLiteral("available"), arcs || moonAlwaysUp || moonAlwaysDown },
        { QStringLiteral("riseMin"), moonRise },
        { QStringLiteral("setMin"), moonSet },
        { QStringLiteral("nowMin"), nowMin },
        { QStringLiteral("upMin"), moonUp },
        { QStringLiteral("transitMin"), moonHigh },
        { QStringLiteral("riseLabel"), hhmm(pass.rise) },
        { QStringLiteral("riseSuffix"), suffix(pass.rise) },
        { QStringLiteral("setLabel"), hhmm(pass.set) },
        { QStringLiteral("setSuffix"), suffix(pass.set) },
        { QStringLiteral("upLength"), arcs ? length(moonUp)
                                    : moonAlwaysUp ? tr("Up all day")
                                    : moonAlwaysDown ? tr("Down all day") : QString() },
        { QStringLiteral("phase"), phase },
        { QStringLiteral("illumination"), lit.value_or(0.0) },
        // Which limb is lit. The illuminated fraction cannot say: a waxing and
        // a waning gibbous are the same number and mirror images of each other,
        // and a disc drawn from the fraction alone gets one of the two
        // backwards for half of every month.
        { QStringLiteral("waxing"), isWaxing(day.moonPhase) },
        { QStringLiteral("trend"), QStringLiteral("none") },
        { QStringLiteral("status"), phase.isEmpty() ? noReading() : phase },
        { QStringLiteral("body"), moonBody.join(QLatin1Char(' ')) },
    };

    buildMoonPhase(day, reference);
}

// ---- the phase, as its own card ------------------------------------------------------

void ConditionsData::buildMoonPhase(const DailyPoint &day, const QDate &reference)
{
    if (!day.moonPhase)
        return;

    const Reading lit     = moonIllumination(day.moonPhase);
    const int     percent = int(std::lround(lit.value_or(0.0) * 100));
    const bool    waxing  = isWaxing(day.moonPhase);

    // The next full moon, from the provider's own phase readings where the
    // horizon reaches it and from the mean cycle where it does not - see
    // libclimat/domain/forecast.h, which explains which of the two answered and
    // how far out the second one can be.
    const std::optional<QDate> nextFull = nextFullMoon(m_forecast.daily, reference);

    // Days from today rather than a stamp, because "in 5 days" is the reading a
    // sentence wants and the date is the reading the card's own line wants, and
    // deriving one from the other in QML would put date arithmetic in a view.
    const int days = nextFull ? int(reference.daysTo(*nextFull)) : -1;

    m_moonPhase = QVariantMap{
        { QStringLiteral("available"), true },
        { QStringLiteral("illumination"), lit.value_or(0.0) },
        { QStringLiteral("percent"), percent },
        { QStringLiteral("waxing"), waxing },
        // Month and day, and no year: the far end of the fallback is a month
        // out, so a year would be the same one every time it was printed and
        // would take room from the part that varies.
        //
        // The pattern is translatable rather than fixed. "MMM d" localises the
        // month NAME and not the order, so every locale would read "Aug 28"
        // however it writes a date; a translator supplies "d. MMM" or "M月d日"
        // instead. The default is the reference's own order.
        { QStringLiteral("nextFullLabel"),
          nextFull ? QLocale().toString(
                         *nextFull,
                         tr("MMM d", "abbreviated month and day, for the next full moon"))
                   : QString() },
        { QStringLiteral("nextFullDays"), days },
        { QStringLiteral("trend"), QStringLiteral("none") },
        { QStringLiteral("status"),
          ForecastData::moonPhaseLabel(moonPhaseName(day.moonPhase)) },
        // Three sentences and not one with `%n` in it. Qt only chooses a plural
        // form from a TRANSLATION, so in the source language `%n day(s)` stays
        // literally "day(s)" - which is how the card came to read "It is full
        // again in 28 day(s)". Branching gives every language a whole sentence
        // to translate and gives this one the words it actually uses; the case
        // that made it necessary is `days == 1`, once every twenty-nine and a
        // half nights, which read "in 1 days".
        { QStringLiteral("body"),
          days < 0
              ? tr("The moon is %1% illuminated tonight.").arg(percent)
              : (days == 0
                     ? tr("The moon is %1% illuminated, and full tonight.").arg(percent)
                     : (days == 1
                            ? tr("The moon is %1% illuminated and %2. It is full tomorrow.")
                                  .arg(percent)
                                  .arg(waxing ? tr("waxing") : tr("waning"))
                            : tr("The moon is %1% illuminated and %2. It is full again in "
                                 "%3 days.")
                                  .arg(percent)
                                  .arg(waxing ? tr("waxing") : tr("waning"))
                                  .arg(days))) },
    };
}

// ---- pollen: gated, not computed ------------------------------------------------------

void ConditionsData::buildPollen(bool hasPollen)
{
    m_hasPollen = hasPollen;
    m_pollen[QStringLiteral("available")] = hasPollen;
    if (!hasPollen || m_air.hourly.isEmpty())
        return;

    // The hour we are in, from the air-quality series' own axis.
    const AirQualityPoint *point = nullptr;
    for (const AirQualityPoint &candidate : m_air.hourly) {
        if (candidate.time <= m_now)
            point = &candidate;
        else
            break;
    }
    if (point == nullptr || !point->pollen)
        return;

    // Grains per cubic metre, banded the way every European pollen service
    // bands them. The three shown are the three a European reader recognises;
    // alder, birch and olive are seasonal and out of season most of the year,
    // and a card with six rows of "Low" is a card nobody reads.
    struct Row { PollenSpecies species; const char *label; double moderate; double high; };
    static const Row rows[] = {
        { PollenSpecies::Grass,   QT_TR_NOOP("Grass"),   20, 50 },
        { PollenSpecies::Birch,   QT_TR_NOOP("Tree"),    20, 50 },
        { PollenSpecies::Ragweed, QT_TR_NOOP("Weed"),    10, 20 },
    };

    QVariantList items;
    double       worstLevel = 0;
    QString      worstName;
    QString      worstLabel = tr("Low");
    QString      worstTone  = QStringLiteral("good");

    for (const Row &row : rows) {
        const auto found = point->pollen->constFind(row.species);
        if (found == point->pollen->cend())
            continue;

        const double grains = *found;
        const bool   high   = grains >= row.high;
        const bool   medium = grains >= row.moderate;

        const QString label = high ? tr("High") : medium ? tr("Moderate") : tr("Low");
        const QString tone  = toneFor(!medium, medium && !high);
        const double  level = qBound(0.0, grains / (row.high * 2.0), 1.0);

        items.append(QVariantMap{ { QStringLiteral("name"), tr(row.label) },
                                  { QStringLiteral("label"), label },
                                  { QStringLiteral("tone"), tone },
                                  { QStringLiteral("level"), level } });

        if (level > worstLevel) {
            worstLevel = level;
            worstName  = tr(row.label);
            worstLabel = label;
            worstTone  = tone;
        }
    }

    if (items.isEmpty())
        return;

    m_pollen[QStringLiteral("band")]  = worstLabel;
    m_pollen[QStringLiteral("tone")]  = worstTone;
    m_pollen[QStringLiteral("main")]  = worstName;
    m_pollen[QStringLiteral("items")] = items;
    m_pollen[QStringLiteral("body")]  =
        worstTone == QLatin1String("good")
            ? tr("Pollen is low across the board today.")
            : tr("%1 pollen is the main allergen today. %2 risk for sensitive individuals.")
                  .arg(worstName, worstLabel);
}

// ---- activities: ours, and labelled as ours -------------------------------------------

void ConditionsData::buildActivities()
{
    // NOTHING PUBLISHES THIS. There is no "do I need an umbrella" product at
    // Open-Meteo, at MET Norway or anywhere else, so every row below is a rule
    // written here, applied to numbers that are on the same screen. The card
    // says so in its own subtitle; see MobileActivitiesCard.qml.
    //
    // Each rule is one line and each is deliberately dull. A verdict a reader
    // cannot reconstruct from what they can see is a verdict they cannot
    // disagree with, which is worse than a crude one.

    const CurrentConditions &now = m_observation;

    // ---- umbrella: the highest probability in the next twelve hours ---------
    //
    // An amount stands in for a source that sends no probability. Snow is left
    // out, because an umbrella is not what anybody takes into it.
    double wettest = 0;
    bool   snowy   = false;
    for (int i = m_hourNow; i < qMin(int(m_hours.size()), m_hourNow + 12); ++i) {
        const HourlyPoint &hour = m_hours.at(i);
        const double chance = hour.precipitationProbability.value_or(
            hour.precipitation.value_or(0.0) >= 0.3 ? 80.0 : 0.0);
        if (hour.weatherCode && precipitationTypeFor(*hour.weatherCode) == PrecipitationType::Snow)
            snowy = snowy || chance >= 30;
        else
            wettest = qMax(wettest, chance);
    }

    const QString umbrella = wettest >= 60 ? tr("Take one")
                             : wettest >= 30 ? tr("Maybe")
                                             : tr("No need");

    // ---- UV: the WHO band, as it stands now ---------------------------------
    const double uvNow = value(now.uvIndex);

    // ---- heat or cold: apparent temperature, which is the one that matters --
    //
    // A row whose reading is missing is left out. Every rule below reads NaN as
    // cold, and the card would have told a reader in July to wrap up.
    const double  feels = value(now.apparentTemperature ? now.apparentTemperature
                                                        : now.temperature);
    const bool    felt  = !qIsNaN(feels);
    const QString heat  = feels >= 32 || feels <= -20  ? tr("Take care")
                          : feels >= 27 || feels <= -5 ? tr("Caution")
                                                       : tr("Comfortable");

    // ---- clothing: apparent temperature again, in four bands ----------------
    const QString clothing = feels >= 24 ? tr("Light wear")
                             : feels >= 15 ? tr("A layer")
                             : feels >= 5  ? tr("A jacket")
                                           : tr("Wrap up");

    // ---- outdoors: the composite, and the only row that reads the others ----
    const bool wet   = wettest >= 50 || snowy;
    const bool burnt = uvNow >= 8;
    const bool harsh = feels >= 32 || feels <= -5;
    const QString outdoors = (wet || burnt || harsh) ? (wet && harsh ? tr("Poor") : tr("Fair"))
                                                     : tr("Good");

    m_activities.clear();
    if (felt) {
        m_activities.append(activity(tr("Outdoors"), outdoors,
                                     toneFor(outdoors == tr("Good"), outdoors == tr("Fair"))));
        m_activities.append(activity(tr("Clothing"), clothing,
                                     toneFor(feels >= 15 && feels < 27, true)));
        m_activities.append(activity(feels < 10 ? tr("Cold") : tr("Heat"), heat,
                                     toneFor(heat == tr("Comfortable"), heat == tr("Caution"))));
    }
    m_activities.append(activity(tr("Umbrella"), umbrella, toneFor(wettest < 30, wettest < 60)));
    if (!qIsNaN(uvNow))
        m_activities.append(activity(tr("UV index"), uvBand(uvNow),
                                     toneFor(uvNow < 6, uvNow < 8)));
}

// ---- the headline sentence -------------------------------------------------------------

void ConditionsData::buildSummary()
{
    const CurrentConditions &now = m_observation;
    const DailyPoint         day = today();
    const Units             *units = Units::instance();

    const bool    daylight  = now.isDay.value_or(true);
    const QString condition = now.weatherCode ? climat::conditionText(*now.weatherCode, daylight)
                                              : QString();

    // The next run of precipitation, if there is one in the next twelve hours,
    // and how hard it gets. Both come out of the same series the chart draws,
    // which is what stops the sentence and the wash under it disagreeing about
    // whether it is going to rain.
    // An onset, not merely the next wet hour: `from` names a time the reader is
    // meant to act on, and an hour that is already raining does not have one.
    // The scan therefore wants a wet hour whose predecessor was dry, which is
    // what makes the clause hold when the standing hour is itself wet - before,
    // a rain that had been falling since two o'clock was announced as starting
    // at five, which is the same sentence a forecast would use for a dry
    // afternoon.
    const auto wet = [this](int i) {
        return i >= 0 && i < m_hours.size()
            && m_hours.at(i).precipitation.value_or(0.0) >= 0.1;
    };

    int                startsAt = -1;
    QList<HourlyPoint> run;
    for (int i = m_hourNow + 1; i < qMin(int(m_hours.size()), m_hourNow + 13); ++i) {
        if (!wet(i)) {
            if (startsAt >= 0)
                break;
            continue;
        }
        if (startsAt < 0) {
            if (wet(i - 1))
                continue;   // the run we are already standing in
            startsAt = i;
        }
        run.append(m_hours.at(i));
    }

    // Assembled as whole sentences and joined. Each carries its own full stop,
    // and oneStop() above folds it into the one a 12-hour time already ends in.
    QStringList sentences;

    if (!condition.isEmpty())
        sentences.append(tr("%1 now.").arg(condition));

    if (startsAt >= 0) {
        sentences.append(oneStop(tr("%1 from %2.").arg(fallingText(run),
                                                       spokenTime(m_hours.at(startsAt).time))));
    }

    // The next extreme and not the day's. Once the peak is behind the reader the
    // figure they are waiting for is how cold the night gets.
    QDateTime peakAt;
    double    peak = -1e9;
    for (const HourlyPoint &hour : m_hours) {
        if (hour.time.toTimeZone(m_zone).date() == day.date && hour.temperature
            && *hour.temperature > peak) {
            peak   = *hour.temperature;
            peakAt = hour.time;
        }
    }
    if (day.temperatureMax && !isOver(peakAt)) {
        sentences.append(tr("The high will be %1.")
                             .arg(readingOf(day.temperatureMax, Units::Quantity::Temperature)));
    } else if (day.temperatureMax) {
        const QDateTime morning(day.date.addDays(1), QTime(8, 0), m_zone);
        Reading         low;
        for (int i = m_hourNow; i < m_hours.size() && m_hours.at(i).time <= morning; ++i) {
            const Reading reading = m_hours.at(i).temperature;
            if (reading && (!low || *reading < *low))
                low = reading;
        }
        if (low) {
            sentences.append(tr("The low tonight will be %1.")
                                 .arg(readingOf(low, Units::Quantity::Temperature)));
        }
    }

    m_current = QVariantMap{
        { QStringLiteral("conditionKind"),
          now.weatherCode
              ? conditionKindName(climat::conditionFor(*now.weatherCode, daylight))
              : QString() },
        { QStringLiteral("unitLabel"), units->bareSymbol(Units::Quantity::Temperature) },
        { QStringLiteral("summary"), sentences.join(QLatin1Char(' ')) },
    };
}

// ---- the two constants ------------------------------------------------------------------

QVariantList ConditionsData::order() const
{
    return { QStringLiteral("temperature"), QStringLiteral("feelsLike"),
             QStringLiteral("cloudCover"),  QStringLiteral("precipitation"),
             QStringLiteral("wind"),        QStringLiteral("humidity"),
             QStringLiteral("uv"),          QStringLiteral("airQuality"),
             QStringLiteral("visibility"),  QStringLiteral("pressure"),
             QStringLiteral("sun"),         QStringLiteral("moon"),
             QStringLiteral("moonPhase") };
}

QVariantMap ConditionsData::bands() const
{
    // Colour bands published by the relevant authority, normalised over each
    // card's own range. detaildata.js's table, moved rather than changed.
    return QVariantMap{
        { QStringLiteral("uv"),
          QVariantList{ stop(0.00, QStringLiteral("#5ec18a")), stop(0.27, QStringLiteral("#e8c73c")),
                        stop(0.50, QStringLiteral("#f5a02f")), stop(0.72, QStringLiteral("#d6484e")),
                        stop(1.00, QStringLiteral("#8b5fc4")) } },
        { QStringLiteral("aqi"),
          QVariantList{ stop(0.00, QStringLiteral("#4ec3c8")), stop(0.25, QStringLiteral("#5cc79a")),
                        stop(0.50, QStringLiteral("#e8c93f")), stop(0.75, QStringLiteral("#f08a45")),
                        stop(1.00, QStringLiteral("#c03050")) } },
        { QStringLiteral("visibility"),
          QVariantList{ stop(0.00, QStringLiteral("#5f8f78")), stop(0.50, QStringLiteral("#6fbf95")),
                        stop(1.00, QStringLiteral("#8fe0b4")) } },
    };
}
