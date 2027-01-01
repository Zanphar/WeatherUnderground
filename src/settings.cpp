// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
#include "settings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <string>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

namespace fs = std::filesystem;

fs::path config_directory(const char* windows_name, const char* mac_name, const char* linux_name) {
    (void)windows_name;
    (void)mac_name;
    (void)linux_name;
#ifdef _WIN32
    wchar_t buf[32768];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, 32768);
    std::wstring name(windows_name, windows_name + std::char_traits<char>::length(windows_name));
    fs::path dir = (n > 0 && n < 32768) ? fs::path(buf) / name : fs::current_path() / name;
#elif defined(__APPLE__)
    const char* home = std::getenv("HOME");
    fs::path dir = home && *home ? fs::path(home) / "Library" / "Application Support" / mac_name
                                 : fs::path(".") / mac_name;
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const char* home = std::getenv("HOME");
    fs::path base = xdg && *xdg ? fs::path(xdg)
                                : (home && *home ? fs::path(home) / ".config" : fs::path("."));
    fs::path dir = base / linux_name;
#endif
    return dir;
}

fs::path settings_directory() {
    fs::path dir = config_directory("WeatherUnderground", "WeatherUnderground", "weatherunderground");
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

fs::path settings_file() {
    return settings_directory() / "last_location.txt";
}

// The app was called Wunderboard before. Copy the old location file once.
void copy_legacy_location() {
    std::error_code ec;
    fs::path legacy =
        config_directory("Wunderboard", "Wunderboard", "wunderboard") / "last_location.txt";
    if (!fs::is_regular_file(legacy, ec) || ec) return;
    fs::path target = settings_file();
    if (fs::exists(target, ec)) return;
    fs::create_directories(target.parent_path(), ec);
    fs::copy_file(legacy, target, fs::copy_options::none, ec);
}

std::string one_line(std::string text) {
    for (char& ch : text) {
        if (ch == '\n' || ch == '\r') ch = ' ';
    }
    return text;
}

std::string strip_cr(std::string line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return line;
}

bool parse_coordinate(const std::string& text, double& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    double value = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || !std::isfinite(value)) return false;
    out = value;
    return true;
}

}  // namespace

