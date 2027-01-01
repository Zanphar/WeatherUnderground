// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>

namespace {

constexpr double kPi = 3.14159265358979323846;

double clamp01(double v) {
    return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}

std::uint8_t to_byte(float v) {
    if (v <= 0.0f) return 0;
    if (v >= 1.0f) return 255;
    return static_cast<std::uint8_t>(v * 255.0f + 0.5f);
}

// ---------------------------------------------------------------------------
// Geometric stroke font (cap height = 10 units)
// ---------------------------------------------------------------------------

using Stroke = std::vector<Pt>;

Pt P(double x, double y) { return Pt{x, y}; }

Stroke add_cubic(Stroke s, Pt p1, Pt p2, Pt p3, int steps = 14) {
    Pt p0 = s.back();
    for (int i = 1; i <= steps; ++i) {
        double t = static_cast<double>(i) / steps;
        double u = 1.0 - t;
        double x = u * u * u * p0.x + 3 * u * u * t * p1.x + 3 * u * t * t * p2.x + t * t * t * p3.x;
        double y = u * u * u * p0.y + 3 * u * u * t * p1.y + 3 * u * t * t * p2.y + t * t * t * p3.y;
        s.push_back(P(x, y));
    }
    return s;
}

Stroke ellipse_path(double cx, double cy, double rx, double ry, int steps = 30) {
    Stroke s;
    for (int i = 0; i <= steps; ++i) {
        double a = 2.0 * kPi * i / steps;
        s.push_back(P(cx + rx * std::cos(a), cy + ry * std::sin(a)));
    }
    return s;
}

struct Glyph {
    double advance = 6.0;
    std::vector<Stroke> strokes;
};

std::map<char, Glyph> build_font() {
    std::map<char, Glyph> f;
    auto add = [&](char ch, double adv, std::initializer_list<Stroke> strokes) {
        Glyph g;
        g.advance = adv;
        g.strokes = strokes;
        f[ch] = g;
    };

    add('A', 6.8, {{{0.2, 10}, {3.3, 0}, {6.4, 10}}, {{1.25, 6.5}, {5.35, 6.5}}});
    add('B', 6.6, {{{0.7, 0}, {0.7, 10}},
                   add_cubic({{0.7, 0}, {3.0, 0}}, {4.6, 0}, {5.7, 1.0}, {5.7, 2.5}),
                   add_cubic(add_cubic({{5.7, 2.5}}, {5.7, 3.9}, {4.6, 4.7}, {3.0, 4.7}), {3.0, 4.7}, {3.0, 4.7}, {0.7, 4.7}, 1),
                   add_cubic({{0.7, 4.7}, {3.3, 4.7}}, {4.9, 4.7}, {6.0, 5.6}, {6.0, 7.3}),
                   add_cubic(add_cubic({{6.0, 7.3}}, {6.0, 9.0}, {4.8, 10}, {3.2, 10}), {3.2, 10}, {3.2, 10}, {0.7, 10}, 1)});
    add('C', 6.8, {ellipse_path(3.4, 5, 3.0, 5.0, 34)});
    // Trim C to an open arc.
    {
        Stroke arc;
        for (int i = 0; i <= 30; ++i) {
            double a = (42.0 + (310.0 - 42.0) * i / 30.0) * kPi / 180.0;
            arc.push_back(P(3.4 + 3.0 * std::cos(a), 5.0 + 5.0 * std::sin(a)));
        }
        f['C'].strokes = {arc};
    }
    add('D', 7.0, {{{0.7, 0}, {0.7, 10}},
                   add_cubic(add_cubic({{0.7, 0}, {2.8, 0}}, {5.0, 0}, {6.2, 2.0}, {6.2, 5.0}),
                             {6.2, 8.0}, {5.0, 10}, {2.8, 10}),
                   {{2.8, 10}, {0.7, 10}}});
    add('E', 5.9, {{{5.4, 0}, {0.7, 0}, {0.7, 10}, {5.5, 10}}, {{0.7, 4.9}, {4.5, 4.9}}});
    add('F', 5.7, {{{5.3, 0}, {0.7, 0}, {0.7, 10}}, {{0.7, 4.8}, {4.4, 4.8}}});
    add('G', 7.5, {{{6.72, 5.0}, {3.9, 5.0}}, {{6.72, 5.0}, {6.72, 7.75}}});
    {
        Stroke arc;
        for (int i = 0; i <= 32; ++i) {
            double a = (35.0 + (320.0 - 35.0) * i / 32.0) * kPi / 180.0;
            arc.push_back(P(3.6 + 3.0 * std::cos(a), 5.0 + 5.0 * std::sin(a)));
        }
        f['G'].strokes.push_back(arc);
    }
    add('H', 6.8, {{{0.7, 0}, {0.7, 10}}, {{6.1, 0}, {6.1, 10}}, {{0.7, 5.0}, {6.1, 5.0}}});
    add('I', 2.2, {{{1.1, 0}, {1.1, 10}}});
    add('J', 5.6, {add_cubic(add_cubic({{4.7, 0}, {4.7, 7.2}}, {4.7, 9.1}, {3.7, 10}, {2.5, 10}),
                                   {1.2, 10}, {0.35, 9.1}, {0.3, 7.8})});
    add('K', 6.4, {{{0.7, 0}, {0.7, 10}}, {{6.1, 0}, {0.7, 5.4}}, {{2.4, 3.9}, {6.3, 10}}});
    add('L', 5.4, {{{0.7, 0}, {0.7, 10}, {5.1, 10}}});
    add('M', 8.2, {{{0.7, 10}, {0.7, 0}, {4.1, 5.6}, {7.5, 0}, {7.5, 10}}});
    add('N', 6.9, {{{0.7, 10}, {0.7, 0}, {6.2, 10}, {6.2, 0}}});
    add('O', 7.6, {ellipse_path(3.8, 5, 3.0, 5.0, 36)});
    add('P', 6.4, {{{0.7, 0}, {0.7, 10}},
                   add_cubic({{0.7, 0}, {3.0, 0}}, {4.6, 0}, {5.7, 1.0}, {5.7, 2.6}),
                   add_cubic(add_cubic({{5.7, 2.6}}, {5.7, 4.3}, {4.5, 5.2}, {3.0, 5.2}), {3.0, 5.2}, {3.0, 5.2}, {0.7, 5.2}, 1)});
    add('Q', 7.6, {ellipse_path(3.8, 5, 3.0, 5.0, 36), {{4.5, 7.5}, {7.0, 10.3}}});
    add('R', 6.6, {{{0.7, 0}, {0.7, 10}},
                   add_cubic({{0.7, 0}, {3.0, 0}}, {4.6, 0}, {5.7, 1.0}, {5.7, 2.6}),
                   add_cubic(add_cubic({{5.7, 2.6}}, {5.7, 4.3}, {4.5, 5.2}, {3.0, 5.2}), {3.0, 5.2}, {3.0, 5.2}, {0.7, 5.2}, 1),
                   {{3.2, 5.2}, {6.1, 10}}});
    add('S', 6.2, {add_cubic(add_cubic(add_cubic(add_cubic(add_cubic(add_cubic(
                   {{5.3, 1.6}}, {4.8, 0.4}, {3.6, 0.0}, {2.6, 0.0}),
                   {1.4, 0.0}, {0.7, 0.9}, {0.7, 2.2}),
                   {0.7, 3.7}, {1.8, 4.3}, {3.1, 4.8}),
                   {4.6, 5.3}, {5.5, 6.0}, {5.5, 7.5}),
                   {5.5, 9.0}, {4.4, 10.0}, {3.1, 10.0}),
                   {2.0, 10.0}, {0.8, 9.4}, {0.5, 8.1})});
    add('T', 6.2, {{{0.2, 0}, {6.0, 0}}, {{3.1, 0}, {3.1, 10}}});
    add('U', 6.8, {add_cubic(add_cubic({{0.7, 0}, {0.7, 6.7}}, {0.7, 8.7}, {1.9, 10}, {3.4, 10}),
                                   {4.9, 10}, {6.1, 8.7}, {6.1, 6.7}), {{6.1, 6.7}, {6.1, 0}}});
    add('V', 6.8, {{{0.3, 0}, {3.4, 10}, {6.5, 0}}});
    add('W', 9.4, {{{0.3, 0}, {2.2, 10}, {4.7, 4.3}, {7.2, 10}, {9.1, 0}}});
    add('X', 6.4, {{{0.4, 0}, {6.0, 10}}, {{6.0, 0}, {0.4, 10}}});
    add('Y', 6.4, {{{0.3, 0}, {3.2, 5.1}, {6.1, 0}}, {{3.2, 5.1}, {3.2, 10}}});
    add('Z', 6.2, {{{0.4, 0}, {5.8, 0}, {0.4, 10}, {5.8, 10}}});

    add('0', 7.2, {ellipse_path(3.6, 5, 2.9, 5.0, 36)});
    add('1', 5.2, {{{1.0, 2.0}, {3.1, 0.0}, {3.1, 10.0}}});
    add('2', 6.7, {add_cubic(add_cubic(add_cubic(
                   {{0.9, 2.5}}, {0.9, 0.9}, {1.9, 0.0}, {3.2, 0.0}),
                   {4.6, 0.0}, {5.6, 1.0}, {5.6, 2.5}),
                   {5.6, 4.2}, {4.2, 5.6}, {2.8, 7.2})});
    {
        Stroke s = f['2'].strokes[0];
        s.push_back(P(0.7, 10.0));
        s.push_back(P(5.9, 10.0));
        f['2'].strokes = {s};
    }
    {
        Stroke s3 = add_cubic({{0.8, 1.7}}, {1.5, 0.6}, {2.4, 0.0}, {3.3, 0.0});
        s3 = add_cubic(s3, {4.7, 0.0}, {5.6, 0.9}, {5.6, 2.3});
        s3 = add_cubic(s3, {5.6, 3.7}, {4.5, 4.8}, {2.8, 4.8});
        s3.push_back(P(2.3, 4.8));
        s3 = add_cubic(s3, {4.6, 4.8}, {5.9, 6.0}, {5.9, 7.3});
        s3 = add_cubic(s3, {5.9, 8.9}, {4.7, 10.0}, {3.2, 10.0});
        s3 = add_cubic(s3, {2.0, 10.0}, {1.0, 9.4}, {0.5, 8.3});
        add('3', 6.6, {s3});
    }
    add('4', 6.8, {{{4.8, 10}, {4.8, 0}, {0.3, 6.9}, {6.3, 6.9}}});
    add('5', 6.6, {add_cubic(add_cubic(add_cubic(add_cubic(
                   {{5.4, 0}, {1.1, 0}, {0.8, 4.5}}, {1.7, 4.0}, {2.6, 3.8}, {3.4, 3.8}),
                   {4.9, 3.8}, {5.9, 4.9}, {5.9, 6.8}),
                   {5.9, 8.7}, {4.7, 10.0}, {3.2, 10.0}),
                   {1.9, 10.0}, {0.9, 9.3}, {0.5, 8.2})});
    add('6', 6.8, {add_cubic(add_cubic(add_cubic(add_cubic(add_cubic(add_cubic(
                   {{5.4, 1.3}}, {4.8, 0.4}, {3.9, 0.0}, {3.1, 0.0}),
                   {1.5, 0.0}, {0.6, 3.4}, {0.6, 5.9}),
                   {0.6, 8.3}, {1.8, 10.0}, {3.4, 10.0}),
                   {5.0, 10.0}, {6.1, 8.4}, {6.1, 6.8}),
                   {6.1, 5.0}, {4.9, 3.9}, {3.4, 3.9}),
                   {2.1, 3.9}, {1.0, 4.7}, {0.6, 5.9})});
    add('7', 6.2, {{{0.4, 0}, {5.8, 0}, {2.3, 10}}});
    add('8', 6.8, {ellipse_path(3.4, 2.6, 2.5, 2.6, 28), ellipse_path(3.4, 7.45, 2.9, 2.55, 28)});
    {
        Stroke s9;
        for (const Pt& p : f['6'].strokes[0]) s9.push_back(P(6.8 - p.x, 10.0 - p.y));
        add('9', 6.8, {s9});
    }

    add('.', 2.4, {{{1.2, 9.3}, {1.2, 9.6}}});
    add(',', 2.4, {{{1.3, 9.2}, {1.3, 9.8}, {0.7, 11.2}}});
    add(':', 2.4, {{{1.2, 3.2}, {1.2, 3.5}}, {{1.2, 9.2}, {1.2, 9.5}}});
    add('\xB0', 4.4, {ellipse_path(2.2, 2.3, 1.65, 1.65, 20)});  // degree sign
    add('%', 8.0, {ellipse_path(2.1, 2.5, 1.5, 2.1, 18), ellipse_path(5.9, 7.5, 1.5, 2.1, 18), {{6.9, 0.6}, {1.1, 9.4}}});
    add('/', 4.4, {{{0.5, 10.3}, {3.9, -0.3}}});
    add('-', 4.0, {{{0.6, 5.2}, {3.4, 5.2}}});
    add('+', 5.0, {{{0.5, 5.2}, {4.5, 5.2}}, {{2.5, 3.2}, {2.5, 7.2}}});
    add('\'', 2.2, {{{1.3, 0.0}, {0.9, 2.4}}});
    add('!', 2.4, {{{1.2, 0}, {1.2, 6.8}}, {{1.2, 9.2}, {1.2, 9.5}}});
    add('?', 5.6, {add_cubic(add_cubic(add_cubic(
                   {{0.7, 2.4}}, {0.7, 0.8}, {1.8, 0.0}, {2.9, 0.0}),
                   {4.3, 0.0}, {5.2, 1.0}, {5.2, 2.4}),
                   {5.2, 4.4}, {3.0, 4.8}, {3.0, 7.0}), {{3.0, 9.2}, {3.0, 9.5}}});
    add('(', 3.2, {add_cubic({{2.7, 0.0}}, {0.6, 2.2}, {0.6, 7.8}, {2.7, 10.0})});
    add(')', 3.2, {add_cubic({{0.5, 0.0}}, {2.6, 2.2}, {2.6, 7.8}, {0.5, 10.0})});
    add('|', 2.6, {{{1.3, 0}, {1.3, 10}}});
    add(' ', 3.0, {});
    add('\t', 3.0, {});
    return f;
}

const std::map<char, Glyph>& font() {
    static const std::map<char, Glyph> kFont = build_font();
    return kFont;
}

// ---------------------------------------------------------------------------
// PNG writer (stored DEFLATE blocks, no external compression library)
// ---------------------------------------------------------------------------

std::uint32_t crc32_update(std::uint32_t crc, const std::uint8_t* data, std::size_t len) {
    static std::uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
        ready = true;
    }
    for (std::size_t i = 0; i < len; ++i) crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return crc;
}

