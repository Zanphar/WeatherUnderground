// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Linux window, input and presentation layer (X11 + libcurl).
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <curl/curl.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "app.h"
#include "canvas.h"
#include "http.h"
#include "icon_data.h"
#include "settings.h"

// ---------------------------------------------------------------------------
// HTTPS through libcurl
// ---------------------------------------------------------------------------

namespace {

size_t curl_write(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* body = static_cast<std::string*>(userdata);
    body->append(ptr, size * nmemb);
    return size * nmemb;
}

}  // namespace

HttpResult http_get(const std::string& url) {
    HttpResult result;
    static bool initialized = false;
    if (!initialized) {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        initialized = true;
    }
    CURL* curl = curl_easy_init();
    if (!curl) {
        result.error = "Could not start an HTTPS session.";
        return result;
    }
    char errbuf[CURL_ERROR_SIZE] = {};
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 4L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 18L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errbuf);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &result.body);
    curl_easy_setopt(curl, CURLOPT_USERAGENT,
                     "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Safari/537.36");
    curl_easy_setopt(curl, CURLOPT_REFERER, "https://www.wunderground.com/");
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    CURLcode code = curl_easy_perform(curl);
    if (code != CURLE_OK) {
        result.error = errbuf[0] ? std::string(errbuf) : std::string(curl_easy_strerror(code));
    } else {
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        result.status = status;
    }
    curl_easy_cleanup(curl);
    return result;
}

