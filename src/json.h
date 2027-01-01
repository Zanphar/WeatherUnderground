// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// Tiny JSON reader used for Weather Underground data. No external code.
#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;

    static Json parse(const std::string& text, std::string* error = nullptr);

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_bool() const { return type_ == Type::Bool; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_string() const { return type_ == Type::String; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    bool boolean(bool fallback = false) const;
    double number(double fallback = 0.0) const;
    const std::string& string() const;

    std::size_t size() const;
    const Json& at(std::size_t index) const;
    const Json& at(const std::string& key) const;
    bool has(const std::string& key) const;

    // Convenience getters that tolerate missing keys and null values.
    const Json& operator[](const std::string& key) const { return at(key); }
    const Json& operator[](const char* key) const { return at(key); }
    const Json& operator[](std::size_t index) const { return at(index); }

    double num_at(const std::string& key, double fallback = 0.0) const;
    double num_index(std::size_t index, double fallback = 0.0) const;
    std::string str_at(const std::string& key, const std::string& fallback = "") const;
    std::string str_index(std::size_t index, const std::string& fallback = "") const;
    bool has_number(const std::string& key) const;
    bool has_string(const std::string& key) const;

private:
    friend class JsonParser;

    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<Json> array_;
    std::map<std::string, Json> object_;
};

std::string json_escape(const std::string& text);