void put_be32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
}

void add_png_chunk(std::vector<std::uint8_t>& out, const char* type, const std::vector<std::uint8_t>& data) {
    put_be32(out, static_cast<std::uint32_t>(data.size()));
    std::size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    std::uint32_t crc = crc32_update(0xFFFFFFFFu, out.data() + start, out.size() - start) ^ 0xFFFFFFFFu;
    put_be32(out, crc);
}

}  // namespace

// ---------------------------------------------------------------------------
// Colors
// ---------------------------------------------------------------------------

Color hex_color(std::uint32_t rgb, float alpha) {
    return Color{static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                 static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                 static_cast<float>(rgb & 0xFF) / 255.0f, alpha};
}

Color mix_color(const Color& a, const Color& b, float t) {
    t = static_cast<float>(clamp01(t));
    float u = 1.0f - t;
    return Color{a.r * u + b.r * t, a.g * u + b.g * t, a.b * u + b.b * t, a.a * u + b.a * t};
}

Color with_alpha(const Color& c, float alpha) {
    return Color{c.r, c.g, c.b, c.a * alpha};
}

Color lighten(const Color& c, float amount) {
    return Color{c.r + (1.0f - c.r) * amount, c.g + (1.0f - c.g) * amount, c.b + (1.0f - c.b) * amount, c.a};
}

