// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// WinHTTP + shell helpers for Windows. Uses only the Windows SDK.
#include "http.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <shlobj.h>
#include <shellapi.h>

#include <string>
#include <vector>

namespace {

std::wstring widen(const std::string& utf8) {
    if (utf8.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), n);
    return out;
}

std::string narrow(const std::wstring& wide) {
    if (wide.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), out.data(), n, nullptr, nullptr);
    return out;
}

bool crack_url(const std::wstring& url, std::wstring& host, std::wstring& path, INTERNET_PORT& port, bool& https) {
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host_buf[256] = {};
    wchar_t path_buf[4096] = {};
    uc.lpszHostName = host_buf;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host_buf));
    uc.lpszUrlPath = path_buf;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(path_buf));
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) return false;
    host = host_buf;
    path = path_buf;
    port = uc.nPort;
    https = uc.nScheme == INTERNET_SCHEME_HTTPS;
    return true;
}

}  // namespace

HttpResult http_get(const std::string& url) {
    HttpResult result;
    std::wstring wurl = widen(url);
    std::wstring host, path;
    INTERNET_PORT port = 0;
    bool https = true;
    if (!crack_url(wurl, host, path, port, https)) {
        result.error = "Invalid request URL.";
        return result;
    }

    HINTERNET session = WinHttpOpen(L"WeatherUnderground/1.0",
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        result.error = "Could not start an HTTPS session (error " + std::to_string(GetLastError()) + ").";
        return result;
    }
    WinHttpSetTimeouts(session, 5000, 5000, 7000, 12000);

    HINTERNET connect = WinHttpConnect(session, host.c_str(), port, 0);
    if (!connect) {
        result.error = "Could not connect to " + narrow(host) + ".";
        WinHttpCloseHandle(session);
        return result;
    }
    DWORD flags = https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request) {
        result.error = "Could not create the HTTPS request.";
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return result;
    }

    const wchar_t* headers =
        L"User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Safari/537.36\r\n"
        L"Accept: application/json, text/html;q=0.9, */*;q=0.8\r\n"
        L"Referer: https://www.wunderground.com/\r\n";
    BOOL ok = WinHttpSendRequest(request, headers, static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(request, nullptr);
    if (!ok) {
        DWORD err = GetLastError();
        result.error = "Network request failed (error " + std::to_string(err) + ").";
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return result;
    }

    DWORD status = 0, status_size = sizeof(status);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX);
    result.status = static_cast<long>(status);

    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available)) break;
        if (available == 0) break;
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(request, chunk.data(), available, &read)) {
            result.error = "The connection closed while reading data.";
            break;
        }
        if (read == 0) break;
        result.body.append(chunk.data(), read);
        if (result.body.size() > 8 * 1024 * 1024) {
            result.error = "The server response was too large.";
            break;
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return result;
}

std::string pictures_directory() {
    PWSTR folder = nullptr;
    std::string result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &folder)) && folder) {
        result = std::string(folder, folder + wcslen(folder));
        CoTaskMemFree(folder);
        return result;
    }
    wchar_t buf[MAX_PATH];
    DWORD n = GetCurrentDirectoryW(MAX_PATH, buf);
    if (n > 0 && n < MAX_PATH) {
        int len = WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(n), nullptr, 0, nullptr, nullptr);
        result.assign(static_cast<std::size_t>(len), '\0');
        WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(n), result.data(), len, nullptr, nullptr);
    }
    return result.empty() ? "." : result;
}

void open_in_browser(const std::string& url) {
    std::wstring wurl = widen(url);
    ShellExecuteW(nullptr, L"open", wurl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
