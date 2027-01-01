// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Platform services that every OS backend must provide.
#pragma once

#include <string>

struct HttpResult {
    long status = 0;
    std::string body;
    std::string error;  // non-empty when the request did not complete
    bool ok() const { return error.empty() && status >= 200 && status < 300; }
};

// Blocking HTTPS GET. Called from the background worker thread only.
HttpResult http_get(const std::string& url);

// Directory for exported PNG snapshots (the user's Pictures folder when possible).
std::string pictures_directory();

// Open a URL in the default browser.
void open_in_browser(const std::string& url);
