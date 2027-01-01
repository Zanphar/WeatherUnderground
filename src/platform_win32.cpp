// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Windows window, input and presentation layer (Win32 + GDI).
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "app.h"
#include "canvas.h"
#include "http.h"
#include "settings.h"

namespace {

const int kMinLogicalW = 1000;
const int kMinLogicalH = 860;
const UINT_PTR kTimerId = 1;
const UINT kMsgWake = WM_APP + 17;
const UINT kMsgTray = WM_APP + 18;

struct WindowState {
    HWND hwnd = nullptr;
    App* app = nullptr;
    Canvas canvas;
    std::vector<std::uint8_t> bgra;
    double scale = 1.0;
    int client_w = 0;
    int client_h = 0;
    bool painting = false;
    bool dirty = true;
    int current_cursor = 0;
    NOTIFYICONDATAW nid{};
    bool tray_added = false;
    HICON tray_icon = nullptr;
    std::wstring tray_tip;
};

WindowState* g_state = nullptr;

void tray_update(WindowState* st) {
    if (!st || !st->tray_added || !st->app) return;
    std::string text = st->app->status_text();
    std::wstring tip = L"WeatherUnderground";
    if (!text.empty()) {
        int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
        if (n > 1) {
            std::wstring w(static_cast<std::size_t>(n), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, w.data(), n);
            w.resize(static_cast<std::size_t>(n - 1));
            tip += L" - ";
            tip += w;
        }
    }
    if (tip == st->tray_tip) return;
    st->tray_tip = tip;
    wcsncpy(st->nid.szTip, tip.c_str(), 127);
    st->nid.szTip[127] = L'\0';
    Shell_NotifyIconW(NIM_MODIFY, &st->nid);
}

void tray_add(WindowState* st, HICON icon) {
    if (!st || !st->hwnd) return;
    st->tray_icon = icon ? icon : LoadIconW(nullptr, IDI_APPLICATION);
    st->nid = {};
    st->nid.cbSize = sizeof(NOTIFYICONDATAW);
    st->nid.hWnd = st->hwnd;
    st->nid.uID = 1;
    st->nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    st->nid.uCallbackMessage = kMsgTray;
    st->nid.hIcon = st->tray_icon;
    wcsncpy(st->nid.szTip, L"WeatherUnderground", 127);
    st->tray_tip = st->nid.szTip;
    st->tray_added = Shell_NotifyIconW(NIM_ADD, &st->nid) != FALSE;
}

void on_timer() {
    WindowState* st = g_state;
    if (!st || !st->app) return;
    if (st->app->tick(0.033)) st->dirty = true;
    tray_update(st);
    if (st->dirty && !st->painting) InvalidateRect(st->hwnd, nullptr, FALSE);
}

void layout(WindowState* st, int pw, int ph) {
    RECT rc{};
    GetClientRect(st->hwnd, &rc);
    UINT dpi = 96;
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        auto get_dpi = reinterpret_cast<UINT(WINAPI*)(HWND)>(GetProcAddress(user32, "GetDpiForWindow"));
        if (get_dpi) dpi = get_dpi(st->hwnd);
    }
    st->scale = dpi > 0 ? static_cast<double>(dpi) / 96.0 : 1.0;
    st->client_w = std::max(1, pw);
    st->client_h = std::max(1, ph);
    st->canvas.resize(st->client_w, st->client_h, st->scale);
    st->app->on_resize(st->client_w / st->scale, st->client_h / st->scale);
    st->dirty = true;
    (void)rc;
}

