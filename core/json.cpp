#include "core/json.hpp"
#include <cstdlib>

namespace ui4 {
namespace {
struct Reader {
    std::string_view s; size_t i = 0;
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) i++; }
    static void utf8(std::string& o, uint32_t c) {
        if (c < 0x80) o += (char)c;
        else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
        else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    }
    bool hex(uint32_t& v) {
        if (i + 4 > s.size()) return false;
        v = 0;
        for (int k = 0; k < 4; k++) {
            char c = s[i++];
            int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
            if (d < 0) return false;
            v = v << 4 | (uint32_t)d;
        }
        return true;
    }
    bool string(std::string& o) {
        if (i >= s.size() || s[i] != '"') return false;
        for (i++; i < s.size();) {
            char c = s[i++];
            if (c == '"') return true;
            if (c != '\\') { o += c; continue; }
            if (i >= s.size()) return false;
            switch (c = s[i++]) {
                case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': o += '\r'; break;
                case 'b': o += '\b'; break; case 'f': o += '\f'; break;
                case 'u': {
                    uint32_t v, lo;
                    if (!hex(v)) return false;
                    if (v >= 0xD800 && v < 0xDC00 && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        i += 2;
                        if (!hex(lo)) return false;
                        v = lo >= 0xDC00 && lo < 0xE000 ? 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00) : 0xFFFD;
                    } else if (v >= 0xD800 && v < 0xE000) v = 0xFFFD;
                    utf8(o, v); break;
                }
                default: o += c;
            }
        }
        return false;
    }
    bool value(Json& o, int depth) {
        if (depth > 64) return false;
        ws();
        if (i >= s.size()) return false;
        char c = s[i];
        if (c == '"') { o.type = Json::String; return string(o.text); }
        if (c == '[' || c == '{') {
            bool obj = c == '{'; char end = obj ? '}' : ']';
            o.type = obj ? Json::Object : Json::Array;
            i++; ws();
            if (i < s.size() && s[i] == end) { i++; return true; }
            while (true) {
                Json v; std::string k;
                if (obj) { ws(); if (!string(k)) return false; ws(); if (i >= s.size() || s[i++] != ':') return false; }
                if (!value(v, depth + 1)) return false;
                if (obj) o.fields.emplace_back(std::move(k), std::move(v)); else o.items.push_back(std::move(v));
                ws();
                if (i >= s.size()) return false;
                if (s[i] == ',') { i++; continue; }
                if (s[i++] != end) return false;
                return true;
            }
        }
        size_t b = i;
        while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'z') || s[i] == '-' || s[i] == '+' || s[i] == '.' || s[i] == 'E')) i++;
        o.text = std::string(s.substr(b, i - b));
        if (o.text == "null") { o.text.clear(); return true; }
        if (o.text == "true" || o.text == "false") { o.type = Json::Bool; return true; }
        o.type = Json::Number;
        return !o.text.empty() && (o.text[0] == '-' || (o.text[0] >= '0' && o.text[0] <= '9'));
    }
};
const Json none;
}
bool Json::parse(std::string_view src, Json& out) {
    Reader r{ src };
    out = Json();
    if (src.substr(0, 3) == "\xEF\xBB\xBF") r.i = 3;
    if (!r.value(out, 0)) return false;
    r.ws();
    return r.i == src.size();
}
const Json& Json::operator[](std::string_view k) const {
    for (auto& f : fields) if (f.first == k) return f.second;
    return none;
}
std::string Json::str(std::string_view k, std::string fb) const {
    const Json& v = (*this)[k];
    return v.type == String || v.type == Number ? v.text : fb;
}
long long Json::num(std::string_view k, long long fb) const {
    std::string t = str(k);
    char* e = nullptr;
    long long v = std::strtoll(t.c_str(), &e, 10);
    return e == t.c_str() ? fb : v;
}
std::string Json::quote(std::string_view s) {
    static const char* H = "0123456789abcdef";
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 32) { o += "\\u00"; o += H[c >> 4]; o += H[c & 15]; }
        else o += (char)c;
    }
    return o + '"';
}
std::string Json::dump() const {
    std::string o;
    switch (type) {
        case Null: return "null";
        case Bool: case Number: return text;
        case String: return quote(text);
        case Array: o = "["; for (auto& x : items) { if (o.size() > 1) o += ','; o += x.dump(); } return o + ']';
        case Object: o = "{"; for (auto& f : fields) { if (o.size() > 1) o += ','; o += quote(f.first) + ':' + f.second.dump(); } return o + '}';
    }
    return o;
}
}
