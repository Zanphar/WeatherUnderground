// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
#include "weather_api.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <regex>
#include <sstream>

#include "http.h"
#include "json.h"

namespace {

const char* kFallbackKey = "f6d2efe5720d47ea92efe5720df7eaa8";
const char* kApiBase = "https://api.weather.com";

bool is_hex_key(const std::string& key) {
    if (key.size() < 16 || key.size() > 64) return false;
    for (char c : key) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

// Look for a quoted key after one marker, for example "API_KEY":".
std::string key_after_marker(const std::string& body, const std::string& marker) {
    std::size_t pos = body.find(marker);
    if (pos == std::string::npos) return "";
    pos += marker.size();
    std::size_t end = body.find('"', pos);
    if (end == std::string::npos) return "";
    std::string key = body.substr(pos, end - pos);
    return is_hex_key(key) ? key : std::string();
}

std::string lat_lon(double lat, double lon) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.4f,%.4f", lat, lon);
    return buf;
}

}  // namespace

std::string trim_text(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string sanitize_filename(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
        else if (c == ' ' || c == '-' || c == '_') out.push_back('-');
    }
    while (!out.empty() && out.front() == '-') out.erase(out.begin());
    while (!out.empty() && out.back() == '-') out.pop_back();
    if (out.empty()) out = "weather";
    return out;
}

std::string WeatherService::url_encode(const std::string& text) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}

std::string WeatherService::ensure_api_key() {
    if (key_tried_) return api_key_;
    key_tried_ = true;
    key_from_page_ = false;
    api_key_ = kFallbackKey;

    // The public Weather Underground page carries the site's current API key.
    // Try several places, because the page markup can change between releases.
    HttpResult home = http_get("https://www.wunderground.com/");
    if (home.ok()) {
        const char* markers[] = {
            "\"API_KEY\":\"",
            "\"apiKey\":\"",
            "\"api_key\":\"",
            "\"key\":\"",
            "apiKey=",
        };
        for (const char* marker : markers) {
            std::string key = key_after_marker(home.body, marker);
            if (!key.empty()) {
                api_key_ = key;
                key_from_page_ = true;
                break;
            }
        }
    }
    return api_key_;
}

SearchResult WeatherService::search(const std::string& query) {
    std::string q = trim_text(query);
    if (q.empty()) return SearchResult{false, {}, "Type a city or postcode to search."};
    std::string key = ensure_api_key();
    SearchResult result = search_with_key(q, key);
    if (!result.ok || result.locations.empty()) {
        // A rotated key is the most likely cause; rediscover it once.
        if (!result.ok) {
            key_tried_ = false;
            api_key_.clear();
            std::string fresh = ensure_api_key();
            if (fresh != key) result = search_with_key(q, fresh);
        }
    }
    if (result.ok && result.locations.empty()) {
        result.ok = false;
        result.error = "No place matched '" + q + "'.";
    }
    return result;
}

SearchResult WeatherService::search_with_key(const std::string& query, const std::string& key) {
    std::string url = std::string(kApiBase) + "/v3/location/search?query=" + url_encode(query) +
                      "&language=en-US&locationType=city,airport,postCode&format=json&apiKey=" + key;
    HttpResult response = http_get(url);
    if (!response.error.empty()) return SearchResult{false, {}, "Could not reach Weather Underground: " + response.error};
    if (response.status == 401 || response.status == 403) {
        if (key == kFallbackKey && !key_from_page_)
            return SearchResult{false, {}, "The Weather Underground page no longer shows its data key, and the built-in key was refused."};
        return SearchResult{false, {}, "The Weather Underground lookup key was refused."};
    }
    if (response.status == 404) return SearchResult{true, {}, ""};
    if (response.status < 200 || response.status >= 300) {
        return SearchResult{false, {}, "Location lookup returned HTTP " + std::to_string(response.status) + "."};
    }
    std::string parse_error;
    Json root = Json::parse(response.body, &parse_error);
    if (!parse_error.empty()) return SearchResult{false, {}, "Location data was not valid JSON."};
    const Json& loc = root["location"];
    if (!loc.is_object()) return SearchResult{true, {}, ""};

    const Json& names = loc["displayName"];
    const Json& contexts = loc["displayContext"];
    const Json& places = loc["placeId"];
    const Json& countries = loc["countryCode"];
    const Json& lats = loc["latitude"];
    const Json& lons = loc["longitude"];
    const Json& types = loc["type"];
    const Json& admin = loc["adminDistrict"];
    const Json& country_names = loc["country"];

    std::vector<Location> out;
    for (std::size_t i = 0; i < names.size() && i < places.size() && out.size() < 6; ++i) {
        if (!names[i].is_string() || !places[i].is_string() || names[i].string().empty() || places[i].string().empty()) continue;
        std::string type = types.str_index(i);
        if (type == "pws") continue;  // Keep station-level noise out of the list.
        Location l;
        l.name = names[i].string();
        l.place_id = places[i].string();
        l.context = contexts.str_index(i);
        if (l.context.empty()) {
            std::string a = admin.str_index(i);
            std::string c = country_names.str_index(i);
            l.context = a.empty() ? c : (c.empty() ? a : a + ", " + c);
        }
        l.country_code = countries.str_index(i);
        l.latitude = lats.num_index(i, 0.0);
        l.longitude = lons.num_index(i, 0.0);
        bool duplicate = false;
        for (const Location& existing : out) {
            if (existing.place_id == l.place_id) { duplicate = true; break; }
        }
        if (!duplicate) out.push_back(std::move(l));
    }
    return SearchResult{true, std::move(out), ""};
}

