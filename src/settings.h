// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Small, user-local settings that persist between runs.
#pragma once

#include "model.h"

// Most places the saved list can hold.
constexpr int kMaxSavedPlaces = 8;

// Store the place that loaded most recently. Returns false if it could not be written.
bool save_last_location(const Location& loc);

// Read the stored place. Returns false when no valid place is stored.
bool load_last_location(Location& out);

// Store and read the chosen unit system (true = Celsius).
bool save_units(bool metric);
bool load_units(bool& out);

// Minutes between automatic refreshes. 5, 10, 15 and 30 are valid.
constexpr int kRefreshMinutesDefault = 10;
bool save_refresh_minutes(int minutes);
bool load_refresh_minutes(int& out);

// Store and read the window frame in screen pixels: x, y, width, height.
bool save_window_rect(int x, int y, int width, int height);
bool load_window_rect(int& x, int& y, int& width, int& height);

// Store and read the saved places list, in order. The list is capped at
// kMaxSavedPlaces and duplicate place IDs are dropped.
bool save_places(const std::vector<Location>& places);
bool load_places(std::vector<Location>& out);

// Offline cache: the last good weather, so a failed load can still show data.
bool save_weather_cache(const WeatherData& data);
bool load_weather_cache(WeatherData& out);
