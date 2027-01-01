// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Fake network for the parser tests: serves saved replies from a sample folder.
#pragma once

#include <string>

// Folder that holds home.html, search.json, current.json, hourly.json, daily.json
// and alerts.json.
void mock_http_set_sample_dir(const std::string& dir);

// When not empty, home.html gets this key instead of the saved API_KEY.
void mock_http_set_home_key(const std::string& key);

// Status for the alerts endpoint: 200 (saved alerts.json) or 204 (no alerts).
void mock_http_set_alert_status(int status);

// When true, all weather data requests answer HTTP 401.
void mock_http_set_refuse(bool refuse);

// URL of the most recent request, and the number of requests since start.
const std::string& mock_http_last_url();
int mock_http_request_count();
