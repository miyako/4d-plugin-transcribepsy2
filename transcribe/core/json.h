// Minimal JSON value, parser and writer (UTF-8). Enough for option and result objects.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <locale>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace transcribe {

struct Json {
    enum Type { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> a;
    std::map<std::string, Json> o;

    Json() = default;
    Json(bool v) : type(Bool), b(v) {}
    Json(int v) : type(Number), n(v) {}
    Json(long long v) : type(Number), n(static_cast<double>(v)) {}
    Json(unsigned long long v) : type(Number), n(static_cast<double>(v)) {}
    Json(double v) : type(Number), n(v) {}
    Json(const char * v) : type(String), s(v) {}
    Json(const std::string & v) : type(String), s(v) {}
    static Json array() { Json j; j.type = Array; return j; }
    static Json object() { Json j; j.type = Object; return j; }

    Json & operator[](const std::string & key) { type = Object; return o[key]; }
    void push(Json v) { type = Array; a.push_back(std::move(v)); }
    const Json * find(const std::string & key) const {
        auto it = o.find(key);
        return it == o.end() ? nullptr : &it->second;
    }

    static void quote(const std::string & in, std::string & out) {
        out += '"';
        for (unsigned char c : in) {
            if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof(buf), "\\u%04x", c); out += buf; }
            else out += static_cast<char>(c);
        }
        out += '"';
    }

    void write(std::string & out) const {
        switch (type) {
            case Null: out += "null"; break;
            case Bool: out += b ? "true" : "false"; break;
            case Number: {
                if (!std::isfinite(n)) { out += "0"; break; }
                std::ostringstream ss;
                ss.imbue(std::locale::classic());
                ss.precision(15);
                ss << n;
                out += ss.str();
                break;
            }
            case String: quote(s, out); break;
            case Array: {
                out += '[';
                bool first = true;
                for (const auto & v : a) { if (!first) out += ','; first = false; v.write(out); }
                out += ']';
                break;
            }
            case Object: {
                out += '{';
                bool first = true;
                for (const auto & kv : o) {
                    if (!first) out += ',';
                    first = false;
                    quote(kv.first, out);
                    out += ':';
                    kv.second.write(out);
                }
                out += '}';
                break;
            }
        }
    }
    std::string dump() const { std::string out; write(out); return out; }

    // Returns false on malformed input.
    static bool parse(const std::string & text, Json & out) {
        size_t i = 0;
        if (!parse_value(text, i, out, 0)) return false;
        skip(text, i);
        return i == text.size();
    }

private:
    static void skip(const std::string & t, size_t & i) {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\r' || t[i] == '\n')) ++i;
    }
    static void utf8(unsigned cp, std::string & out) {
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
    static bool hex4(const std::string & t, size_t & i, unsigned & v) {
        if (i + 4 > t.size()) return false;
        v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = t[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0';
            else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
            else return false;
        }
        return true;
    }
    static bool parse_string(const std::string & t, size_t & i, std::string & out) {
        if (i >= t.size() || t[i] != '"') return false;
        ++i;
        while (i < t.size()) {
            char c = t[i++];
            if (c == '"') return true;
            if (c != '\\') { out += c; continue; }
            if (i >= t.size()) return false;
            char e = t[i++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    unsigned cp = 0;
                    if (!hex4(t, i, cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && i + 2 <= t.size() && t[i] == '\\' && t[i + 1] == 'u') {
                        i += 2;
                        unsigned lo = 0;
                        if (!hex4(t, i, lo)) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(cp, out);
                    break;
                }
                default: out += e;
            }
        }
        return false;
    }
    static bool parse_value(const std::string & t, size_t & i, Json & out, int depth) {
        if (depth > 32) return false;
        skip(t, i);
        if (i >= t.size()) return false;
        const char c = t[i];
        if (c == '{') {
            ++i;
            out = object();
            skip(t, i);
            if (i < t.size() && t[i] == '}') { ++i; return true; }
            while (true) {
                skip(t, i);
                std::string key;
                if (!parse_string(t, i, key)) return false;
                skip(t, i);
                if (i >= t.size() || t[i++] != ':') return false;
                Json v;
                if (!parse_value(t, i, v, depth + 1)) return false;
                out.o[key] = std::move(v);
                skip(t, i);
                if (i >= t.size()) return false;
                if (t[i] == ',') { ++i; continue; }
                return t[i++] == '}';
            }
        }
        if (c == '[') {
            ++i;
            out = array();
            skip(t, i);
            if (i < t.size() && t[i] == ']') { ++i; return true; }
            while (true) {
                Json v;
                if (!parse_value(t, i, v, depth + 1)) return false;
                out.a.push_back(std::move(v));
                skip(t, i);
                if (i >= t.size()) return false;
                if (t[i] == ',') { ++i; continue; }
                return t[i++] == ']';
            }
        }
        if (c == '"') { out = Json(""); return parse_string(t, i, out.s); }
        if (t.compare(i, 4, "true") == 0) { i += 4; out = Json(true); return true; }
        if (t.compare(i, 5, "false") == 0) { i += 5; out = Json(false); return true; }
        if (t.compare(i, 4, "null") == 0) { i += 4; out = Json(); return true; }
        const size_t start = i;
        while (i < t.size() && std::string("+-.0123456789eE").find(t[i]) != std::string::npos) ++i;
        if (i == start) return false;
        std::istringstream ss(t.substr(start, i - start));
        ss.imbue(std::locale::classic());
        double v = 0;
        if (!(ss >> v)) return false;
        out = Json(v);
        return true;
    }
};

}  // namespace transcribe
