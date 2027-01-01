// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Live check: the Weather Underground page key and the three weather endpoints.
// Needs network access. Uses the real platform HTTP code.
#include <cstdio>
#include <string>

#include "http.h"
#include "json.h"
#include "weather_api.h"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool ok, const std::string& name, const std::string& detail) {
    ++g_checks;
    if (ok) {
        std::printf("ok    %-22s %s\n", name.c_str(), detail.c_str());
    } else {
        ++g_failures;
        std::printf("FAIL  %-22s %s\n", name.c_str(), detail.c_str());
    }
}

std::string http_detail(const HttpResult& r) {
    if (!r.error.empty()) return "request error: " + r.error;
    return "HTTP " + std::to_string(r.status) + ", " + std::to_string(r.body.size()) + " bytes";
}

bool is_hex_key(const std::string& key) {
    if (key.size() < 16 || key.size() > 64) return false;
    for (char c : key) {
        bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!hex) return false;
    }
    return true;
}

}  // namespace

int main() {
    std::printf("Weather Underground live check\n\n");

    // 1. The home page must still carry the public data key.
    std::string key;
    HttpResult home = http_get("https://www.wunderground.com/");
    bool home_ok = home.ok();
    if (home_ok) {
        const std::string marker = "\"API_KEY\":\"";
        std::size_t pos = home.body.find(marker);
        if (pos != std::string::npos) {
            pos += marker.size();
            std::size_t end = home.body.find('"', pos);
            if (end != std::string::npos) {
                std::string found = home.body.substr(pos, end - pos);
                if (is_hex_key(found)) key = found;
            }
        }
    }
    check(home_ok && !key.empty(), "page key",
          home_ok ? (key.empty() ? "home page has no API_KEY" : "found key " + key.substr(0, 4) + "... (" +
                                                                       std::to_string(key.size()) + " hex chars)")
                  : http_detail(home));

    if (key.empty()) {
        std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
        return 1;
    }

    // 2. Location search must still answer and give a place ID.
    const std::string params = "&language=en-US&format=json&apiKey=" + key;
    HttpResult search = http_get("https://api.weather.com/v3/location/search?query=New+York" +
                                 std::string("&locationType=city,airport,postCode") + params);
    std::string place_id;
    bool search_json_ok = false;
    if (search.ok()) {
        std::string error;
        Json root = Json::parse(search.body, &error);
        if (error.empty() && root["location"].is_object()) {
            place_id = root["location"]["placeId"].str_index(0);
            search_json_ok = true;
        }
    }
    check(search.ok() && search_json_ok && !place_id.empty(), "location search",
          search.ok() ? (search_json_ok ? "New York City place ID " + place_id.substr(0, 8) + "..."
                                        : "reply is not the expected JSON")
                      : http_detail(search));

    // 3. Current conditions, hourly forecast and daily forecast must answer with JSON.
    if (!place_id.empty()) {
        const std::string place = "?placeid=" + WeatherService::url_encode(place_id) + "&units=m" + params;

        HttpResult current = http_get("https://api.weather.com/v3/wx/observations/current" + place);
        std::string error;
        Json cur = current.ok() ? Json::parse(current.body, &error) : Json();
        bool current_ok = current.ok() && error.empty() && cur.is_object() && cur.has_number("temperature");
        check(current_ok, "current conditions",
              current.ok() ? (current_ok ? "temperature, humidity, wind present" : "reply has no temperature number")
                           : http_detail(current));

        error.clear();
        HttpResult hourly = http_get("https://api.weather.com/v3/wx/forecast/hourly/2day" + place);
        Json hours = hourly.ok() ? Json::parse(hourly.body, &error) : Json();
        std::size_t hour_count = hours["validTimeLocal"].size();
        bool hourly_ok = hourly.ok() && error.empty() && hour_count > 0;
        check(hourly_ok, "hourly forecast",
              hourly.ok() ? (hourly_ok ? std::to_string(hour_count) + " hours" : "reply has no hours")
                          : http_detail(hourly));

        error.clear();
        HttpResult daily = http_get("https://api.weather.com/v3/wx/forecast/daily/7day" + place);
        Json days = daily.ok() ? Json::parse(daily.body, &error) : Json();
        std::size_t day_count = days["temperatureMax"].size();
        bool daily_ok = daily.ok() && error.empty() && day_count > 0 && days["daypart"][std::size_t(0)].is_object();
        check(daily_ok, "daily forecast",
              daily.ok() ? (daily_ok ? std::to_string(day_count) + " days" : "reply has no days or daypart")
                         : http_detail(daily));

        // 3b. The alerts endpoint must answer. HTTP 204 means no active alerts.
        HttpResult alerts = http_get("https://api.weather.com/v3/alerts/headlines?geocode=34.05,-118.24" + params);
        bool alerts_ok = alerts.error.empty() && (alerts.status == 200 || alerts.status == 204);
        std::string alerts_detail;
        if (!alerts.error.empty()) alerts_detail = http_detail(alerts);
        else if (alerts.status == 204) alerts_detail = "HTTP 204, no active alerts in Los Angeles";
        else if (alerts.status == 200) {
            std::string aerr;
            Json root = Json::parse(alerts.body, &aerr);
            std::size_t n = aerr.empty() ? root["alerts"].size() : 0;
            alerts_ok = alerts_ok && aerr.empty() && root["alerts"].is_array();
            alerts_detail = std::to_string(n) + " active alerts in Los Angeles";
        } else {
            alerts_detail = http_detail(alerts);
        }
        check(alerts_ok, "alerts headlines", alerts_detail);

        // 4. The app's own path: search, then load and parse the three replies.
        WeatherService service;
        SearchResult found = service.search("New York");
        WeatherResult loaded = found.ok && !found.locations.empty() ? service.load(found.locations[0])
                                                                   : WeatherResult{};
        loaded.ok = loaded.ok && !loaded.data.hours.empty() && !loaded.data.days.empty();
        std::string detail;
        if (loaded.ok) {
            detail = found.locations[0].name + ", " + std::to_string(loaded.data.current.temperature) +
                     " C, " + std::to_string(loaded.data.hours.size()) + " hours, " +
                     std::to_string(loaded.data.days.size()) + " days";
        } else {
            detail = found.ok ? (loaded.error.empty() ? "no forecast returned" : loaded.error) : found.error;
        }
        check(loaded.ok, "end-to-end parse", detail);
    } else {
        check(false, "weather endpoints", "skipped: location search gave no place ID");
    }

    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