std::string pictures_directory() {
    const char* home = std::getenv("HOME");
    if (!home || !*home) return ".";
    std::string base(home);
    std::string pictures = base + "/Pictures";
    struct stat st{};
    if (stat(pictures.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) return pictures;
    return base;
}

void open_in_browser(const std::string& url) {
    std::string target = url;
    pid_t pid = fork();
    if (pid == 0) {
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execlp("xdg-open", "xdg-open", target.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
}

// ---------------------------------------------------------------------------
// X11 window
// ---------------------------------------------------------------------------

namespace {

struct LinuxWindow {
    Display* dpy = nullptr;
    int screen = 0;
    Visual* visual = nullptr;
    int depth = 24;
    Window win = 0;
    GC gc = nullptr;
    Atom wm_delete = 0;
    XImage* image = nullptr;
    int w = 0;
    int h = 0;
    int pipe_fds[2] = {-1, -1};
    bool running = true;
    bool dirty = true;
    App* app = nullptr;
    Canvas canvas;
    Cursor arrow = 0, hand = 0, ibeam = 0;
    int current_cursor = -1;
    int red_shift = 16, green_shift = 8, blue_shift = 0;
    unsigned long red_max = 255, green_max = 255, blue_max = 255;
};

void reset_image(LinuxWindow* st, int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (st->image) {
        XDestroyImage(st->image);
        st->image = nullptr;
    }
    st->w = w;
    st->h = h;
    char* data = static_cast<char*>(std::calloc(static_cast<std::size_t>(w) * h, 4));
    st->image = XCreateImage(st->dpy, st->visual, static_cast<unsigned int>(st->depth), ZPixmap, 0, data,
                             static_cast<unsigned int>(w), static_cast<unsigned int>(h), 32, w * 4);
    st->canvas.resize(w, h, 1.0);
    st->app->on_resize(static_cast<double>(w), static_cast<double>(h));
}

void paint(LinuxWindow* st) {
    if (!st->image || !st->app) return;
    st->app->render(st->canvas);
    st->dirty = false;
    const auto& px = st->canvas.pixels();
    for (int y = 0; y < st->h; ++y) {
        for (int x = 0; x < st->w; ++x) {
            std::size_t i = (static_cast<std::size_t>(y) * st->w + x) * 4;
            unsigned long r = static_cast<unsigned long>((px[i] * st->red_max + 127) / 255) << st->red_shift;
            unsigned long g = static_cast<unsigned long>((px[i + 1] * st->green_max + 127) / 255) << st->green_shift;
            unsigned long b = static_cast<unsigned long>((px[i + 2] * st->blue_max + 127) / 255) << st->blue_shift;
            unsigned long p = r | g | b;
            std::memcpy(st->image->data + static_cast<std::size_t>(y) * st->image->bytes_per_line + x * 4, &p, 4);
        }
    }
    XPutImage(st->dpy, st->win, st->gc, st->image, 0, 0, 0, 0, static_cast<unsigned int>(st->w),
              static_cast<unsigned int>(st->h));
    XFlush(st->dpy);
}

int trailing_zeros(unsigned long mask) {
    int n = 0;
    if (mask == 0) return 0;
    while ((mask & 1UL) == 0) { mask >>= 1; ++n; }
    return n;
}

void set_cursor(LinuxWindow* st, int want) {
    if (want == st->current_cursor) return;
    st->current_cursor = want;
    Cursor c = want == 1 ? st->hand : (want == 2 ? st->ibeam : st->arrow);
    if (c) XDefineCursor(st->dpy, st->win, c);
}

void handle_motion(LinuxWindow* st, int x, int y) {
    if (st->app && st->app->on_mouse_move(x, y)) st->dirty = true;
    set_cursor(st, st->app ? st->app->cursor_at(x, y) : 0);
}

void handle_key(LinuxWindow* st, XKeyEvent& ev) {
    if (!st->app) return;
    char buf[32] = {};
    KeySym sym = 0;
    int len = XLookupString(&ev, buf, static_cast<int>(sizeof(buf) - 1), &sym, nullptr);
    bool ctrl = (ev.state & ControlMask) != 0;
    if (ctrl) {
        char shortcut = 0;
        if (sym == XK_r || sym == XK_R) shortcut = 'r';
        else if (sym == XK_f || sym == XK_F) shortcut = 'f';
        else if (sym == XK_u || sym == XK_U) shortcut = 'u';
        else if (sym == XK_s || sym == XK_S) shortcut = 's';
        if (shortcut) {
            if (st->app->on_shortcut(shortcut)) st->dirty = true;
            return;
        }
    }
    bool handled = false;
    switch (sym) {
        case XK_BackSpace: handled = st->app->on_key(AppKey::Backspace); break;
        case XK_Return:
        case XK_KP_Enter: handled = st->app->on_key(AppKey::Enter); break;
        case XK_Escape: handled = st->app->on_key(AppKey::Escape); break;
        case XK_Delete: handled = st->app->on_key(AppKey::Delete); break;
        case XK_Left: handled = st->app->on_key(AppKey::Left); break;
        case XK_Right: handled = st->app->on_key(AppKey::Right); break;
        case XK_Home: handled = st->app->on_key(AppKey::Home); break;
        case XK_End: handled = st->app->on_key(AppKey::End); break;
        case XK_Tab: handled = st->app->on_key(AppKey::Tab); break;
        default: break;
    }
    if (handled) {
        st->dirty = true;
        return;
    }
    if (!ctrl && len > 0 && !(ev.state & (Mod1Mask | Mod4Mask))) {
        std::string text;
        for (int i = 0; i < len; ++i) {
            unsigned char c = static_cast<unsigned char>(buf[i]);
            if (c >= 0x20 && c != 0x7F) text.push_back(static_cast<char>(c));
        }
        if (!text.empty() && st->app->on_text(text)) st->dirty = true;
    }
}

}  // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    signal(SIGCHLD, SIG_IGN);

    LinuxWindow st;
    st.dpy = XOpenDisplay(nullptr);
    if (!st.dpy) {
        std::fprintf(stderr, "weatherunderground: cannot open the X display (is DISPLAY set?)\n");
        return 1;
    }
    st.screen = DefaultScreen(st.dpy);
    st.visual = DefaultVisual(st.dpy, st.screen);
    st.depth = DefaultDepth(st.dpy, st.screen);
    st.red_shift = trailing_zeros(st.visual->red_mask);
    st.green_shift = trailing_zeros(st.visual->green_mask);
    st.blue_shift = trailing_zeros(st.visual->blue_mask);
    st.red_max = st.visual->red_mask >> st.red_shift;
    st.green_max = st.visual->green_mask >> st.green_shift;
    st.blue_max = st.visual->blue_mask >> st.blue_shift;
    if (st.red_max == 0) st.red_max = 255;
    if (st.green_max == 0) st.green_max = 255;
    if (st.blue_max == 0) st.blue_max = 255;

    Window root = RootWindow(st.dpy, st.screen);
    int black = BlackPixel(st.dpy, st.screen);
    int win_w = 1320, win_h = 900;
    // Start in the center of the screen.
    int screen_w = DisplayWidth(st.dpy, st.screen);
    int screen_h = DisplayHeight(st.dpy, st.screen);
    int win_x = std::max(0, (screen_w - win_w) / 2);
    int win_y = std::max(0, (screen_h - win_h) / 2);
    // Restore the last frame when it still fits on the screen.
    {
        int sx = 0, sy = 0, sw = 0, sh = 0;
        if (load_window_rect(sx, sy, sw, sh)) {
            if (sw >= 1000 && sh >= 860 && sw <= screen_w && sh <= screen_h && sx < screen_w &&
                sy < screen_h && sx + sw > 0 && sy + sh > 0) {
                win_x = std::max(0, std::min(sx, screen_w - sw));
                win_y = std::max(0, std::min(sy, screen_h - sh));
                win_w = sw;
                win_h = sh;
            }
        }
    }
    st.win = XCreateSimpleWindow(st.dpy, root, win_x, win_y, win_w, win_h, 0, black, black);
    XStoreName(st.dpy, st.win, "WeatherUnderground");
    XClassHint class_hint{};
    class_hint.res_name = const_cast<char*>("weatherunderground");
    class_hint.res_class = const_cast<char*>("WeatherUnderground");
    XSetClassHint(st.dpy, st.win, &class_hint);

    // Window and taskbar icon (ARGB pixels in _NET_WM_ICON format).
    Atom net_wm_icon = XInternAtom(st.dpy, "_NET_WM_ICON", False);
    if (net_wm_icon != None) {
        const int icon_pixels = kAppIconWidth * kAppIconHeight;
        std::vector<unsigned long> icon(static_cast<std::size_t>(icon_pixels) + 2);
        icon[0] = static_cast<unsigned long>(kAppIconWidth);
        icon[1] = static_cast<unsigned long>(kAppIconHeight);
        for (int i = 0; i < icon_pixels; ++i) {
            const unsigned char* p = kAppIconRGBA + static_cast<std::size_t>(i) * 4;
            icon[static_cast<std::size_t>(i) + 2] = (static_cast<unsigned long>(p[3]) << 24) |
                                                   (static_cast<unsigned long>(p[0]) << 16) |
                                                   (static_cast<unsigned long>(p[1]) << 8) |
                                                   static_cast<unsigned long>(p[2]);
        }
        XChangeProperty(st.dpy, st.win, net_wm_icon, XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(icon.data()), static_cast<int>(icon.size()));
    }

    XSizeHints hints{};
    hints.flags = USPosition | USSize | PMinSize;
    hints.x = win_x;
    hints.y = win_y;
    hints.width = win_w;
    hints.height = win_h;
    hints.min_width = 1000;
    hints.min_height = 860;
    XSetWMNormalHints(st.dpy, st.win, &hints);

    st.wm_delete = XInternAtom(st.dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(st.dpy, st.win, &st.wm_delete, 1);
    XSelectInput(st.dpy, st.win,
                 ExposureMask | StructureNotifyMask | ButtonPressMask | ButtonReleaseMask |
                     PointerMotionMask | KeyPressMask);
    st.gc = XCreateGC(st.dpy, st.win, 0, nullptr);
    st.arrow = XCreateFontCursor(st.dpy, XC_left_ptr);
    st.hand = XCreateFontCursor(st.dpy, XC_hand2);
    st.ibeam = XCreateFontCursor(st.dpy, XC_xterm);
    XDefineCursor(st.dpy, st.win, st.arrow);

    if (pipe(st.pipe_fds) != 0) {
        std::fprintf(stderr, "weatherunderground: cannot create the wake pipe\n");
        return 1;
    }
    fcntl(st.pipe_fds[0], F_SETFL, O_NONBLOCK);
    fcntl(st.pipe_fds[1], F_SETFL, O_NONBLOCK);

    App app(PlatformHooks{
        [&st]() {
            char b = 1;
            ssize_t ignored = write(st.pipe_fds[1], &b, 1);
            (void)ignored;
        },
        [&st]() { st.dirty = true; }});
    st.app = &app;

    XMapWindow(st.dpy, st.win);
    XFlush(st.dpy);
    reset_image(&st, win_w, win_h);
    app.start();

    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    int xfd = ConnectionNumber(st.dpy);

    while (st.running) {
        while (XPending(st.dpy) > 0) {
            XEvent ev{};
            XNextEvent(st.dpy, &ev);
            switch (ev.type) {
                case Expose:
                    if (ev.xexpose.count == 0) st.dirty = true;
                    break;
                case ConfigureNotify:
                    if (ev.xconfigure.width != st.w || ev.xconfigure.height != st.h) {
                        reset_image(&st, ev.xconfigure.width, ev.xconfigure.height);
                        st.dirty = true;
                    }
                    break;
                case MotionNotify:
                    handle_motion(&st, ev.xmotion.x, ev.xmotion.y);
                    break;
                case ButtonPress:
                    if (ev.xbutton.button == Button1) {
                        int x = ev.xbutton.x, y = ev.xbutton.y;
                        if (st.app->on_mouse_move(x, y)) st.dirty = true;
                        if (st.app->on_mouse_down(x, y, 0)) st.dirty = true;
                        set_cursor(&st, st.app->cursor_at(x, y));
                    }
                    break;
                case KeyPress:
                    handle_key(&st, ev.xkey);
                    break;
                case ClientMessage:
                    if (static_cast<Atom>(ev.xclient.data.l[0]) == st.wm_delete) st.running = false;
                    break;
                default:
                    break;
            }
        }

        auto now = Clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        if (st.app->tick(dt)) st.dirty = true;
        if (st.dirty) paint(&st);
        if (!st.running) break;

        struct pollfd fds[2];
        fds[0].fd = xfd;
        fds[0].events = POLLIN;
        fds[0].revents = 0;
        fds[1].fd = st.pipe_fds[0];
        fds[1].events = POLLIN;
        fds[1].revents = 0;
        int pr = poll(fds, 2, 33);
        if (pr > 0 && (fds[1].revents & POLLIN)) {
            char drain[64];
            while (read(st.pipe_fds[0], drain, sizeof(drain)) > 0) {}
            if (st.app->tick(0.0)) st.dirty = true;
            if (st.dirty) paint(&st);
        } else if (pr == 0) {
            if (st.app->tick(0.0)) st.dirty = true;
            if (st.dirty) paint(&st);
        }
    }

    {
        int rx = 0, ry = 0;
        Window child = 0;
        if (XTranslateCoordinates(st.dpy, st.win, root, 0, 0, &rx, &ry, &child) && st.w > 0 && st.h > 0) {
            save_window_rect(rx, ry, st.w, st.h);
        }
    }
    app.shutdown();
    close(st.pipe_fds[0]);
    close(st.pipe_fds[1]);
    if (st.image) XDestroyImage(st.image);
    if (st.gc) XFreeGC(st.dpy, st.gc);
    if (st.arrow) XFreeCursor(st.dpy, st.arrow);
    if (st.hand) XFreeCursor(st.dpy, st.hand);
    if (st.ibeam) XFreeCursor(st.dpy, st.ibeam);
    if (st.win) XDestroyWindow(st.dpy, st.win);
    if (st.dpy) XCloseDisplay(st.dpy);
    return 0;
}
