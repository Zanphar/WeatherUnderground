// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Offline tests: the JSON reader and the weather parsers, on saved replies.
// Network calls are served by mock_http.cpp from the samples folder.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "json.h"
#include "mock_http.h"
#include "model.h"
#include "weather_api.h"

#ifndef WU_SAMPLE_DIR
#define WU_SAMPLE_DIR "tests/samples"
#endif

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool ok, const std::string& name) {
    ++g_checks;
    if (ok) {
        std::printf("ok    %s\n", name.c_str());
    } else {
        ++g_failures;
        std::printf("FAIL  %s\n", name.c_str());
    }
}

bool near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) <= eps; }

void json_tests() {
    std::string error;
    Json root = Json::parse(
        "{\"name\":\"New York\",\"temp\":2.5,\"neg\":-1,\"flag\":true,\"none\":null,"
        "\"list\":[1,2,3],\"nested\":{\"a\":[\"x\",\"y\"]}}",
        &error);
    check(error.empty() && root.is_object(), "json: parse object");
    check(root.str_at("name") == "New York", "json: string value");
    check(near(root.num_at("temp"), 2.5), "json: decimal number");
    check(near(root.num_at("neg"), -1.0), "json: negative number");
    check(root.at("flag").boolean(), "json: boolean true");
    check(root.at("none").is_null(), "json: null value");
    check(root["list"].size() == 3 && near(root["list"][std::size_t(1)].number(), 2.0), "json: array index");
    check(root["nested"]["a"][std::size_t(1)].string() == "y", "json: nested object and array");
    check(near(root["missing"].number(7.0), 7.0), "json: missing key uses fallback");
    check(root.str_at("flag", "fb") == "fb", "json: wrong type uses fallback");
    check(root.has("temp") && !root.has("absent"), "json: has key");

    Json esc = Json::parse("\"a\\\"b\\\\c\\/d\\n\\t\\u00e9\\ud83d\\ude00\"");
    check(esc.string() == "a\"b\\c/d\n\t\xC3\xA9\xF0\x9F\x98\x80", "json: escapes and UTF-8");

    Json big = Json::parse("1.5e2");
    check(big.is_number() && near(big.number(), 150.0), "json: exponent number");

    Json empty = Json::parse("   ");
    check(empty.is_null(), "json: empty text is null");

    std::string bad_error;
    Json bad = Json::parse("{\"a\":1,}", &bad_error);
    check(!bad_error.empty() && bad.is_null(), "json: trailing comma gives an error");

    std::string trail_error;
    Json::parse("{\"a\":1} extra", &trail_error);
    check(!trail_error.empty(), "json: trailing characters give an error");

    Json round = Json::parse("{\"s\":\"" + json_escape("a\"b\\c\nd") + "\"}");
    check(round.str_at("s") == "a\"b\\c\nd", "json: escape round trip");
}

void helper_tests() {
    check(trim_text("  New York \t\n") == "New York", "text: trim spaces");
    check(sanitize_filename("New York City!") == "new-york-city", "text: file name");
    check(sanitize_filename("  ") == "weather", "text: empty file name");
    check(WeatherService::url_encode("New York & Co") == "New+York+%26+Co", "text: URL encode");
}

void search_tests() {
    WeatherService service;

    SearchResult blank = service.search("   ");
    check(!blank.ok && !blank.error.empty(), "search: empty query is refused");

    SearchResult result = service.search("New York");
    check(result.ok, "search: sample reply is accepted");
    check(result.locations.size() == 6, "search: result list is capped at 6");
    if (result.locations.size() < 4) return;
    const Location& first = result.locations[0];
    check(first.name == "New York City", "search: first place name");
    check(first.place_id == "98e8083bb7de0fc467fd1e22a1692f8f200343e4e0acc3b3fc31e71d29113b54",
          "search: first place ID");
    check(first.context == "New York, United States", "search: first place context");
    check(first.country_code == "US", "search: first place country");
    check(near(first.latitude, 40.713) && near(first.longitude, -74.006), "search: first place coordinates");
    const Location& airport = result.locations[3];
    check(airport.name == "New York Stewart Intl Airport" && airport.context == "New York, United States",
          "search: missing context uses state and country");

    bool all_ids = true;
    for (std::size_t i = 0; i < result.locations.size(); ++i) {
        if (result.locations[i].place_id.empty()) all_ids = false;
        for (std::size_t j = i + 1; j < result.locations.size(); ++j) {
            if (result.locations[i].place_id == result.locations[j].place_id) all_ids = false;
        }
    }
    check(all_ids, "search: no empty or duplicate place IDs");

    mock_http_set_home_key("00112233445566778899aabbccddeeff");
    WeatherService keyed;
    keyed.search("New York");
    check(mock_http_last_url().find("apiKey=00112233445566778899aabbccddeeff") != std::string::npos,
          "search: key comes from the home page");
    mock_http_set_home_key("");
}

