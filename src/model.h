// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Shared data types. All measurements use metric units as the base.
#pragma once

#include <string>
#include <vector>

struct Location {
    std::string place_id;
    std::string name;
    std::string context;
    std::string country_code;
    double latitude = 0.0;
    double longitude = 0.0;
};

struct CurrentConditions {
    double temperature = 0.0;       // Celsius
    double feels_like = 0.0;        // Celsius
    double dew_point = 0.0;         // Celsius
    double humidity = 0.0;          // percent
    double wind_speed = 0.0;        // km/h
    double wind_gust = 0.0;         // km/h (has_gust tells whether it is reported)
    bool has_gust = false;
    double wind_direction = 0.0;    // degrees the wind comes from
    double pressure = 0.0;          // hPa at mean sea level
    double pressure_change = 0.0;   // hPa
    double visibility = 0.0;        // km
    double uv_index = 0.0;
    double cloud_cover = 0.0;       // percent
    double precip_1h = 0.0;         // mm
    int icon_code = 32;
    bool is_night = false;
    std::string wind_cardinal;
    std::string phrase;
    std::string uv_description;
    std::string pressure_trend;
    std::string valid_local;        // ISO-like local time from the API
    std::string sunrise_local;
    std::string sunset_local;
};

struct HourPoint {
    double temperature = 0.0;
    double precip_chance = 0.0;
    double wind_speed = 0.0;
    int icon_code = 32;
    bool is_night = false;
    std::string time_local;
    std::string phrase;
};

struct DayPoint {
    std::string day_name;
    std::string date_iso;
    std::string narrative;
    int icon_code = 32;
    double high = 0.0;
    double low = 0.0;
    double precip_chance = 0.0;
    double wind_speed = 0.0;
};

struct WeatherAlert {
    std::string event;
    std::string headline;
    std::string severity;
    std::string expires_local;
    std::string source;
};

struct WeatherData {
    Location location;
    CurrentConditions current;
    std::vector<HourPoint> hours;
    std::vector<DayPoint> days;
    std::vector<WeatherAlert> alerts;
    std::string moon_phase;
    double moon_age = 0.0;
    std::string moonrise_local;
    std::string moonset_local;
    long long fetched_unix = 0;
};

struct WeatherResult {
    bool ok = false;
    WeatherData data;
    std::string error;
};

struct SearchResult {
    bool ok = false;
    std::vector<Location> locations;
    std::string error;
};
