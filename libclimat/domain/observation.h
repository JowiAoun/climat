// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: MPL-2.0
//
// What the weather is now, out of a forecast that may be hours old.
//
// A provider's `current` block is stamped to the quarter hour and is the better
// answer for an instant, such as the temperature at 4:47 instead of at four. It
// is only that while it is current. A cached response is served for as long as
// its freshness window allows, so the block inside it can be hours old.
//
// Measured on the recorded fixtures: Toronto's block says 06:30 against a
// recording at 12:28, so a reader of the block reported 15 °C and "Sunny" while
// the hourly series said 23 °C for the same instant.
//
// So within the hour it is the block, and otherwise it is the hour the reader is
// standing in, which is what the chart and the hourly list draw. The app's
// conditionsdata.cpp follows the same rule.

#pragma once

#include "libclimat/domain/forecast.h"

#include <QDateTime>

namespace climat {

// Empty when neither the block nor any hour covers `now`.
[[nodiscard]] CurrentConditions observationAt(const Forecast &forecast, const QDateTime &now);

} // namespace climat