// ---------------------------------------------------------------------------
// Text folding: UTF-8 to uppercase ASCII for the stroke font
// ---------------------------------------------------------------------------

std::string fold_text(const std::string& utf8) {
    std::string out;
    out.reserve(utf8.size() + 8);
    std::size_t i = 0;
    while (i < utf8.size()) {
        unsigned char c = static_cast<unsigned char>(utf8[i]);
        unsigned int cp = c;
        std::size_t extra = 0;
        if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        ++i;
        for (std::size_t k = 0; k < extra && i < utf8.size(); ++k, ++i) {
            cp = (cp << 6) | (static_cast<unsigned char>(utf8[i]) & 0x3F);
        }

        if (cp == '&') { out += " AND "; continue; }
        if (cp == 0x00B0 || cp == 0x00BA) { out.push_back('\xB0'); continue; }
        if (cp == 0x2014 || cp == 0x2013 || cp == 0x2212) { out.push_back('-'); continue; }
        if (cp == 0x2019 || cp == 0x2018 || cp == 0x2032) { out.push_back('\''); continue; }
        if (cp == 0x201C || cp == 0x201D) { out.push_back('"'); continue; }
        if (cp == 0x00B7 || cp == 0x2022) { out.push_back('.'); continue; }
        if (cp == 0x00D7) { out.push_back('X'); continue; }
        if (cp == 0x2026) { out += "..."; continue; }
        if (cp < 32 || cp == 127) { out.push_back(' '); continue; }

        const char* folded = nullptr;
        char single = 0;
        if (cp < 128) {
            single = static_cast<char>(cp);
        } else {
            switch (cp) {
                case 0xC0: case 0xC1: case 0xC2: case 0xC3: case 0xC4: case 0xC5:
                case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE4: case 0xE5:
                case 0x104: case 0x105: case 0x102: case 0x103: case 0x0100: case 0x0101: single = 'A'; break;
                case 0xC6: case 0xE6: folded = "AE"; break;
                case 0xC7: case 0xE7: case 0x106: case 0x107: case 0x10C: case 0x10D: single = 'C'; break;
                case 0xD0: case 0xF0: case 0x10E: case 0x10F: single = 'D'; break;
                case 0xC8: case 0xC9: case 0xCA: case 0xCB: case 0xE8: case 0xE9: case 0xEA: case 0xEB:
                case 0x118: case 0x119: case 0x11A: case 0x11B: case 0x112: case 0x113: single = 'E'; break;
                case 0x11E: case 0x11F: case 0x11C: case 0x11D: single = 'G'; break;
                case 0xCC: case 0xCD: case 0xCE: case 0xCF: case 0xEC: case 0xED: case 0xEE: case 0xEF:
                case 0x130: case 0x131: single = 'I'; break;
                case 0x139: case 0x13A: case 0x13D: case 0x13E: case 0x141: case 0x142: single = 'L'; break;
                case 0xD1: case 0xF1: case 0x143: case 0x144: case 0x147: case 0x148: single = 'N'; break;
                case 0xD2: case 0xD3: case 0xD4: case 0xD5: case 0xD6: case 0xD8:
                case 0xF2: case 0xF3: case 0xF4: case 0xF5: case 0xF6: case 0xF8:
                case 0x150: case 0x151: case 0x14C: case 0x14D: case 0x152: case 0x153: single = 'O'; break;
                case 0x154: case 0x155: case 0x158: case 0x159: case 0x156: case 0x157: single = 'R'; break;
                case 0x15A: case 0x15B: case 0x160: case 0x161: case 0x15E: case 0x15F: single = 'S'; break;
                case 0x162: case 0x163: case 0x164: case 0x165: case 0x166: case 0x167: single = 'T'; break;
                case 0x17B: case 0x17C: case 0x179: case 0x17A: case 0x17D: case 0x17E: single = 'Z'; break;
                case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xF9: case 0xFA: case 0xFB: case 0xFC:
                case 0x170: case 0x171: case 0x16E: case 0x16F: case 0x16A: case 0x16B: single = 'U'; break;
                case 0xDD: case 0xFD: case 0xFF: case 0x176: case 0x177: single = 'Y'; break;
                case 0xDE: case 0xFE: folded = "TH"; break;
                case 0xDF: folded = "SS"; break;
                default: single = '?'; break;
            }
        }
        if (folded) {
            out += folded;
        } else {
            if (single >= 'a' && single <= 'z') single = static_cast<char>(single - 'a' + 'A');
            out.push_back(single);
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Canvas drawing
// ---------------------------------------------------------------------------

void Canvas::resize(int pixel_width, int pixel_height, double scale) {
    if (pixel_width < 0) pixel_width = 0;
    if (pixel_height < 0) pixel_height = 0;
    pw_ = pixel_width;
    ph_ = pixel_height;
    scale_ = scale > 0.0 ? scale : 1.0;
    px_.assign(static_cast<std::size_t>(pw_) * static_cast<std::size_t>(ph_) * 4, 0);
}

void Canvas::blend_pixel(int x, int y, const Color& c, float coverage) {
    if (x < 0 || y < 0 || x >= pw_ || y >= ph_) return;
    float a = c.a * coverage;
    if (a <= 0.0f) return;
    if (a > 1.0f) a = 1.0f;
    std::size_t i = (static_cast<std::size_t>(y) * pw_ + x) * 4;
    float inv = 1.0f - a;
    px_[i + 0] = static_cast<std::uint8_t>(px_[i + 0] * inv + c.r * 255.0f * a + 0.5f);
    px_[i + 1] = static_cast<std::uint8_t>(px_[i + 1] * inv + c.g * 255.0f * a + 0.5f);
    px_[i + 2] = static_cast<std::uint8_t>(px_[i + 2] * inv + c.b * 255.0f * a + 0.5f);
    px_[i + 3] = 255;
}

void Canvas::clear(const Color& color) {
    for (int y = 0; y < ph_; ++y) {
        for (int x = 0; x < pw_; ++x) {
            std::size_t i = (static_cast<std::size_t>(y) * pw_ + x) * 4;
            px_[i + 0] = to_byte(color.r);
            px_[i + 1] = to_byte(color.g);
            px_[i + 2] = to_byte(color.b);
            px_[i + 3] = 255;
        }
    }
}

void Canvas::vertical_gradient(double x, double y, double w, double h, const Color& top, const Color& bottom) {
    int x0 = std::max(0, static_cast<int>(std::floor(x * scale_)));
    int y0 = std::max(0, static_cast<int>(std::floor(y * scale_)));
    int x1 = std::min(pw_, static_cast<int>(std::ceil((x + w) * scale_)));
    int y1 = std::min(ph_, static_cast<int>(std::ceil((y + h) * scale_)));
    double py0 = y * scale_;
    double phh = std::max(1.0, h * scale_);
    for (int py = y0; py < y1; ++py) {
        float t = static_cast<float>(clamp01((py + 0.5 - py0) / phh));
        Color c = mix_color(top, bottom, t);
        for (int px = x0; px < x1; ++px) blend_pixel(px, py, c, 1.0f);
    }
}

void Canvas::horizontal_gradient(double x, double y, double w, double h, const Color& left, const Color& right) {
    int x0 = std::max(0, static_cast<int>(std::floor(x * scale_)));
    int y0 = std::max(0, static_cast<int>(std::floor(y * scale_)));
    int x1 = std::min(pw_, static_cast<int>(std::ceil((x + w) * scale_)));
    int y1 = std::min(ph_, static_cast<int>(std::ceil((y + h) * scale_)));
    double px0 = x * scale_;
    double pww = std::max(1.0, w * scale_);
    for (int px = x0; px < x1; ++px) {
        float t = static_cast<float>(clamp01((px + 0.5 - px0) / pww));
        Color c = mix_color(left, right, t);
        for (int py = y0; py < y1; ++py) blend_pixel(px, py, c, 1.0f);
    }
}

void Canvas::diagonal_gradient(double x, double y, double w, double h, const Color& a, const Color& b, const Color& c) {
    int x0 = std::max(0, static_cast<int>(std::floor(x * scale_)));
    int y0 = std::max(0, static_cast<int>(std::floor(y * scale_)));
    int x1 = std::min(pw_, static_cast<int>(std::ceil((x + w) * scale_)));
    int y1 = std::min(ph_, static_cast<int>(std::ceil((y + h) * scale_)));
    for (int py = y0; py < y1; ++py) {
        float ty = static_cast<float>(clamp01((py + 0.5 - y * scale_) / std::max(1.0, h * scale_)));
        for (int px = x0; px < x1; ++px) {
            float tx = static_cast<float>(clamp01((px + 0.5 - x * scale_) / std::max(1.0, w * scale_)));
            float t = clamp01(tx * 0.45f + ty * 0.55f);
            Color color = t < 0.5f ? mix_color(a, b, t * 2.0f) : mix_color(b, c, (t - 0.5f) * 2.0f);
            blend_pixel(px, py, color, 1.0f);
        }
    }
}

void Canvas::fill_rect(double x, double y, double w, double h, const Color& color) {
    if (w <= 0.0 || h <= 0.0) return;
    double px0 = x * scale_, py0 = y * scale_, px1 = (x + w) * scale_, py1 = (y + h) * scale_;
    double cx = (px0 + px1) * 0.5, cy = (py0 + py1) * 0.5;
    double hx = (px1 - px0) * 0.5, hy = (py1 - py0) * 0.5;
    int x0 = std::max(0, static_cast<int>(std::floor(px0 - 1)));
    int x1 = std::min(pw_, static_cast<int>(std::ceil(px1 + 1)));
    int y0 = std::max(0, static_cast<int>(std::floor(py0 - 1)));
    int y1 = std::min(ph_, static_cast<int>(std::ceil(py1 + 1)));
    for (int py = y0; py < y1; ++py) {
        double qy = std::abs(py + 0.5 - cy) - hy;
        for (int px = x0; px < x1; ++px) {
            double qx = std::abs(px + 0.5 - cx) - hx;
            double d = std::sqrt(std::max(qx, 0.0) * std::max(qx, 0.0) + std::max(qy, 0.0) * std::max(qy, 0.0)) +
                       std::min(std::max(qx, qy), 0.0);
            float cov = static_cast<float>(clamp01(0.5 - d));
            if (cov > 0.0f) blend_pixel(px, py, color, cov);
        }
    }
}

void Canvas::fill_round_rect(double x, double y, double w, double h, double radius, const Color& color) {
    if (w <= 0.0 || h <= 0.0) return;
    double px0 = x * scale_, py0 = y * scale_, px1 = (x + w) * scale_, py1 = (y + h) * scale_;
    double r = std::max(0.0, std::min(radius * scale_, std::min(px1 - px0, py1 - py0) * 0.5));
    double cx = (px0 + px1) * 0.5, cy = (py0 + py1) * 0.5;
    double bx = (px1 - px0) * 0.5 - r, by = (py1 - py0) * 0.5 - r;
    int ix0 = std::max(0, static_cast<int>(std::floor(px0 - 1)));
    int ix1 = std::min(pw_, static_cast<int>(std::ceil(px1 + 1)));
    int iy0 = std::max(0, static_cast<int>(std::floor(py0 - 1)));
    int iy1 = std::min(ph_, static_cast<int>(std::ceil(py1 + 1)));
    for (int py = iy0; py < iy1; ++py) {
        double qy = std::abs(py + 0.5 - cy) - by;
        for (int px = ix0; px < ix1; ++px) {
            double qx = std::abs(px + 0.5 - cx) - bx;
            double ox = std::max(qx, 0.0), oy = std::max(qy, 0.0);
            double d = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0) - r;
            float cov = static_cast<float>(clamp01(0.5 - d));
            if (cov > 0.0f) blend_pixel(px, py, color, cov);
        }
    }
}

void Canvas::fill_round_rect_gradient(double x, double y, double w, double h, double radius,
                                      const Color& a, const Color& b, const Color& c) {
    if (w <= 0.0 || h <= 0.0) return;
    double px0 = x * scale_, py0 = y * scale_, px1 = (x + w) * scale_, py1 = (y + h) * scale_;
    double r = std::max(0.0, std::min(radius * scale_, std::min(px1 - px0, py1 - py0) * 0.5));
    double cx = (px0 + px1) * 0.5, cy = (py0 + py1) * 0.5;
    double bx = (px1 - px0) * 0.5 - r, by = (py1 - py0) * 0.5 - r;
    int ix0 = std::max(0, static_cast<int>(std::floor(px0 - 1)));
    int ix1 = std::min(pw_, static_cast<int>(std::ceil(px1 + 1)));
    int iy0 = std::max(0, static_cast<int>(std::floor(py0 - 1)));
    int iy1 = std::min(ph_, static_cast<int>(std::ceil(py1 + 1)));
    for (int py = iy0; py < iy1; ++py) {
        double qy = std::abs(py + 0.5 - cy) - by;
        float ty = static_cast<float>(clamp01((py + 0.5 - py0) / std::max(1.0, py1 - py0)));
        for (int px = ix0; px < ix1; ++px) {
            double qx = std::abs(px + 0.5 - cx) - bx;
            double ox = std::max(qx, 0.0), oy = std::max(qy, 0.0);
            double d = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0) - r;
            float cov = static_cast<float>(clamp01(0.5 - d));
            if (cov <= 0.0f) continue;
            float tx = static_cast<float>(clamp01((px + 0.5 - px0) / std::max(1.0, px1 - px0)));
            float t = clamp01(tx * 0.42f + ty * 0.58f);
            Color color = t < 0.5f ? mix_color(a, b, t * 2.0f) : mix_color(b, c, (t - 0.5f) * 2.0f);
            blend_pixel(px, py, color, cov);
        }
    }
}

void Canvas::stroke_round_rect(double x, double y, double w, double h, double radius, double stroke_width, const Color& color) {
    if (w <= 0.0 || h <= 0.0) return;
    double px0 = x * scale_, py0 = y * scale_, px1 = (x + w) * scale_, py1 = (y + h) * scale_;
    double r = std::max(0.0, std::min(radius * scale_, std::min(px1 - px0, py1 - py0) * 0.5));
    double cx = (px0 + px1) * 0.5, cy = (py0 + py1) * 0.5;
    double bx = (px1 - px0) * 0.5 - r, by = (py1 - py0) * 0.5 - r;
    double half = stroke_width * scale_ * 0.5;
    int ix0 = std::max(0, static_cast<int>(std::floor(px0 - half - 2)));
    int ix1 = std::min(pw_, static_cast<int>(std::ceil(px1 + half + 2)));
    int iy0 = std::max(0, static_cast<int>(std::floor(py0 - half - 2)));
    int iy1 = std::min(ph_, static_cast<int>(std::ceil(py1 + half + 2)));
    for (int py = iy0; py < iy1; ++py) {
        double qy = std::abs(py + 0.5 - cy) - by;
        for (int px = ix0; px < ix1; ++px) {
            double qx = std::abs(px + 0.5 - cx) - bx;
            double ox = std::max(qx, 0.0), oy = std::max(qy, 0.0);
            double d = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0) - r;
            float cov = static_cast<float>(clamp01(half + 0.5 - std::abs(d)));
            if (cov > 0.0f) blend_pixel(px, py, color, cov);
        }
    }
}

