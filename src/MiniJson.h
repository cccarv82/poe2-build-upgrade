#pragma once
// ============================================================================
// MiniJson.h — a small read-only JSON parser (objects, arrays, strings,
// numbers, booleans, null). Enough for the host's mod catalog and our own
// settings file; not a general-purpose library.
// ============================================================================

#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace bu::json {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;

    bool IsObject() const { return type == Type::Object; }
    bool IsArray() const { return type == Type::Array; }
    bool IsString() const { return type == Type::String; }
    bool IsNumber() const { return type == Type::Number; }

    const Value* Find(std::string_view key) const {
        if (type != Type::Object) return nullptr;
        for (const auto& kv : obj)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    double NumOr(std::string_view key, double def) const {
        const Value* v = Find(key);
        return (v && v->type == Type::Number) ? v->num : def;
    }
    bool BoolOr(std::string_view key, bool def) const {
        const Value* v = Find(key);
        return (v && v->type == Type::Bool) ? v->b : def;
    }
    std::string StrOr(std::string_view key, const std::string& def) const {
        const Value* v = Find(key);
        return (v && v->type == Type::String) ? v->str : def;
    }
};

class Parser {
public:
    explicit Parser(std::string_view text) : m_s(text) {}

    bool Parse(Value& out) {
        SkipWs();
        // Tolerate a UTF-8 byte order mark.
        if (m_s.size() - m_p >= 3 && (unsigned char)m_s[m_p] == 0xEF &&
            (unsigned char)m_s[m_p + 1] == 0xBB && (unsigned char)m_s[m_p + 2] == 0xBF)
            m_p += 3;
        if (!ParseValue(out, 0)) return false;
        SkipWs();
        return true;
    }

private:
    std::string_view m_s;
    size_t m_p = 0;

    void SkipWs() {
        while (m_p < m_s.size() && (m_s[m_p] == ' ' || m_s[m_p] == '\t' || m_s[m_p] == '\n' || m_s[m_p] == '\r'))
            ++m_p;
    }

    bool ParseValue(Value& v, int depth) {
        if (depth > 64) return false;
        SkipWs();
        if (m_p >= m_s.size()) return false;
        char c = m_s[m_p];
        if (c == '{') return ParseObject(v, depth);
        if (c == '[') return ParseArray(v, depth);
        if (c == '"') { v.type = Value::Type::String; return ParseString(v.str); }
        if (c == 't' && m_s.substr(m_p, 4) == "true")  { v.type = Value::Type::Bool; v.b = true;  m_p += 4; return true; }
        if (c == 'f' && m_s.substr(m_p, 5) == "false") { v.type = Value::Type::Bool; v.b = false; m_p += 5; return true; }
        if (c == 'n' && m_s.substr(m_p, 4) == "null")  { v.type = Value::Type::Null; m_p += 4; return true; }
        return ParseNumber(v);
    }

    bool ParseNumber(Value& v) {
        size_t start = m_p;
        while (m_p < m_s.size()) {
            char c = m_s[m_p];
            if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') ++m_p;
            else break;
        }
        if (m_p == start) return false;
        std::string tmp(m_s.substr(start, m_p - start));
        char* end = nullptr;
        v.type = Value::Type::Number;
        v.num = std::strtod(tmp.c_str(), &end);
        return end && *end == '\0';
    }

    static void AppendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    bool ParseHex4(unsigned& cp) {
        if (m_p + 4 > m_s.size()) return false;
        cp = 0;
        for (int i = 0; i < 4; ++i) {
            char c = m_s[m_p++];
            cp <<= 4;
            if (c >= '0' && c <= '9') cp |= c - '0';
            else if (c >= 'a' && c <= 'f') cp |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') cp |= c - 'A' + 10;
            else return false;
        }
        return true;
    }

    bool ParseString(std::string& out) {
        ++m_p;  // opening quote
        out.clear();
        while (m_p < m_s.size()) {
            char c = m_s[m_p++];
            if (c == '"') return true;
            if (c != '\\') { out += c; continue; }
            if (m_p >= m_s.size()) return false;
            char e = m_s[m_p++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp = 0;
                    if (!ParseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF && m_p + 6 <= m_s.size() && m_s[m_p] == '\\' && m_s[m_p + 1] == 'u') {
                        m_p += 2;
                        unsigned lo = 0;
                        if (!ParseHex4(lo)) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    bool ParseArray(Value& v, int depth) {
        v.type = Value::Type::Array;
        ++m_p;
        SkipWs();
        if (m_p < m_s.size() && m_s[m_p] == ']') { ++m_p; return true; }
        while (true) {
            v.arr.emplace_back();
            if (!ParseValue(v.arr.back(), depth + 1)) return false;
            SkipWs();
            if (m_p >= m_s.size()) return false;
            if (m_s[m_p] == ',') { ++m_p; continue; }
            if (m_s[m_p] == ']') { ++m_p; return true; }
            return false;
        }
    }

    bool ParseObject(Value& v, int depth) {
        v.type = Value::Type::Object;
        ++m_p;
        SkipWs();
        if (m_p < m_s.size() && m_s[m_p] == '}') { ++m_p; return true; }
        while (true) {
            SkipWs();
            if (m_p >= m_s.size() || m_s[m_p] != '"') return false;
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (m_p >= m_s.size() || m_s[m_p] != ':') return false;
            ++m_p;
            v.obj.emplace_back(std::move(key), Value{});
            if (!ParseValue(v.obj.back().second, depth + 1)) return false;
            SkipWs();
            if (m_p >= m_s.size()) return false;
            if (m_s[m_p] == ',') { ++m_p; continue; }
            if (m_s[m_p] == '}') { ++m_p; return true; }
            return false;
        }
    }
};

inline bool Parse(std::string_view text, Value& out) {
    Parser p(text);
    return p.Parse(out);
}

// Escape a string for writing into a JSON file.
inline std::string Escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); out += b; }
                else out += c;
        }
    }
    return out;
}

}  // namespace bu::json
