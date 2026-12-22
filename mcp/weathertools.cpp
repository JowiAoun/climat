// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later

#include "weathertools.h"

#include "libclimat/core/clock.h"
#include "libclimat/domain/airquality.h"
#include "libclimat/domain/alert.h"
#include "libclimat/domain/forecast.h"
#include "libclimat/domain/hourconvention.h"
#include "libclimat/domain/observation.h"
#include "libclimat/domain/scales.h"
#include "libclimat/domain/weathercode.h"
#include "libclimat/places/locationcontroller.h"
#include "libclimat/providers/geocoding/igeocoder.h"
#include "libclimat/providers/registry.h"

#include <QLocale>
#include <QMap>
#include <QStringList>
#include <QTimeZone>

#include <cmath>
#include <memory>
#include <utility>

namespace climat::mcp {

namespace {

// Asked for once and kept in the shared cache, so every tool asks for the same
// sixteen days and a second question about a city costs no second request.
constexpr int kForecastDays   = 16;
constexpr int kAirQualityDays = 5;

constexpr int kDefaultHours = 24;
constexpr int kMostHours    = 72;
constexpr int kDefaultDays  = 7;
constexpr int kDefaultFound = 5;
constexpr int kMostFound    = 10;

// A bad night on the Prairies is a dozen warnings. Beyond this the answer says
// how many it left out.
constexpr int kMostAlerts = 20;

using Q = units::Quantity;

// ---- the definitions ----------------------------------------------------------

QJsonObject stringProperty(const QString &description)
{
    return { { QStringLiteral("type"), QStringLiteral("string") },
             { QStringLiteral("description"), description } };
}

QJsonObject numberProperty(const QString &description, double least, double most)
{
    return { { QStringLiteral("type"), QStringLiteral("number") },
             { QStringLiteral("description"), description },
             { QStringLiteral("minimum"), least },
             { QStringLiteral("maximum"), most } };
}

QJsonObject countProperty(const QString &description, int most, int fallback)
{
    return { { QStringLiteral("type"), QStringLiteral("integer") },
             { QStringLiteral("description"), description },
             { QStringLiteral("minimum"), 1 },
             { QStringLiteral("maximum"), most },
             { QStringLiteral("default"), fallback } };
}

QJsonObject placeProperties()
{
    return {
        { QStringLiteral("place"),
          stringProperty(QStringLiteral(
              "A town or city, with its region or country when the name is a common one: "
              "\"Toronto\", \"Portland, Maine\". Leave out both this and the coordinates to use "
              "the place that is open in the user's Climat app.")) },
        { QStringLiteral("latitude"),
          numberProperty(QStringLiteral("Degrees north. Use with longitude, instead of place."),
                         -90, 90) },
        { QStringLiteral("longitude"),
          numberProperty(QStringLiteral("Degrees east. Use with latitude, instead of place."),
                         -180, 180) },
    };
}

QJsonObject unitsProperty()
{
    return { { QStringLiteral("type"), QStringLiteral("string") },
             { QStringLiteral("enum"),
               QJsonArray{ QStringLiteral("metric"), QStringLiteral("imperial") } },
             { QStringLiteral("description"),
               QStringLiteral("Leave out to use the units the user chose in the app. The answer "
                              "names its units.") } };
}

QJsonObject merged(QJsonObject into, const QJsonObject &from)
{
    for (auto it = from.begin(); it != from.end(); ++it)
        into.insert(it.key(), it.value());
    return into;
}

QJsonObject tool(const QString &name, const QString &title, const QString &description,
                 const QJsonObject &properties, const QStringList &required, bool openWorld)
{
    QJsonObject schema{ { QStringLiteral("type"), QStringLiteral("object") },
                        { QStringLiteral("properties"), properties },
                        { QStringLiteral("additionalProperties"), false } };
    if (!required.isEmpty())
        schema.insert(QStringLiteral("required"), QJsonArray::fromStringList(required));

    return {
        { QStringLiteral("name"), name },
        { QStringLiteral("title"), title },
        { QStringLiteral("description"), description },
        { QStringLiteral("inputSchema"), schema },
        { QStringLiteral("annotations"),
          QJsonObject{ { QStringLiteral("title"), title },
                       { QStringLiteral("readOnlyHint"), true },
                       { QStringLiteral("destructiveHint"), false },
                       { QStringLiteral("idempotentHint"), true },
                       { QStringLiteral("openWorldHint"), openWorld } } },
    };
}

QJsonArray definitions()
{
    return {
        tool(QStringLiteral("get_current_weather"), QStringLiteral("Current weather"),
             QStringLiteral("The weather at a place now: temperature, feels like, wind, humidity, "
                            "sky and precipitation, with today's high and low, sunrise and sunset, "
                            "and the names of any official warnings in force."),
             merged(placeProperties(), { { QStringLiteral("units"), unitsProperty() } }), {}, true),

        tool(QStringLiteral("get_hourly_forecast"), QStringLiteral("Hourly forecast"),
             QStringLiteral("The forecast hour by hour. Starts at the current hour, or covers one "
                            "whole day when a date is given. Each time is the start of its hour, "
                            "in the place's own time zone."),
             merged(placeProperties(),
                    { { QStringLiteral("hours"),
                        countProperty(QStringLiteral("How many hours, from now. Not used with date."),
                                      kMostHours, kDefaultHours) },
                      { QStringLiteral("date"),
                        stringProperty(QStringLiteral(
                            "One day at the place, as YYYY-MM-DD, up to 15 days ahead.")) },
                      { QStringLiteral("units"), unitsProperty() } }),
             {}, true),

        tool(QStringLiteral("get_daily_forecast"), QStringLiteral("Daily forecast"),
             QStringLiteral("The forecast day by day, starting today: high and low, sky, "
                            "precipitation, wind, UV, sunrise and sunset."),
             merged(placeProperties(),
                    { { QStringLiteral("days"),
                        countProperty(QStringLiteral("How many days, counting today."),
                                      kForecastDays, kDefaultDays) },
                      { QStringLiteral("units"), unitsProperty() } }),
             {}, true),

        tool(QStringLiteral("get_weather_alerts"), QStringLiteral("Weather warnings"),
             QStringLiteral("The official warnings, watches and advisories in force at a place, "
                            "with their full text as issued. Covers Canada and the United States. "
                            "The answer says when a place is not covered, which is not the same "
                            "as having no warnings."),
             placeProperties(), {}, true),

        tool(QStringLiteral("get_air_quality"), QStringLiteral("Air quality"),
             QStringLiteral("The air quality at a place now: the European and US indexes, the "
                            "main pollutant and each concentration, pollen where it is measured "
                            "(Europe only), and the worst index expected on each of the next few "
                            "days."),
             placeProperties(), {}, true),

        tool(QStringLiteral("search_places"), QStringLiteral("Search for a place"),
             QStringLiteral("Find places by name, with their coordinates and time zones. Use it "
                            "when a name could mean several places, then pass the coordinates of "
                            "the right one to the other tools."),
             { { QStringLiteral("query"),
                 stringProperty(QStringLiteral("The name, at least two letters.")) },
               { QStringLiteral("limit"),
                 countProperty(QStringLiteral("How many places to return."), kMostFound,
                               kDefaultFound) } },
             { QStringLiteral("query") }, true),

        tool(QStringLiteral("list_saved_places"), QStringLiteral("Saved places"),
             QStringLiteral("The places the user saved in the Climat app, with home and the one "
                            "that is open marked."),
             {}, {}, false),
    };
}

// ---- reading arguments ----------------------------------------------------------

// The first thing wrong with `arguments` against the tool's own schema, or an
// empty string. Written against the schema so that what is refused is exactly
// what the definition says is not accepted.
QString problemWith(const QJsonObject &arguments, const QJsonObject &schema)
{
    const QJsonObject properties = schema.value(QLatin1String("properties")).toObject();

    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
        const QString key = it.key();
        if (!properties.contains(key)) {
            return properties.isEmpty()
                       ? QStringLiteral("This tool takes no arguments, and got \"%1\".").arg(key)
                       : QStringLiteral("There is no argument called \"%1\". Use: %2.")
                             .arg(key, properties.keys().join(QStringLiteral(", ")));
        }

        const QJsonObject property = properties.value(key).toObject();
        const QString     type     = property.value(QLatin1String("type")).toString();
        const QJsonValue  value    = it.value();

        if (type == QLatin1String("string")) {
            if (!value.isString())
                return QStringLiteral("%1 must be text.").arg(key);
            const QJsonArray allowed = property.value(QLatin1String("enum")).toArray();
            if (!allowed.isEmpty() && !allowed.contains(value)) {
                QStringList names;
                for (const QJsonValue &one : allowed)
                    names.append(one.toString());
                return QStringLiteral("%1 must be one of: %2.")
                    .arg(key, names.join(QStringLiteral(", ")));
            }
            continue;
        }

        const double least = property.value(QLatin1String("minimum")).toDouble();
        const double most  = property.value(QLatin1String("maximum")).toDouble();
        const double given = value.toDouble();
        const bool   whole = type == QLatin1String("integer");
        if (!value.isDouble() || (whole && std::floor(given) != given) || given < least
            || given > most) {
            return QStringLiteral("%1 must be a %2 from %3 to %4.")
                .arg(key, whole ? QStringLiteral("whole number") : QStringLiteral("number"))
                .arg(least)
                .arg(most);
        }
    }