void load_tests(const Location& place) {
    WeatherService service;
    WeatherResult result = service.load(place);
    check(result.ok, "load: sample replies are accepted");
    if (!result.ok) {
        std::printf("      error: %s\n", result.error.c_str());
        return;
    }

    const WeatherData& w = result.data;
    const CurrentConditions& c = w.current;
    check(near(c.temperature, 2.0), "load: temperature");
    check(near(c.feels_like, 1.0), "load: feels like");
    check(near(c.dew_point, -2.0), "load: dew point");
    check(near(c.humidity, 74.0), "load: humidity");
    check(near(c.wind_speed, 5.0), "load: wind speed");
    check(!c.has_gust, "load: null gust is not reported");
    check(near(c.wind_direction, 60.0) && c.wind_cardinal == "ENE", "load: wind direction");
    check(near(c.pressure, 1025.2), "load: pressure");
    check(near(c.pressure_change, 1.02), "load: pressure change");
    check(c.pressure_trend == "Rising", "load: pressure trend");
    check(near(c.visibility, 16.09), "load: visibility");
    check(near(c.uv_index, 0.0) && c.uv_description == "Low", "load: UV");
    check(near(c.cloud_cover, 3.0), "load: cloud cover");
    check(c.icon_code == 32, "load: icon code");
    check(!c.is_night, "load: day or night");
    check(c.phrase == "Sunny", "load: condition phrase");
    check(c.valid_local == "2027-01-01T07:43:10-0500", "load: valid time");
    check(c.sunrise_local == "2027-01-01T07:19:50-0500", "load: sunrise");
    check(c.sunset_local == "2027-01-01T16:39:30-0500", "load: sunset");

    check(w.hours.size() == 48, "load: 48 hours");
    if (!w.hours.empty()) {
        check(w.hours[0].time_local == "2027-01-01T08:00:00-0500", "load: first hour time");
        check(near(w.hours[0].temperature, 2.0), "load: first hour temperature");
        check(near(w.hours[0].precip_chance, 2.0), "load: first hour rain chance");
        check(near(w.hours[0].wind_speed, 5.0), "load: first hour wind");
        check(w.hours[0].icon_code == 32 && !w.hours[0].is_night && w.hours[0].phrase == "Sunny",
              "load: first hour icon and phrase");
    }

    check(w.days.size() == 8, "load: 8 days in the daily reply");
    if (w.days.size() >= 2) {
        const DayPoint& d0 = w.days[0];
        check(d0.day_name == "Friday" && d0.date_iso == "2027-01-01T07:00:00-0500", "load: first day label");
        check(near(d0.high, 9.0) && near(d0.low, 3.0), "load: first day high and low");
        check(d0.icon_code == 34 && near(d0.precip_chance, 2.0) && near(d0.wind_speed, 6.0),
              "load: first day uses the daytime forecast");
        check(d0.narrative.find("Sunny to partly cloudy") != std::string::npos, "load: first day text");
        const DayPoint& d1 = w.days[1];
        check(near(d1.high, 7.0) && near(d1.low, -1.0) && d1.day_name == "Saturday", "load: second day");
    }

    check(w.moon_phase == "Waning Crescent" && near(w.moon_age, 24.0), "load: moon phase");
    check(w.moonrise_local == "2027-01-01T01:45:53-0500" && w.moonset_local == "2027-01-01T12:06:56-0500",
          "load: moon rise and set");
    check(w.moon_phase == "Waning Crescent", "load: moon phase repeat");
    check(w.location.place_id == place.place_id, "load: place is kept");

    const std::string& url = mock_http_last_url();
    check(url.find("/v3/wx/forecast/daily/7day?") != std::string::npos &&
              url.find("units=m") != std::string::npos &&
              url.find("placeid=" + place.place_id) != std::string::npos,
          "load: daily request uses metric units and the place ID");

    Location none;
    WeatherResult missing = service.load(none);
    check(!missing.ok && !missing.error.empty(), "load: place without an ID is refused");
}

void alert_tests(const Location& place) {
    // Saved alerts: duplicates are removed and the list is capped at five.
    mock_http_set_alert_status(200);
    WeatherService service;
    WeatherResult result = service.load(place);
    check(result.ok, "alerts: load with alerts succeeds");
    if (!result.ok) return;
    const auto& a = result.data.alerts;
    check(a.size() == 3, "alerts: duplicate headline is kept once");
    if (a.size() >= 3) {
        check(a[0].event == "Tornado Warning" && a[0].severity == "Extreme", "alerts: first event and severity");
        check(a[0].headline == "Tornado Warning until FRI 8:15 AM PST", "alerts: first headline");
        check(a[0].expires_local == "2027-01-01T08:15:00-08:00" && a[0].source == "National Weather Service",
              "alerts: first expiry and source");
        check(a[1].event == "Flash Flood Warning" && a[1].severity == "Severe", "alerts: second event");
        check(a[2].event == "Wind Advisory" && a[2].severity == "Moderate", "alerts: third event");
    }
    // No active alerts: HTTP 204 is normal and gives an empty list.
    mock_http_set_alert_status(204);
    WeatherResult quiet = service.load(place);
    check(quiet.ok && quiet.data.alerts.empty(), "alerts: HTTP 204 means no alerts");
    mock_http_set_alert_status(200);

    // A refused key gives a clear message about a changed page or data key.
    mock_http_set_refuse(true);
    WeatherService refused;
    WeatherResult blocked = refused.load(place);
    check(!blocked.ok && blocked.error.find("key") != std::string::npos, "alerts: refused key gives a clear message");
    mock_http_set_refuse(false);

    // A home page with no key falls back to the built-in key.
    mock_http_set_home_key("none");
    WeatherService no_key;
    SearchResult plain = no_key.search("New York");
    check(plain.ok && !plain.locations.empty(), "search: home page without a key uses the built-in key");
    check(mock_http_last_url().find("apiKey=") != std::string::npos, "search: request still carries a key");
    mock_http_set_home_key("");
}

}  // namespace

int main(int argc, char** argv) {
    std::string samples = (argc > 1) ? argv[1] : WU_SAMPLE_DIR;
    mock_http_set_sample_dir(samples);
    std::printf("samples: %s\n\n", samples.c_str());

    json_tests();
    helper_tests();
    search_tests();

    WeatherService service;
    SearchResult found = service.search("New York");
    if (!found.ok || found.locations.empty()) {
        check(false, "setup: sample search reply");
    } else {
        load_tests(found.locations[0]);
        alert_tests(found.locations[0]);
    }

    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
