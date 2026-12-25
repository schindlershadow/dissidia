// watch_json.h: a small JSON reader for the spectator server's answers (watch.cpp). Host code only: tests/test_watch_stream.cpp.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace watch {

struct Json {
    enum Kind : uint8_t { Null, Bool, Num, Str, Arr, Obj } kind = Null;
    double num = 0;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    const Json& operator[](const char* k) const { for (const auto& e : obj) if (e.first == k) return e.second; return none(); }
    const Json& operator[](size_t i) const { return i < arr.size() ? arr[i] : none(); }
    size_t size() const { return arr.size(); }
    int i(int def = 0) const { return kind == Num && num > -2e9 && num < 2e9 ? static_cast<int>(num) : def; }
    double d(double def = 0) const { return kind == Num ? num : def; }
    // text of a string or number (ids are numbers for stored matches and strings for live ones)
    std::string s() const { if (kind == Str) return str; if (kind == Num) return std::to_string(static_cast<long long>(num)); return {}; }

    static bool parse(const std::string& t, Json& out) { const char* p = t.c_str(); const char* e = p + t.size(); out = Json{}; if (!value(p, e, out, 0)) return false; ws(p, e); return p == e; }

private:
    static const Json& none() { static const Json n; return n; }
    static void ws(const char*& p, const char* e) { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
    static bool lit(const char*& p, const char* e, const char* w) { const size_t n = std::strlen(w); if (size_t(e - p) < n || std::memcmp(p, w, n)) return false; p += n; return true; }
    static void utf8(std::string& o, uint32_t c) {
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
        else { o += char(0xF0 | c >> 18); o += char(0x80 | (c >> 12 & 63)); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
    }
    static bool hex4(const char*& p, const char* e, uint32_t& v) {
        if (e - p < 4) return false;
        v = 0;
        for (int k = 0; k < 4; k++) { const char c = *p++; v <<= 4; if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else return false; }
        return true;
    }
    static bool string(const char*& p, const char* e, std::string& o) {
        if (p >= e || *p != '"') return false;
        for (p++; p < e && *p != '"';) {
            if (*p != '\\') { o += *p++; continue; }
            if (++p >= e) return false;
            const char c = *p++;
            switch (c) {
            case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': o += '\r'; break; case 'b': o += '\b'; break; case 'f': o += '\f'; break;
            case 'u': { uint32_t v, lo; if (!hex4(p, e, v)) return false; if (v >= 0xD800 && v < 0xDC00) { if (!lit(p, e, "\\u") || !hex4(p, e, lo) || lo < 0xDC00 || lo > 0xDFFF) return false; v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00); } utf8(o, v); break; }
            default: o += c;
            }
        }
        if (p >= e) return false;
        p++; return true;
    }
    static bool value(const char*& p, const char* e, Json& o, int depth) {
        ws(p, e);
        if (p >= e || depth > 32) return false;
        if (*p == '{') {
            o.kind = Obj; p++; ws(p, e);
            if (p < e && *p == '}') { p++; return true; }
            for (;;) { ws(p, e); std::string k; if (!string(p, e, k)) return false; ws(p, e); if (p >= e || *p++ != ':') return false; o.obj.emplace_back(std::move(k), Json{}); if (!value(p, e, o.obj.back().second, depth + 1)) return false; ws(p, e); if (p >= e) return false; const char c = *p++; if (c == '}') return true; if (c != ',') return false; }
        }
        if (*p == '[') {
            o.kind = Arr; p++; ws(p, e);
            if (p < e && *p == ']') { p++; return true; }
            for (;;) { o.arr.emplace_back(); if (!value(p, e, o.arr.back(), depth + 1)) return false; ws(p, e); if (p >= e) return false; const char c = *p++; if (c == ']') return true; if (c != ',') return false; }
        }
        if (*p == '"') { o.kind = Str; return string(p, e, o.str); }
        if (lit(p, e, "true")) { o.kind = Bool; o.num = 1; return true; }
        if (lit(p, e, "false")) { o.kind = Bool; return true; }
        if (lit(p, e, "null")) return true;
        char* end = nullptr; o.num = std::strtod(p, &end);   // (the text is a C string: strtod stops at its end)
        if (end == p) return false;
        o.kind = Num; p = end; return true;
    }
};

}  // namespace watch
