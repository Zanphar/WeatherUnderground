// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
#include "mock_http.h"

#include <fstream>
#include <sstream>
#include <utility>

#include "http.h"

namespace {

std::string g_dir = "tests/samples";
std::string g_home_key;
std::string g_last_url;
int g_requests = 0;
int g_alert_status = 200;
bool g_refuse = false;

bool read_file(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

}  // namespace

void mock_http_set_sample_dir(const std::string& dir) { g_dir = dir; }
void mock_http_set_home_key(const std::string& key) { g_home_key = key; }
void mock_http_set_alert_status(int status) { g_alert_status = status; }
void mock_http_set_refuse(bool refuse) { g_refuse = refuse; }
const std::string& mock_http_last_url() { return g_last_url; }
int mock_http_request_count() { return g_requests; }

HttpResult http_get(const std::string& url) {
    g_last_url = url;
    ++g_requests;

    HttpResult result;
    bool is_home = url.find("www.wunderground.com/") != std::string::npos;
    if (is_home && g_home_key == "none") {
        // A home page with no API key at all.
        result.status = 200;
        result.body = "<html><body>Weather Underground</body></html>";
        return result;
    }
    if (g_refuse && !is_home) {
        result.status = 401;
        result.body = "The Weather Underground lookup key was refused.";
        return result;
    }
    if (url.find("/v3/alerts/headlines") != std::string::npos) {
        result.status = g_alert_status;
        if (result.status != 200) return result;
        std::string alerts;
        if (read_file(g_dir + "/alerts.json", alerts)) result.body = std::move(alerts);
        return result;
    }
    std::string file;
    if (is_home) file = "home.html";
    else if (url.find("/v3/location/search") != std::string::npos) file = "search.json";
    else if (url.find("/observations/current") != std::string::npos) file = "current.json";
    else if (url.find("/forecast/hourly") != std::string::npos) file = "hourly.json";
    else if (url.find("/forecast/daily") != std::string::npos) file = "daily.json";
    else {
        result.status = 404;
        return result;
    }

    std::string body;
    if (!read_file(g_dir + "/" + file, body)) {
        result.error = "Sample file is missing: " + file;
        return result;
    }

    if (file == "home.html" && !g_home_key.empty()) {
        const std::string marker = "\"API_KEY\":\"";
        std::size_t pos = body.find(marker);
        if (pos != std::string::npos) {
            pos += marker.size();
            std::size_t end = body.find('"', pos);
            if (end != std::string::npos) body.replace(pos, end - pos, g_home_key);
        }
    }

    result.status = 200;
    result.body = std::move(body);
    return result;
}