void Canvas::fill_circle(double cx, double cy, double radius, const Color& color) {
    double pcx = cx * scale_, pcy = cy * scale_, pr = radius * scale_;
    if (pr <= 0.0) return;
    int x0 = std::max(0, static_cast<int>(std::floor(pcx - pr - 1)));
    int x1 = std::min(pw_, static_cast<int>(std::ceil(pcx + pr + 1)));
    int y0 = std::max(0, static_cast<int>(std::floor(pcy - pr - 1)));
    int y1 = std::min(ph_, static_cast<int>(std::ceil(pcy + pr + 1)));
    for (int py = y0; py < y1; ++py) {
        double dy = py + 0.5 - pcy;
        for (int px = x0; px < x1; ++px) {
            double dx = px + 0.5 - pcx;
            double d = std::sqrt(dx * dx + dy * dy) - pr;
            float cov = static_cast<float>(clamp01(0.5 - d));
            if (cov > 0.0f) blend_pixel(px, py, color, cov);
        }
    }
}

void Canvas::stroke_circle(double cx, double cy, double radius, double stroke_width, const Color& color) {
    double pcx = cx * scale_, pcy = cy * scale_, pr = radius * scale_;
    double half = stroke_width * scale_ * 0.5;
    int x0 = std::max(0, static_cast<int>(std::floor(pcx - pr - half - 2)));
    int x1 = std::min(pw_, static_cast<int>(std::ceil(pcx + pr + half + 2)));
    int y0 = std::max(0, static_cast<int>(std::floor(pcy - pr - half - 2)));
    int y1 = std::min(ph_, static_cast<int>(std::ceil(pcy + pr + half + 2)));
    for (int py = y0; py < y1; ++py) {
        double dy = py + 0.5 - pcy;
        for (int px = x0; px < x1; ++px) {
            double dx = px + 0.5 - pcx;
            double d = std::abs(std::sqrt(dx * dx + dy * dy) - pr) - half;
            float cov = static_cast<float>(clamp01(0.5 - d));
            if (cov > 0.0f) blend_pixel(px, py, color, cov);
        }
    }
}