    const QJsonArray required = schema.value(QLatin1String("required")).toArray();
    for (const QJsonValue &key : required) {
        if (arguments.value(key.toString()).toString().trimmed().isEmpty())
            return QStringLiteral("%1 is needed.").arg(key.toString());
    }
    return {};
}

int countOf(const QJsonObject &arguments, QLatin1String key, int fallback)
{
    return arguments.value(key).toInt(fallback);
}

QString sentenceFor(const Error &error)
{
    switch (error.kind()) {
    case ErrorKind::Network:
        return QStringLiteral("The weather service could not be reached. Check the internet "
                              "connection.");
    case ErrorKind::Timeout:
        return QStringLiteral("The weather service took too long to answer. Try again shortly.");
    case ErrorKind::RateLimited:
    case ErrorKind::ServerError:
        return QStringLiteral("The weather service is busy or down. Try again in a few minutes.");
    case ErrorKind::NotFound:
    case ErrorKind::Unsupported:
        return error.message();
    default:
        return QStringLiteral("The weather service could not answer: %1").arg(error.message());
    }
}

// ---- writing readings ------------------------------------------------------------

// Writes readings into one object, converted and rounded. An absent one is left
// out, so nothing here can turn a missing reading into a zero.
class Readings
{
public:
    explicit Readings(const units::Preset &chosen)
        : m_chosen(chosen)
    {
    }

