// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Weather Underground access: public site key discovery, location search and
// forecast downloads from the same endpoints the Weather Underground site uses.
#pragma once

#include <string>
#include <vector>

#include "model.h"

class WeatherService {
public:
    // Runs on the worker thread. Safe to call repeatedly.
    SearchResult search(const std::string& query);
    WeatherResult load(const Location& location);

    static std::string url_encode(const std::string& text);

private:
    std::string ensure_api_key();
    SearchResult search_with_key(const std::string& query, const std::string& key);

    std::string api_key_;
    bool key_tried_ = false;
    bool key_from_page_ = false;
};

// Formatting helpers shared by the app and the service.
std::string trim_text(const std::string& s);
std::string sanitize_filename(const std::string& s);
