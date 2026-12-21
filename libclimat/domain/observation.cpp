// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: MPL-2.0

#include "observation.h"

#include "hourconvention.h"

#include <QList>

namespace climat {

CurrentConditions observationAt(const Forecast &forecast, const QDateTime &now)
{
    const CurrentConditions &block = forecast.current;
    const QList<HourlyPoint>  hours = asHourStarting(forecast.hourly);

    // The hour the reader is standing in, whether or not the block is usable -
    // because it is needed in both branches.
    const HourlyPoint *standing = nullptr;
    for (int i = hours.size() - 1; i >= 0; --i) {
        const HourlyPoint &hour = hours.at(i);
        if (hour.time.isValid() && hour.time <= now) {
            standing = &hour;
            break;
        }
    }

    if (block.time.isValid() && qAbs(block.time.secsTo(now)) <= 3600) {
        CurrentConditions live = block;

        // Even a current block does not get the last word on these two, and
        // conditionsdata.cpp says why at length: a weather code describes a
        // STRETCH of weather rather than a moment, which is why the hourly
        // series shifts it, and the block's `precipitation` is the PRECEDING
        // hour where the series is the hour starting. Two conventions in one
        // process is how "Mainly sunny" came to sit above a Now column drawing
        // heavy rain - measured on five of twelve cities in one afternoon.
        //
        // So the block is trusted for the instants it is genuinely better at
        // and the interval fields come from the interval.
        if (standing != nullptr) {
            live.weatherCode   = standing->weatherCode;
            live.precipitation = standing->precipitation;
        }
        return live;
    }

    // Not current. Rebuilt from the hour, exactly as the app does.
    if (standing == nullptr) {
        // No hour covers `now` either - a forecast with no usable series at
        // all. Empty, rather than the stale block this function exists to
        // suppress; the app leaves the observation empty here too.
        return {};
    }

    CurrentConditions rebuilt;
    rebuilt.time                = standing->time;
    rebuilt.temperature         = standing->temperature;
    rebuilt.apparentTemperature = standing->apparentTemperature;
    rebuilt.relativeHumidity    = standing->relativeHumidity;
    rebuilt.dewPoint            = standing->dewPoint;
    rebuilt.precipitation       = standing->precipitation;
    rebuilt.windSpeed           = standing->windSpeed;
    rebuilt.windGust            = standing->windGust;
    rebuilt.windDirection       = standing->windDirection;
    rebuilt.pressureMsl         = standing->pressureMsl;
    rebuilt.cloudCover          = standing->cloudCover;
    rebuilt.visibility          = standing->visibility;
    rebuilt.uvIndex             = standing->uvIndex;
    rebuilt.weatherCode         = standing->weatherCode;
    rebuilt.isDay               = standing->isDay;
    return rebuilt;
}

} // namespace climat