    void put(const char *key, const Reading &canonical, Q quantity)
    {
        if (!canonical.has_value())
            return;
        const QString unit = unitFor(quantity);
        // One more decimal than the app shows for a temperature. A model asked
        // to compare two afternoons can use it.
        const int decimals = quantity == Q::Temperature || quantity == Q::Visibility
                                 ? 1
                                 : units::decimals(quantity, unit);
        number(key, units::convert(quantity, unit, *canonical), decimals);
    }

    void number(const char *key, double value, int decimals)
    {
        const double scale = std::pow(10.0, decimals);
        // Adding zero turns a negative zero into a plain one.
        m_out.insert(QLatin1String(key), std::round(value * scale) / scale + 0.0);
    }

    // Centimetres of snow, which is inches to a reader who measures rain in them.
    void snow(const char *key, const Reading &centimetres)
    {
        if (!centimetres.has_value())
            return;
        const bool inches = m_chosen.precipitation == QLatin1String("in");
        number(key, inches ? *centimetres / 2.54 : *centimetres, 1);
    }

    void text(const char *key, const QString &value)
    {
        if (!value.isEmpty())
            m_out.insert(QLatin1String(key), value);
    }

    void time(const char *key, const QDateTime &instant, const QTimeZone &zone)
    {
        if (instant.isValid())
            m_out.insert(QLatin1String(key), instant.toTimeZone(zone).toString(Qt::ISODate));
    }

    void wind(const Reading &speed, const Reading &gust, const Reading &degrees)
    {
        put("windSpeed", speed, Q::Wind);
        put("windGust", gust, Q::Wind);
        if (degrees.has_value())
            text("windFrom", scales::compassPoint(*degrees));
    }

    [[nodiscard]] QJsonObject object() const { return m_out; }

