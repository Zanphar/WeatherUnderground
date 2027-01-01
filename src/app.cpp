// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
#include "app.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "canvas.h"
#include "http.h"
#include "model.h"
#include "settings.h"
#include "weather_api.h"

namespace {

constexpr double kPi = 3.14159265358979323846;
const char* kDegree = "\xC2\xB0";

double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
double ease_out_cubic(double t) {
    t = clampd(t, 0.0, 1.0);
    double u = 1.0 - t;
    return 1.0 - u * u * u;
}
double smooth01(double t) {
    t = clampd(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

Color white_a(float a) { return Color{1.0f, 1.0f, 1.0f, a}; }
Color black_a(float a) { return Color{0.0f, 0.0f, 0.0f, a}; }

std::string fmt_int(double value) {
    long long n = static_cast<long long>(std::llround(value));
    return std::to_string(n);
}

// Extracts "HH:MM" from an ISO-like local timestamp: 2026-12-31T14:26:24-0500
int iso_minutes(const std::string& iso) {
    if (iso.size() < 16 || iso[10] != 'T') return -1;
    int h = (iso[11] - '0') * 10 + (iso[12] - '0');
    int m = (iso[14] - '0') * 10 + (iso[15] - '0');
    if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
    return h * 60 + m;
}

std::string time_12h(const std::string& iso) {
    int mins = iso_minutes(iso);
    if (mins < 0) return "--";
    int h = mins / 60, m = mins % 60;
    int h12 = h % 12;
    if (h12 == 0) h12 = 12;
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%d:%02d %s", h12, m, h < 12 ? "AM" : "PM");
    return buf;
}

std::string hour_label(const std::string& iso) {
    int mins = iso_minutes(iso);
    if (mins < 0) return "--";
    int h = mins / 60;
    int h12 = h % 12;
    if (h12 == 0) h12 = 12;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d %s", h12, h < 12 ? "AM" : "PM");
    return buf;
}

std::string date_short(const std::string& iso) {
    static const char* months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                   "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    if (iso.size() < 10) return "";
    int mon = (iso[5] - '0') * 10 + (iso[6] - '0');
    int day = (iso[8] - '0') * 10 + (iso[9] - '0');
    if (mon < 1 || mon > 12 || day < 1 || day > 31) return "";
    return std::string(months[mon - 1]) + " " + std::to_string(day);
}

std::string upper_ascii(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

enum class SceneKind { Clear, Partly, Cloudy, Rain, Snow, Storm, Fog, Wind };

SceneKind weather_kind(int code) {
    switch (code) {
        case 31: case 32: case 33: case 34: case 25: case 36: return SceneKind::Clear;
        case 28: case 29: case 30: case 44: return SceneKind::Partly;
        case 26: case 27: return SceneKind::Cloudy;
        case 0: case 1: case 2: case 3: case 4: case 17: case 35: case 37: case 38: case 47:
            return SceneKind::Storm;
        case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 39: case 40: case 45:
            return SceneKind::Rain;
        case 13: case 14: case 15: case 16: case 18: case 41: case 42: case 43: case 46:
            return SceneKind::Snow;
        case 19: case 20: case 21: case 22: return SceneKind::Fog;
        case 23: case 24: return SceneKind::Wind;
        default: return SceneKind::Partly;
    }
}

bool code_is_night(int code) {
    return code == 27 || code == 29 || code == 31 || code == 33 || code == 37 || code == 42 || code == 47;
}

struct Scene {
    SceneKind kind = SceneKind::Partly;
    bool night = false;
    Color g1, g2, g3;  // hero gradient, diagonal
    Color accent;      // matching highlight color
};

Scene scene_for(int code, bool night_flag) {
    Scene s;
    s.kind = weather_kind(code);
    s.night = night_flag || code_is_night(code);
    switch (s.kind) {
        case SceneKind::Clear:
            if (s.night) {
                s.g1 = hex_color(0x2D3E8C); s.g2 = hex_color(0x45358A); s.g3 = hex_color(0x151B47);
                s.accent = hex_color(0xBFCBFF);
            } else {
                s.g1 = hex_color(0xE9743C); s.g2 = hex_color(0xB73F7C); s.g3 = hex_color(0x2F2875);
                s.accent = hex_color(0xFFD58A);
            }
            break;
        case SceneKind::Partly:
            if (s.night) {
                s.g1 = hex_color(0x2C3C80); s.g2 = hex_color(0x3A3278); s.g3 = hex_color(0x131A40);
                s.accent = hex_color(0xC6D2FF);
            } else {
                s.g1 = hex_color(0xDD7B4A); s.g2 = hex_color(0x94559D); s.g3 = hex_color(0x2B3177);
                s.accent = hex_color(0xFFD49A);
            }
            break;
        case SceneKind::Cloudy:
            s.g1 = hex_color(0x4E628C); s.g2 = hex_color(0x354A7C); s.g3 = hex_color(0x192546);
            s.accent = hex_color(0xD3E0FF);
            break;
        case SceneKind::Rain:
            s.g1 = hex_color(0x236C9B); s.g2 = hex_color(0x1D417B); s.g3 = hex_color(0x111C43);
            s.accent = hex_color(0x8EDBFF);
            break;
        case SceneKind::Snow:
            s.g1 = hex_color(0x6486C9); s.g2 = hex_color(0x405A98); s.g3 = hex_color(0x1C2B56);
            s.accent = hex_color(0xE6F1FF);
            break;
        case SceneKind::Storm:
            s.g1 = hex_color(0x4B3C8D); s.g2 = hex_color(0x2D2866); s.g3 = hex_color(0x12122F);
            s.accent = hex_color(0xFFE07A);
            break;
        case SceneKind::Fog:
            s.g1 = hex_color(0x60718A); s.g2 = hex_color(0x40516A); s.g3 = hex_color(0x1D283C);
            s.accent = hex_color(0xD7DEE8);
            break;
        case SceneKind::Wind:
            s.g1 = hex_color(0x3E7492); s.g2 = hex_color(0x2A4A72); s.g3 = hex_color(0x142442);
            s.accent = hex_color(0xBCEBFF);
            break;
    }
    return s;
}

enum class Phase { Loading, Loaded, Error };

enum class HitKind {
    Brand, Places, PlacePanel, PlaceAdd, PlaceRow, PlaceRemove, Search, ClearSearch,
    UnitF, UnitC, Refresh, Snapshot, Suggestion, Retry,
    About, AboutPanel, AboutSite, AboutClose, Alerts, AlertPanel, RefreshOption
};

// Choices in the About panel, in minutes.
constexpr int kRefreshChoices[] = {5, 10, 15, 30};

// Keyboard focus on the top-bar buttons. The search box uses search_focused.
enum class Focus { None, UnitF, UnitC, Places, Refresh, Snapshot };

struct Rect {
    double x = 0, y = 0, w = 0, h = 0;
    bool contains(double px, double py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
};

struct Hit {
    Rect r;
    HitKind kind;
    int index = -1;
};

struct Job {
    enum class Kind { Suggest, LoadQuery, LoadLocation };
    Kind kind = Kind::LoadQuery;
    long long gen = 0;
    std::string query;
    Location location;
};

struct Incoming {
    enum class Kind { Weather, Suggest };
    Kind kind = Kind::Weather;
    long long gen = 0;
    WeatherResult weather;
    SearchResult search;
};

std::string pop_last_codepoint(std::string s) {
    if (s.empty()) return s;
    while (s.size() > 1 && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
    return s;
}

}  // namespace

struct App::Impl {
    explicit Impl(PlatformHooks hooks_in) : hooks(std::move(hooks_in)) { start_worker(); }
    ~Impl() { shutdown(); }

    PlatformHooks hooks;

    // ---- Worker -----------------------------------------------------------
    std::thread worker;
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<Job> jobs;
    std::vector<Incoming> inbox;
    bool stopping = false;
    long long latest_load_gen = 0;
    long long latest_suggest_gen = 0;

    // Refresh the current place in the background at this interval.
    int refresh_minutes = kRefreshMinutesDefault;
    double auto_refresh_seconds() const { return refresh_minutes * 60.0; }
    double next_auto_refresh = auto_refresh_seconds();

    // ---- UI state ---------------------------------------------------------
    Phase phase = Phase::Loading;
    bool has_data = false;
    // True when the screen shows old weather because the last load failed.
    bool stale = false;
    bool refreshing = false;
    bool background_load = false;
    bool metric = false;
    double W = 1320.0, H = 900.0;
    double clock = 0.0;
    double reveal = 0.0;
    WeatherData data;
    Location current_location;
    Location retry_location;
    std::string error_text;
    std::string retry_query;
    std::string pending_name = "New York City";
    bool pending_auto_units = true;
    long long load_gen = 0;

    std::string query_text;
    bool search_focused = false;
    Focus focus = Focus::None;
    bool suggestions_open = false;
    bool suggest_loading = false;
    bool pending_suggest = false;
    bool pending_suggest_auto_units = false;
    double suggest_due = 0.0;
    long long suggest_gen = 0;
    std::vector<Location> suggestions;
    std::vector<Location> saved_places;
    bool places_open = false;
    bool about_open = false;
    bool alerts_open = false;
    int hover_place = -1;

    bool last_caret_blink = false;
    std::string toast_text;
    double toast_start = -100.0;
    double toast_until = -100.0;
    double mouse_x = -1.0, mouse_y = -1.0;
    int hover_suggest = -1;
    int hover_hour = -1;
    HitKind hover_hit_kind = HitKind::Brand;
    bool has_hover_hit = false;
    bool started = false;

    std::vector<Hit> hits;
    Rect brand_rect, places_rect, search_rect, unit_rect, snap_rect, refresh_rect, about_rect;
    Rect about_panel_rect, about_site_rect, about_close_rect, alerts_panel_rect, alert_banner_rect;
    Rect refresh_chip_rects[4];
    Rect chart_rect;
    std::vector<double> chart_xs;

    // ---- Worker implementation -------------------------------------------
    void start_worker() {
        worker = std::thread([this] { worker_loop(); });
    }

    void enqueue(Job job) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            jobs.push_back(std::move(job));
        }
        cv.notify_one();
    }

    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (stopping) return;
            stopping = true;
        }
        cv.notify_all();
        if (worker.joinable()) worker.join();
    }

    void worker_loop() {
        WeatherService service;
        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock, [this] { return stopping || !jobs.empty(); });
                if (stopping) return;
                job = std::move(jobs.front());
                jobs.pop_front();
                if (job.kind == Job::Kind::Suggest && job.gen != latest_suggest_gen) continue;
                if (job.kind != Job::Kind::Suggest && job.gen != latest_load_gen) continue;
            }

            Incoming incoming;
            incoming.gen = job.gen;
            if (job.kind == Job::Kind::Suggest) {
                incoming.kind = Incoming::Kind::Suggest;
                incoming.search = service.search(job.query);
            } else {
                incoming.kind = Incoming::Kind::Weather;
                if (job.kind == Job::Kind::LoadQuery) {
                    SearchResult found = service.search(job.query);
                    if (!found.ok) {
                        incoming.weather = WeatherResult{false, {}, found.error};
                    } else if (found.locations.empty()) {
                        incoming.weather = WeatherResult{false, {}, "No place matched '" + job.query + "'."};
                    } else {
                        incoming.weather = service.load(found.locations.front());
                    }
                } else {
                    incoming.weather = service.load(job.location);
                }
            }

