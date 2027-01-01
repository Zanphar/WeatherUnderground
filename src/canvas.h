// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Small anti-aliased software renderer. It draws one pixel buffer on every OS,
// so the dashboard looks the same on Windows, macOS and Linux.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct Pt {
    double x = 0.0;
    double y = 0.0;
};

struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;
};

Color hex_color(std::uint32_t rgb, float alpha = 1.0f);
Color mix_color(const Color& a, const Color& b, float t);
Color with_alpha(const Color& c, float alpha);
Color lighten(const Color& c, float amount);

class Canvas {
public:
    Canvas() = default;

    void resize(int pixel_width, int pixel_height, double scale);
    int pixel_width() const { return pw_; }
    int pixel_height() const { return ph_; }
    double scale() const { return scale_; }
    const std::vector<std::uint8_t>& pixels() const { return px_; }
    bool empty() const { return pw_ <= 0 || ph_ <= 0; }

    void clear(const Color& color);
    void vertical_gradient(double x, double y, double w, double h, const Color& top, const Color& bottom);
    void horizontal_gradient(double x, double y, double w, double h, const Color& left, const Color& right);
    void diagonal_gradient(double x, double y, double w, double h, const Color& a, const Color& b, const Color& c);

    void fill_rect(double x, double y, double w, double h, const Color& color);
    void fill_round_rect(double x, double y, double w, double h, double radius, const Color& color);
    void fill_round_rect_gradient(double x, double y, double w, double h, double radius,
                                  const Color& a, const Color& b, const Color& c);
    void stroke_round_rect(double x, double y, double w, double h, double radius, double stroke_width, const Color& color);
    void fill_circle(double cx, double cy, double radius, const Color& color);
    void stroke_circle(double cx, double cy, double radius, double stroke_width, const Color& color);
    void line(double x1, double y1, double x2, double y2, double width, const Color& color);
    void polyline(const std::vector<Pt>& points, double width, const Color& color, bool closed = false);
    void ellipse_arc(double cx, double cy, double rx, double ry, double start_deg, double sweep_deg,
                     double width, const Color& color);
    void fill_polygon(const std::vector<Pt>& points, const Color& color);
    void radial_glow(double cx, double cy, double radius, const Color& color, float strength = 1.0f);
    void radial_glow_clipped(double cx, double cy, double radius, const Color& color, float strength,
                             double clip_x, double clip_y, double clip_w, double clip_h, double clip_radius);
    void soft_shadow(double x, double y, double w, double h, double radius, float alpha);
    void fill_under_curve(const std::vector<Pt>& curve, double base_y, const Color& top, const Color& bottom);

    double text_width(const std::string& text, double size, double tracking_em = 0.08) const;
    void text(double x, double baseline_y, const std::string& text, double size, const Color& color,
              double stroke_width, double tracking_em = 0.08, int anchor = 0);

    bool save_png(const std::string& path) const;

private:
    int pw_ = 0;
    int ph_ = 0;
    double scale_ = 1.0;
    std::vector<std::uint8_t> px_;

    inline void blend_pixel(int x, int y, const Color& c, float coverage);
};

std::string fold_text(const std::string& utf8);