    [[nodiscard]] QString unitFor(Q quantity) const
    {
        switch (quantity) {
        case Q::Temperature:   return m_chosen.temperature;
        case Q::Wind:          return m_chosen.wind;
        case Q::Pressure:      return m_chosen.pressure;
        case Q::Visibility:    return m_chosen.visibility;
        case Q::Precipitation: return m_chosen.precipitation;
        default:               return {};
        }
    }

private:
    units::Preset m_chosen;
    QJsonObject   m_out;
};

QJsonObject unitNames(const units::Preset &chosen)
{
    return {
        { QStringLiteral("temperature"), units::symbol(Q::Temperature, chosen.temperature) },
        { QStringLiteral("wind"), units::symbol(Q::Wind, chosen.wind) },
        { QStringLiteral("pressure"), units::symbol(Q::Pressure, chosen.pressure) },
        { QStringLiteral("visibility"), units::symbol(Q::Visibility, chosen.visibility) },
        { QStringLiteral("precipitation"), units::symbol(Q::Precipitation, chosen.precipitation) },
        { QStringLiteral("snowfall"), chosen.precipitation == QLatin1String("in")
                                          ? QStringLiteral("in")
                                          : QStringLiteral("cm") },
    };
}

QString sky(const WeatherCode &code, const std::optional<bool> &isDay)
{
    return code.has_value() ? conditionText(*code, isDay.value_or(true)) : QString();
}

QJsonObject hourOf(const HourlyPoint &hour, const units::Preset &chosen, const QTimeZone &zone)
{
    Readings out(chosen);
    out.time("time", hour.time, zone);
    out.text("condition", sky(hour.weatherCode, hour.isDay));
    out.put("temperature", hour.temperature, Q::Temperature);
    out.put("feelsLike", hour.apparentTemperature, Q::Temperature);
    out.put("precipitationChancePercent", hour.precipitationProbability, Q::Percentage);
    out.put("precipitation", hour.precipitation, Q::Precipitation);
    // Only where there is some, or a July answer would carry 72 zeros.
    if (hour.snowfall.value_or(0.0) > 0.0)
        out.snow("snowfall", hour.snowfall);
    out.wind(hour.windSpeed, hour.windGust, hour.windDirection);
    out.put("humidityPercent", hour.relativeHumidity, Q::Percentage);
    out.put("cloudCoverPercent", hour.cloudCover, Q::Percentage);
    if (hour.uvIndex.has_value())
        out.number("uvIndex", *hour.uvIndex, 1);
    return out.object();
}

QJsonObject dayOf(const DailyPoint &day, const units::Preset &chosen, const QTimeZone &zone)
{
    Readings out(chosen);
    out.text("date", day.date.toString(Qt::ISODate));
    out.text("weekday", QLocale::c().dayName(day.date.dayOfWeek()));
    out.text("condition", sky(day.weatherCode, !day.sunNeverRises()));
    out.put("high", day.temperatureMax, Q::Temperature);
    out.put("low", day.temperatureMin, Q::Temperature);
    out.put("precipitationChancePercent", day.precipitationProbabilityMax, Q::Percentage);
    out.put("precipitation", day.precipitationSum, Q::Precipitation);
    if (day.snowfallSum.value_or(0.0) > 0.0)
        out.snow("snowfall", day.snowfallSum);
    out.wind(day.windSpeedMax, day.windGustMax, day.windDirectionDominant);
    if (day.uvIndexMax.has_value())
        out.number("uvIndexMax", *day.uvIndexMax, 1);
    // Midnight is what the provider sends on a day with no sunrise in it.
    if (day.sunNeverRises()) {
        out.text("sun", QStringLiteral("does not rise"));
    } else if (day.sunNeverSets()) {
        out.text("sun", QStringLiteral("does not set"));
    } else {
        out.time("sunrise", day.sunrise, zone);
        out.time("sunset", day.sunset, zone);
    }
    return out.object();
}

QJsonObject placeOf(const Place &place, const QTimeZone &zone)
{
    QJsonObject out;
    if (!place.name.isEmpty())
        out.insert(QStringLiteral("name"), place.name);
    if (!place.admin1.isEmpty())
        out.insert(QStringLiteral("region"), place.admin1);
    if (!place.country.isEmpty())
        out.insert(QStringLiteral("country"), place.country);
    out.insert(QStringLiteral("latitude"), place.coordinate.latitude);
    out.insert(QStringLiteral("longitude"), place.coordinate.longitude);
    const QString timeZone = zone.isValid() ? QString::fromUtf8(zone.id()) : place.timezone;
    if (!timeZone.isEmpty())
        out.insert(QStringLiteral("timeZone"), timeZone);
    return out;
}

QTimeZone zoneOf(const Forecast &forecast)
{
    return forecast.timeZone.isValid() ? forecast.timeZone : QTimeZone::utc();
}

ForecastRequest requestFor(const Place &place, int days)
{
    ForecastRequest request;
    request.coord    = place.coordinate;
    request.days     = days;
    request.timeZone = place.zone();
    return request;
}

// What can be said about warnings from one answer. Silence is never one of them:
// a model that hears nothing will say there are none.
QString warningState(const Result<AlertAnswer> &answer, int inForce)
{
    if (!answer) {
        return answer.errorKind() == ErrorKind::Unsupported
                   ? QStringLiteral("not covered: no warning service that Climat reads covers "
                                    "this place")
                   : QStringLiteral("unknown: the warning service could not be reached");
    }
    if (!answer.value().value.complete)
        return QStringLiteral("incomplete: one of the warning services could not be reached");
    return inForce > 0 ? QStringLiteral("in force") : QStringLiteral("none in force");
}

} // namespace

// ---- the host -----------------------------------------------------------------------

WeatherTools::WeatherTools(Sources sources, QObject *parent)
    : QObject(parent)
    , m_sources(std::move(sources))
{
}

WeatherTools::~WeatherTools() = default;

QString WeatherTools::instructions()
{
    return QStringLiteral(
        "Weather from the Climat app: current conditions, hourly and daily forecasts, official "
        "warnings and air quality, for anywhere. With no place given, a tool answers for the place "
        "that is open in the user's app. Times are local to the place. Each answer names its units "
        "and its source; credit the source when you show the data. Quote an official warning in "
        "its own words, and say so when a place is not covered or could not be checked.");
}

QJsonArray WeatherTools::tools() const
{
    static const QJsonArray all = definitions();
    return all;
}

void WeatherTools::call(const QString &name, const QJsonObject &arguments, Reply reply)
{
    QJsonObject      schema;
    const QJsonArray all = tools();
    for (const QJsonValue &one : all) {
        if (one.toObject().value(QLatin1String("name")).toString() == name)
            schema = one.toObject().value(QLatin1String("inputSchema")).toObject();
    }
    if (const QString problem = problemWith(arguments, schema); !problem.isEmpty()) {
        reply(ToolResult::failed(problem));
        return;
    }

    if (name == QLatin1String("search_places")) {
        searchPlaces(arguments, reply);
        return;
    }
    if (name == QLatin1String("list_saved_places")) {
        savedPlaces(reply);
        return;
    }

    units::Preset chosen = m_sources.preferredUnits ? m_sources.preferredUnits() : units::metric();
    const QString asked  = arguments.value(QLatin1String("units")).toString();
    if (asked == QLatin1String("metric"))
        chosen = units::metric();
    else if (asked == QLatin1String("imperial"))
        chosen = units::imperial();

    resolve(arguments, [this, name, chosen, arguments, reply](const Result<Place> &found) {
        if (!found) {
            reply(ToolResult::failed(sentenceFor(found.error())));
            return;
        }
        const Place &place = found.value();
        if (name == QLatin1String("get_current_weather"))
            currentWeather(place, chosen, reply);
        else if (name == QLatin1String("get_hourly_forecast"))
            hourlyForecast(place, chosen, arguments, reply);
        else if (name == QLatin1String("get_daily_forecast"))
            dailyForecast(place, chosen, arguments, reply);
        else if (name == QLatin1String("get_weather_alerts"))
            alerts(place, reply);
        else
            airQuality(place, reply);
    });
}