            bool wake = false;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (!stopping) {
                    inbox.push_back(std::move(incoming));
                    wake = true;
                }
            }
            if (wake && hooks.wake) hooks.wake();
        }
    }

    // Returns true when a reply changed the view, so the window repaints.
    bool process_inbox() {
        bool changed = false;
        std::vector<Incoming> local;
        {
            std::lock_guard<std::mutex> lock(mutex);
            local.swap(inbox);
        }
        for (Incoming& in : local) {
            if (in.kind == Incoming::Kind::Suggest) {
                if (in.gen != suggest_gen || !search_focused) continue;
                suggest_loading = false;
                suggestions = in.search.ok ? in.search.locations : std::vector<Location>{};
                suggestions_open = search_focused && !query_text.empty();
                hover_suggest = -1;
                changed = true;
                continue;
            }
            if (in.gen != load_gen) continue;
            changed = true;
            const bool was_background = background_load;
            refreshing = false;
            background_load = false;
            next_auto_refresh = clock + auto_refresh_seconds();
            if (in.weather.ok) {
                data = std::move(in.weather.data);
                current_location = data.location;
                hover_hour = -1;
                has_data = true;
                stale = false;
                phase = Phase::Loaded;
                error_text.clear();
                if (!was_background) reveal = 0.0;
                if (pending_auto_units && !current_location.country_code.empty()) {
                    metric = current_location.country_code != "US";
                }
                pending_auto_units = false;
                retry_location = current_location;
                retry_query.clear();
                save_last_location(current_location);
                save_weather_cache(data);
            } else {
                std::string message = in.weather.error.empty() ? "The weather service is not available." : in.weather.error;
                // Offline cache: keep the last good weather on screen when one exists.
                if (data.location.place_id.empty()) {
                    WeatherData cached;
                    if (load_weather_cache(cached)) {
                        data = std::move(cached);
                        current_location = data.location;
                        hover_hour = -1;
                    }
                }
                if (!data.location.place_id.empty()) {
                    has_data = true;
                    stale = true;
                    phase = Phase::Loaded;
                    pending_auto_units = false;
                    show_toast("LAST UPDATE FAILED - " + message);
                } else {
                    phase = Phase::Error;
                    error_text = message;
                }
            }
        }
        return changed;
    }

    // ---- Load control -----------------------------------------------------
    void start() {
        if (started) return;
        started = true;
        bool saved_metric = false;
        const bool have_units = load_units(saved_metric);
        if (have_units) metric = saved_metric;
        load_refresh_minutes(refresh_minutes);
        next_auto_refresh = auto_refresh_seconds();
        load_places(saved_places);
        Location saved;
        // A saved unit choice wins over the country default on the first load.
        if (load_last_location(saved)) begin_location(saved, !have_units);
        else begin_query("New York City", !have_units);
    }

    void set_metric(bool value) {
        if (metric == value) return;
        metric = value;
        save_units(metric);
    }

    void set_refresh_minutes(int minutes) {
        if (minutes == refresh_minutes) return;
        refresh_minutes = minutes;
        save_refresh_minutes(refresh_minutes);
        next_auto_refresh = clock + auto_refresh_seconds();
        show_toast("AUTO-REFRESH EVERY " + std::to_string(minutes) + " MINUTES");
    }

    void leave_search(bool keep_query) {
        search_focused = false;
        suggestions_open = false;
        pending_suggest = false;
        suggest_loading = false;
        if (!keep_query) query_text.clear();
        hover_suggest = -1;
        ++suggest_gen;
    }

    void blur_search() { leave_search(false); }

    void focus_search_field() {
        focus = Focus::None;
        places_open = false;
        search_focused = true;
        suggestions_open = !query_text.empty();
    }

    void activate_focus() {
        switch (focus) {
            case Focus::UnitF: set_metric(false); break;
            case Focus::UnitC: set_metric(true); break;
            case Focus::Places: toggle_places(); break;
            case Focus::Refresh: refresh(); break;
            case Focus::Snapshot: take_snapshot(); break;
            case Focus::None: break;
        }
    }

    // ---- Saved places -----------------------------------------------------
    bool place_is_saved(const std::string& place_id) const {
        if (place_id.empty()) return false;
        for (const Location& loc : saved_places) {
            if (loc.place_id == place_id) return true;
        }
        return false;
    }

    bool can_save_current() const {
        return !current_location.place_id.empty() && !place_is_saved(current_location.place_id) &&
               static_cast<int>(saved_places.size()) < kMaxSavedPlaces;
    }

    void toggle_places() {
        places_open = !places_open;
        hover_place = -1;
        if (places_open) leave_search(false);
    }

    void add_current_place() {
        if (!can_save_current()) return;
        saved_places.push_back(current_location);
        save_places(saved_places);
        hover_place = -1;
        show_toast("SAVED " + current_location.name + " TO YOUR PLACES");
    }

    void remove_place(int index) {
        if (index < 0 || index >= static_cast<int>(saved_places.size())) return;
        std::string name = saved_places[index].name;
        saved_places.erase(saved_places.begin() + index);
        save_places(saved_places);
        hover_place = -1;
        show_toast("REMOVED " + name + " FROM YOUR PLACES");
    }

    void select_saved_place(int index) {
        if (index < 0 || index >= static_cast<int>(saved_places.size())) return;
        Location loc = saved_places[index];
        places_open = false;
        begin_location(loc, true);
    }

    void begin_query(const std::string& raw_query, bool auto_units) {
        std::string q = trim_text(raw_query);
        if (q.empty()) return;
        long long gen = ++load_gen;
        latest_load_gen = gen;
        retry_query = q;
        retry_location = Location{};
        pending_auto_units = auto_units;
        pending_name = q;
        error_text.clear();
        has_data = false;
        phase = Phase::Loading;
        refreshing = true;
        background_load = false;
        reveal = 0.0;
        places_open = false;
        blur_search();
        Job job;
        job.kind = Job::Kind::LoadQuery;
        job.gen = gen;
        job.query = q;
        enqueue(std::move(job));
    }

    void begin_location(const Location& loc, bool auto_units) {
        if (loc.place_id.empty()) return;
        long long gen = ++load_gen;
        latest_load_gen = gen;
        retry_query.clear();
        retry_location = loc;
        pending_auto_units = auto_units;
        pending_name = loc.name;
        if (auto_units && !loc.country_code.empty()) metric = loc.country_code != "US";
        error_text.clear();
        has_data = false;
        phase = Phase::Loading;
        refreshing = true;
        background_load = false;
        reveal = 0.0;
        places_open = false;
        blur_search();
        Job job;
        job.kind = Job::Kind::LoadLocation;
        job.gen = gen;
        job.location = loc;
        enqueue(std::move(job));
    }

    // background: keep the current view steady (no entrance animation).
    void refresh(bool background = false) {
        if (refreshing) return;
        if (phase == Phase::Error) {
            retry();
            return;
        }
        if (current_location.place_id.empty()) return;
        long long gen = ++load_gen;
        latest_load_gen = gen;
        retry_query.clear();
        retry_location = current_location;
        pending_auto_units = false;
        pending_name = current_location.name;
        refreshing = true;
        background_load = background;
        if (!background) reveal = 0.0;
        blur_search();
        Job job;
        job.kind = Job::Kind::LoadLocation;
        job.gen = gen;
        job.location = current_location;
        enqueue(std::move(job));
    }

    void retry() {
        if (refreshing) return;
        if (!retry_query.empty()) {
            begin_query(retry_query, pending_auto_units);
        } else if (!retry_location.place_id.empty()) {
            begin_location(retry_location, pending_auto_units);
        }
    }

    void schedule_suggestions() {
        ++suggest_gen;
        if (query_text.empty()) {
            suggestions.clear();
            suggestions_open = false;
            pending_suggest = false;
            suggest_loading = false;
            return;
        }
        suggestions.clear();
        suggestions_open = search_focused;
        suggest_loading = true;
        pending_suggest = true;
        pending_suggest_auto_units = metric;
        suggest_due = clock + 0.26;
        hover_suggest = -1;
    }

    void fire_pending_suggestions() {
        if (!pending_suggest || query_text.empty() || !search_focused) return;
        pending_suggest = false;
        long long gen = suggest_gen;
        latest_suggest_gen = gen;
        Job job;
        job.kind = Job::Kind::Suggest;
        job.gen = gen;
        job.query = query_text;
        enqueue(std::move(job));
    }

    void show_toast(const std::string& text) {
        toast_text = text;
        toast_start = clock;
        // Total visible time, including the fade in and fade out.
        toast_until = clock + 2.0;
    }

    void commit_search() {
        if (!search_focused && trim_text(query_text).empty()) return;
        if (!suggestions.empty() && suggestions_open) {
            Location loc = suggestions.front();
            begin_location(loc, true);
            return;
        }
        std::string q = trim_text(query_text);
        if (!q.empty()) begin_query(q, true);
    }

    void select_suggestion(int index) {
        if (index < 0 || index >= static_cast<int>(suggestions.size())) return;
        begin_location(suggestions[index], true);
    }

    // ---- Units and formatting --------------------------------------------
    double display_temp(double celsius) const { return metric ? celsius : celsius * 9.0 / 5.0 + 32.0; }
    std::string temp_text(double celsius) const { return fmt_int(display_temp(celsius)) + kDegree; }
    std::string wind_unit() const { return metric ? "KM/H" : "MPH"; }
    double wind_value(double kmh) const { return metric ? kmh : kmh * 0.621371; }

    std::string visibility_value(double km) const {
        if (km <= 0.0) return "--";
        double v = metric ? km : km * 0.621371;
        if (v >= 10.0) return fmt_int(v);
        char buf[24];
        std::snprintf(buf, sizeof(buf), "%.1f", v);
        return buf;
    }
    std::string pressure_text(double hpa) const {
        if (hpa <= 0.0) return "--";
        if (metric) return fmt_int(hpa);
        char buf[24];
        std::snprintf(buf, sizeof(buf), "%.2f", hpa * 0.02953);
        return buf;
    }
    double dominant_day_temp_high() const {
        return data.days.empty() ? data.current.temperature : data.days[0].high;
    }

    // ---- Text helpers -----------------------------------------------------
    double tw(Canvas& c, const std::string& s, double size, double tracking = 0.08) const {
        return c.text_width(s, size, tracking);
    }

    std::string fit(Canvas& c, const std::string& text, double size, double tracking, double max_w) const {
        if (c.text_width(text, size, tracking) <= max_w) return text;
        std::string s = text;
        while (!s.empty()) {
            s = pop_last_codepoint(s);
            if (c.text_width(s + "..", size, tracking) <= max_w) return s + "..";
        }
        return "..";
    }

    std::string fit_tail(Canvas& c, const std::string& text, double size, double tracking, double max_w) const {
        if (c.text_width(text, size, tracking) <= max_w) return text;
        std::string s = text;
        while (!s.empty()) {
            std::size_t cut = 0;
            if (!s.empty()) {
                cut = 1;
                while (cut < s.size() && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) ++cut;
            }
            s.erase(0, cut);
            if (c.text_width(s, size, tracking) <= max_w) return s;
        }
        return "";
    }

    std::vector<std::string> wrap_text(Canvas& c, const std::string& text, double size, double tracking, double max_w, int max_lines) const {
        std::vector<std::string> lines;
        std::string current;
        std::string word;
        auto flush_word = [&]() {
            if (word.empty()) return true;
            std::string candidate = current.empty() ? word : current + " " + word;
            if (c.text_width(candidate, size, tracking) <= max_w) {
                current = candidate;
                word.clear();
                return true;
            }
            if (!current.empty()) {
                lines.push_back(current);
                current.clear();
                if (static_cast<int>(lines.size()) >= max_lines) return false;
            }
            if (c.text_width(word, size, tracking) > max_w) {
                word = fit(c, word, size, tracking, max_w);
            }
            current = word;
            word.clear();
            return true;
        };
        for (char ch : text) {
            if (ch == ' ' || ch == '\n') {
                if (!flush_word()) break;
            } else {
                word.push_back(ch);
            }
        }
        if (static_cast<int>(lines.size()) < max_lines) {
            flush_word();
            if (!current.empty()) lines.push_back(current);
        }
        if (static_cast<int>(lines.size()) == max_lines && !word.empty()) {
            lines.back() = fit(c, lines.back() + " " + word, size, tracking, max_w);
        }
        return lines;
    }

    // ---- Hit testing ------------------------------------------------------
    const Hit* hit_at(double x, double y) const {
        for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
            if (it->r.contains(x, y)) return &*it;
        }
        return nullptr;
    }

    bool over(const Rect& r) const { return r.contains(mouse_x, mouse_y); }

    int nearest_hour(double x) const {
        if (chart_xs.empty()) return -1;
        int best = 0;
        double best_d = 1e30;
        for (int i = 0; i < static_cast<int>(chart_xs.size()); ++i) {
            double d = std::abs(chart_xs[i] - x);
            if (d < best_d) { best_d = d; best = i; }
        }
        return best;
    }

    // ---- Input ------------------------------------------------------------
    bool mouse_move(double x, double y) {
        mouse_x = x;
        mouse_y = y;
        bool changed = false;
        const Hit* hit = hit_at(x, y);
        bool new_has = hit != nullptr;
        HitKind new_kind = hit ? hit->kind : HitKind::Brand;
        if (new_has != has_hover_hit || (hit && new_kind != hover_hit_kind)) {
            has_hover_hit = new_has;
            hover_hit_kind = new_kind;
            changed = true;
        }
        int new_suggest = (hit && hit->kind == HitKind::Suggestion) ? hit->index : -1;
        if (new_suggest != hover_suggest) {
            hover_suggest = new_suggest;
            changed = true;
        }
        bool on_place_row = hit && (hit->kind == HitKind::PlaceRow || hit->kind == HitKind::PlaceRemove);
        int new_place = on_place_row ? hit->index : -1;
        if (new_place != hover_place) {
            hover_place = new_place;
            changed = true;
        }
        int new_hour = -1;
        if (has_data && phase == Phase::Loaded && !suggestions_open && chart_rect.contains(x, y)) {
            new_hour = nearest_hour(x);
        }
        if (new_hour != hover_hour) {
            hover_hour = new_hour;
            changed = true;
        }
        return changed;
    }

    bool mouse_down(double x, double y, int button) {
        if (button != 0) return false;
        mouse_x = x;
        mouse_y = y;
        focus = Focus::None;
        const Hit* hit = hit_at(x, y);
        // Modal panels take every click while they are open.
        if (about_open) {
            if (hit) {
                if (hit->kind == HitKind::AboutClose) { about_open = false; return true; }
                if (hit->kind == HitKind::AboutSite) { open_in_browser("https://weatherunderground-ni2iyv.freebuff.site"); return true; }
                if (hit->kind == HitKind::RefreshOption) { set_refresh_minutes(hit->index); return true; }
                if (hit->kind == HitKind::AboutPanel) return true;
            }
            about_open = false;
            return true;
        }
        if (alerts_open) {
            if (hit) {
                if (hit->kind == HitKind::AlertPanel) return true;
                if (hit->kind == HitKind::Alerts) { alerts_open = false; return true; }
            }
            alerts_open = false;
            return true;
        }
        if (hit) {
            switch (hit->kind) {
                case HitKind::Places:
                    toggle_places();
                    return true;
                case HitKind::PlacePanel:
                    return true;
                case HitKind::PlaceAdd:
                    add_current_place();
                    return true;
                case HitKind::PlaceRow:
                    select_saved_place(hit->index);
                    return true;
                case HitKind::PlaceRemove:
                    remove_place(hit->index);
                    return true;
                case HitKind::Suggestion:
                    select_suggestion(hit->index);
                    return true;
                case HitKind::Search:
                    places_open = false;
                    if (!search_focused) {
                        search_focused = true;
                        if (!query_text.empty()) {
                            suggestions_open = true;
                            suggest_loading = suggestions.empty() && pending_suggest;
                        }
                    }
                    return true;
                case HitKind::ClearSearch:
                    query_text.clear();
                    suggestions.clear();
                    pending_suggest = false;
                    suggest_loading = false;
                    suggestions_open = false;
                    ++suggest_gen;
                    search_focused = true;
                    return true;
                case HitKind::UnitF:
                    places_open = false;
                    set_metric(false);
                    blur_search();
                    return true;
                case HitKind::UnitC:
                    places_open = false;
                    set_metric(true);
                    blur_search();
                    return true;
                case HitKind::Refresh:
                    places_open = false;
                    refresh();
                    return true;
                case HitKind::Snapshot:
                    places_open = false;
                    take_snapshot();
                    return true;
                case HitKind::Retry:
                    places_open = false;
                    retry();
                    return true;
                case HitKind::Brand:
                    places_open = false;
                    open_in_browser("https://www.wunderground.com/");
                    return true;
                case HitKind::About:
                    about_open = true;
                    places_open = false;
                    return true;
                case HitKind::Alerts:
                    alerts_open = true;
                    places_open = false;
                    return true;
                case HitKind::AboutPanel:
                case HitKind::AboutSite:
                case HitKind::AboutClose:
                case HitKind::AlertPanel:
                case HitKind::RefreshOption:
                    return true;
            }
        }
        // A click outside the panels closes them.
        if (places_open) {
            places_open = false;
            return true;
        }
        // A click on empty space closes and clears the search field.
        if (search_focused || suggestions_open) {
            blur_search();
            return true;
        }
        return false;
    }

    bool text_input(const std::string& utf8) {
        if (about_open || alerts_open) return false;
        std::string clean;
        for (unsigned char c : utf8) {
            if (c >= 0x20 && c != 0x7F) clean.push_back(static_cast<char>(c));
        }
        if (clean.empty()) return false;
        if (!search_focused && focus != Focus::None && clean == " ") {
            activate_focus();
            return true;
        }
        if (!search_focused) {
            focus = Focus::None;
            places_open = false;
            search_focused = true;
            suggestions_open = !query_text.empty();
        }
        if (query_text.size() + clean.size() > 72) return true;
        query_text += clean;
        schedule_suggestions();
        return true;
    }

    bool key_input(AppKey key) {
        if (about_open || alerts_open) {
            if (key == AppKey::Escape) {
                about_open = false;
                alerts_open = false;
                return true;
            }
            return false;
        }
        switch (key) {
            case AppKey::Backspace:
                if (search_focused && !query_text.empty()) {
                    query_text = pop_last_codepoint(query_text);
                    schedule_suggestions();
                    return true;
                }
                break;
            case AppKey::Enter:
                if (!search_focused && focus != Focus::None) {
                    activate_focus();
                    return true;
                }
                if (search_focused || !trim_text(query_text).empty()) {
                    commit_search();
                    return true;
                }
                if (phase == Phase::Error) {
                    retry();
                    return true;
                }
                break;
            case AppKey::Escape:
                if (search_focused || suggestions_open) {
                    blur_search();
                    return true;
                }
                if (about_open) {
                    about_open = false;
                    return true;
                }
                if (alerts_open) {
                    alerts_open = false;
                    return true;
                }
                if (places_open) {
                    places_open = false;
                    return true;
                }
                if (focus != Focus::None) {
                    focus = Focus::None;
                    return true;
                }
                break;
            case AppKey::Tab: {
                // Order: search box, °F, °C, Places, Refresh, Save PNG, then back.
                if (search_focused) {
                    leave_search(true);
                    focus = Focus::UnitF;
                } else if (focus == Focus::None) {
                    focus_search_field();
                } else if (focus == Focus::UnitF) {
                    focus = Focus::UnitC;
                } else if (focus == Focus::UnitC) {
                    focus = Focus::Places;
                } else if (focus == Focus::Places) {
                    focus = Focus::Refresh;
                } else if (focus == Focus::Refresh) {
                    focus = Focus::Snapshot;
                } else {
                    focus_search_field();
                }
                return true;
            }
            case AppKey::Delete:
                if (search_focused && !query_text.empty()) {
                    query_text.clear();
                    schedule_suggestions();
                    return true;
                }
                break;
            default:
                break;
        }
        return false;
    }

    bool shortcut(char key) {
        char k = static_cast<char>(std::tolower(static_cast<unsigned char>(key)));
        if (k == 'r') { refresh(); return true; }
        if (k == 'f') {
            focus_search_field();
            return true;
        }
        if (k == 'u') {
            set_metric(!metric);
            return true;
        }
        if (k == 's') {
            take_snapshot();
            return true;
        }
        return false;
    }

    int cursor_at(double x, double y) const {
        const Hit* hit = hit_at(x, y);
        if (hit) {
            if (hit->kind == HitKind::Search) return 2;
            if (hit->kind == HitKind::PlacePanel) return 0;
            if (hit->kind == HitKind::PlaceAdd && !can_save_current()) return 0;
            return 1;
        }
        return 0;
    }

    void take_snapshot() {
        if (!has_data || phase != Phase::Loaded) return;
        const int logical_w = 1440, logical_h = 960;
        const double export_scale = 1.25;
        Canvas snap;
        snap.resize(static_cast<int>(logical_w * export_scale), static_cast<int>(logical_h * export_scale), export_scale);
        double keep_reveal = reveal;
        reveal = 1.0;
        render_scene(snap, logical_w, logical_h, false);
        reveal = keep_reveal;

        std::time_t t = std::time(nullptr);
        std::tm tmv{};
    #if defined(_WIN32)
        localtime_s(&tmv, &t);
    #else
        localtime_r(&t, &tmv);
    #endif
        char stamp[32];
        std::snprintf(stamp, sizeof(stamp), "%04d%02d%02d-%02d%02d%02d", tmv.tm_year + 1900, tmv.tm_mon + 1,
                      tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
        std::string dir = pictures_directory();
        while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
        std::string filename = "weatherunderground-" + sanitize_filename(data.location.name) + "-" + stamp + ".png";
        std::string path = dir + "/" + filename;
        if (snap.save_png(path)) {
            show_toast("SNAPSHOT SAVED TO PICTURES - " + filename);
        } else {
            show_toast("COULD NOT SAVE THE SNAPSHOT");
        }
        if (hooks.redraw) hooks.redraw();
    }

    // ---- Weather icon -----------------------------------------------------
    void draw_cloud(Canvas& c, double cx, double y_base, double s, double offset_x, double alpha,
                    const Color& shade, const Color& main, double scale) const {
        double k = s * scale;
        Color sh = with_alpha(shade, shade.a * alpha);
        Color mn = with_alpha(main, main.a * alpha);
        c.fill_round_rect(cx + offset_x - 0.33 * k, y_base, 0.66 * k, 0.21 * k, 0.105 * k, sh);
        c.fill_circle(cx + offset_x - 0.19 * k, y_base + 0.012 * k, 0.135 * k, mn);
        c.fill_circle(cx + offset_x, y_base - 0.075 * k, 0.185 * k, mn);
        c.fill_circle(cx + offset_x + 0.18 * k, y_base + 0.005 * k, 0.145 * k, mn);
    }

    void draw_weather_icon(Canvas& c, double cx, double cy, double s, int code, bool night, bool hero,
                           double alpha, const Color& glow_color, double time) const {
        SceneKind kind = weather_kind(code);
        bool use_night = night || code_is_night(code);
        double a = clampd(alpha, 0.0, 1.0);
        if (a <= 0.001) return;

        Color sun = with_alpha(hex_color(0xFFD166), a);
        Color sun_light = with_alpha(hex_color(0xFFE7A8), a);
        Color moon = with_alpha(hex_color(0xEEF2FF), a);
        Color cloud = with_alpha(hex_color(0xF3F7FF), 0.98f * a);
        Color shade = with_alpha(hex_color(0xBFD0F0), 0.97f * a);
        Color rain = with_alpha(hex_color(0x8EDFFF), a);
        Color snow = with_alpha(hex_color(0xFFFFFF), a);
        Color bolt = with_alpha(hex_color(0xFFDF6A), a);

        if (hero) {
            c.radial_glow(cx, cy, s * 0.82, with_alpha(glow_color, 0.38f * a), 1.0f);
        }

        auto draw_sun = [&](double sx, double sy, double r, bool rays) {
            if (rays) {
                c.fill_circle(sx, sy, r * 1.20, with_alpha(sun_light, 0.22f * a));
                double jitter = hero ? std::sin(time * 0.8) * 0.025 : 0.0;
                for (int i = 0; i < 8; ++i) {
                    double ang = i * kPi / 4.0 + jitter;
                    double x1 = sx + std::cos(ang) * r * 1.36, y1 = sy + std::sin(ang) * r * 1.36;
                    double x2 = sx + std::cos(ang) * r * 1.72, y2 = sy + std::sin(ang) * r * 1.72;
                    c.line(x1, y1, x2, y2, s * 0.045, sun);
                }
            }
            c.fill_circle(sx, sy, r, sun);
            c.fill_circle(sx - r * 0.22, sy - r * 0.24, r * 0.55, with_alpha(sun_light, 0.32f * a));
        };

        auto draw_moon = [&](double mx, double my, double r) {
            c.fill_circle(mx, my, r * 1.28, with_alpha(moon, 0.10f * a));
            c.ellipse_arc(mx, my, r, r, 55.0, 250.0, s * 0.20 * (r / (s * 0.24)), moon);
            // little stars
            double pts[3][2] = {{0.27, -0.25}, {0.32, 0.02}, {-0.05, -0.33}};
            for (int i = 0; i < 3; ++i) {
                double px = mx + pts[i][0] * s, py = my + pts[i][1] * s;
                c.line(px - s * 0.026, py, px + s * 0.026, py, s * 0.028, with_alpha(moon, 0.85f * a));
                c.line(px, py - s * 0.026, px, py + s * 0.026, s * 0.028, with_alpha(moon, 0.85f * a));
            }
        };

        switch (kind) {
            case SceneKind::Clear:
                if (use_night) draw_moon(cx, cy - 0.03 * s, s * 0.24);
                else draw_sun(cx, cy - 0.03 * s, s * 0.22, true);
                break;
            case SceneKind::Partly: {
                if (use_night) draw_moon(cx - 0.14 * s, cy - 0.15 * s, s * 0.155);
                else draw_sun(cx - 0.15 * s, cy - 0.15 * s, s * 0.155, true);
                draw_cloud(c, cx, cy + 0.02 * s, s, 0.09 * s, a, shade, cloud, 0.90);
                break;
            }
            case SceneKind::Cloudy:
                draw_cloud(c, cx, cy - 0.13 * s, s, -0.07 * s, a * 0.55, shade, cloud, 0.72);
                draw_cloud(c, cx, cy + 0.02 * s, s, 0.03 * s, a, shade, cloud, 0.94);
                break;
            case SceneKind::Rain: {
                draw_cloud(c, cx, cy - 0.02 * s, s, 0.0, a, shade, cloud, 0.90);
                double xs[3] = {-0.18, 0.01, 0.18};
                double ys[3] = {0.22, 0.25, 0.21};
                for (int i = 0; i < 3; ++i) {
                    double x = cx + xs[i] * s, y = cy + ys[i] * s;
                    c.line(x, y, x - 0.055 * s, y + 0.15 * s, s * 0.05, rain);
                }
                break;
            }
            case SceneKind::Snow: {
                draw_cloud(c, cx, cy - 0.04 * s, s, 0.0, a, shade, cloud, 0.90);
                double fxs[3] = {-0.19, 0.02, 0.21};
                double fys[3] = {0.30, 0.35, 0.25};
                for (int i = 0; i < 3; ++i) {
                    double x = cx + fxs[i] * s, y = cy + fys[i] * s, r = 0.062 * s;
                    for (int k = 0; k < 3; ++k) {
                        double ang = k * kPi / 3.0 + 0.2;
                        c.line(x - std::cos(ang) * r, y - std::sin(ang) * r,
                               x + std::cos(ang) * r, y + std::sin(ang) * r, s * 0.036, snow);
                    }
                }
                break;
            }
            case SceneKind::Storm: {
                draw_cloud(c, cx, cy - 0.05 * s, s, 0.0, a, shade, cloud, 0.92);
                c.line(cx - 0.25 * s, cy + 0.21 * s, cx - 0.29 * s, cy + 0.34 * s, s * 0.045, with_alpha(rain, 0.75f));
                c.polyline({{cx + 0.03 * s, cy + 0.12 * s}, {cx - 0.08 * s, cy + 0.30 * s},
                            {cx + 0.01 * s, cy + 0.30 * s}, {cx - 0.05 * s, cy + 0.49 * s}},
                           s * 0.07, bolt, false);
                break;
            }
            case SceneKind::Fog: {
                draw_cloud(c, cx, cy - 0.10 * s, s, 0.0, a * 0.92, shade, cloud, 0.86);
                double ys[3] = {0.17, 0.27, 0.37};
                double lens[3] = {0.58, 0.70, 0.50};
                double offs[3] = {0.0, -0.05, 0.05};
                for (int i = 0; i < 3; ++i) {
                    double y = cy + ys[i] * s;
                    c.line(cx + (offs[i] - lens[i] * 0.5) * s, y, cx + (offs[i] + lens[i] * 0.5) * s, y,
                           s * 0.055, with_alpha(cloud, 0.86f));
                }
                break;
            }
            case SceneKind::Wind: {
                std::vector<Pt> s1 = {{cx - 0.36 * s, cy - 0.16 * s}, {cx + 0.12 * s, cy - 0.16 * s}};
                for (int i = 1; i <= 10; ++i) {
                    double t = i / 10.0, u = 1.0 - t;
                    double x1 = 0.12, y1 = -0.16, x2 = 0.37, y2 = -0.16, x3 = 0.40, y3 = -0.44, x4 = 0.19, y4 = -0.44;
                    double px = u * u * u * x1 + 3 * u * u * t * x2 + 3 * u * t * t * x3 + t * t * t * x4;
                    double py = u * u * u * y1 + 3 * u * u * t * y2 + 3 * u * t * t * y3 + t * t * t * y4;
                    s1.push_back(Pt{cx + px * s, cy + py * s});
                }
                std::vector<Pt> s2 = {{cx - 0.30 * s, cy + 0.04 * s}, {cx + 0.22 * s, cy + 0.04 * s}};
                for (int i = 1; i <= 10; ++i) {
                    double t = i / 10.0, u = 1.0 - t;
                    double x1 = 0.22, y1 = 0.04, x2 = 0.45, y2 = 0.04, x3 = 0.46, y3 = 0.30, x4 = 0.25, y4 = 0.30;
                    double px = u * u * u * x1 + 3 * u * u * t * x2 + 3 * u * t * t * x3 + t * t * t * x4;
                    double py = u * u * u * y1 + 3 * u * u * t * y2 + 3 * u * t * t * y3 + t * t * t * y4;
                    s2.push_back(Pt{cx + px * s, cy + py * s});
                }
                c.polyline(s1, s * 0.055, cloud, false);
                c.polyline(s2, s * 0.055, cloud, false);
                c.line(cx - 0.19 * s, cy + 0.23 * s, cx + 0.06 * s, cy + 0.23 * s, s * 0.055, with_alpha(cloud, 0.85f));
                break;
            }
        }
    }

    // ---- Cards and general widgets ---------------------------------------
    void draw_card(Canvas& c, const Rect& r, double radius = 22.0) const {
        c.soft_shadow(r.x, r.y, r.w, r.h, radius, 0.24f);
        c.fill_round_rect_gradient(r.x, r.y, r.w, r.h, radius,
                                   Color{0.066f, 0.105f, 0.215f, 0.86f},
                                   Color{0.047f, 0.078f, 0.170f, 0.86f},
                                   Color{0.040f, 0.062f, 0.135f, 0.88f});
        c.stroke_round_rect(r.x, r.y, r.w, r.h, radius, 1.0, white_a(0.085f));
    }

    void section_header(Canvas& c, const Rect& r, const std::string& title, const std::string& right,
                        const Color& accent) const {
        c.fill_round_rect(r.x + 24, r.y + 17, 3.5, 15.0, 1.75, with_alpha(accent, 0.95f));
        c.text(r.x + 37, r.y + 31.0, title, 13.4, white_a(0.95f), 2.7, 0.10, 0);
        if (!right.empty()) {
            c.text(r.x + r.w - 24, r.y + 30.0, right, 11.0, white_a(0.72f), 2.05, 0.05, 2);
        }
    }

    void draw_spinner(Canvas& c, double cx, double cy, double radius, double width, double angle_deg,
                      const Color& track, const Color& arc_color) const {
        c.stroke_circle(cx, cy, radius, width, track);
        c.ellipse_arc(cx, cy, radius, radius, angle_deg, 105.0, width, arc_color);
    }

    // ---- Background -------------------------------------------------------
    void draw_background(Canvas& c, double W, double H, bool animate) const {
        c.diagonal_gradient(0, 0, W, H, hex_color(0x070A1A), hex_color(0x0C1229), hex_color(0x080D1F));
        double t = animate ? clock : 0.0;
        double d = std::max(W, H);
        c.radial_glow(W * 0.10 + std::sin(t * 0.11) * 26.0, H * 0.06 + std::cos(t * 0.09) * 18.0, d * 0.52,
                      hex_color(0x675CFF, 0.30f), 0.95f);
        c.radial_glow(W * 0.93 + std::cos(t * 0.08) * 20.0, H * 0.20 + std::sin(t * 0.10) * 22.0, d * 0.42,
                      hex_color(0x1CB7D8, 0.20f), 0.85f);
        c.radial_glow(W * 0.56, H * 1.03 + std::sin(t * 0.07) * 16.0, d * 0.44,
                      hex_color(0xFF7A4D, 0.11f), 0.9f);

        // Small, quiet dot fields in two corners.
        for (int row = 0; row < 4; ++row) {
            for (int col = 0; col < 7; ++col) {
                double x = W - 58.0 - col * 20.0;
                double y = 110.0 + row * 20.0;
                c.fill_circle(x, y, 1.25, white_a(0.055f - col * 0.005f));
                double x2 = 34.0 + col * 20.0;
                double y2 = H - 34.0 - row * 20.0;
                c.fill_circle(x2, y2, 1.25, white_a(0.045f - col * 0.004f));
            }
        }
        // Thin hairline under the top bar.
        c.horizontal_gradient(28.0, 78.0, W - 56.0, 1.0, white_a(0.0f), white_a(0.07f));
        c.horizontal_gradient(28.0, 78.0, (W - 56.0) * 0.5, 1.0, white_a(0.08f), white_a(0.0f));
    }

    // ---- Top bar ----------------------------------------------------------
    void draw_topbar(Canvas& c, double W, bool interactive) {
        const double y = 24.0, h = 40.0, pad = 28.0;
        brand_rect = Rect{pad, y, 226.0, h};
        // Place the bookmark button right after the brand name, which is wider than its box.
        double brand_end = pad + 52.0 + c.text_width("WEATHERUNDERGROUND", 16.5, 0.12);
        places_rect = Rect{brand_end + 14.0, y, 42.0, h};
        double right = W - pad;
        about_rect = Rect{right - 42.0, y, 42.0, h};
        refresh_rect = Rect{about_rect.x - 8.0 - 42.0, y, 42.0, h};
        snap_rect = Rect{refresh_rect.x - 8.0 - 124.0, y, 124.0, h};
        unit_rect = Rect{snap_rect.x - 8.0 - 104.0, y, 104.0, h};
        double search_w = clampd((W - 50.0) * 0.25, 230.0, 340.0);
        search_rect = Rect{unit_rect.x - 12.0 - search_w, y, search_w, h};

        if (interactive) {
            hits.push_back(Hit{brand_rect, HitKind::Brand});
            hits.push_back(Hit{places_rect, HitKind::Places});
            hits.push_back(Hit{search_rect, HitKind::Search});
            hits.push_back(Hit{unit_rect, HitKind::UnitF, 0});
            hits.push_back(Hit{Rect{unit_rect.x + unit_rect.w * 0.5, unit_rect.y, unit_rect.w * 0.5, unit_rect.h}, HitKind::UnitC});
            hits.push_back(Hit{refresh_rect, HitKind::Refresh});
            hits.push_back(Hit{snap_rect, HitKind::Snapshot});
            hits.push_back(Hit{about_rect, HitKind::About});
        }

        // Brand mark: a small gradient tile with a sun and cloud.
        Rect mark{pad, y, 40.0, 40.0};
        c.fill_round_rect_gradient(mark.x, mark.y, mark.w, mark.h, 12.5,
                                   hex_color(0x7F6DFF), hex_color(0x5567F4), hex_color(0x27C4E8));
        c.fill_circle(mark.x + 25.5, mark.y + 14.0, 5.6, hex_color(0xFFD36E));
        c.fill_circle(mark.x + 25.5, mark.y + 14.0, 8.6, hex_color(0xFFD36E, 0.20f));
        c.fill_circle(mark.x + 13.5, mark.y + 26.5, 5.4, hex_color(0xFFFFFF, 0.96f));
        c.fill_circle(mark.x + 20.5, mark.y + 22.5, 7.0, hex_color(0xFFFFFF, 0.96f));
        c.fill_circle(mark.x + 27.5, mark.y + 26.5, 5.4, hex_color(0xFFFFFF, 0.96f));
        c.fill_round_rect(mark.x + 12.5, mark.y + 25.0, 21.0, 7.5, 3.7, hex_color(0xFFFFFF, 0.96f));

        c.text(pad + 52.0, y + 20.0, "WEATHERUNDERGROUND", 16.5, white_a(0.97f), 2.5, 0.12, 0);
        c.text(pad + 52.0, y + 35.5, "LIVE WEATHER DASHBOARD", 10.8, white_a(0.72f), 2.05, 0.06, 0);

        // Saved places button.
        bool places_hover = over(places_rect);
        bool places_on = places_open || places_hover;
        c.fill_round_rect(places_rect.x, places_rect.y, places_rect.w, places_rect.h, 12.0,
                          white_a(places_on ? 0.115f : 0.052f));
        c.stroke_round_rect(places_rect.x, places_rect.y, places_rect.w, places_rect.h, 12.0, 1.1,
                            places_open ? hex_color(0x8E8CFF, 0.72f) : white_a(0.10f));
        Color plcol = white_a(places_on ? 1.0f : 0.86f);
        double bmx = places_rect.x + places_rect.w * 0.5, bmy = places_rect.y + places_rect.h * 0.5;
        c.polyline({{bmx - 4.6, bmy - 6.8}, {bmx + 4.6, bmy - 6.8}, {bmx + 4.6, bmy + 6.8},
                    {bmx, bmy + 2.4}, {bmx - 4.6, bmy + 6.8}},
                   1.8, plcol, true);
        if (!saved_places.empty()) {
            double bx = places_rect.x + places_rect.w - 7.0, by = places_rect.y + 7.5;
            c.fill_circle(bx, by, 7.6, hex_color(0x7A7CFF, 0.98f));
            c.text(bx, by + 3.1, std::to_string(saved_places.size()), 8.6, white_a(1.0f), 1.8, 0.02, 1);
        }

        // Search field.
        bool search_hover = over(search_rect) && !suggestions_open;
        Color sfill = white_a(search_focused ? 0.085f : (search_hover ? 0.075f : 0.052f));
        c.fill_round_rect(search_rect.x, search_rect.y, search_rect.w, search_rect.h, 12.0, sfill);
        c.stroke_round_rect(search_rect.x, search_rect.y, search_rect.w, search_rect.h, 12.0, 1.1,
                            search_focused ? hex_color(0x8E8CFF, 0.72f) : white_a(0.10f));
        double icon_cx = search_rect.x + 23.0, icon_cy = search_rect.y + search_rect.h * 0.5 - 0.5;
        Color icon_col = search_focused ? hex_color(0xBFC2FF, 0.95f) : white_a(0.48f);
        c.stroke_circle(icon_cx - 1.0, icon_cy - 1.0, 5.6, 1.9, icon_col);
        c.line(icon_cx + 3.4, icon_cy + 3.4, icon_cx + 7.8, icon_cy + 7.8, 2.0, icon_col);

        double text_x = search_rect.x + 42.0;
        double text_base = search_rect.y + 25.8;
        double max_text_w = search_rect.w - 42.0 - (query_text.empty() ? 16.0 : 46.0);
        double caret_x = text_x;
        if (query_text.empty()) {
            c.text(text_x, text_base, "SEARCH CITY OR POSTCODE", 11.2, white_a(0.62f), 1.95, 0.06, 0);
            caret_x = text_x;
        } else {
            std::string shown = fit_tail(c, query_text, 12.4, 0.05, max_text_w);
            c.text(text_x, text_base, shown, 12.4, white_a(0.97f), 2.1, 0.05, 0);
            caret_x = text_x + tw(c, shown, 12.4, 0.05) + 2.5;
        }
        if (search_focused) {
            bool blink = std::fmod(clock, 1.0) < 0.56;
            if (blink) c.fill_round_rect(caret_x, search_rect.y + 10.5, 2.0, 19.0, 1.0, hex_color(0xBFC2FF));
        }
        if (!query_text.empty()) {
            Rect clear{search_rect.x + search_rect.w - 34.0, search_rect.y + 8.0, 26.0, 24.0};
            if (interactive) hits.push_back(Hit{clear, HitKind::ClearSearch});
            bool ch = over(clear);
            Color cc = white_a(ch ? 0.8f : 0.42f);
            double ccx = clear.x + clear.w * 0.5, ccy = clear.y + clear.h * 0.5;
            c.line(ccx - 4.2, ccy - 4.2, ccx + 4.2, ccy + 4.2, 1.7, cc);
            c.line(ccx + 4.2, ccy - 4.2, ccx - 4.2, ccy + 4.2, 1.7, cc);
        }

        // Unit toggle.
        c.fill_round_rect(unit_rect.x, unit_rect.y, unit_rect.w, unit_rect.h, 12.0, white_a(0.052f));
        c.stroke_round_rect(unit_rect.x, unit_rect.y, unit_rect.w, unit_rect.h, 12.0, 1.1, white_a(0.10f));
        double half = unit_rect.w * 0.5;
        Rect f_half{unit_rect.x + 3.0, unit_rect.y + 3.0, half - 4.0, unit_rect.h - 6.0};
        Rect c_half{unit_rect.x + half + 1.0, unit_rect.y + 3.0, half - 4.0, unit_rect.h - 6.0};
        Rect active = metric ? c_half : f_half;
        c.fill_round_rect(active.x, active.y, active.w, active.h, 9.0, hex_color(0x7A7CFF, 0.96f));
        c.radial_glow(active.x + active.w * 0.5, active.y + active.h * 0.5, active.w * 0.7, hex_color(0xB7B5FF, 0.22f), 0.8f);
        Color f_col = metric ? white_a(0.62f) : white_a(0.98f);
        Color c_col = metric ? white_a(0.98f) : white_a(0.62f);
        if (!metric && over(f_half)) f_col = white_a(1.0f);
        if (metric && over(c_half)) c_col = white_a(1.0f);
        c.text(f_half.x + f_half.w * 0.5, unit_rect.y + 25.9, "\xC2\xB0""F", 12.6, f_col, 2.3, 0.04, 1);
        c.text(c_half.x + c_half.w * 0.5, unit_rect.y + 25.9, "\xC2\xB0""C", 12.6, c_col, 2.3, 0.04, 1);

        // Save PNG button.
        bool snap_hover = over(snap_rect);
        c.fill_round_rect(snap_rect.x, snap_rect.y, snap_rect.w, snap_rect.h, 12.0, white_a(snap_hover ? 0.115f : 0.052f));
        c.stroke_round_rect(snap_rect.x, snap_rect.y, snap_rect.w, snap_rect.h, 12.0, 1.1, white_a(0.10f));
        Color scol = white_a(snap_hover ? 1.0f : 0.86f);
        double cam_x = snap_rect.x + 20.0, cam_cy = snap_rect.y + snap_rect.h * 0.5 + 0.5;
        c.stroke_round_rect(cam_x - 8.0, cam_cy - 5.8, 16.0, 12.0, 3.2, 1.8, scol);
        c.polyline({{cam_x - 3.7, cam_cy - 5.8}, {cam_x - 2.3, cam_cy - 8.6}, {cam_x + 2.3, cam_cy - 8.6}, {cam_x + 3.7, cam_cy - 5.8}}, 1.8, scol, false);
        c.stroke_circle(cam_x, cam_cy + 0.3, 2.9, 1.7, scol);
        c.text(snap_rect.x + 40.0, snap_rect.y + 25.7, "SAVE PNG", 10.6, scol, 2.1, 0.07, 0);

        // Refresh button.
        bool ref_hover = over(refresh_rect);
        c.fill_round_rect(refresh_rect.x, refresh_rect.y, refresh_rect.w, refresh_rect.h, 12.0, white_a(ref_hover ? 0.115f : 0.052f));
        c.stroke_round_rect(refresh_rect.x, refresh_rect.y, refresh_rect.w, refresh_rect.h, 12.0, 1.1, white_a(0.10f));
        double rcx = refresh_rect.x + refresh_rect.w * 0.5, rcy = refresh_rect.y + refresh_rect.h * 0.5;
        if (refreshing) {
            draw_spinner(c, rcx, rcy, 7.2, 2.0, clock * 260.0, white_a(0.18f), hex_color(0xBFC2FF));
        } else {
            Color rcol = white_a(ref_hover ? 1.0f : 0.86f);
            double end_deg = -32.0, start_deg = end_deg - 262.0;
            c.ellipse_arc(rcx, rcy, 7.2, 7.2, start_deg, 262.0, 2.0, rcol);
            double a = end_deg * kPi / 180.0;
            double tip_x = rcx + 7.2 * std::cos(a), tip_y = rcy + 7.2 * std::sin(a);
            double tx = -std::sin(a), ty = std::cos(a);
            double nx = std::cos(a), ny = std::sin(a);
            c.line(tip_x, tip_y, tip_x - tx * 4.2 + nx * 3.0, tip_y - ty * 4.2 + ny * 3.0, 2.0, rcol);
            c.line(tip_x, tip_y, tip_x - tx * 4.2 - nx * 3.0, tip_y - ty * 4.2 - ny * 3.0, 2.0, rcol);
        }

        // About button: a small information mark at the far right.
        bool about_hover = over(about_rect);
        bool about_on = about_open || about_hover;
        c.fill_round_rect(about_rect.x, about_rect.y, about_rect.w, about_rect.h, 12.0,
                          white_a(about_on ? 0.115f : 0.052f));
        c.stroke_round_rect(about_rect.x, about_rect.y, about_rect.w, about_rect.h, 12.0, 1.1,
                            about_open ? hex_color(0x8E8CFF, 0.72f) : white_a(0.10f));
        Color icol = white_a(about_on ? 1.0f : 0.86f);
        double icx = about_rect.x + about_rect.w * 0.5, icy = about_rect.y + about_rect.h * 0.5;
        c.stroke_circle(icx, icy, 8.6, 1.7, icol);
        c.fill_circle(icx, icy - 4.0, 1.35, icol);
        c.line(icx, icy - 1.0, icx, icy + 5.0, 1.9, icol);

        // Keyboard focus ring (not drawn in exported snapshots).
        if (interactive) {
            auto ring = [&](const Rect& r, double radius) {
                c.stroke_round_rect(r.x - 3.0, r.y - 3.0, r.w + 6.0, r.h + 6.0, radius, 4.0,
                                    hex_color(0xAFAEFF, 0.28f));
                c.stroke_round_rect(r.x - 3.0, r.y - 3.0, r.w + 6.0, r.h + 6.0, radius, 1.8,
                                    hex_color(0xE4E2FF, 0.96f));
            };
            if (search_focused) ring(search_rect, 14.0);
            if (focus == Focus::UnitF) ring(f_half, 11.0);
            if (focus == Focus::UnitC) ring(c_half, 11.0);
            if (focus == Focus::Places) ring(places_rect, 14.0);
            if (focus == Focus::Refresh) ring(refresh_rect, 14.0);
            if (focus == Focus::Snapshot) ring(snap_rect, 14.0);
        }
    }

    // ---- Hero -------------------------------------------------------------
    void draw_hero(Canvas& c, const Rect& r, const Scene& sc, double e, bool interactive) {
        const CurrentConditions& cur = data.current;
        c.fill_round_rect_gradient(r.x, r.y, r.w, r.h, 22.0, sc.g1, sc.g2, sc.g3);
        // Deepen the text corner a little, and add a soft glow behind the icon.
        c.radial_glow_clipped(r.x + 20.0, r.y + 10.0, r.w * 0.78, black_a(0.26f), 0.95f,
                              r.x, r.y, r.w, r.h, 22.0);
        double i_size = std::min(114.0, r.w * 0.265);
        double icon_cx = r.x + r.w - 18.0 - i_size * 0.52;
        double icon_cy = r.y + r.h * 0.40;
        c.radial_glow_clipped(icon_cx, icon_cy, i_size * 1.02, with_alpha(lighten(sc.accent, 0.25f), 0.34f), 1.0f,
                              r.x, r.y, r.w, r.h, 22.0);
        // Decorative orbit rings behind the condition icon.
        c.stroke_circle(icon_cx, icon_cy, i_size * 0.56, 1.1, white_a(0.16f));
        c.stroke_circle(icon_cx, icon_cy, i_size * 0.72, 1.0, white_a(0.08f));
        c.fill_circle(icon_cx + i_size * 0.66, icon_cy - i_size * 0.44, 2.6, white_a(0.55f));
        c.fill_circle(icon_cx - i_size * 0.72, icon_cy + i_size * 0.36, 1.8, white_a(0.38f));
        c.stroke_round_rect(r.x + 0.5, r.y + 0.5, r.w - 1.0, r.h - 1.0, 22.0, 1.1, white_a(0.18f));

        double pad = 28.0;
        // On the shortest cards, lift the condition pill so the large number still has room.
        double squeeze = clampd((320.0 - r.h) * 0.60, 0.0, 10.0);
        // Location.
        double name_size = 27.0;
        while (name_size > 18.0 && tw(c, data.location.name, name_size, 0.04) > r.w - pad * 2.0) name_size -= 1.0;
        c.text(r.x + pad, r.y + 44.0, fit(c, data.location.name, name_size, 0.04, r.w - pad * 2.0), name_size,
               with_alpha(white_a(0.99f), 0.98f * e), 3.2, 0.04, 0);
        std::string context = data.location.context;
        c.text(r.x + pad, r.y + 65.0, fit(c, context, 10.8, 0.07, r.w - pad * 2.0), 10.8,
               with_alpha(white_a(0.86f), 0.9f * e), 2.0, 0.07, 0);

        // Condition pill.
        std::string phrase = fit(c, cur.phrase, 11.0, 0.07, std::max(100.0, r.w - pad * 2.0 - i_size - 14.0));
        double pill_w = tw(c, phrase, 11.0, 0.07) + 32.0;
        double pill_y = r.y + 78.0 - squeeze;
        c.fill_round_rect(r.x + pad, pill_y, pill_w, 28.0, 14.0, with_alpha(white_a(0.20f), 0.94f * e));
        c.stroke_round_rect(r.x + pad, pill_y, pill_w, 28.0, 14.0, 1.2, with_alpha(white_a(0.28f), 0.94f * e));
        c.text(r.x + pad + 16.0, pill_y + 19.0, phrase, 11.0, with_alpha(white_a(0.99f), 0.97f * e), 2.2, 0.07, 0);

        // Huge temperature. Keep a clear gap below the pill on every card height.
        std::string temp = temp_text(cur.temperature);
        double temp_base = r.y + r.h - 90.0;
        double temp_size = std::min(112.0, temp_base - (pill_y + 28.0 + 9.0));
        double max_temp_w = r.w - pad - (i_size + 44.0);
        while (temp_size > 64.0 && tw(c, temp, temp_size, -0.01) > max_temp_w) temp_size -= 2.0;
        c.text(r.x + pad - 4.0, temp_base, temp, temp_size, with_alpha(white_a(1.0f), 0.98f * e),
               std::max(5.0, temp_size * 0.085), -0.01, 0);

        // Feels like.
        c.text(r.x + pad + 2.0, temp_base + 25.0, "FEELS LIKE " + temp_text(cur.feels_like), 11.2,
               with_alpha(white_a(0.94f), 0.96f * e), 2.05, 0.06, 0);

        // Bottom strip: high/low and update time, or an offline note with Retry.
        double line_y = r.y + r.h - 42.0;
        c.horizontal_gradient(r.x + pad, line_y, r.w - pad * 2.0, 1.0, with_alpha(white_a(0.28f), 0.9f * e), white_a(0.0f));
        if (stale) {
            Color note = with_alpha(hex_color(0xFFD67A), 0.98f * static_cast<float>(e));
            Rect btn{r.x + r.w - pad - 84.0, r.y + r.h - 35.0, 84.0, 26.0};
            if (interactive) hits.push_back(Hit{btn, HitKind::Retry});
            std::string note_text = trim_text("LAST UPDATED " + date_short(cur.valid_local) + " " + time_12h(cur.valid_local));
            double note_max = std::max(60.0, btn.x - 10.0 - (r.x + pad + 14.0));
            c.fill_circle(r.x + pad + 4.0, r.y + r.h - 25.5, 3.4, note);
            c.text(r.x + pad + 14.0, r.y + r.h - 22.0, fit(c, note_text, 10.6, 0.05, note_max), 10.6, note, 2.05, 0.05, 0);
            bool hov = interactive && over(btn);
            c.fill_round_rect(btn.x, btn.y, btn.w, btn.h, 13.0, hex_color(hov ? 0x9B9CFF : 0x7C7DFF, 0.98f));
            c.stroke_round_rect(btn.x, btn.y, btn.w, btn.h, 13.0, 1.2, white_a(0.26f));
            c.text(btn.x + btn.w * 0.5, btn.y + 17.5, "RETRY", 9.8, white_a(1.0f), 2.0, 0.08, 1);
        } else {
            double high = data.days.empty() ? cur.temperature : data.days[0].high;
            double low = data.days.empty() ? cur.temperature : data.days[0].low;
            c.text(r.x + pad, r.y + r.h - 17.0, "HIGH " + temp_text(high) + "   LOW " + temp_text(low), 11.4,
                   with_alpha(white_a(0.97f), 0.97f * e), 2.2, 0.05, 0);
            c.text(r.x + r.w - pad, r.y + r.h - 17.0, "UPDATED " + time_12h(cur.valid_local), 10.4,
                   with_alpha(white_a(0.86f), 0.94f * e), 1.85, 0.04, 2);
        }

        // Icon on top, then fade in.
        c.fill_circle(icon_cx, icon_cy, i_size * 0.58, white_a(0.045f));
        draw_weather_icon(c, icon_cx, icon_cy, i_size, cur.icon_code, cur.is_night, true, e, sc.accent, clock);
    }

    // ---- Hourly chart -----------------------------------------------------
    struct ChartPoint {
        std::string label;
        std::string time_local;
        std::string phrase;
        double temp = 0.0;
        double precip = 0.0;
        double temp_y = 0.0;
        double x = 0.0;
        int icon = 32;
        bool night = false;
    };

    static Pt catmull(const std::vector<Pt>& pts, double t_global) {
        int n = static_cast<int>(pts.size());
        if (n == 0) return Pt{};
        if (n == 1) return pts[0];
        int i = static_cast<int>(std::floor(t_global));
        if (i < 0) i = 0;
        if (i >= n - 1) i = n - 2;
        double t = t_global - i;
        Pt p0 = pts[std::max(0, i - 1)], p1 = pts[i], p2 = pts[i + 1], p3 = pts[std::min(n - 1, i + 2)];
        // Monotone-friendly Catmull-Rom with a gentle tension.
        double t2 = t * t, t3 = t2 * t;
        double x = 0.5 * ((2 * p1.x) + (-p0.x + p2.x) * t + (2 * p0.x - 5 * p1.x + 4 * p2.x - p3.x) * t2 +
                          (-p0.x + 3 * p1.x - 3 * p2.x + p3.x) * t3);
        double y = 0.5 * ((2 * p1.y) + (-p0.y + p2.y) * t + (2 * p0.y - 5 * p1.y + 4 * p2.y - p3.y) * t2 +
                          (-p0.y + 3 * p1.y - 3 * p2.y + p3.y) * t3);
        return Pt{x, y};
    }

    std::vector<Pt> smooth_monotone(const std::vector<Pt>& p, int per_seg) const {
        int n = static_cast<int>(p.size());
        std::vector<Pt> out;
        if (n < 2) return out;
        std::vector<double> dx(n - 1), slope(n - 1), m(n, 0.0);
        for (int i = 0; i < n - 1; ++i) {
            dx[i] = p[i + 1].x - p[i].x;
            slope[i] = dx[i] != 0.0 ? (p[i + 1].y - p[i].y) / dx[i] : 0.0;
        }
        for (int i = 1; i < n - 1; ++i) {
            if (slope[i - 1] * slope[i] <= 0.0) {
                m[i] = 0.0;
            } else {
                double w1 = 2.0 * dx[i] + dx[i - 1];
                double w2 = dx[i] + 2.0 * dx[i - 1];
                m[i] = (w1 + w2) / (w1 / slope[i - 1] + w2 / slope[i]);
            }
        }
        m[0] = slope[0];
        m[n - 1] = slope[n - 2];
        for (int i = 0; i < n - 1; ++i) {
            for (int k = 0; k < per_seg; ++k) {
                double t = static_cast<double>(k) / per_seg;
                double t2 = t * t, t3 = t2 * t;
                double h00 = 2 * t3 - 3 * t2 + 1, h10 = t3 - 2 * t2 + t, h01 = -2 * t3 + 3 * t2, h11 = t3 - t2;
                double y = h00 * p[i].y + h10 * dx[i] * m[i] + h01 * p[i + 1].y + h11 * dx[i] * m[i + 1];
                out.push_back(Pt{p[i].x + dx[i] * t, y});
            }
        }
        out.push_back(p.back());
        return out;
    }

    void draw_hourly(Canvas& c, const Rect& r, const Scene& sc, double e, bool interactive) {
        draw_card(c, r);
        section_header(c, r, "HOURLY TREND", "NEXT 12 HOURS  -  RAIN %", sc.accent);

        std::vector<ChartPoint> pts;
        ChartPoint now;
        now.label = "NOW";
        now.time_local = data.current.valid_local;
        now.phrase = data.current.phrase;
        now.temp = data.current.temperature;
        now.precip = data.hours.empty() ? 0.0 : data.hours.front().precip_chance;
        now.icon = data.current.icon_code;
        now.night = data.current.is_night;
        pts.push_back(now);
        for (int i = 0; i < static_cast<int>(data.hours.size()) && static_cast<int>(pts.size()) < 12; ++i) {
            const HourPoint& h = data.hours[i];
            ChartPoint p;
            p.label = hour_label(h.time_local);
            p.time_local = h.time_local;
            p.phrase = h.phrase;
            p.temp = h.temperature;
            p.precip = h.precip_chance;
            p.icon = h.icon_code;
            p.night = h.is_night;
            pts.push_back(p);
        }
        int n = static_cast<int>(pts.size());
        if (n < 2) return;

        double left = r.x + 32.0, right = r.x + r.w - 32.0;
        double plot_top = r.y + 100.0;
        double rain_base = r.y + r.h - 52.0;
        double plot_bottom = r.y + r.h - 112.0;
        double rain_max = 26.0;
        double label_base = r.y + r.h - 18.0;
        double dx = (right - left) / (n - 1);

        double tmin = pts[0].temp, tmax = pts[0].temp;
        for (const auto& p : pts) { tmin = std::min(tmin, p.temp); tmax = std::max(tmax, p.temp); }
        double span = std::max(1.5, tmax - tmin);
        double lo = tmin - span * 0.22, hi = tmax + span * 0.28;
        auto map_y = [&](double temp) {
            double t = (temp - lo) / std::max(0.001, hi - lo);
            return plot_bottom - clampd(t, 0.0, 1.0) * (plot_bottom - plot_top);
        };

        // Grid lines.
        for (int i = 0; i < 3; ++i) {
            double gy = plot_top + (plot_bottom - plot_top) * i / 2.0;
            c.horizontal_gradient(left, gy, right - left, 1.0, white_a(0.05f), white_a(0.02f));
        }
        c.horizontal_gradient(left, rain_base, right - left, 1.0, white_a(0.08f), white_a(0.04f));

        for (int i = 0; i < n; ++i) {
            pts[i].x = left + dx * i;
            pts[i].temp_y = map_y(pts[i].temp);
        }
        if (interactive) {
            chart_rect = Rect{left - dx * 0.45, r.y + 50.0, right - left + dx * 0.9, r.h - 70.0};
            chart_xs.clear();
            for (const auto& p : pts) chart_xs.push_back(p.x);
        }

        // Drawn portion of the curve (for the reveal animation).
        double prog = clampd(e, 0.0, 1.0);
        std::vector<Pt> anchors;
        for (const auto& p : pts) anchors.push_back(Pt{p.x, p.temp_y});
        std::vector<Pt> curve = smooth_monotone(anchors, 12);
        double max_x = left + (right - left) * prog;
        std::vector<Pt> shown;
        for (const Pt& p : curve) {
            if (p.x <= max_x) shown.push_back(p);
            else {
                if (!shown.empty()) {
                    Pt prev = shown.back();
                    double denom = p.x - prev.x;
                    double t = denom > 1e-9 ? (max_x - prev.x) / denom : 0.0;
                    shown.push_back(Pt{prev.x + (p.x - prev.x) * t, prev.y + (p.y - prev.y) * t});
                }
                break;
            }
        }

        // Rain bars behind the curve.
        for (int i = 0; i < n; ++i) {
            double p = clampd(pts[i].precip, 0.0, 100.0);
            double h = std::max(2.5, p / 100.0 * rain_max);
            Color bar = hex_color(0x6DCBFF, 0.18f + 0.52f * static_cast<float>(p / 100.0));
            if (i > (n - 1) * prog + 0.5) bar.a *= 0.35f;
            c.fill_round_rect(pts[i].x - 4.0, rain_base - h, 8.0, h, 4.0, with_alpha(bar, bar.a * e));
            if (p >= 10.0) {
                c.text(pts[i].x, rain_base - h - 7.0, fmt_int(p) + "%", 9.4,
                       with_alpha(hex_color(0xB5E7FF, 0.96f), 0.95f * e), 1.8, 0.02, 1);
            }
        }

        // Area fill under the temperature curve.
        if (shown.size() >= 2) {
            c.fill_under_curve(shown, plot_bottom + 14.0, with_alpha(sc.accent, 0.28f * e), with_alpha(sc.accent, 0.0f));
            c.polyline(shown, 2.6, with_alpha(sc.accent, 0.96f * e), false);
        }

        // Vertical guide for the hovered hour.
        if (interactive && hover_hour >= 0 && hover_hour < n && prog > 0.98) {
            const ChartPoint& hp = pts[hover_hour];
            c.line(hp.x, plot_top - 8.0, hp.x, rain_base + 2.0, 1.1, white_a(0.20f));
        }

        // Points, temperature labels, and time labels.
        for (int i = 0; i < n; ++i) {
            const ChartPoint& p = pts[i];
            float local = static_cast<float>(clampd(prog * (n - 1) - i + 1.0, 0.0, 1.0));
            if (local <= 0.0f) continue;
            bool active = (interactive && i == hover_hour) || i == 0;
            Color dot = active ? white_a(1.0f) : with_alpha(sc.accent, 1.0f);
            double radius = active ? 4.0 : 3.0;
            c.fill_circle(p.x, p.temp_y, radius + (active ? 3.0 : 0.0), with_alpha(dot, (active ? 0.18f : 0.10f) * local * e));
            c.fill_circle(p.x, p.temp_y, radius, with_alpha(dot, local * e));
            if (!active) c.stroke_circle(p.x, p.temp_y, radius + 0.9, 1.2, with_alpha(hex_color(0x0D1733), 0.95f * local * e));
            c.text(p.x, p.temp_y - 12.5, temp_text(p.temp), 11.2,
                   with_alpha(white_a(active ? 1.0f : 0.90f), local * 0.96f * e), active ? 2.45 : 2.1, 0.0, 1);
            c.text(p.x, label_base, p.label, 10.2,
                   with_alpha(white_a(active ? 1.0f : 0.70f), local * 0.96f * e), active ? 2.15 : 1.85, 0.02, 1);
        }

        // Hover card.
        if (interactive && hover_hour >= 0 && hover_hour < n && prog > 0.98) {
            const ChartPoint& hp = pts[hover_hour];
            std::string title = (hover_hour == 0 ? std::string("NOW") : time_12h(hp.time_local)) + "  /  " + temp_text(hp.temp);
            std::string sub = fit(c, hp.phrase.empty() ? "FORECAST" : hp.phrase, 10.0, 0.04, 150.0);
            std::string rain_line = "RAIN " + fmt_int(hp.precip) + "%";
            double bw = 230.0, bh = 72.0;
            double bx = clampd(hp.x - bw * 0.5, r.x + 12.0, r.x + r.w - bw - 12.0);
            double by = std::max(r.y + 52.0, std::min(hp.temp_y - 82.0, plot_top - 8.0));
            if (hover_hour == 0) by = r.y + 52.0;
            c.soft_shadow(bx, by, bw, bh, 14.0, 0.30f);
            c.fill_round_rect(bx, by, bw, bh, 14.0, hex_color(0x0A1228, 0.97f));
            c.stroke_round_rect(bx, by, bw, bh, 14.0, 1.2, with_alpha(sc.accent, 0.62f));
            c.text(bx + 15.0, by + 25.0, title, 11.2, white_a(0.98f), 2.3, 0.04, 0);
            c.text(bx + 15.0, by + 45.0, sub, 10.0, white_a(0.74f), 1.85, 0.04, 0);
            c.text(bx + bw - 15.0, by + 25.0, rain_line, 10.0, hex_color(0xB5E7FF, 0.98f), 2.0, 0.04, 2);
            c.text(bx + bw - 15.0, by + 45.0, "CHANCE", 9.2, white_a(0.64f), 1.7, 0.06, 2);
        }
    }

    // ---- 7-day outlook ----------------------------------------------------
    void draw_daily(Canvas& c, const Rect& r, const Scene& sc, double e) const {
        draw_card(c, r);
        int count = std::min<int>(7, static_cast<int>(data.days.size()));
        if (count <= 0) return;
        // The API narrative is fetched in metric units, so only show it in metric mode.
        std::string summary = metric ? data.days[0].narrative : std::string();
        if (!summary.empty() && r.w > 1040.0) {
            if (summary.size() > 72) {
                std::size_t cut = summary.rfind(' ', 72);
                summary = summary.substr(0, cut == std::string::npos ? 72 : cut) + "...";
            }
            summary = fit(c, summary, 10.2, 0.03, r.w * 0.55);
        } else {
            summary.clear();
        }
        section_header(c, r, "7-DAY OUTLOOK", summary, sc.accent);

        double gap = 10.0;
        double start_x = r.x + 22.0;
        double cols_w = r.w - 44.0;
        double col_w = (cols_w - gap * (count - 1)) / count;
        double tile_top = r.y + 44.0;
        double tile_h = r.h - 44.0 - 14.0;
        if (tile_h < 140.0) {
            tile_top = r.y + 40.0;
            tile_h = r.h - 40.0 - 10.0;
        }
        double week_min = data.days[0].low, week_max = data.days[0].high;
        for (int i = 1; i < count; ++i) {
            week_min = std::min(week_min, data.days[i].low);
            week_max = std::max(week_max, data.days[i].high);
        }
        double week_span = std::max(1.0, week_max - week_min);

        for (int i = 0; i < count; ++i) {
            const DayPoint& d = data.days[i];
            double x = start_x + i * (col_w + gap);
            double cx = x + col_w * 0.5;
            bool today = i == 0;
            c.fill_round_rect(x, tile_top, col_w, tile_h, 15.0,
                              today ? with_alpha(sc.accent, 0.115f * static_cast<float>(e)) : white_a(0.028f * static_cast<float>(e)));
            c.stroke_round_rect(x, tile_top, col_w, tile_h, 15.0, 1.0,
                                today ? with_alpha(sc.accent, 0.42f * static_cast<float>(e)) : white_a(0.045f * static_cast<float>(e)));

            double content_h = 165.0;
            double top = tile_top + std::max(3.0, (tile_h - content_h) * 0.5);
            std::string day = today ? "TODAY" : (i == 1 ? "TOMORROW" : upper_ascii(d.day_name.substr(0, 3)));
            double day_size = i == 1 && !today ? 10.8 : 12.0;
            c.text(cx, top + 15.0, day, day_size, with_alpha(today ? white_a(1.0f) : white_a(0.94f), 0.97f * e),
                   today ? 2.6 : 2.3, 0.07, 1);
            c.text(cx, top + 30.5, date_short(d.date_iso), 9.8, with_alpha(white_a(0.72f), 0.94f * e), 1.8, 0.05, 1);

            draw_weather_icon(c, cx, top + 62.0, 40.5, d.icon_code, false, false, e, sc.accent, 0.0);

            c.text(cx, top + 106.0, temp_text(d.high), 19.0, with_alpha(white_a(0.99f), 0.98f * e), 3.35, 0.0, 1);
            c.text(cx, top + 123.0, "LOW " + temp_text(d.low), 10.2, with_alpha(white_a(0.74f), 0.96f * e), 1.9, 0.05, 1);

            // Temperature range track.
            double track_w = std::max(24.0, col_w - 34.0);
            double track_x = cx - track_w * 0.5;
            double track_y = top + 137.0;
            c.fill_round_rect(track_x, track_y, track_w, 5.0, 2.5, white_a(0.14f));
            double t0 = (d.low - week_min) / week_span;
            double t1 = (d.high - week_min) / week_span;
            double sx = track_x + track_w * t0;
            double ex = track_x + track_w * t1;
            if (ex - sx < 9.0) ex = sx + 9.0;
            if (ex > track_x + track_w) { ex = track_x + track_w; sx = std::max(track_x, ex - 9.0); }
            c.fill_round_rect(sx, track_y, ex - sx, 5.0, 2.5, with_alpha(sc.accent, 0.98f * static_cast<float>(e)));
            c.fill_circle(ex, track_y + 2.5, 4.0, with_alpha(white_a(0.97f), 0.97f * e));
            c.fill_circle(sx, track_y + 2.5, 2.8, with_alpha(sc.accent, 0.98f * e));

            c.text(cx, top + 160.0, fmt_int(d.precip_chance) + "% RAIN", 9.9,
                   with_alpha(hex_color(0xB5E7FF, 0.97f), 0.96f * e), 1.9, 0.04, 1);
        }
    }

    // ---- Wind -------------------------------------------------------------
    void draw_wind(Canvas& c, const Rect& r, const Scene& sc, double e) const {
        draw_card(c, r);
        section_header(c, r, "WIND", "", sc.accent);
        const CurrentConditions& cur = data.current;
        double cx = r.x + 68.0;
        double cy = r.y + r.h * 0.5 + 9.0;
        double radius = 37.0;

        c.radial_glow(cx, cy, 52.0, with_alpha(sc.accent, 0.12f * static_cast<float>(e)), 0.9f);
        c.stroke_circle(cx, cy, radius, 1.3, with_alpha(white_a(0.16f), static_cast<float>(e)));
        c.stroke_circle(cx, cy, radius - 7.0, 1.0, with_alpha(white_a(0.06f), static_cast<float>(e)));
        // Tick marks around the compass.
        for (int i = 0; i < 24; ++i) {
            double a = i * kPi / 12.0;
            bool major = i % 6 == 0;
            double r1 = radius - (major ? 4.0 : 2.0), r2 = radius + (major ? 0.0 : 1.0);
            Color tc = major ? white_a(0.58f) : white_a(0.24f);
            c.line(cx + std::cos(a) * r1, cy + std::sin(a) * r1, cx + std::cos(a) * r2, cy + std::sin(a) * r2,
                   major ? 2.0 : 1.2, with_alpha(tc, static_cast<float>(e)));
        }
        const char* cards[4] = {"N", "E", "S", "W"};
        for (int i = 0; i < 4; ++i) {
            double a = (i * 90.0 - 90.0) * kPi / 180.0;
            double lx = cx + std::cos(a) * (radius + 15.0);
            double ly = cy + std::sin(a) * (radius + 15.0);
            Color lc = i == 0 ? with_alpha(sc.accent, 0.98f * static_cast<float>(e)) : with_alpha(white_a(0.74f), 0.95f * static_cast<float>(e));
            c.text(lx, ly + 3.7, cards[i], 10.4, lc, i == 0 ? 2.3 : 2.0, 0.02, 1);
        }
        // Direction pointer: the arrow points toward where the wind comes from.
        double ang = (cur.wind_direction - 90.0) * kPi / 180.0;
        double ux = std::cos(ang), uy = std::sin(ang);
        double tip_x = cx + ux * radius * 0.66, tip_y = cy + uy * radius * 0.66;
        double tail_x = cx - ux * radius * 0.30, tail_y = cy - uy * radius * 0.30;
        c.line(tail_x, tail_y, tip_x, tip_y, 3.2, with_alpha(sc.accent, 0.98f * static_cast<float>(e)));
        for (int sign = -1; sign <= 1; sign += 2) {
            double wa = ang + kPi + sign * 0.52;
            c.line(tip_x, tip_y, tip_x + std::cos(wa) * 8.5, tip_y + std::sin(wa) * 8.5, 2.7,
                   with_alpha(sc.accent, 0.98f * static_cast<float>(e)));
        }
        c.fill_circle(cx, cy, 5.0, with_alpha(hex_color(0x101A35), 0.98f));
        c.stroke_circle(cx, cy, 5.0, 1.8, with_alpha(sc.accent, 0.98f * static_cast<float>(e)));
        c.fill_circle(tip_x, tip_y, 3.2, with_alpha(white_a(0.92f), static_cast<float>(e)));

        // Speed, direction and gusts.
        double tx = r.x + 132.0;
        double avail = r.w - 132.0 - 14.0;
        double base = r.y + r.h * 0.5;
        c.text(tx, base - 49.0, "SPEED", 10.4, with_alpha(white_a(0.74f), 0.95f * e), 1.95, 0.06, 0);
        std::string speed = fmt_int(wind_value(cur.wind_speed));
        std::string unit = wind_unit();
        double big = 40.0;
        while (big > 24.0 && tw(c, speed, big, 0.0) + 8.0 + tw(c, unit, 10.8, 0.05) > avail) big -= 2.0;
        c.text(tx, base + 3.0, speed, big, with_alpha(white_a(0.99f), 0.98f * e), big * 0.10, 0.0, 0);
        c.text(tx + tw(c, speed, big, 0.0) + 8.0, base, unit, 10.8, with_alpha(white_a(0.84f), 0.95f * e), 2.0, 0.05, 0);
        std::string card = cur.wind_cardinal.empty() ? "--" : cur.wind_cardinal;
        c.text(tx, base + 29.0, fit(c, "FROM " + card + "  /  " + fmt_int(cur.wind_direction) + kDegree, 10.4, 0.04, avail), 10.4,
               with_alpha(white_a(0.95f), 0.96f * e), 2.05, 0.04, 0);
        std::string gust;
        if (cur.has_gust && cur.wind_gust > 0.0) {
            gust = "GUSTS " + fmt_int(wind_value(cur.wind_gust)) + " " + unit;
        } else {
            gust = "NO GUSTS REPORTED";
        }
        c.text(tx, base + 48.0, fit(c, gust, 10.2, 0.02, avail), 10.2, with_alpha(white_a(0.74f), 0.94f * e), 1.95, 0.02, 0);
    }

    // ---- Air and comfort --------------------------------------------------
    void draw_comfort(Canvas& c, const Rect& r, const Scene& sc, double e) const {
        draw_card(c, r);
        section_header(c, r, "AIR & COMFORT", "", sc.accent);
        const CurrentConditions& cur = data.current;
        double pad = 24.0, col_gap = 16.0;
        double col_w = (r.w - pad * 2.0 - col_gap) * 0.5;
        double top0 = r.y + 55.0;
        double row_step = (r.h - 64.0) / 3.0;

        struct Cell { const char* label; std::string value; std::string suffix; };
        Cell cells[6];
        cells[0] = {"HUMIDITY", fmt_int(cur.humidity) + "%", ""};
        cells[1] = {"DEW POINT", temp_text(cur.dew_point), ""};
        cells[2] = {"VISIBILITY", visibility_value(cur.visibility), cur.visibility > 0.0 ? (metric ? "KM" : "MI") : ""};
        cells[3] = {"PRESSURE", pressure_text(cur.pressure), cur.pressure > 0.0 ? (metric ? "HPA" : "IN") : ""};
        cells[4] = {"UV INDEX", fmt_int(cur.uv_index), cur.uv_description.empty() ? "" : fit(c, cur.uv_description, 10.2, 0.04, 68.0)};
        cells[5] = {"CLOUD COVER", fmt_int(cur.cloud_cover) + "%", ""};

        for (int i = 0; i < 6; ++i) {
            int col = i % 2, row = i / 2;
            double x = r.x + pad + col * (col_w + col_gap);
            double y = top0 + row * row_step;
            c.text(x, y + 9.5, cells[i].label, 10.2, with_alpha(white_a(0.74f), 0.95f * e), 1.95, 0.05, 0);
            c.text(x, y + 34.0, cells[i].value, 19.0, with_alpha(white_a(0.99f), 0.98f * e), 3.35, 0.0, 0);
            if (!cells[i].suffix.empty()) {
                double vw = tw(c, cells[i].value, 19.0, 0.0);
                c.text(x + vw + 7.0, y + 33.0, cells[i].suffix, 10.2, with_alpha(sc.accent, 0.96f * static_cast<float>(e)), 2.0, 0.04, 0);
            }
            if (row < 2) {
                c.horizontal_gradient(x, y + row_step - 7.0, col_w, 1.0, white_a(0.10f), white_a(0.015f));
            }
        }
    }

    // ---- Sun and moon -----------------------------------------------------
    void draw_sun(Canvas& c, const Rect& r, const Scene& sc, double e) const {
        draw_card(c, r);
        section_header(c, r, "SUN & MOON", "", sc.accent);
        const CurrentConditions& cur = data.current;
        double cx = r.x + r.w * 0.5;
        double horizon = r.y + 96.0;
        double rx = std::min(104.0, r.w * 0.30);
        double ry = 36.0;

        c.horizontal_gradient(cx - rx - 20.0, horizon, (rx + 20.0) * 2.0, 1.0, white_a(0.0f), white_a(0.16f));
        c.horizontal_gradient(cx, horizon, rx + 20.0, 1.0, white_a(0.16f), white_a(0.0f));
        c.ellipse_arc(cx, horizon, rx, ry, 180.0, 180.0, 1.7, with_alpha(white_a(0.18f), static_cast<float>(e)));

        int rise = iso_minutes(cur.sunrise_local);
        int set = iso_minutes(cur.sunset_local);
        int now = iso_minutes(cur.valid_local);
        double progress = 0.5;
        if (rise >= 0 && set > rise && now >= 0) progress = clampd(static_cast<double>(now - rise) / (set - rise), 0.0, 1.0);
        double sun_ang = (180.0 + 180.0 * progress) * kPi / 180.0;
        double sun_x = cx + rx * std::cos(sun_ang), sun_y = horizon + ry * std::sin(sun_ang);
        bool above = rise >= 0 && set > rise && now >= rise && now <= set;
        if (above) {
            c.ellipse_arc(cx, horizon, rx, ry, 180.0, 180.0 * progress, 2.4, with_alpha(sc.accent, 0.95f * static_cast<float>(e)));
            c.radial_glow(sun_x, sun_y, 34.0, hex_color(0xFFC864, 0.55f * static_cast<float>(e)), 1.0f);
            c.fill_circle(sun_x, sun_y, 6.2, with_alpha(hex_color(0xFFD67A), static_cast<float>(e)));
            c.fill_circle(sun_x - 1.6, sun_y - 1.8, 2.2, with_alpha(hex_color(0xFFF0C0), 0.75f * static_cast<float>(e)));
        } else {
            // Show the moon on the night arc instead of a sun sitting on the horizon.
            c.ellipse_arc(cx, horizon, rx, ry, 200.0, 140.0, 1.6, with_alpha(white_a(0.20f), static_cast<float>(e)));
            double moon_ang = 250.0 * kPi / 180.0;
            double mx = cx + rx * std::cos(moon_ang), my = horizon + ry * std::sin(moon_ang);
            c.radial_glow(mx, my, 26.0, hex_color(0xCFD8FF, 0.30f * static_cast<float>(e)), 1.0f);
            c.ellipse_arc(mx, my, 5.6, 5.6, 60.0, 240.0, 4.6, with_alpha(hex_color(0xEEF2FF), static_cast<float>(e)));
        }

        double lx = r.x + 24.0, rxr = r.x + r.w - 24.0;
        double label_base = horizon + 26.0;
        double value_base = horizon + 46.0;
        c.text(lx, label_base, "SUNRISE", 10.2, with_alpha(white_a(0.74f), 0.95f * e), 1.95, 0.06, 0);
        c.text(lx, value_base, time_12h(cur.sunrise_local), 12.2, with_alpha(white_a(0.98f), 0.97f * e), 2.5, 0.03, 0);
        c.text(rxr, label_base, "SUNSET", 10.2, with_alpha(white_a(0.74f), 0.95f * e), 1.95, 0.06, 2);
        c.text(rxr, value_base, time_12h(cur.sunset_local), 12.0, with_alpha(white_a(0.98f), 0.97f * e), 2.45, 0.04, 2);

        double moon_base = r.y + r.h - 16.0;
        c.horizontal_gradient(r.x + 24.0, moon_base - 23.0, r.w - 48.0, 1.0, white_a(0.10f), white_a(0.02f));
        std::string mright = data.moon_age > 0.0 ? "DAY " + fmt_int(data.moon_age) : "";
        double right_w = mright.empty() ? 0.0 : tw(c, mright, 10.2, 0.05) + 14.0;
        std::string mleft = "MOON  " + (data.moon_phase.empty() ? std::string("--") : data.moon_phase);
        mleft = fit(c, mleft, 10.2, 0.04, r.w - 48.0 - right_w);
        c.text(r.x + 24.0, moon_base, mleft, 10.2, with_alpha(white_a(0.82f), 0.96f * e), 2.0, 0.04, 0);
        if (!mright.empty()) {
            c.text(rxr, moon_base, mright, 10.2, with_alpha(sc.accent, 0.96f * static_cast<float>(e)), 2.0, 0.05, 2);
        }
    }

    // ---- Loading and error states ----------------------------------------
    void draw_loading(Canvas& c, double W, double H) const {
        double cw = 490.0, ch = 292.0;
        double x = (W - cw) * 0.5, y = (H - ch) * 0.5 + 8.0;
        c.soft_shadow(x, y, cw, ch, 24.0, 0.30f);
        c.fill_round_rect_gradient(x, y, cw, ch, 24.0, Color{0.075f, 0.115f, 0.235f, 0.92f},
                                   Color{0.052f, 0.084f, 0.185f, 0.92f}, Color{0.042f, 0.064f, 0.145f, 0.94f});
        c.stroke_round_rect(x, y, cw, ch, 24.0, 1.1, white_a(0.11f));
        c.radial_glow(x + cw * 0.5, y + 80.0, 150.0, hex_color(0x7F7CFF, 0.24f), 0.95f);
        double cx = x + cw * 0.5, cy = y + 82.0;
        draw_spinner(c, cx, cy, 34.0, 3.2, clock * 240.0 - 90.0, white_a(0.10f), hex_color(0x9B9AFF));
        c.stroke_circle(cx, cy, 23.0, 1.2, white_a(0.08f));
        c.fill_circle(cx, cy, 4.0, hex_color(0xB9B8FF, 0.95f));

        c.text(cx, y + 168.0, "READING THE SKY", 20.0, white_a(0.97f), 3.2, 0.12, 1);
        c.text(cx, y + 196.0, "FETCHING LIVE CONDITIONS FOR", 10.8, white_a(0.72f), 2.0, 0.08, 1);
        std::string place = fit(c, pending_name, 14.5, 0.06, cw - 56.0);
        c.text(cx, y + 223.0, place, 14.5, hex_color(0xC5C5FF, 0.98f), 2.7, 0.06, 1);
        c.text(cx, y + 254.0, "CURRENT  /  HOURLY  /  7-DAY  /  WIND  /  SUN", 9.8, white_a(0.56f), 1.8, 0.08, 1);
    }

    void draw_error(Canvas& c, double W, double H, bool interactive) {
        double cw = 560.0, ch = 338.0;
        double x = (W - cw) * 0.5, y = (H - ch) * 0.5 + 6.0;
        c.soft_shadow(x, y, cw, ch, 24.0, 0.30f);
        c.fill_round_rect_gradient(x, y, cw, ch, 24.0, Color{0.085f, 0.10f, 0.22f, 0.94f},
                                   Color{0.058f, 0.075f, 0.17f, 0.94f}, Color{0.045f, 0.06f, 0.14f, 0.95f});
        c.stroke_round_rect(x, y, cw, ch, 24.0, 1.1, white_a(0.11f));
        double cx = x + cw * 0.5;
        c.radial_glow(cx, y + 72.0, 120.0, hex_color(0x7F7CFF, 0.22f), 0.9f);
        // Broken cloud mark.
        c.stroke_circle(cx - 11.0, y + 64.0, 20.0, 2.4, white_a(0.55f));
        c.fill_circle(cx - 25.0, y + 70.0, 14.0, hex_color(0x18244A));
        c.fill_circle(cx + 3.0, y + 70.0, 18.0, hex_color(0x18244A));
        c.fill_round_rect(cx - 38.0, y + 68.0, 62.0, 18.0, 9.0, hex_color(0x18244A));
        c.line(cx - 27.0, y + 54.0, cx + 29.0, y + 92.0, 2.6, hex_color(0xFF8C9E));

        c.text(cx, y + 148.0, "LOST IN THE CLOUDS", 20.0, white_a(0.97f), 3.2, 0.11, 1);
        std::vector<std::string> lines = wrap_text(c, error_text.empty() ? std::string("The weather service did not answer.") : error_text,
                                                   11.2, 0.05, cw - 84.0, 2);
        for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
            c.text(cx, y + 180.0 + i * 23.0, lines[i], 11.2, white_a(0.82f), 2.0, 0.05, 1);
        }
        Rect btn{cx - 86.0, y + ch - 80.0, 172.0, 44.0};
        if (interactive) hits.push_back(Hit{btn, HitKind::Retry});
        bool hov = over(btn);
        c.soft_shadow(btn.x, btn.y, btn.w, btn.h, 14.0, 0.20f);
        c.fill_round_rect(btn.x, btn.y, btn.w, btn.h, 14.0, hex_color(hov ? 0x8F91FF : 0x7C7DFF, 0.98f));
        c.stroke_round_rect(btn.x, btn.y, btn.w, btn.h, 14.0, 1.2, white_a(0.26f));
        c.text(btn.x + btn.w * 0.5, btn.y + 27.5, "TRY AGAIN", 11.8, white_a(1.0f), 2.35, 0.10, 1);
        c.text(cx, y + ch - 16.0, "SEARCH FOR ANOTHER CITY ABOVE", 10.2, white_a(0.72f), 1.95, 0.06, 1);
    }

    // ---- Suggestions and toast -------------------------------------------
    void draw_suggestions(Canvas& c, bool interactive) {
        if (!search_focused || query_text.empty() || (!suggestions_open && !suggest_loading && !pending_suggest)) return;
        bool loading = suggest_loading;
        int rows = 1;
        if (!loading && !suggestions.empty()) rows = std::min<int>(5, static_cast<int>(suggestions.size()));
        double x = search_rect.x, y = search_rect.y + search_rect.h + 8.0;
        double w = std::max(search_rect.w, 350.0);
        if (x + w > W - 22.0) x = W - 22.0 - w;
        double row_h = 50.0;
        double h = rows * row_h + 12.0;
        c.soft_shadow(x, y, w, h, 16.0, 0.36f);
        c.fill_round_rect(x, y, w, h, 16.0, hex_color(0x0D1530, 0.985f));
        c.stroke_round_rect(x, y, w, h, 16.0, 1.1, white_a(0.13f));

        if (loading) {
            draw_spinner(c, x + 28.0, y + 6.0 + row_h * 0.5, 7.5, 2.0, clock * 300.0, white_a(0.16f), hex_color(0xA8A7FF));
            c.text(x + 46.0, y + 6.0 + row_h * 0.5 + 4.0, "SEARCHING WEATHER UNDERGROUND...", 10.6, white_a(0.82f), 1.95, 0.05, 0);
            return;
        }
        if (suggestions.empty()) {
            c.text(x + 18.0, y + 6.0 + row_h * 0.5 + 4.0, "NO MATCHES - PRESS ENTER TO SEARCH", 10.6, white_a(0.78f), 1.95, 0.04, 0);
            return;
        }
        for (int i = 0; i < rows; ++i) {
            const Location& loc = suggestions[i];
            double ry = y + 6.0 + i * row_h;
            Rect row{x + 6.0, ry, w - 12.0, row_h - 2.0};
            bool hov = interactive ? (hover_suggest == i || (over(row) && !suggestions_open ? false : over(row))) : false;
            if (interactive && hover_suggest < 0 && over(row)) hov = true;
            if (hov) c.fill_round_rect(row.x, row.y, row.w, row.h, 11.0, white_a(0.075f));
            if (interactive) hits.push_back(Hit{row, HitKind::Suggestion, i});
            // Small pin dot.
            c.fill_circle(row.x + 20.0, ry + row_h * 0.5, 3.4, hex_color(0x9E9DFF, 0.98f));
            c.stroke_circle(row.x + 20.0, ry + row_h * 0.5, 6.6, 1.4, hex_color(0x9E9DFF, 0.52f));
            std::string name = fit(c, loc.name, 12.4, 0.04, row.w - 70.0);
            std::string context = fit(c, loc.context, 10.0, 0.05, row.w - 70.0);
            c.text(row.x + 40.0, ry + 21.5, name, 12.4, white_a(hov ? 1.0f : 0.97f), 2.2, 0.04, 0);
            c.text(row.x + 40.0, ry + 38.5, context, 10.0, white_a(0.70f), 1.8, 0.05, 0);
            if (i == 0) {
                c.text(row.x + row.w - 12.0, ry + 22.5, "ENTER", 9.2, white_a(0.62f), 1.75, 0.06, 2);
            }
        }
    }

    void draw_places_panel(Canvas& c, bool interactive) {
        if (!places_open) return;
        const double pw = 332.0;
        double px = clampd(places_rect.x, 12.0, std::max(12.0, W - pw - 12.0));
        double py = 72.0;
        int n = static_cast<int>(saved_places.size());
        double list_y = py + 82.0;
        double list_h = n > 0 ? n * 46.0 : 34.0;
        double ph = 82.0 + list_h + 10.0;
        Rect panel{px, py, pw, ph};
        if (interactive) hits.push_back(Hit{panel, HitKind::PlacePanel});
        c.soft_shadow(px, py, pw, ph, 16.0, 0.42f);
        c.fill_round_rect(px, py, pw, ph, 16.0, hex_color(0x0C1530, 0.985f));
        c.stroke_round_rect(px, py, pw, ph, 16.0, 1.2, white_a(0.22f));
        c.text(px + 16.0, py + 26.0, "SAVED PLACES", 10.0, white_a(0.72f), 1.9, 0.09, 0);

        // Add row: saves the place on screen when it is not in the list yet.
        Rect add{px + 8.0, py + 36.0, pw - 16.0, 38.0};
        bool saved_now = !current_location.place_id.empty() && place_is_saved(current_location.place_id);
        bool can_add = can_save_current();
        bool add_hover = interactive && can_add && over(add);
        std::string add_label = "SAVE CURRENT PLACE";
        if (saved_now) add_label = "CURRENT PLACE IS SAVED";
        else if (current_location.place_id.empty()) add_label = "NO CURRENT PLACE";
        else if (n >= kMaxSavedPlaces) add_label = "PLACES LIST IS FULL";
        c.fill_round_rect(add.x, add.y, add.w, add.h, 10.0, white_a(add_hover ? 0.13f : (can_add ? 0.07f : 0.03f)));
        c.stroke_round_rect(add.x, add.y, add.w, add.h, 10.0, 1.1, white_a(0.12f));
        if (interactive && can_add) hits.push_back(Hit{add, HitKind::PlaceAdd});
        Color add_col = white_a(can_add ? (add_hover ? 1.0f : 0.90f) : 0.42f);
        double plus_x = add.x + 20.0, plus_y = add.y + add.h * 0.5;
        c.line(plus_x - 5.0, plus_y, plus_x + 5.0, plus_y, 1.9, add_col);
        c.line(plus_x, plus_y - 5.0, plus_x, plus_y + 5.0, 1.9, add_col);
        c.text(add.x + 36.0, add.y + 24.0, fit(c, add_label, 10.2, 0.07, add.w - 48.0), 10.2, add_col, 1.95, 0.07, 0);

        if (n == 0) {
            c.text(px + 16.0, list_y + 20.0, "NO SAVED PLACES YET", 9.8, white_a(0.50f), 1.8, 0.06, 0);
            return;
        }
        for (int i = 0; i < n; ++i) {
            const Location& loc = saved_places[i];
            Rect row{px + 8.0, list_y + i * 46.0, pw - 16.0, 42.0};
            bool is_current = !current_location.place_id.empty() && loc.place_id == current_location.place_id;
            bool hov = interactive && hover_place == i;
            c.fill_round_rect(row.x, row.y, row.w, row.h, 10.0, white_a(hov ? 0.11f : (is_current ? 0.07f : 0.035f)));
            if (is_current) c.stroke_round_rect(row.x, row.y, row.w, row.h, 10.0, 1.0, hex_color(0x8E8CFF, 0.55f));
            double text_w = row.w - 46.0;
            c.text(row.x + 12.0, row.y + 18.5, fit(c, loc.name, 11.6, 0.04, text_w), 11.6, white_a(0.97f), 2.15, 0.04, 0);
            c.text(row.x + 12.0, row.y + 33.0, fit(c, loc.context, 9.6, 0.05, text_w), 9.6, white_a(0.66f), 1.75, 0.05, 0);
            Rect cross{row.x + row.w - 32.0, row.y + row.h * 0.5 - 15.0, 28.0, 30.0};
            if (interactive) {
                hits.push_back(Hit{row, HitKind::PlaceRow, i});
                hits.push_back(Hit{cross, HitKind::PlaceRemove, i});
            }
            Color xc = white_a(interactive && over(cross) ? 0.95f : 0.38f);
            double cx = row.x + row.w - 18.0, cy = row.y + row.h * 0.5;
            c.line(cx - 4.0, cy - 4.0, cx + 4.0, cy + 4.0, 1.7, xc);
            c.line(cx + 4.0, cy - 4.0, cx - 4.0, cy + 4.0, 1.7, xc);
        }
    }

    void draw_toast(Canvas& c) {
        if (clock < toast_start || clock > toast_until || toast_text.empty()) return;
        double a_in = smooth01((clock - toast_start) / 0.18);
        const double fade_out = 0.28;
        double a_out = 1.0 - smooth01((clock - (toast_until - fade_out)) / fade_out);
        float vis = static_cast<float>(clampd(std::min(a_in, a_out), 0.0, 1.0));
        if (vis <= 0.0f) return;
        std::string text = fit(c, toast_text, 10.8, 0.06, W - 140.0);
        double twidth = tw(c, text, 10.8, 0.06);
        double bw = twidth + 66.0, bh = 46.0;
        double bx = (W - bw) * 0.5, by = H - 68.0 + (1.0 - a_in) * 10.0;
        c.soft_shadow(bx, by, bw, bh, 23.0, 0.32f * vis);
        c.fill_round_rect(bx, by, bw, bh, 23.0, hex_color(0x0B142C, 0.97f * vis));
        c.stroke_round_rect(bx, by, bw, bh, 23.0, 1.2, white_a(0.22f * vis));
        c.fill_circle(bx + 25.0, by + bh * 0.5, 4.5, hex_color(0x5CE6A8, 0.96f * vis));
        c.text(bx + 40.0, by + 28.3, text, 10.8, white_a(0.97f * vis), 2.05, 0.06, 0);
    }

    // ---- Severe-weather alerts and About ----------------------------------
    bool alerts_severe() const {
        for (const WeatherAlert& a : data.alerts) {
            if (a.severity == "Extreme" || a.severity == "Severe") return true;
        }
        return false;
    }

    static std::string upper_text(std::string s) {
        for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        return s;
    }

    void draw_alert_banner(Canvas& c, const Rect& r, bool interactive) {
        if (data.alerts.empty()) return;
        const bool severe = alerts_severe();
        Color fill = severe ? hex_color(0x4E1A24, 0.94f) : hex_color(0x40300F, 0.94f);
        Color edge = severe ? hex_color(0xFF8C9E, 0.66f) : hex_color(0xFFD67A, 0.66f);
        Color ink = severe ? hex_color(0xFFE3E7, 0.98f) : hex_color(0xFFF0CE, 0.98f);
        Color mark = severe ? hex_color(0xFF8C9E, 0.98f) : hex_color(0xFFD67A, 0.98f);
        if (interactive) hits.push_back(Hit{r, HitKind::Alerts});
        bool hov = interactive && over(r);
        c.fill_round_rect(r.x, r.y, r.w, r.h, 12.0, fill);
        c.stroke_round_rect(r.x, r.y, r.w, r.h, 12.0, hov ? 1.7 : 1.1, edge);
        // Warning triangle.
        double tx = r.x + 24.0, ty = r.y + r.h * 0.5;
        c.polyline({{tx, ty - 8.0}, {tx + 9.0, ty + 7.0}, {tx - 9.0, ty + 7.0}}, 1.9, mark, true);
        c.line(tx, ty - 3.0, tx, ty + 2.0, 1.9, mark);
        c.fill_circle(tx, ty + 4.8, 1.2, mark);

        std::string label = upper_text(data.alerts[0].event.empty() ? std::string("WEATHER ALERT") : data.alerts[0].event);
        c.text(r.x + 42.0, r.y + 22.6, label, 11.8, ink, 2.3, 0.08, 0);
        double label_w = tw(c, label, 11.8, 0.08);
        std::string right_txt = std::to_string(data.alerts.size()) + (data.alerts.size() == 1 ? " ALERT" : " ALERTS");
        double right_w = tw(c, right_txt, 9.6, 0.07);
        c.text(r.x + r.w - 16.0, r.y + 22.2, right_txt, 9.6, mark, 1.85, 0.07, 2);
        c.text(r.x + r.w - 26.0 - right_w, r.y + 22.2, ">", 10.6, mark, 2.0, 0.04, 2);
        double hl_max = r.w - 42.0 - label_w - 30.0 - right_w - 44.0;
        if (hl_max > 60.0) {
            std::string hl = data.alerts[0].headline;
            std::string event_upper = upper_text(data.alerts[0].event);
            // The headline often starts with the event name that is already on the left.
            if (!event_upper.empty() && upper_text(hl).compare(0, event_upper.size(), event_upper) == 0) {
                hl = trim_text(hl.substr(event_upper.size()));
            }
            if (hl.empty() || hl == data.alerts[0].event) {
                hl = "EXPIRES " + trim_text(date_short(data.alerts[0].expires_local) + " " + time_12h(data.alerts[0].expires_local));
            }
            c.text(r.x + 58.0 + label_w, r.y + 22.2, fit(c, hl, 10.4, 0.04, hl_max), 10.4, white_a(0.82f), 1.95, 0.04, 0);
        }
    }

    void draw_alerts_panel(Canvas& c, bool interactive) {
        if (!alerts_open) return;
        const int n = static_cast<int>(data.alerts.size());
        if (n == 0) { alerts_open = false; return; }
        double pw = std::min(680.0, W - 52.0);
        double row_h = 96.0;
        double ph = 78.0 + n * row_h + 26.0;
        double px = (W - pw) * 0.5;
        double py = std::max(86.0, (H - ph) * 0.5);
        Rect panel{px, py, pw, ph};
        alerts_panel_rect = panel;
        if (interactive) hits.push_back(Hit{panel, HitKind::AlertPanel});
        c.soft_shadow(px, py, pw, ph, 20.0, 0.46f);
        c.fill_round_rect(px, py, pw, ph, 20.0, hex_color(0x0C1530, 0.988f));
        c.stroke_round_rect(px, py, pw, ph, 20.0, 1.2, white_a(0.22f));
        const bool severe = alerts_severe();
        Color mark = severe ? hex_color(0xFF8C9E, 0.98f) : hex_color(0xFFD67A, 0.98f);
        c.fill_round_rect(px + 24.0, py + 23.0, 3.5, 16.0, 1.75, mark);
        c.text(px + 38.0, py + 37.0, "WEATHER ALERTS", 13.0, white_a(0.96f), 2.7, 0.10, 0);
        c.text(px + pw - 24.0, py + 36.0, "GOVERNMENT ISSUED", 9.4, white_a(0.52f), 1.8, 0.07, 2);
        double ry = py + 60.0;
        for (int i = 0; i < n; ++i) {
            const WeatherAlert& a = data.alerts[i];
            Rect row{px + 14.0, ry, pw - 28.0, row_h - 10.0};
            bool row_severe = a.severity == "Extreme" || a.severity == "Severe";
            Color rmark = row_severe ? hex_color(0xFF8C9E, 0.98f) : hex_color(0xFFD67A, 0.98f);
            c.fill_round_rect(row.x, row.y, row.w, row.h, 12.0, white_a(0.045f));
            c.fill_round_rect(row.x, row.y + 12.0, 3.0, row.h - 24.0, 1.5, rmark);
            std::string event = upper_text(a.event.empty() ? a.headline : a.event);
            c.text(row.x + 18.0, row.y + 23.0, fit(c, event, 12.2, 0.06, row.w - 36.0), 12.2, white_a(0.97f), 2.3, 0.06, 0);
            if (!a.severity.empty()) {
                c.text(row.x + row.w - 16.0, row.y + 22.5, upper_text(a.severity), 9.2, rmark, 1.8, 0.08, 2);
            }
            std::vector<std::string> lines = wrap_text(c, a.headline, 10.8, 0.04, row.w - 36.0, 2);
            for (int l = 0; l < static_cast<int>(lines.size()); ++l) {
                c.text(row.x + 18.0, row.y + 42.5 + l * 16.5, lines[l], 10.8, white_a(0.80f), 2.0, 0.04, 0);
            }
            std::string meta = "EXPIRES " + trim_text(date_short(a.expires_local) + " " + time_12h(a.expires_local));
            if (!a.source.empty()) meta += "  -  " + a.source;
            c.text(row.x + 18.0, row.y + row.h - 9.0, fit(c, meta, 9.2, 0.04, row.w - 36.0), 9.2, white_a(0.56f), 1.75, 0.04, 0);
            ry += row_h;
        }
        c.text(px + pw * 0.5, py + ph - 14.0, "CLICK OUTSIDE OR PRESS ESC TO CLOSE", 9.2, white_a(0.5f), 1.75, 0.07, 1);
    }

    void draw_about_panel(Canvas& c, bool interactive) {
        if (!about_open) return;
        const char* kVersion = "1.1.0";
        const char* kDate = "JANUARY 1, 2027";
        double pw = std::min(640.0, W - 52.0);
        double ph = std::min(474.0, H - 32.0);
        double px = (W - pw) * 0.5;
        double py = std::max(16.0, (H - ph) * 0.5);
        Rect panel{px, py, pw, ph};
        about_panel_rect = panel;
        if (interactive) hits.push_back(Hit{panel, HitKind::AboutPanel});
        c.soft_shadow(px, py, pw, ph, 22.0, 0.46f);
        c.fill_round_rect(px, py, pw, ph, 22.0, hex_color(0x0C1530, 0.988f));
        c.stroke_round_rect(px, py, pw, ph, 22.0, 1.2, white_a(0.22f));

        // Brand tile, drawn at 44 px like the top bar mark at 40 px.
        Rect mark{px + 28.0, py + 24.0, 44.0, 44.0};
        c.fill_round_rect_gradient(mark.x, mark.y, mark.w, mark.h, 13.5,
                                   hex_color(0x7F6DFF), hex_color(0x5567F4), hex_color(0x27C4E8));
        c.fill_circle(mark.x + 28.0, mark.y + 15.5, 6.2, hex_color(0xFFD36E));
        c.fill_circle(mark.x + 28.0, mark.y + 15.5, 9.4, hex_color(0xFFD36E, 0.20f));
        c.fill_circle(mark.x + 15.0, mark.y + 29.0, 5.9, hex_color(0xFFFFFF, 0.96f));
        c.fill_circle(mark.x + 22.6, mark.y + 24.7, 7.7, hex_color(0xFFFFFF, 0.96f));
        c.fill_circle(mark.x + 30.2, mark.y + 29.0, 5.9, hex_color(0xFFFFFF, 0.96f));
        c.fill_round_rect(mark.x + 13.8, mark.y + 27.5, 23.0, 8.2, 4.0, hex_color(0xFFFFFF, 0.96f));

        c.text(px + 88.0, py + 44.0, "WeatherUnderground", 20.0, white_a(0.98f), 3.0, 0.06, 0);
        c.text(px + 88.0, py + 62.0, std::string("VERSION ") + kVersion + "  -  " + kDate, 10.2, hex_color(0xBFC2FF, 0.95f), 1.9, 0.09, 0);

        std::vector<std::string> intro = wrap_text(
            c,
            "A native C++ weather dashboard for Windows, macOS and Linux. Built from live Weather Underground data. No account, API key or extra service is needed.",
            10.8, 0.04, pw - 56.0, 2);
        double y = py + 98.0;
        for (const std::string& line : intro) {
            c.text(px + 28.0, y, line, 10.8, white_a(0.82f), 2.0, 0.04, 0);
            y += 18.0;
        }

        y += 6.0;
        c.text(px + 28.0, y + 8.0, "WHAT'S NEW IN " + std::string(kVersion), 10.2, hex_color(0xFFD67A, 0.98f), 1.9, 0.10, 0);
        y += 26.0;
        const char* bullets[] = {
            "Severe-weather alerts with a warning banner and full details",
            "Temperature in the Windows tray and the macOS menu bar",
            "About panel with version, license and change list",
            "More robust data fetch and clearer error messages",
        };
        for (const char* b : bullets) {
            c.fill_circle(px + 34.0, y - 3.6, 2.2, hex_color(0x8E8CFF, 0.95f));
            c.text(px + 46.0, y, fit(c, b, 10.6, 0.04, pw - 82.0), 10.6, white_a(0.85f), 2.0, 0.04, 0);
            y += 19.0;
        }

        y += 8.0;
        c.text(px + 28.0, y + 8.0, "BSD 3-CLAUSE LICENSE", 10.2, hex_color(0xFFD67A, 0.98f), 1.9, 0.10, 0);
        y += 26.0;
        c.text(px + 28.0, y, "Copyright (c) 2026-2027 Charles McDonald. All rights reserved.", 10.4, white_a(0.85f), 2.0, 0.04, 0);
        y += 17.0;
        c.text(px + 28.0, y, "Free to use, change and share with the notice kept. No warranty.", 10.4, white_a(0.68f), 2.0, 0.04, 0);

        // Auto-refresh interval: one chip per choice.
        y += 18.0;
        c.text(px + 28.0, y + 8.0, "AUTO-REFRESH EVERY", 10.2, hex_color(0xFFD67A, 0.98f), 1.9, 0.10, 0);
        y += 26.0;
        for (int i = 0; i < 4; ++i) {
            Rect chip{px + 28.0 + i * 84.0, y, 76.0, 34.0};
            refresh_chip_rects[i] = chip;
            if (interactive) hits.push_back(Hit{chip, HitKind::RefreshOption, kRefreshChoices[i]});
            const bool on = refresh_minutes == kRefreshChoices[i];
            const bool hov = interactive && over(chip);
            c.fill_round_rect(chip.x, chip.y, chip.w, chip.h, 10.0,
                              on ? hex_color(0x7A7CFF, 0.96f) : white_a(hov ? 0.115f : 0.052f));
            c.stroke_round_rect(chip.x, chip.y, chip.w, chip.h, 10.0, 1.1,
                                on ? hex_color(0xBFC2FF, 0.70f) : white_a(0.10f));
            Color ink = on ? white_a(1.0f) : white_a(hov ? 1.0f : 0.80f);
            std::string label = std::to_string(kRefreshChoices[i]) + " MIN";
            c.text(chip.x + chip.w * 0.5, chip.y + 21.8, label, 10.4, ink, 2.0, 0.08, 1);
        }

        double by = py + ph - 62.0;
        Rect site{px + 28.0, by, 190.0, 40.0};
        about_site_rect = site;
        if (interactive) hits.push_back(Hit{site, HitKind::AboutSite});
        bool sh = interactive && over(site);
        c.fill_round_rect(site.x, site.y, site.w, site.h, 12.0, hex_color(sh ? 0x8F91FF : 0x7C7DFF, 0.98f));
        c.stroke_round_rect(site.x, site.y, site.w, site.h, 12.0, 1.2, white_a(0.26f));
        c.text(site.x + site.w * 0.5, site.y + 25.0, "OPEN WEBSITE", 10.4, white_a(1.0f), 2.1, 0.09, 1);
        Rect close{site.x + site.w + 12.0, by, 118.0, 40.0};
        about_close_rect = close;
        if (interactive) hits.push_back(Hit{close, HitKind::AboutClose});
        bool chv = interactive && over(close);
        c.fill_round_rect(close.x, close.y, close.w, close.h, 12.0, white_a(chv ? 0.115f : 0.052f));
        c.stroke_round_rect(close.x, close.y, close.w, close.h, 12.0, 1.1, white_a(0.10f));
        c.text(close.x + close.w * 0.5, close.y + 25.0, "CLOSE", 10.4, white_a(chv ? 1.0f : 0.86f), 2.1, 0.09, 1);
        c.text(px + pw - 28.0, by + 25.0, "ESC", 9.2, white_a(0.45f), 1.75, 0.06, 2);
    }

    // ---- Full scene -------------------------------------------------------
    void render_scene(Canvas& c, double width, double height, bool interactive) {
        double keep_W = W, keep_H = H;
        W = width;
        H = height;
        if (interactive) hits.clear();
        draw_background(c, W, H, interactive);
        draw_topbar(c, W, interactive);

        if (has_data && phase == Phase::Loaded) {
            double content_w = W - 56.0;
            double top = 92.0;
            bool show_alerts = !data.alerts.empty();
            if (show_alerts) {
                alert_banner_rect = Rect{28.0, 88.0, content_w, 36.0};
                draw_alert_banner(c, alert_banner_rect, interactive);
                top = 136.0;
            } else {
                alert_banner_rect = Rect{};
            }
            double bottom = H - 24.0;
            double gap = 16.0;
            double avail = std::max(300.0, bottom - top - gap * 2.0);
            double row1 = clampd(avail * 0.425, 286.0, 326.0);
            double row3 = clampd(avail * 0.265, 180.0, 222.0);
            double row2 = avail - row1 - row3;
            if (row2 < 205.0) {
                row2 = 205.0;
                row1 = std::max(252.0, avail - row2 - row3);
                row3 = std::max(160.0, avail - row1 - row2);
            }
            double hero_w = clampd(content_w * 0.39, 366.0, 510.0);
            Rect hero{28.0, top, hero_w, row1};
            Rect hourly{hero.x + hero.w + gap, top, content_w - hero_w - gap, row1};
            Rect daily{28.0, top + row1 + gap, content_w, row2};
            double third_gap = 16.0;
            double cw = (content_w - third_gap * 2.0);
            double wind_w = cw * 0.305;
            double comfort_w = cw * 0.352;
            double sun_w = cw - wind_w - comfort_w;
            double row3_y = daily.y + daily.h + gap;
            Rect wind{28.0, row3_y, wind_w, row3};
            Rect comfort{wind.x + wind.w + third_gap, row3_y, comfort_w, row3};
            Rect sun{comfort.x + comfort.w + third_gap, row3_y, sun_w, row3};

            if (interactive) {
                chart_rect = Rect{};
                chart_xs.clear();
            }
            double e = interactive ? ease_out_cubic(reveal) : 1.0;
            Scene sc = scene_for(data.current.icon_code, data.current.is_night);
            double lift = (1.0 - e) * 10.0;
            hero.y += lift; hourly.y += lift; daily.y += lift; wind.y += lift; comfort.y += lift; sun.y += lift;
            draw_hero(c, hero, sc, e, interactive);
            draw_hourly(c, hourly, sc, e, interactive);
            draw_daily(c, daily, sc, e);
            draw_wind(c, wind, sc, e);
            draw_comfort(c, comfort, sc, e);
            draw_sun(c, sun, sc, e);
            if (interactive) {
                // Chart hit area uses the shifted rect; adjust as the lift is negligible.
                chart_rect.y += lift;
            }
        } else if (phase == Phase::Error) {
            draw_error(c, W, H, interactive);
        } else {
            draw_loading(c, W, H);
        }

        if (interactive) {
            draw_suggestions(c, true);
            draw_places_panel(c, true);
            draw_alerts_panel(c, true);
            draw_about_panel(c, true);
            draw_toast(c);
        }
        W = keep_W;
        H = keep_H;
    }

    void render(Canvas& c) { render_scene(c, W, H, true); }

    std::string status_text() const {
        if (!has_data || phase != Phase::Loaded) return "";
        return temp_text(data.current.temperature);
    }

    bool tick(double dt) {
        if (dt < 0.0) dt = 0.0;
        if (dt > 0.25) dt = 0.25;
        clock += dt;
        bool need = process_inbox();
        // Timed refresh of the loaded place. Skip it while a load is running or
        // while the user is working in the search box; try again on a later tick.
        if (clock >= next_auto_refresh && has_data && phase == Phase::Loaded && !refreshing && !stale &&
            !search_focused && !suggestions_open && !places_open && trim_text(query_text).empty() &&
            !current_location.place_id.empty()) {
            next_auto_refresh = clock + auto_refresh_seconds();
            refresh(true);
            need = true;
        }
        if (has_data && phase == Phase::Loaded && reveal < 1.0) {
            reveal = std::min(1.0, reveal + dt / 0.65);
            need = true;
        }
        if (phase == Phase::Loading || refreshing) need = true;  // spinner animation
        if (pending_suggest && clock >= suggest_due) {
            fire_pending_suggestions();
            need = true;
        }
        if (search_focused) {
            bool blink = std::fmod(clock, 1.0) < 0.56;
            if (blink != last_caret_blink) {
                last_caret_blink = blink;
                need = true;
            }
        }
        if (clock <= toast_until + 0.05 && !toast_text.empty()) need = true;
        return need;
    }
};

App::App(PlatformHooks hooks) : impl_(new Impl(std::move(hooks))) {}
App::~App() { impl_->shutdown(); }
void App::start() { impl_->start(); }
void App::shutdown() { impl_->shutdown(); }
void App::on_resize(double width, double height) {
    impl_->W = std::max(320.0, width);
    impl_->H = std::max(240.0, height);
}
bool App::tick(double dt) { return impl_->tick(dt); }
void App::render(Canvas& canvas) { impl_->render(canvas); }
bool App::on_mouse_move(double x, double y) { return impl_->mouse_move(x, y); }
bool App::on_mouse_down(double x, double y, int button) { return impl_->mouse_down(x, y, button); }
bool App::on_text(const std::string& utf8) { return impl_->text_input(utf8); }
bool App::on_key(AppKey key) { return impl_->key_input(key); }
bool App::on_shortcut(char key) { return impl_->shortcut(key); }
int App::cursor_at(double x, double y) const { return impl_->cursor_at(x, y); }
std::string App::status_text() const { return impl_->status_text(); }
