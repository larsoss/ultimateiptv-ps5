// Small JSON reader for provider answers. Numbers keep their text: ids and tmdb numbers come as either.
#pragma once
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ui4 {
struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    std::string text;                                   // String / Number / "true"
    std::vector<Json> items;                            // Array
    std::vector<std::pair<std::string, Json>> fields;   // Object

    static bool parse(std::string_view src, Json& out); // false: not valid JSON
    const Json& operator[](std::string_view key) const; // missing: Null
    std::string str(std::string_view key, std::string fallback = "") const;
    long long num(std::string_view key, long long fallback = 0) const;
    std::string dump() const;                           // for our own small files
    static std::string quote(std::string_view s);
};
}