// ---- which place ---------------------------------------------------------------------

void WeatherTools::resolve(const QJsonObject &arguments, const PlaceReply &done)
{
    const QString asked     = arguments.value(QLatin1String("place")).toString().trimmed();
    const bool    latitude  = arguments.contains(QLatin1String("latitude"));
    const bool    longitude = arguments.contains(QLatin1String("longitude"));

    if (latitude != longitude) {
        done(Error(ErrorKind::NotFound, QStringLiteral("latitude and longitude go together.")));
        return;
    }
    if (latitude && !asked.isEmpty()) {
        done(Error(ErrorKind::NotFound,
                   QStringLiteral("Give a place or coordinates, and not both.")));
        return;
    }

    if (m_sources.recorded.has_value()) {
        const Place &recorded = *m_sources.recorded;
        if (latitude || (!asked.isEmpty() && !asked.startsWith(recorded.name, Qt::CaseInsensitive))) {
            done(Error(ErrorKind::NotFound,
                       QStringLiteral("This server is playing a recording of %1, and has no other "
                                      "place.").arg(recorded.label())));
            return;
        }
        done(recorded);
        return;
    }

    if (latitude) {
        Place place;
        place.coordinate = { arguments.value(QLatin1String("latitude")).toDouble(),
                             arguments.value(QLatin1String("longitude")).toDouble() };
        // The name is the nearest town's and the coordinates stay the caller's.
        if (IReverseGeocoder *reverse = m_sources.reverse ? m_sources.reverse() : nullptr) {
            if (const Result<ReverseMatch> match = reverse->reverse(place.coordinate)) {
                const Coordinate exact = place.coordinate;
                place                  = match.value().place;
                place.coordinate       = exact;
            }
        }
        done(place);
        return;
    }

    if (asked.isEmpty()) {
        m_sources.places->load();
        const Place current = m_sources.places->currentPlace();
        if (current.id != 0) {
            done(current);
            return;
        }
        done(Error(ErrorKind::NotFound,
                   QStringLiteral("No place was given, and none is saved in the Climat app. Pass "
                                  "a place.")));
        return;
    }

    GeocodeQuery query;
    query.name  = asked;
    query.count = 1;
    m_sources.search->search(query).then(this, [asked, done](const Result<QList<Place>> &found) {
        if (!found)
            done(found.error());
        else if (found.value().isEmpty())
            done(Error(ErrorKind::NotFound,
                       QStringLiteral("No place is called \"%1\". Check the spelling, or try "
                                      "search_places.").arg(asked)));
        else
            done(found.value().constFirst());
    });
}

// ---- the places ------------------------------------------------------------------------

void WeatherTools::searchPlaces(const QJsonObject &arguments, const Reply &reply)
{
    const QString name  = arguments.value(QLatin1String("query")).toString().trimmed();
    const int     count = countOf(arguments, QLatin1String("limit"), kDefaultFound);

    const auto answer = [reply](const QList<Place> &places) {
        QJsonArray out;
        for (const Place &place : places)
            out.append(placeOf(place, place.zone()));
        ToolResult result;
        result.data = {
            { QStringLiteral("places"), out },
            { QStringLiteral("source"),
              QJsonArray{ QJsonObject{
                  { QStringLiteral("credit"),
                    QStringLiteral("Place names from the GeoNames geographical database") },
                  { QStringLiteral("licence"), QStringLiteral("CC BY 4.0") },
                  { QStringLiteral("url"), QStringLiteral("https://www.geonames.org/") } } } },
        };
        reply(result);
    };

    if (m_sources.recorded.has_value()) {
        QList<Place> found;
        if (m_sources.recorded->name.startsWith(name, Qt::CaseInsensitive))
            found.append(*m_sources.recorded);
        answer(found);
        return;
    }

    GeocodeQuery query;
    query.name  = name;
    query.count = count;
    m_sources.search->search(query).then(this, [reply, answer](const Result<QList<Place>> &found) {
        if (!found)
            reply(ToolResult::failed(sentenceFor(found.error())));
        else
            answer(found.value());
    });
}

void WeatherTools::savedPlaces(const Reply &reply)
{
    QList<Place> places;
    qint64       open = 0;
    if (m_sources.recorded.has_value()) {
        places.append(*m_sources.recorded);
        open = m_sources.recorded->id;
    } else {
        m_sources.places->load();
        places = m_sources.places->places();
        open   = m_sources.places->currentPlace().id;
    }

    QJsonArray out;
    for (const Place &place : std::as_const(places)) {
        QJsonObject one = placeOf(place, place.zone());
        one.insert(QStringLiteral("home"), place.isHome);
        one.insert(QStringLiteral("open"), place.id == open);
        out.append(one);
    }
    ToolResult result;
    result.data = { { QStringLiteral("places"), out } };
    reply(result);
}