void Canvas::line(double x1, double y1, double x2, double y2, double width, const Color& color) {
    polyline({Pt{x1, y1}, Pt{x2, y2}}, width, color, false);
}

void Canvas::polyline(const std::vector<Pt>& points, double width, const Color& color, bool closed) {
    if (points.size() < 2) {
        if (points.size() == 1 && width > 0.0) {
            fill_circle(points[0].x, points[0].y, width * 0.5, color);
        }
        return;
    }
    double half = std::max(0.35, width * scale_ * 0.5);
    double minx = 1e30, miny = 1e30, maxx = -1e30, maxy = -1e30;
    for (const Pt& p : points) {
        double x = p.x * scale_, y = p.y * scale_;
        minx = std::min(minx, x); maxx = std::max(maxx, x);
        miny = std::min(miny, y); maxy = std::max(maxy, y);
    }
    int bx0 = std::max(0, static_cast<int>(std::floor(minx - half - 2)));
    int bx1 = std::min(pw_, static_cast<int>(std::ceil(maxx + half + 2)));
    int by0 = std::max(0, static_cast<int>(std::floor(miny - half - 2)));
    int by1 = std::min(ph_, static_cast<int>(std::ceil(maxy + half + 2)));
    if (bx0 >= bx1 || by0 >= by1) return;

    std::size_t seg_count = closed ? points.size() : points.size() - 1;
    for (std::size_t s = 0; s < seg_count; ++s) {
        Pt a = points[s];
        Pt b = points[(s + 1) % points.size()];
        double ax = a.x * scale_, ay = a.y * scale_, bx = b.x * scale_, by = b.y * scale_;
        double sx0 = std::max(0, static_cast<int>(std::floor(std::min(ax, bx) - half - 2)));
        double sx1 = std::min(pw_, static_cast<int>(std::ceil(std::max(ax, bx) + half + 2)));
        double sy0 = std::max(0, static_cast<int>(std::floor(std::min(ay, by) - half - 2)));
        double sy1 = std::min(ph_, static_cast<int>(std::ceil(std::max(ay, by) + half + 2)));
        double dx = bx - ax, dy = by - ay;
        double len2 = dx * dx + dy * dy;
        for (int py = static_cast<int>(sy0); py < static_cast<int>(sy1); ++py) {
            for (int px = static_cast<int>(sx0); px < static_cast<int>(sx1); ++px) {
                double qx = px + 0.5 - ax, qy = py + 0.5 - ay;
                double t = len2 > 1e-9 ? (qx * dx + qy * dy) / len2 : 0.0;
                t = std::max(0.0, std::min(1.0, t));
                double ex = qx - dx * t, ey = qy - dy * t;
                double dist = std::sqrt(ex * ex + ey * ey);
                float cov = static_cast<float>(clamp01(half + 0.5 - dist));
                if (cov > 0.0f) blend_pixel(px, py, color, cov);
            }
        }
    }
    (void)bx0; (void)bx1; (void)by0; (void)by1;
}