void paint(WindowState* st, HDC hdc) {
    if (!st->app || st->client_w <= 0 || st->client_h <= 0) return;
    if (st->painting) return;
    st->painting = true;
    st->app->render(st->canvas);
    st->dirty = false;

    const auto& px = st->canvas.pixels();
    std::size_t count = static_cast<std::size_t>(st->client_w) * st->client_h;
    st->bgra.resize(count * 4);
    for (std::size_t i = 0; i < count; ++i) {
        st->bgra[i * 4 + 0] = px[i * 4 + 2];
        st->bgra[i * 4 + 1] = px[i * 4 + 1];
        st->bgra[i * 4 + 2] = px[i * 4 + 0];
        st->bgra[i * 4 + 3] = 255;
    }
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = st->client_w;
    bmi.bmiHeader.biHeight = -st->client_h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    StretchDIBits(hdc, 0, 0, st->client_w, st->client_h, 0, 0, st->client_w, st->client_h,
                  st->bgra.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
    st->painting = false;
}

double logical_x(WindowState* st, int px) { return px / st->scale; }
double logical_y(WindowState* st, int py) { return py / st->scale; }

void save_geometry(WindowState* st) {
    if (!st->hwnd) return;
    if (IsIconic(st->hwnd) || IsZoomed(st->hwnd)) return;
    RECT r{};
    if (!GetWindowRect(st->hwnd, &r)) return;
    save_window_rect(r.left, r.top, r.right - r.left, r.bottom - r.top);
}

void update_cursor(WindowState* st, double lx, double ly) {
    int want = st->app ? st->app->cursor_at(lx, ly) : 0;
    if (want == st->current_cursor) return;
    st->current_cursor = want;
    LPCWSTR id = want == 1 ? IDC_HAND : (want == 2 ? IDC_IBEAM : IDC_ARROW);
    SetCursor(LoadCursorW(nullptr, id));
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WindowState* st = g_state;
    if (!st) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
        case kMsgWake:
            on_timer();
            return 0;
        case kMsgTray:
            if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) {
                ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
                SetForegroundWindow(hwnd);
            } else if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
                HMENU menu = CreatePopupMenu();
                if (menu) {
                    AppendMenuW(menu, MF_STRING, 1, L"Show WeatherUnderground");
                    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(menu, MF_STRING, 2, L"Exit");
                    POINT pt{};
                    GetCursorPos(&pt);
                    SetForegroundWindow(hwnd);
                    int cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0, hwnd, nullptr);
                    DestroyMenu(menu);
                    if (cmd == 1) {
                        ShowWindow(hwnd, SW_SHOW);
                        SetForegroundWindow(hwnd);
                    } else if (cmd == 2) {
                        PostMessageW(hwnd, WM_CLOSE, 0, 0);
                    }
                }
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            layout(st, LOWORD(lp), HIWORD(lp));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            paint(st, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_TIMER:
            if (wp == kTimerId) on_timer();
            return 0;
        case WM_MOUSEMOVE: {
            double lx = logical_x(st, GET_X_LPARAM(lp)), ly = logical_y(st, GET_Y_LPARAM(lp));
            if (st->app && st->app->on_mouse_move(lx, ly)) {
                st->dirty = true;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            update_cursor(st, lx, ly);
            if (st->current_cursor != 0) {
                LPCWSTR id = st->current_cursor == 1 ? IDC_HAND : IDC_IBEAM;
                SetCursor(LoadCursorW(nullptr, id));
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (st->app) {
                double lx = logical_x(st, GET_X_LPARAM(lp)), ly = logical_y(st, GET_Y_LPARAM(lp));
                if (st->app->on_mouse_down(lx, ly, 0)) {
                    st->dirty = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                update_cursor(st, lx, ly);
            }
            return 0;
        }
        case WM_CHAR: {
            wchar_t wc = static_cast<wchar_t>(wp);
            if (wc >= 32 && wc != 127 && st->app) {
                wchar_t buf[2] = {wc, 0};
                char utf8[8] = {};
                int n = WideCharToMultiByte(CP_UTF8, 0, buf, 1, utf8, sizeof(utf8), nullptr, nullptr);
                if (n > 0 && st->app->on_text(std::string(utf8, static_cast<std::size_t>(n)))) {
                    st->dirty = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        case WM_KEYDOWN: {
            if (!st->app) return 0;
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (ctrl) {
                char ch = 0;
                if (wp == 'R') ch = 'r';
                else if (wp == 'F') ch = 'f';
                else if (wp == 'U') ch = 'u';
                else if (wp == 'S') ch = 's';
                if (ch) {
                    if (st->app->on_shortcut(ch)) {
                        st->dirty = true;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }
            }
            bool handled = false;
            switch (wp) {
                case VK_BACK: handled = st->app->on_key(AppKey::Backspace); break;
                case VK_RETURN: handled = st->app->on_key(AppKey::Enter); break;
                case VK_ESCAPE: handled = st->app->on_key(AppKey::Escape); break;
                case VK_DELETE: handled = st->app->on_key(AppKey::Delete); break;
                case VK_LEFT: handled = st->app->on_key(AppKey::Left); break;
                case VK_RIGHT: handled = st->app->on_key(AppKey::Right); break;
                case VK_HOME: handled = st->app->on_key(AppKey::Home); break;
                case VK_END: handled = st->app->on_key(AppKey::End); break;
                case VK_TAB: handled = st->app->on_key(AppKey::Tab); break;
                default: break;
            }
            if (handled) {
                st->dirty = true;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            UINT dpi = 96;
            HMODULE user32 = GetModuleHandleW(L"user32.dll");
            if (user32) {
                auto get_dpi = reinterpret_cast<UINT(WINAPI*)(HWND)>(GetProcAddress(user32, "GetDpiForWindow"));
                if (get_dpi) dpi = get_dpi(hwnd);
            }
            double s = dpi > 0 ? dpi / 96.0 : 1.0;
            mmi->ptMinTrackSize.x = static_cast<LONG>(kMinLogicalW * s);
            mmi->ptMinTrackSize.y = static_cast<LONG>(kMinLogicalH * s);
            return 0;
        }
        case WM_EXITSIZEMOVE:
            save_geometry(st);
            return 0;
        case WM_CLOSE:
            save_geometry(st);
            if (st->app) st->app->shutdown();
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (st->tray_added) {
                Shell_NotifyIconW(NIM_DELETE, &st->nid);
                st->tray_added = false;
            }
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show_cmd) {
    // Opt in to per-monitor DPI awareness when the OS supports it.
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using SetDpiFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        auto set_dpi = reinterpret_cast<SetDpiFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (set_dpi) set_dpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        else SetProcessDPIAware();
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    if (!wc.hIconSm) wc.hIconSm = wc.hIcon;
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"WeatherUndergroundWindow";
    RegisterClassExW(&wc);

    WindowState state;
    g_state = &state;

    App app(PlatformHooks{
        [&state]() {
            if (state.hwnd) PostMessageW(state.hwnd, kMsgWake, 0, 0);
        },
        [&state]() {
            if (state.hwnd) InvalidateRect(state.hwnd, nullptr, FALSE);
        }});
    state.app = &app;

    UINT dpi = 96;
    if (user32) {
        auto get_dpi = reinterpret_cast<UINT(WINAPI*)()>(GetProcAddress(user32, "GetDpiForSystem"));
        if (get_dpi) dpi = get_dpi();
    }
    double s = dpi > 0 ? dpi / 96.0 : 1.0;
    RECT rc{0, 0, static_cast<LONG>(1320 * s), static_cast<LONG>(900 * s)};
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    int win_w = rc.right - rc.left, win_h = rc.bottom - rc.top;
    // Start in the center of the primary monitor's work area.
    int win_x = 0, win_y = 0;
    {
        RECT work{};
        if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
            win_x = static_cast<int>(work.left) + std::max(0, (static_cast<int>(work.right - work.left) - win_w) / 2);
            win_y = static_cast<int>(work.top) + std::max(0, (static_cast<int>(work.bottom - work.top) - win_h) / 2);
        }
    }
    // Restore the last frame when it still fits on a connected monitor.
    {
        const int min_w = static_cast<int>(kMinLogicalW * s);
        const int min_h = static_cast<int>(kMinLogicalH * s);
        int sx = 0, sy = 0, sw = 0, sh = 0;
        if (load_window_rect(sx, sy, sw, sh)) {
            RECT saved{sx, sy, sx + sw, sy + sh};
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            HMONITOR mon = MonitorFromRect(&saved, MONITOR_DEFAULTTONULL);
            if (mon && GetMonitorInfoW(mon, &mi) && sw >= min_w && sh >= min_h) {
                int work_w = mi.rcWork.right - mi.rcWork.left;
                int work_h = mi.rcWork.bottom - mi.rcWork.top;
                if (sw <= work_w && sh <= work_h) {
                    win_x = std::min(std::max(sx, static_cast<int>(mi.rcWork.left)),
                                     static_cast<int>(mi.rcWork.right) - sw);
                    win_y = std::min(std::max(sy, static_cast<int>(mi.rcWork.top)),
                                     static_cast<int>(mi.rcWork.bottom) - sh);
                    win_w = sw;
                    win_h = sh;
                }
            }
        }
    }

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"WeatherUnderground",
                                WS_OVERLAPPEDWINDOW, win_x, win_y, win_w, win_h, nullptr, nullptr,
                                instance, nullptr);
    if (!hwnd) return 1;
    state.hwnd = hwnd;
    tray_add(&state, wc.hIcon);

    RECT client{};
    GetClientRect(hwnd, &client);
    layout(&state, client.right - client.left, client.bottom - client.top);

    ShowWindow(hwnd, show_cmd);
    UpdateWindow(hwnd);
    SetTimer(hwnd, kTimerId, 33, nullptr);
    app.start();
    InvalidateRect(hwnd, nullptr, FALSE);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    KillTimer(hwnd, kTimerId);
    app.shutdown();
    g_state = nullptr;
    CoUninitialize();
    return 0;
}