// ---- the weather -------------------------------------------------------------------------

void WeatherTools::currentWeather(const Place &place, const units::Preset &chosen,
                                  const Reply &reply)
{
    // Asked for together and answered together. The forecast is the answer and
    // the warnings are a part of it that is allowed to be missing.
    struct Pending {
        std::optional<Result<ForecastAnswer>> forecast;
        std::optional<Result<AlertAnswer>>    alerts;
    };
    auto pending = std::make_shared<Pending>();

    const auto finish = [this, pending, place, chosen, reply] {
        if (!pending->forecast.has_value() || !pending->alerts.has_value())
            return;
        if (!*pending->forecast) {
            reply(ToolResult::failed(sentenceFor(pending->forecast->error())));
            return;
        }

        const Forecast         &forecast = pending->forecast->value().value;
        const QTimeZone         zone     = zoneOf(forecast);
        const QDateTime         now      = m_sources.clock->now();
        const CurrentConditions c        = observationAt(forecast, now);

        Readings out(chosen);
        out.text("condition", sky(c.weatherCode, c.isDay));
        out.put("temperature", c.temperature, Q::Temperature);
        out.put("feelsLike", c.apparentTemperature, Q::Temperature);
        out.put("humidityPercent", c.relativeHumidity, Q::Percentage);
        out.put("dewPoint", c.dewPoint, Q::Temperature);
        out.wind(c.windSpeed, c.windGust, c.windDirection);
        out.put("precipitationThisHour", c.precipitation, Q::Precipitation);
        out.put("pressure", c.pressureMsl, Q::Pressure);
        out.put("cloudCoverPercent", c.cloudCover, Q::Percentage);
        out.put("visibility", c.visibility, Q::Visibility);
        if (c.uvIndex.has_value())
            out.number("uvIndex", *c.uvIndex, 1);
        if (out.object().isEmpty()) {
            reply(ToolResult::failed(
                QStringLiteral("The forecast for this place has no reading for the present.")));
            return;
        }
        out.time("observedAt", c.time, zone);

        QJsonObject today;
        const QDate date = now.toTimeZone(zone).date();
        for (const DailyPoint &day : forecast.daily) {
            if (day.date == date)
                today = dayOf(day, chosen, zone);
        }

        QJsonArray warnings;
        QString    warnedBy;
        if (*pending->alerts) {
            warnedBy = pending->alerts->value().servedBy;
            const QList<Alert> inForce = pending->alerts->value().value.displayableAt(now);
            for (const Alert &alert : inForce) {
                Readings one(chosen);
                one.text("event", alert.event);
                one.text("severity", alertSeverityName(alert.severity));
                one.time("ends", alert.hazardEnd(), zone);
                warnings.append(one.object());
            }
        }

        QJsonArray source = credit(pending->forecast->value().servedBy)
                                .value(QLatin1String("source")).toArray();
        if (!warnings.isEmpty()) {
            const QJsonArray more = credit(warnedBy).value(QLatin1String("source")).toArray();
            for (const QJsonValue &one : more)
                source.append(one);
        }

        ToolResult result;
        result.data = {
            { QStringLiteral("place"), placeOf(place, zone) },
            { QStringLiteral("localTime"), now.toTimeZone(zone).toString(Qt::ISODate) },
            { QStringLiteral("units"), unitNames(chosen) },
            { QStringLiteral("current"), out.object() },
            { QStringLiteral("today"), today },
            { QStringLiteral("warningStatus"),
              warningState(*pending->alerts, int(warnings.size())) },
            { QStringLiteral("warnings"), warnings },
            { QStringLiteral("source"), source },
        };
        reply(result);
    };

    m_sources.registry->fetchForecast(requestFor(place, kForecastDays))
        .then(this, [pending, finish](const Result<ForecastAnswer> &answer) {
            pending->forecast = answer;
            finish();
        });

    AlertRequest request;
    request.coord = place.coordinate;
    m_sources.registry->fetchAlerts(request).then(
        this, [pending, finish](const Result<AlertAnswer> &answer) {
            pending->alerts = answer;
            finish();
        });
}