void Canvas::ellipse_arc(double cx, double cy, double rx, double ry, double start_deg, double sweep_deg,
                         double width, const Color& color) {
    int steps = std::max(6, static_cast<int>(std::ceil(std::abs(sweep_deg) / 6.0)));
    std::vector<Pt> pts;
    pts.reserve(static_cast<std::size_t>(steps) + 1);
    for (int i = 0; i <= steps; ++i) {
        double a = (start_deg + sweep_deg * static_cast<double>(i) / steps) * kPi / 180.0;
        pts.push_back(Pt{cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
    polyline(pts, width, color, false);
}

void Canvas::fill_polygon(const std::vector<Pt>& points, const Color& color) {
    if (points.size() < 3) return;
    double minx = 1e30, miny = 1e30, maxx = -1e30, maxy = -1e30;
    for (const Pt& p : points) {
        minx = std::min(minx, p.x * scale_); maxx = std::max(maxx, p.x * scale_);
        miny = std::min(miny, p.y * scale_); maxy = std::max(maxy, p.y * scale_);
    }
    int bx0 = std::max(0, static_cast<int>(std::floor(minx - 1)));
    int bx1 = std::min(pw_, static_cast<int>(std::ceil(maxx + 1)));
    int by0 = std::max(0, static_cast<int>(std::floor(miny - 1)));
    int by1 = std::min(ph_, static_cast<int>(std::ceil(maxy + 1)));
    static const double sample[3] = {-0.25, 0.0, 0.25};
    for (int py = by0; py < by1; ++py) {
        for (int px = bx0; px < bx1; ++px) {
            int hits = 0;
            for (int sy = 0; sy < 3; ++sy) {
                for (int sx = 0; sx < 3; ++sx) {
                    double x = px + 0.5 + sample[sx], y = py + 0.5 + sample[sy];
                    bool inside = false;
                    for (std::size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
                        double xi = points[i].x * scale_, yi = points[i].y * scale_;
                        double xj = points[j].x * scale_, yj = points[j].y * scale_;
                        if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi)) inside = !inside;
                    }
                    if (inside) ++hits;
                }
            }
            if (hits > 0) blend_pixel(px, py, color, static_cast<float>(hits) / 9.0f);
        }
    }
}

void Canvas::radial_glow(double cx, double cy, double radius, const Color& color, float strength) {
    double pcx = cx * scale_, pcy = cy * scale_, pr = radius * scale_;
    if (pr <= 0.0) return;
    int x0 = std::max(0, static_cast<int>(std::floor(pcx - pr)));
    int x1 = std::min(pw_, static_cast<int>(std::ceil(pcx + pr)));
    int y0 = std::max(0, static_cast<int>(std::floor(pcy - pr)));
    int y1 = std::min(ph_, static_cast<int>(std::ceil(pcy + pr)));
    for (int py = y0; py < y1; ++py) {
        double dy = (py + 0.5 - pcy) / pr;
        for (int px = x0; px < x1; ++px) {
            double dx = (px + 0.5 - pcx) / pr;
            double d2 = dx * dx + dy * dy;
            if (d2 >= 1.0) continue;
            float falloff = static_cast<float>((1.0 - std::sqrt(d2)));
            falloff = falloff * falloff * (0.35f + 0.65f * falloff);
            Color c = color;
            c.a *= falloff * strength;
            blend_pixel(px, py, c, 1.0f);
        }
    }
}

void Canvas::radial_glow_clipped(double cx, double cy, double radius, const Color& color, float strength,
                                 double clip_x, double clip_y, double clip_w, double clip_h, double clip_radius) {
    double pcx = cx * scale_, pcy = cy * scale_, pr = radius * scale_;
    if (pr <= 0.0) return;
    double px0 = clip_x * scale_, py0 = clip_y * scale_, px1 = (clip_x + clip_w) * scale_, py1 = (clip_y + clip_h) * scale_;
    double cr = std::min(clip_radius * scale_, std::min(px1 - px0, py1 - py0) * 0.5);
    double mx = (px0 + px1) * 0.5, my = (py0 + py1) * 0.5;
    double bx = (px1 - px0) * 0.5 - cr, by = (py1 - py0) * 0.5 - cr;
    int x0 = std::max(0, static_cast<int>(std::floor(std::max(pcx - pr, px0 - 1))));
    int x1 = std::min(pw_, static_cast<int>(std::ceil(std::min(pcx + pr, px1 + 1))));
    int y0 = std::max(0, static_cast<int>(std::floor(std::max(pcy - pr, py0 - 1))));
    int y1 = std::min(ph_, static_cast<int>(std::ceil(std::min(pcy + pr, py1 + 1))));
    for (int py = y0; py < y1; ++py) {
        double dy = (py + 0.5 - pcy) / pr;
        double qy = std::abs(py + 0.5 - my) - by;
        for (int px = x0; px < x1; ++px) {
            double dx = (px + 0.5 - pcx) / pr;
            double d2 = dx * dx + dy * dy;
            if (d2 >= 1.0) continue;
            double qx = std::abs(px + 0.5 - mx) - bx;
            double ox = std::max(qx, 0.0), oy = std::max(qy, 0.0);
            double sd = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0) - cr;
            float mask = static_cast<float>(clamp01(0.5 - sd));
            if (mask <= 0.0f) continue;
            float falloff = static_cast<float>(1.0 - std::sqrt(d2));
            falloff = falloff * falloff * (0.35f + 0.65f * falloff);
            Color c = color;
            c.a *= falloff * strength * mask;
            blend_pixel(px, py, c, 1.0f);
        }
    }
}