bool save_last_location(const Location& loc) {
    if (loc.place_id.empty()) return false;
    std::ofstream file(settings_file(), std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << one_line(loc.place_id) << '\n'
         << one_line(loc.name) << '\n'
         << one_line(loc.context) << '\n'
         << one_line(loc.country_code) << '\n'
         << std::fixed << std::setprecision(6) << loc.latitude << '\n'
         << loc.longitude << '\n';
    return file.good();
}

bool load_last_location(Location& out) {
    copy_legacy_location();
    std::ifstream file(settings_file(), std::ios::binary);
    if (!file) return false;
    std::string lines[6];
    for (std::string& line : lines) {
        if (!std::getline(file, line)) return false;
        line = strip_cr(line);
    }
    Location loc;
    loc.place_id = lines[0];
    loc.name = lines[1];
    loc.context = lines[2];
    loc.country_code = lines[3];
    if (loc.place_id.empty() || loc.name.empty()) return false;
    if (!parse_coordinate(lines[4], loc.latitude) || !parse_coordinate(lines[5], loc.longitude)) return false;
    out = loc;
    return true;
}

namespace {

fs::path units_file() { return settings_directory() / "units.txt"; }

fs::path refresh_file() { return settings_directory() / "refresh.txt"; }

fs::path window_file() { return settings_directory() / "window.txt"; }

fs::path places_file() { return settings_directory() / "places.txt"; }

// Read one place record: six lines, the same layout as last_location.txt.
bool read_location_block(std::ifstream& file, Location& loc) {
    std::string lines[6];
    for (std::string& line : lines) {
        if (!std::getline(file, line)) return false;
        line = strip_cr(line);
    }
    Location parsed;
    parsed.place_id = lines[0];
    parsed.name = lines[1];
    parsed.context = lines[2];
    parsed.country_code = lines[3];
    if (parsed.place_id.empty() || parsed.name.empty()) return false;
    if (!parse_coordinate(lines[4], parsed.latitude) || !parse_coordinate(lines[5], parsed.longitude)) return false;
    loc = parsed;
    return true;
}

void write_location_block(std::ofstream& file, const Location& loc) {
    file << one_line(loc.place_id) << '\n'
         << one_line(loc.name) << '\n'
         << one_line(loc.context) << '\n'
         << one_line(loc.country_code) << '\n'
         << std::fixed << std::setprecision(6) << loc.latitude << '\n'
         << loc.longitude << '\n';
}

bool parse_int(const std::string& text, int& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    long value = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0') return false;
    out = static_cast<int>(value);
    return true;
}

}  // namespace

bool save_units(bool metric) {
    std::ofstream file(units_file(), std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << (metric ? "C\n" : "F\n");
    return file.good();
}

bool load_units(bool& out) {
    std::ifstream file(units_file(), std::ios::binary);
    if (!file) return false;
    std::string line;
    if (!std::getline(file, line)) return false;
    line = strip_cr(line);
    if (line == "C") { out = true; return true; }
    if (line == "F") { out = false; return true; }
    return false;
}

namespace {

bool refresh_minutes_valid(int minutes) {
    return minutes == 5 || minutes == 10 || minutes == 15 || minutes == 30;
}

}  // namespace

bool save_refresh_minutes(int minutes) {
    if (!refresh_minutes_valid(minutes)) return false;
    std::ofstream file(refresh_file(), std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << minutes << '\n';
    return file.good();
}

bool load_refresh_minutes(int& out) {
    std::ifstream file(refresh_file(), std::ios::binary);
    if (!file) return false;
    std::string line;
    if (!std::getline(file, line)) return false;
    int minutes = 0;
    if (!parse_int(strip_cr(line), minutes) || !refresh_minutes_valid(minutes)) return false;
    out = minutes;
    return true;
}

bool save_window_rect(int x, int y, int width, int height) {
    if (width <= 0 || height <= 0) return false;
    std::ofstream file(window_file(), std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << x << '\n' << y << '\n' << width << '\n' << height << '\n';
    return file.good();
}

bool load_window_rect(int& x, int& y, int& width, int& height) {
    std::ifstream file(window_file(), std::ios::binary);
    if (!file) return false;
    int values[4] = {};
    for (int& value : values) {
        std::string line;
        if (!std::getline(file, line)) return false;
        if (!parse_int(strip_cr(line), value)) return false;
    }
    if (values[2] <= 0 || values[3] <= 0) return false;
    x = values[0];
    y = values[1];
    width = values[2];
    height = values[3];
    return true;
}

bool save_places(const std::vector<Location>& places) {
    std::ofstream file(places_file(), std::ios::binary | std::ios::trunc);
    if (!file) return false;
    int count = 0;
    for (const Location& loc : places) {
        if (loc.place_id.empty() || loc.name.empty()) continue;
        if (count >= kMaxSavedPlaces) break;
        write_location_block(file, loc);
        ++count;
    }
    return file.good();
}

bool load_places(std::vector<Location>& out) {
    out.clear();
    std::ifstream file(places_file(), std::ios::binary);
    if (!file) return false;
    while (static_cast<int>(out.size()) < kMaxSavedPlaces) {
        Location loc;
        if (!read_location_block(file, loc)) break;
        bool duplicate = false;
        for (const Location& existing : out) {
            if (existing.place_id == loc.place_id) { duplicate = true; break; }
        }
        if (!duplicate) out.push_back(loc);
    }
    return !out.empty();
}

namespace {

fs::path weather_cache_file() { return settings_directory() / "last_weather.txt"; }

std::string cache_num(double value) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.6g", value);
    return buf;
}

// One line and no field separator, for values inside composite records.
std::string cache_field(std::string text) {
    for (char& ch : text) {
        if (ch == '\n' || ch == '\r' || ch == '|') ch = ' ';
    }
    return text;
}

// Split on '|' into at most count parts. The last part keeps any extra text.
std::vector<std::string> split_fields(const std::string& text, std::size_t count) {
    std::vector<std::string> out;
    std::size_t start = 0;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        std::size_t bar = text.find('|', start);
        if (bar == std::string::npos) break;
        out.push_back(text.substr(start, bar - start));
        start = bar + 1;
    }
    out.push_back(text.substr(start));
    return out;
}

}  // namespace

bool save_weather_cache(const WeatherData& data) {
    if (data.location.place_id.empty() || data.hours.empty() || data.days.empty()) return false;
    std::ofstream file(weather_cache_file(), std::ios::binary | std::ios::trunc);
    if (!file) return false;
    auto put = [&](const char* key, const std::string& value) { file << key << '=' << value << '\n'; };

    put("version", "1");
    put("location.place_id", one_line(data.location.place_id));
    put("location.name", one_line(data.location.name));
    put("location.context", one_line(data.location.context));
    put("location.country_code", one_line(data.location.country_code));
    put("location.latitude", cache_num(data.location.latitude));
    put("location.longitude", cache_num(data.location.longitude));
    put("fetched_unix", std::to_string(data.fetched_unix));

    const CurrentConditions& c = data.current;
    put("current.temperature", cache_num(c.temperature));
    put("current.feels_like", cache_num(c.feels_like));
    put("current.dew_point", cache_num(c.dew_point));
    put("current.humidity", cache_num(c.humidity));
    put("current.wind_speed", cache_num(c.wind_speed));
    put("current.wind_gust", cache_num(c.wind_gust));
    put("current.has_gust", c.has_gust ? "1" : "0");
    put("current.wind_direction", cache_num(c.wind_direction));
    put("current.pressure", cache_num(c.pressure));
    put("current.pressure_change", cache_num(c.pressure_change));
    put("current.visibility", cache_num(c.visibility));
    put("current.uv_index", cache_num(c.uv_index));
    put("current.cloud_cover", cache_num(c.cloud_cover));
    put("current.precip_1h", cache_num(c.precip_1h));
    put("current.icon_code", std::to_string(c.icon_code));
    put("current.is_night", c.is_night ? "1" : "0");
    put("current.wind_cardinal", cache_field(c.wind_cardinal));
    put("current.phrase", cache_field(c.phrase));
    put("current.uv_description", cache_field(c.uv_description));
    put("current.pressure_trend", cache_field(c.pressure_trend));
    put("current.valid_local", cache_field(c.valid_local));
    put("current.sunrise_local", cache_field(c.sunrise_local));
    put("current.sunset_local", cache_field(c.sunset_local));

    put("moon.phase", cache_field(data.moon_phase));
    put("moon.age", cache_num(data.moon_age));
    put("moon.rise", cache_field(data.moonrise_local));
    put("moon.set", cache_field(data.moonset_local));

    for (const HourPoint& h : data.hours) {
        file << "hour=" << cache_num(h.temperature) << '|' << cache_num(h.precip_chance) << '|'
             << cache_num(h.wind_speed) << '|' << h.icon_code << '|' << (h.is_night ? 1 : 0) << '|'
             << cache_field(h.time_local) << '|' << cache_field(h.phrase) << '\n';
    }
    for (const DayPoint& d : data.days) {
        file << "day=" << cache_field(d.day_name) << '|' << cache_field(d.date_iso) << '|'
             << cache_num(d.high) << '|' << cache_num(d.low) << '|' << cache_num(d.precip_chance) << '|'
             << cache_num(d.wind_speed) << '|' << d.icon_code << '|' << cache_field(d.narrative) << '\n';
    }
    for (const WeatherAlert& a : data.alerts) {
        file << "alert=" << cache_field(a.event) << '|' << cache_field(a.severity) << '|'
             << cache_field(a.expires_local) << '|' << cache_field(a.source) << '|' << cache_field(a.headline) << '\n';
    }
    return file.good();
}

bool load_weather_cache(WeatherData& out) {
    std::ifstream file(weather_cache_file(), std::ios::binary);
    if (!file) return false;
    std::map<std::string, std::string> fields;
    std::vector<std::string> hour_lines, day_lines, alert_lines;
    std::string line;
    while (std::getline(file, line)) {
        line = strip_cr(line);
        std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string value = line.substr(eq + 1);
        if (key == "hour") hour_lines.push_back(value);
        else if (key == "day") day_lines.push_back(value);
        else if (key == "alert") alert_lines.push_back(value);
        else fields[key] = value;
    }

    auto text = [&](const char* key) {
        auto it = fields.find(key);
        return it == fields.end() ? std::string() : it->second;
    };
    auto number = [&](const char* key, double fallback) {
        auto it = fields.find(key);
        double value = fallback;
        if (it == fields.end() || !parse_coordinate(it->second, value)) return fallback;
        return value;
    };
    if (text("version") != "1") return false;

    WeatherData w;
    w.location.place_id = text("location.place_id");
    w.location.name = text("location.name");
    w.location.context = text("location.context");
    w.location.country_code = text("location.country_code");
    w.location.latitude = number("location.latitude", 0.0);
    w.location.longitude = number("location.longitude", 0.0);
    if (w.location.place_id.empty() || w.location.name.empty()) return false;
    w.fetched_unix = static_cast<long long>(number("fetched_unix", 0.0));

    CurrentConditions& c = w.current;
    c.temperature = number("current.temperature", 0.0);
    c.feels_like = number("current.feels_like", c.temperature);
    c.dew_point = number("current.dew_point", 0.0);
    c.humidity = number("current.humidity", 0.0);
    c.wind_speed = number("current.wind_speed", 0.0);
    c.wind_gust = number("current.wind_gust", 0.0);
    c.has_gust = text("current.has_gust") == "1";
    c.wind_direction = number("current.wind_direction", 0.0);
    c.pressure = number("current.pressure", 0.0);
    c.pressure_change = number("current.pressure_change", 0.0);
    c.visibility = number("current.visibility", 0.0);
    c.uv_index = number("current.uv_index", 0.0);
    c.cloud_cover = number("current.cloud_cover", 0.0);
    c.precip_1h = number("current.precip_1h", 0.0);
    c.icon_code = static_cast<int>(number("current.icon_code", 32.0));
    c.is_night = text("current.is_night") == "1";
    c.wind_cardinal = text("current.wind_cardinal");
    c.phrase = text("current.phrase");
    c.uv_description = text("current.uv_description");
    c.pressure_trend = text("current.pressure_trend");
    c.valid_local = text("current.valid_local");
    c.sunrise_local = text("current.sunrise_local");
    c.sunset_local = text("current.sunset_local");

    w.moon_phase = text("moon.phase");
    w.moon_age = number("moon.age", 0.0);
    w.moonrise_local = text("moon.rise");
    w.moonset_local = text("moon.set");

    for (const std::string& entry : hour_lines) {
        std::vector<std::string> f = split_fields(entry, 7);
        if (f.size() < 7) continue;
        HourPoint h;
        parse_coordinate(f[0], h.temperature);
        parse_coordinate(f[1], h.precip_chance);
        parse_coordinate(f[2], h.wind_speed);
        double icon = 32.0;
        parse_coordinate(f[3], icon);
        h.icon_code = static_cast<int>(icon);
        h.is_night = f[4] == "1";
        h.time_local = f[5];
        h.phrase = f[6];
        w.hours.push_back(std::move(h));
    }
    for (const std::string& entry : day_lines) {
        std::vector<std::string> f = split_fields(entry, 8);
        if (f.size() < 8) continue;
        DayPoint d;
        d.day_name = f[0];
        d.date_iso = f[1];
        parse_coordinate(f[2], d.high);
        parse_coordinate(f[3], d.low);
        parse_coordinate(f[4], d.precip_chance);
        parse_coordinate(f[5], d.wind_speed);
        double icon = 32.0;
        parse_coordinate(f[6], icon);
        d.icon_code = static_cast<int>(icon);
        d.narrative = f[7];
        w.days.push_back(std::move(d));
    }
    for (const std::string& entry : alert_lines) {
        std::vector<std::string> f = split_fields(entry, 5);
        if (f.size() < 5) continue;
        WeatherAlert a;
        a.event = f[0];
        a.severity = f[1];
        a.expires_local = f[2];
        a.source = f[3];
        a.headline = f[4];
        w.alerts.push_back(std::move(a));
    }
    if (w.hours.empty() || w.days.empty()) return false;
    out = std::move(w);
    return true;
}