void WeatherTools::hourlyForecast(const Place &place, const units::Preset &chosen,
                                  const QJsonObject &arguments, const Reply &reply)
{
    const int     count    = countOf(arguments, QLatin1String("hours"), kDefaultHours);
    const QString dateText = arguments.value(QLatin1String("date")).toString();
    const QDate   date     = QDate::fromString(dateText, Qt::ISODate);
    if (!dateText.isEmpty() && !date.isValid()) {
        reply(ToolResult::failed(QStringLiteral("date must look like 2026-07-04.")));
        return;
    }

    m_sources.registry->fetchForecast(requestFor(place, kForecastDays))
        .then(this, [this, place, chosen, count, date, reply](const Result<ForecastAnswer> &answer) {
            if (!answer) {
                reply(ToolResult::failed(sentenceFor(answer.error())));
                return;
            }

            const Forecast  &forecast = answer.value().value;
            const QTimeZone  zone     = zoneOf(forecast);
            const QDateTime  now      = m_sources.clock->now();

            QJsonArray hours;
            QDate      first;
            QDate      last;
            const QList<HourlyPoint> all = asHourStarting(forecast.hourly);
            for (const HourlyPoint &hour : all) {
                if (!hour.time.isValid())
                    continue;
                const QDate on = hour.time.toTimeZone(zone).date();
                if (!first.isValid())
                    first = on;
                last = on;
                const bool wanted = date.isValid()
                                        ? on == date
                                        : hour.time.addSecs(3600) > now && hours.size() < count;
                if (wanted)
                    hours.append(hourOf(hour, chosen, zone));
            }
            if (hours.isEmpty()) {
                reply(ToolResult::failed(
                    first.isValid() && date.isValid()
                        ? QStringLiteral("There is no forecast for %1. This one runs from %2 to %3.")
                              .arg(date.toString(Qt::ISODate), first.toString(Qt::ISODate),
                                   last.toString(Qt::ISODate))
                        : QStringLiteral("The forecast for this place has no hours in it.")));
                return;
            }

            ToolResult result;
            result.data = credit(answer.value().servedBy);
            result.data.insert(QStringLiteral("place"), placeOf(place, zone));
            result.data.insert(QStringLiteral("localTime"),
                               now.toTimeZone(zone).toString(Qt::ISODate));
            result.data.insert(QStringLiteral("units"), unitNames(chosen));
            result.data.insert(QStringLiteral("hours"), hours);
            reply(result);
        });
}

void WeatherTools::dailyForecast(const Place &place, const units::Preset &chosen,
                                 const QJsonObject &arguments, const Reply &reply)
{
    const int count = countOf(arguments, QLatin1String("days"), kDefaultDays);

    m_sources.registry->fetchForecast(requestFor(place, kForecastDays))
        .then(this, [this, place, chosen, count, reply](const Result<ForecastAnswer> &answer) {
            if (!answer) {
                reply(ToolResult::failed(sentenceFor(answer.error())));
                return;
            }

            const Forecast  &forecast = answer.value().value;
            const QTimeZone  zone     = zoneOf(forecast);
            const QDateTime  now      = m_sources.clock->now();
            const QDate      today    = now.toTimeZone(zone).date();

            QJsonArray days;
            for (const DailyPoint &day : forecast.daily) {
                if (day.date.isValid() && day.date >= today && days.size() < count)
                    days.append(dayOf(day, chosen, zone));
            }
            if (days.isEmpty()) {
                reply(ToolResult::failed(
                    QStringLiteral("The forecast for this place has no days in it.")));
                return;
            }

            ToolResult result;
            result.data = credit(answer.value().servedBy);
            result.data.insert(QStringLiteral("place"), placeOf(place, zone));
            result.data.insert(QStringLiteral("localTime"),
                               now.toTimeZone(zone).toString(Qt::ISODate));
            result.data.insert(QStringLiteral("units"), unitNames(chosen));
            result.data.insert(QStringLiteral("days"), days);
            reply(result);
        });
}

// ---- the warnings --------------------------------------------------------------------------

void WeatherTools::alerts(const Place &place, const Reply &reply)
{
    AlertRequest request;
    request.coord = place.coordinate;

    m_sources.registry->fetchAlerts(request).then(
        this, [this, place, reply](const Result<AlertAnswer> &answer) {
            // A service that did not answer is a failure here, where the
            // warnings are the whole question. A place nobody covers is an
            // answer.
            if (!answer && answer.errorKind() != ErrorKind::Unsupported) {
                reply(ToolResult::failed(
                    QStringLiteral("The warnings could not be checked, so there may be some in "
                                   "force. %1").arg(sentenceFor(answer.error()))));
                return;
            }

            QTimeZone zone = place.zone();
            if (!zone.isValid())
                zone = QTimeZone::utc();
            const QDateTime now = m_sources.clock->now();

            QList<Alert> inForce;
            ToolResult   result;
            if (answer) {
                inForce     = answer.value().value.displayableAt(now);
                result.data = credit(answer.value().servedBy);
            }

            // The issuer's own words, whole. The licences they are published
            // under ask that a warning is not altered.
            QJsonArray out;
            for (const Alert &alert : std::as_const(inForce)) {
                if (out.size() == kMostAlerts)
                    break;
                Readings one(units::metric());
                one.text("event", alert.event);
                one.text("headline", alert.headline);
                one.text("severity", alertSeverityName(alert.severity));
                one.text("urgency", alertUrgencyName(alert.urgency));
                one.text("certainty", alertCertaintyName(alert.certainty));
                one.text("area", alert.areaDescription);
                one.text("issuedBy", alert.senderName);
                one.time("issued", alert.sent, zone);
                one.time("starts", alert.onset, zone);
                one.time("ends", alert.hazardEnd(), zone);
                one.text("description", alert.description);
                one.text("instruction", alert.instruction);
                one.text("url", alert.web.toString());
                out.append(one.object());
            }

            result.data.insert(QStringLiteral("place"), placeOf(place, zone));
            result.data.insert(QStringLiteral("localTime"),
                               now.toTimeZone(zone).toString(Qt::ISODate));
            result.data.insert(QStringLiteral("warningStatus"),
                               warningState(answer, int(inForce.size())));
            result.data.insert(QStringLiteral("warnings"), out);
            if (inForce.size() > out.size())
                result.data.insert(QStringLiteral("leftOut"), int(inForce.size() - out.size()));
            reply(result);
        });
}