void Canvas::soft_shadow(double x, double y, double w, double h, double radius, float alpha) {
    // Several cheap, wide rounded rects give a soft shadow with no blur buffer.
    for (int i = 6; i >= 1; --i) {
        double grow = i * 2.2;
        Color c = hex_color(0x000000, alpha * 0.16f);
        fill_round_rect(x - grow, y - grow + 5.0, w + grow * 2.0, h + grow * 2.0, radius + grow, c);
    }
    fill_round_rect(x, y + 4.0, w, h, radius, hex_color(0x000000, alpha));
}

void Canvas::fill_under_curve(const std::vector<Pt>& curve, double base_y, const Color& top, const Color& bottom) {
    if (curve.size() < 2) return;
    int x0 = std::max(0, static_cast<int>(std::floor(curve.front().x * scale_)));
    int base_py = static_cast<int>(base_y * scale_);
    for (int px = x0; px < std::min(pw_, static_cast<int>(std::ceil(curve.back().x * scale_))); ++px) {
        double lx = (px + 0.5) / scale_;
        // Find the curve segment for this column.
        std::size_t seg = 0;
        while (seg + 1 < curve.size() && curve[seg + 1].x < lx) ++seg;
        if (seg + 1 >= curve.size()) seg = curve.size() - 2;
        double x_a = curve[seg].x, x_b = curve[seg + 1].x;
        double t = x_b > x_a ? clamp01((lx - x_a) / (x_b - x_a)) : 0.0;
        double cy = curve[seg].y + (curve[seg + 1].y - curve[seg].y) * t;
        double top_py = cy * scale_;
        int start = std::max(0, static_cast<int>(std::floor(top_py)));
        double span = std::max(1.0, base_py - top_py);
        for (int py = start; py < std::min(ph_, base_py); ++py) {
            float cov = 1.0f;
            if (py == start) cov = static_cast<float>(clamp01((py + 1.0) - top_py));
            float tt = static_cast<float>(clamp01((py + 0.5 - top_py) / span));
            Color c = mix_color(top, bottom, tt);
            c.a *= cov;
            blend_pixel(px, py, c, 1.0f);
        }
    }
}

