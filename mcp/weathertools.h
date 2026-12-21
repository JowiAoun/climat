// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The tools themselves: seven questions about the weather, all of them read-only.
//
//   search_places         what places have this name
//   list_saved_places     the places the reader keeps in the app
//   get_current_weather   now, today's range, and any warning in force
//   get_hourly_forecast   hour by hour, from now or for one date
//   get_daily_forecast    day by day, up to 16
//   get_weather_alerts    the official warnings, in full
//   get_air_quality       the index, the pollutants, and pollen in Europe
//
// ============================================================================
// WHAT AN ANSWER OWES THE MODEL THAT READS IT
//
// A model repeats what it is given, so every answer names the place it is for,
// the units it is in, the local time there and whose data it is. A reading the
// provider does not carry is left out. It is never sent as zero, because a zero
// would be repeated as a fact.
//
// An argument nobody defined is refused. A model that sent `city` and was
// answered with the weather at home would pass that on as the city's.

#pragma once

#include "mcp/server.h"

#include "libclimat/core/result.h"
#include "libclimat/domain/place.h"
#include "libclimat/domain/units.h"

#include <QObject>

#include <functional>
#include <optional>

namespace climat {
class Clock;
class IForwardGeocoder;
class IReverseGeocoder;
class LocationController;
class ProviderRegistry;
} // namespace climat

namespace climat::mcp {

// What the tools read from. Nothing here is owned.
struct Sources {
    Clock            *clock    = nullptr;
    ProviderRegistry *registry = nullptr;

    // Null when a recording is being played.
    LocationController *places  = nullptr;
    IForwardGeocoder   *search  = nullptr;
    // Names a bare pair of coordinates. Optional: without it they go unnamed.
    std::function<IReverseGeocoder *()> reverse;

    // The one place a recording knows about.
    std::optional<Place> recorded;

    // Asked on every call, because this process can outlive a visit to the
    // app's Preferences.
    std::function<units::Preset()> preferredUnits;
};

class WeatherTools : public QObject, public ToolHost
{
    Q_OBJECT

public:
    explicit WeatherTools(Sources sources, QObject *parent = nullptr);
    ~WeatherTools() override;

    [[nodiscard]] QJsonArray tools() const override;
    void call(const QString &name, const QJsonObject &arguments, Reply reply) override;

    // What a client may show the model about the server as a whole.
    [[nodiscard]] static QString instructions();

private:
    using PlaceReply = std::function<void(const Result<Place> &)>;

    void resolve(const QJsonObject &arguments, const PlaceReply &done);

    void searchPlaces(const QJsonObject &arguments, const Reply &reply);
    void savedPlaces(const Reply &reply);
    void currentWeather(const Place &place, const units::Preset &chosen, const Reply &reply);
    void hourlyForecast(const Place &place, const units::Preset &chosen,
                        const QJsonObject &arguments, const Reply &reply);
    void dailyForecast(const Place &place, const units::Preset &chosen,
                       const QJsonObject &arguments, const Reply &reply);
    void alerts(const Place &place, const Reply &reply);
    void airQuality(const Place &place, const Reply &reply);

    [[nodiscard]] QJsonObject credit(const QString &providerIds) const;

    Sources m_sources;
};

} // namespace climat::mcp
