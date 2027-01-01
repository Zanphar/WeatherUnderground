// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

const Json& null_json() {
    static const Json kNull;
    return kNull;
}

void append_utf8(std::string& out, unsigned int cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

}  // namespace

class JsonParser {
public:
    explicit JsonParser(const std::string& text) : s_(text) {}

    Json parse_document(std::string* error) {
        Json value = parse_value(0);
        skip_ws();
        if (ok_ && pos_ != s_.size()) fail("trailing characters after JSON value");
        if (!ok_ && error) *error = error_;
        return ok_ ? value : Json();
    }

private:
    const std::string& s_;
    std::size_t pos_ = 0;
    bool ok_ = true;
    std::string error_;

    void fail(const std::string& message) {
        if (ok_) {
            ok_ = false;
            error_ = message + " at byte " + std::to_string(pos_);
        }
    }

    void skip_ws() {
        while (pos_ < s_.size()) {
            char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool consume(char c) {
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    Json parse_value(int depth) {
        if (depth > 64) {
            fail("JSON nested too deeply");
            return Json();
        }
        skip_ws();
        if (pos_ >= s_.size()) {
            fail("unexpected end of JSON");
            return Json();
        }
        char c = s_[pos_];
        if (c == '{') return parse_object(depth);
        if (c == '[') return parse_array(depth);
        if (c == '"') return parse_string_value();
        if (c == 't') return parse_literal("true", true);
        if (c == 'f') return parse_literal("false", false);
        if (c == 'n') return parse_null();
        if (c == '-' || (c >= '0' && c <= '9')) return parse_number();
        fail("unexpected character in JSON");
        return Json();
    }

    Json parse_object(int depth) {
        Json out;
        out.type_ = Json::Type::Object;
        ++pos_;  // {
        skip_ws();
        if (consume('}')) return out;
        while (ok_) {
            skip_ws();
            if (pos_ >= s_.size() || s_[pos_] != '"') {
                fail("expected object key");
                return Json();
            }
            std::string key = parse_string();
            if (!consume(':')) {
                fail("expected ':' after object key");
                return Json();
            }
            Json value = parse_value(depth + 1);
            out.object_[key] = std::move(value);
            if (consume('}')) return out;
            if (!consume(',')) {
                fail("expected ',' or '}' in object");
                return Json();
            }
        }
        return Json();
    }

    Json parse_array(int depth) {
        Json out;
        out.type_ = Json::Type::Array;
        ++pos_;  // [
        skip_ws();
        if (consume(']')) return out;
        while (ok_) {
            out.array_.push_back(parse_value(depth + 1));
            if (consume(']')) return out;
            if (!consume(',')) {
                fail("expected ',' or ']' in array");
                return Json();
            }
        }
        return Json();
    }

    Json parse_string_value() {
        Json out;
        out.type_ = Json::Type::String;
        out.string_ = parse_string();
        return out;
    }

    static int hex_value(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    bool read_hex4(unsigned int& value) {
        if (pos_ + 4 > s_.size()) {
            fail("short unicode escape");
            return false;
        }
        value = 0;
        for (int i = 0; i < 4; ++i) {
            int h = hex_value(s_[pos_++]);
            if (h < 0) {
                fail("bad unicode escape");
                return false;
            }
            value = (value << 4) | static_cast<unsigned int>(h);
        }
        return true;
    }

    std::string parse_string() {
        std::string out;
        ++pos_;  // opening quote
        while (pos_ < s_.size()) {
            unsigned char c = static_cast<unsigned char>(s_[pos_++]);
            if (c == '"') return out;
            if (c == '\\') {
                if (pos_ >= s_.size()) break;
                char esc = s_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        unsigned int cp = 0;
                        if (!read_hex4(cp)) return out;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            if (pos_ + 2 <= s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                                pos_ += 2;
                                unsigned int low = 0;
                                if (!read_hex4(low)) return out;
                                if (low >= 0xDC00 && low <= 0xDFFF) {
                                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                                }
                            }
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default:
                        fail("unknown escape in string");
                        return out;
                }
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        fail("unterminated string");
        return out;
    }

    Json parse_number() {
        std::size_t start = pos_;
        if (s_[pos_] == '-') ++pos_;
        while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        std::string token = s_.substr(start, pos_ - start);
        char* end = nullptr;
        double value = std::strtod(token.c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(value)) {
            fail("invalid number");
            return Json();
        }
        Json out;
        out.type_ = Json::Type::Number;
        out.number_ = value;
        return out;
    }

    Json parse_literal(const char* word, bool value) {
        std::size_t n = std::strlen(word);
        if (s_.compare(pos_, n, word) != 0) {
            fail("invalid literal");
            return Json();
        }
        pos_ += n;
        Json out;
        out.type_ = Json::Type::Bool;
        out.bool_ = value;
        return out;
    }

    Json parse_null() {
        if (s_.compare(pos_, 4, "null") != 0) {
            fail("invalid literal");
            return Json();
        }
        pos_ += 4;
        return Json();
    }
};

Json Json::parse(const std::string& text, std::string* error) {
    JsonParser parser(text);
    return parser.parse_document(error);
}

bool Json::boolean(bool fallback) const {
    return type_ == Type::Bool ? bool_ : fallback;
}

double Json::number(double fallback) const {
    return type_ == Type::Number ? number_ : fallback;
}

const std::string& Json::string() const {
    static const std::string kEmpty;
    return type_ == Type::String ? string_ : kEmpty;
}

std::size_t Json::size() const {
    if (type_ == Type::Array) return array_.size();
    if (type_ == Type::Object) return object_.size();
    return 0;
}

const Json& Json::at(std::size_t index) const {
    if (type_ == Type::Array && index < array_.size()) return array_[index];
    return null_json();
}

const Json& Json::at(const std::string& key) const {
    if (type_ != Type::Object) return null_json();
    auto it = object_.find(key);
    return it == object_.end() ? null_json() : it->second;
}

bool Json::has(const std::string& key) const {
    return type_ == Type::Object && object_.find(key) != object_.end();
}

double Json::num_at(const std::string& key, double fallback) const {
    return at(key).number(fallback);
}

double Json::num_index(std::size_t index, double fallback) const {
    return at(index).number(fallback);
}

std::string Json::str_at(const std::string& key, const std::string& fallback) const {
    const Json& v = at(key);
    return v.is_string() ? v.string() : fallback;
}

std::string Json::str_index(std::size_t index, const std::string& fallback) const {
    const Json& v = at(index);
    return v.is_string() ? v.string() : fallback;
}

bool Json::has_number(const std::string& key) const {
    return at(key).is_number();
}

bool Json::has_string(const std::string& key) const {
    const Json& v = at(key);
    return v.is_string() && !v.string().empty();
}

std::string json_escape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (unsigned char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}
