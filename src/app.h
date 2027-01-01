// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Portable application core: state, network worker and dashboard drawing.
#pragma once

#include <functional>
#include <memory>
#include <string>

class Canvas;

struct PlatformHooks {
    std::function<void()> wake;    // Wake the UI thread and let it run App::tick.
    std::function<void()> redraw;  // Ask the window to repaint.
};

enum class AppKey {
    Backspace,
    Enter,
    Escape,
    Delete,
    Left,
    Right,
    Home,
    End,
    Tab
};

class App {
public:
    explicit App(PlatformHooks hooks);
    ~App();

    App(const App&) = delete;
    App& operator=(const App&) = delete;

    void start();     // Starts the first load (call once, on the UI thread).
    void shutdown();  // Stops the worker; safe to call twice.

    void on_resize(double width, double height);
    bool tick(double dt);  // Returns true when the window should repaint.
    void render(Canvas& canvas);

    // Input events use logical window coordinates with the origin at top-left.
    bool on_mouse_move(double x, double y);
    bool on_mouse_down(double x, double y, int button);
    bool on_text(const std::string& utf8);
    bool on_key(AppKey key);
    bool on_shortcut(char key);  // Ctrl/Cmd + r, f, u, s
    int cursor_at(double x, double y) const;  // 0 arrow, 1 hand, 2 text cursor

    // Short text for the tray or menu-bar item, for example "43°". Empty until loaded.
    std::string status_text() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