WeatherResult WeatherService::load(const Location& location) {
    if (location.place_id.empty()) return WeatherResult{false, {}, "This location has no Weather Underground place ID."};
    std::string key = ensure_api_key();
    std::string params = "placeid=" + url_encode(location.place_id) + "&units=m&language=en-US&format=json&apiKey=" + key;
    const char* current_path = "/v3/wx/observations/current?";
    const char* hourly_path = "/v3/wx/forecast/hourly/2day?";
    const char* daily_path = "/v3/wx/forecast/daily/7day?";

    auto fetch_with = [&](const char* path, Json& out, std::string& error, const std::string& use_key) -> long {
        std::string query = "placeid=" + url_encode(location.place_id) + "&units=m&language=en-US&format=json&apiKey=" + use_key;
        HttpResult r = http_get(std::string(kApiBase) + path + query);
        if (!r.error.empty()) { error = "Could not reach Weather Underground: " + r.error; return r.status; }
        if (r.status == 401 || r.status == 403) {
            if (use_key == kFallbackKey && !key_from_page_)
                error = "The Weather Underground page no longer shows its data key, and the built-in key was refused.";
            else
                error = "The Weather Underground data key was refused.";
            return r.status;
        }
        if (r.status < 200 || r.status >= 300) { error = "Weather Underground returned HTTP " + std::to_string(r.status) + "."; return r.status; }
        std::string parse_error;
        out = Json::parse(r.body, &parse_error);
        if (!parse_error.empty()) { error = "Weather Underground returned data in a new format that this version cannot read."; return r.status; }
        return r.status;
    };

    Json cur, hourly, daily;
    std::string error;
    long status = fetch_with(current_path, cur, error, key);
    if (status == 401 || status == 403) {
        // A rotated key is the most likely cause; rediscover it once.
        key_tried_ = false;
        api_key_.clear();
        std::string fresh = ensure_api_key();
        if (fresh != key) {
            key = fresh;
            error.clear();
            status = fetch_with(current_path, cur, error, key);
        }
    }
    if (status < 200 || status >= 300) return WeatherResult{false, {}, error};
    fetch_with(hourly_path, hourly, error, key);
    if (!error.empty()) return WeatherResult{false, {}, error};

    // Severe-weather alerts for the place. No alerts (HTTP 204) is normal.
    // A failed alert request never fails the weather load.
    std::vector<WeatherAlert> alerts;
    if (location.latitude != 0.0 || location.longitude != 0.0) {
        std::string alerts_url = std::string(kApiBase) + "/v3/alerts/headlines?geocode=" +
                                 lat_lon(location.latitude, location.longitude) +
                                 "&language=en-US&format=json&apiKey=" + key;
        HttpResult ar = http_get(alerts_url);
        if (ar.error.empty() && ar.status >= 200 && ar.status < 300 && !ar.body.empty()) {
            std::string alert_error;
            Json root = Json::parse(ar.body, &alert_error);
            const Json& list = root["alerts"];
            for (std::size_t i = 0; i < list.size() && alerts.size() < 5; ++i) {
                const Json& item = list[i];
                WeatherAlert alert;
                alert.event = item.str_at("eventDescription");
                alert.headline = item.str_at("headlineText");
                alert.severity = item.str_at("severity");
                alert.expires_local = item.str_at("expireTimeLocal");
                alert.source = item.str_at("source");
                if (alert.event.empty() && alert.headline.empty()) continue;
                if (alert.headline.empty()) alert.headline = alert.event;
                bool duplicate = false;
                for (const WeatherAlert& existing : alerts) {
                    if (existing.event == alert.event && existing.headline == alert.headline) { duplicate = true; break; }
                }
                if (!duplicate) alerts.push_back(std::move(alert));
            }
        }
    }

    fetch_with(daily_path, daily, error, key);
    if (!error.empty()) return WeatherResult{false, {}, error};

    WeatherResult result;
    result.ok = true;
    WeatherData& w = result.data;
    w.location = location;
    w.fetched_unix = static_cast<long long>(std::time(nullptr));

    CurrentConditions& c = w.current;
    c.temperature = cur.num_at("temperature", 0.0);
    c.feels_like = cur.num_at("temperatureFeelsLike", c.temperature);
    c.dew_point = cur.num_at("temperatureDewPoint", 0.0);
    c.humidity = cur.num_at("relativeHumidity", 0.0);
    c.wind_speed = cur.num_at("windSpeed", 0.0);
    c.wind_gust = cur.num_at("windGust", 0.0);
    c.has_gust = cur.has_number("windGust") && !cur["windGust"].is_null();
    c.wind_direction = cur.num_at("windDirection", 0.0);
    c.pressure = cur.num_at("pressureMeanSeaLevel", cur.num_at("pressureAltimeter", 0.0));
    c.pressure_change = cur.num_at("pressureChange", 0.0);
    c.visibility = cur.num_at("visibility", 0.0);
    c.uv_index = cur.num_at("uvIndex", 0.0);
    c.cloud_cover = cur.num_at("cloudCover", 0.0);
    c.precip_1h = cur.num_at("precip1Hour", 0.0);
    c.icon_code = static_cast<int>(cur.num_at("iconCode", 32.0));
    c.is_night = cur.str_at("dayOrNight") == "N";
    c.wind_cardinal = cur.str_at("windDirectionCardinal");
    c.phrase = cur.str_at("wxPhraseLong", cur.str_at("wxPhraseShort", "Current conditions"));
    c.uv_description = cur.str_at("uvDescription");
    c.pressure_trend = cur.str_at("pressureTendencyTrend");
    c.valid_local = cur.str_at("validTimeLocal");
    c.sunrise_local = cur.str_at("sunriseTimeLocal");
    c.sunset_local = cur.str_at("sunsetTimeLocal");
    const Json& h_times = hourly["validTimeLocal"];
    for (std::size_t i = 0; i < h_times.size(); ++i) {
        HourPoint h;
        h.time_local = h_times.str_index(i);
        h.temperature = hourly["temperature"].num_index(i, c.temperature);
        h.precip_chance = hourly["precipChance"].num_index(i, 0.0);
        h.wind_speed = hourly["windSpeed"].num_index(i, 0.0);
        h.icon_code = static_cast<int>(hourly["iconCode"].num_index(i, c.icon_code));
        h.is_night = hourly["dayOrNight"].str_index(i) == "N";
        h.phrase = hourly["wxPhraseShort"].str_index(i);
        w.hours.push_back(std::move(h));
    }

    const Json& days_max = daily["temperatureMax"];
    const Json& days_min = daily["temperatureMin"];
    const Json& days_time = daily["validTimeLocal"];
    const Json& days_name = daily["dayOfWeek"];
    const Json& daypart = daily["daypart"].at(static_cast<std::size_t>(0));
    const Json& dp_icon = daypart["iconCode"];
    const Json& dp_precip = daypart["precipChance"];
    const Json& dp_narrative = daypart["narrative"];
    const Json& dp_wind = daypart["windSpeed"];

    std::size_t day_count = std::min<std::size_t>(8, days_max.size());
    day_count = std::min(day_count, days_min.size());
    for (std::size_t i = 0; i < day_count; ++i) {
        DayPoint d;
        d.day_name = days_name.str_index(i);
        d.date_iso = days_time.str_index(i);
        d.high = days_max.num_index(i, c.temperature);
        d.low = days_min.num_index(i, c.temperature);
        d.icon_code = static_cast<int>(dp_icon.num_index(i * 2, c.icon_code));
        d.precip_chance = dp_precip.num_index(i * 2, 0.0);
        d.narrative = dp_narrative.str_index(i * 2);
        d.wind_speed = dp_wind.num_index(i * 2, 0.0);
        w.days.push_back(std::move(d));
    }

    w.moon_phase = daily["moonPhase"].str_index(0);
    w.moon_age = daily["moonPhaseDay"].num_index(0, 0.0);
    w.moonrise_local = daily["moonriseTimeLocal"].str_index(0);
    w.moonset_local = daily["moonsetTimeLocal"].str_index(0);
    w.alerts = std::move(alerts);

    if (w.days.empty() || w.hours.empty()) {
        return WeatherResult{false, {}, "Weather Underground did not return a complete forecast for this place."};
    }
    return result;
}