double Canvas::text_width(const std::string& text, double size, double tracking_em) const {
    std::string folded = fold_text(text);
    const auto& f = font();
    double units = 0.0;
    double track = tracking_em * size;
    for (char ch : folded) {
        auto it = f.find(ch);
        if (it == f.end()) it = f.find('?');
        units += it->second.advance + track / (size / 10.0);
    }
    double width = units * size / 10.0;
    if (!folded.empty()) width -= track;
    return std::max(0.0, width);
}

void Canvas::text(double x, double baseline_y, const std::string& text, double size, const Color& color,
                  double stroke_width, double tracking_em, int anchor) {
    if (size <= 0.0) return;
    std::string folded = fold_text(text);
    double width = text_width(folded, size, tracking_em);
    if (anchor == 1) x -= width * 0.5;
    else if (anchor == 2) x -= width;
    double unit = size / 10.0;
    double cursor = x;
    const auto& f = font();
    for (char ch : folded) {
        auto it = f.find(ch);
        if (it == f.end()) it = f.find('?');
        const Glyph& g = it->second;
        for (const Stroke& stroke : g.strokes) {
            std::vector<Pt> pts;
            pts.reserve(stroke.size());
            for (const Pt& p : stroke) pts.push_back(Pt{cursor + p.x * unit, baseline_y + (p.y - 10.0) * unit});
            if (pts.size() == 1) {
                fill_circle(pts[0].x, pts[0].y, stroke_width * 0.5, color);
            } else if (ch == '.' || ch == ':' || ch == '!' || ch == '?' || ch == '\'') {
                // Keep dots visibly round at any text size.
                polyline(pts, std::max(stroke_width * 1.20, size * 0.055), color, false);
            } else {
                polyline(pts, stroke_width, color, false);
            }
        }
        cursor += g.advance * unit + tracking_em * size;
    }
}

bool Canvas::save_png(const std::string& path) const {
    if (pw_ <= 0 || ph_ <= 0) return false;
    std::vector<std::uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(ph_) * (static_cast<std::size_t>(pw_) * 4 + 1));
    for (int y = 0; y < ph_; ++y) {
        raw.push_back(0);  // filter type: none
        const std::uint8_t* row = px_.data() + static_cast<std::size_t>(y) * pw_ * 4;
        raw.insert(raw.end(), row, row + static_cast<std::size_t>(pw_) * 4);
    }
    std::uint32_t a = 1, b = 0;
    for (std::uint8_t byte : raw) {
        a = (a + byte) % 65521u;
        b = (b + a) % 65521u;
    }
    std::uint32_t adler = (b << 16) | a;

    std::vector<std::uint8_t> zlib;
    zlib.reserve(raw.size() + raw.size() / 16000 + 16);
    zlib.push_back(0x78);
    zlib.push_back(0x01);
    std::size_t offset = 0;
    while (offset < raw.size()) {
        std::size_t chunk = std::min<std::size_t>(65535, raw.size() - offset);
        bool final = offset + chunk == raw.size();
        zlib.push_back(final ? 0x01 : 0x00);
        std::uint16_t len = static_cast<std::uint16_t>(chunk);
        std::uint16_t nlen = static_cast<std::uint16_t>(~len);
        zlib.push_back(static_cast<std::uint8_t>(len & 0xFF));
        zlib.push_back(static_cast<std::uint8_t>((len >> 8) & 0xFF));
        zlib.push_back(static_cast<std::uint8_t>(nlen & 0xFF));
        zlib.push_back(static_cast<std::uint8_t>((nlen >> 8) & 0xFF));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
                    raw.begin() + static_cast<std::ptrdiff_t>(offset + chunk));
        offset += chunk;
    }
    zlib.push_back(static_cast<std::uint8_t>((adler >> 24) & 0xFF));
    zlib.push_back(static_cast<std::uint8_t>((adler >> 16) & 0xFF));
    zlib.push_back(static_cast<std::uint8_t>((adler >> 8) & 0xFF));
    zlib.push_back(static_cast<std::uint8_t>(adler & 0xFF));

    std::vector<std::uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<std::uint8_t> ihdr;
    put_be32(ihdr, static_cast<std::uint32_t>(pw_));
    put_be32(ihdr, static_cast<std::uint32_t>(ph_));
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(6);  // RGBA
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    add_png_chunk(png, "IHDR", ihdr);
    add_png_chunk(png, "IDAT", zlib);
    add_png_chunk(png, "IEND", {});

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return static_cast<bool>(out);
}