// ---- the air ---------------------------------------------------------------------------------

void WeatherTools::airQuality(const Place &place, const Reply &reply)
{
    m_sources.registry->fetchAirQuality(requestFor(place, kAirQualityDays))
        .then(this, [this, place, reply](const Result<AirQualityAnswer> &answer) {
            if (!answer) {
                reply(ToolResult::failed(sentenceFor(answer.error())));
                return;
            }

            const AirQuality &air  = answer.value().value;
            const QTimeZone   zone = air.timeZone.isValid() ? air.timeZone : QTimeZone::utc();
            const QDateTime   now  = m_sources.clock->now();

            // The same rule as the weather: the block while it is current, and
            // the hour the reader is standing in once it is not.
            const AirQualityPoint *point = &air.current;
            if (!air.current.time.isValid() || qAbs(air.current.time.secsTo(now)) > 3600) {
                point = nullptr;
                for (const AirQualityPoint &hour : air.hourly) {
                    if (hour.time.isValid() && hour.time <= now)
                        point = &hour;
                }
            }
            if (point == nullptr || (!point->europeanAqi && !point->usAqi
                                     && point->pollutants.isEmpty())) {
                reply(ToolResult::failed(
                    QStringLiteral("There is no air quality reading for this place.")));
                return;
            }

            Readings current(units::metric());
            current.time("time", point->time, zone);
            if (point->europeanAqi) {
                current.number("europeanAqi", *point->europeanAqi, 0);
                current.text("europeanAqiBand", scales::aqiBand(*point->europeanAqi));
            }
            if (point->usAqi)
                current.number("usAqi", *point->usAqi, 0);
            if (const std::optional<Pollutant> worst = point->dominantPollutant())
                current.text("mainPollutant", pollutantId(*worst));

            QJsonObject pollutants;
            for (auto it = point->pollutants.cbegin(); it != point->pollutants.cend(); ++it) {
                pollutants.insert(pollutantId(it.key()),
                                  QStringLiteral("%1 %2").arg(units::figure(it.value(), 1),
                                                              pollutantUnit(it.key())));
            }

            // Pollen comes with the hours and not with the current block.
            QJsonObject pollen;
            for (const AirQualityPoint &hour : air.hourly) {
                if (!hour.time.isValid() || hour.time > now || !hour.pollen)
                    continue;
                pollen = {};
                for (auto it = hour.pollen->cbegin(); it != hour.pollen->cend(); ++it)
                    pollen.insert(pollenSpeciesId(it.key()),
                                  QStringLiteral("%1 grains/m³").arg(units::figure(it.value(), 1)));
            }

            QMap<QDate, int> worstByDay;
            for (const AirQualityPoint &hour : air.hourly) {
                if (!hour.time.isValid() || !hour.europeanAqi || hour.time.addSecs(3600) <= now)
                    continue;
                int &worst = worstByDay[hour.time.toTimeZone(zone).date()];
                worst      = qMax(worst, *hour.europeanAqi);
            }
            QJsonArray ahead;
            for (auto it = worstByDay.cbegin(); it != worstByDay.cend(); ++it) {
                ahead.append(QJsonObject{
                    { QStringLiteral("date"), it.key().toString(Qt::ISODate) },
                    { QStringLiteral("worstEuropeanAqi"), it.value() },
                    { QStringLiteral("band"), scales::aqiBand(it.value()) } });
            }

            ToolResult result;
            result.data = credit(answer.value().servedBy);
            result.data.insert(QStringLiteral("place"), placeOf(place, zone));
            result.data.insert(QStringLiteral("localTime"),
                               now.toTimeZone(zone).toString(Qt::ISODate));
            result.data.insert(QStringLiteral("current"), current.object());
            result.data.insert(QStringLiteral("pollutants"), pollutants);
            if (!pollen.isEmpty())
                result.data.insert(QStringLiteral("pollen"), pollen);
            result.data.insert(QStringLiteral("daysAhead"), ahead);
            reply(result);
        });
}

// ---- the credit --------------------------------------------------------------------------------

// { "source": [ … ] }, one entry for each provider that answered. The data is
// free because it is credited, so the credit travels with it.
QJsonObject WeatherTools::credit(const QString &providerIds) const
{
    QJsonArray                     out;
    const QStringList              ids = providerIds.split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QList<const IProvider *> all = m_sources.registry->providers();
    for (const QString &id : ids) {
        for (const IProvider *provider : all) {
            if (provider->id() != id.trimmed())
                continue;
            const Attribution credit = provider->attribution();
            out.append(QJsonObject{
                { QStringLiteral("credit"), credit.creditLine },
                { QStringLiteral("licence"), credit.licenceName },
                { QStringLiteral("url"), credit.homepage.toString() } });
            break;
        }
    }
    return { { QStringLiteral("source"), out } };
}

} // namespace climat::mcp
