// When the card for the next episode comes. A playlist does not tell where the credits start: the app remembers per series at which moment
// somebody went on by hand. The file has a number of each series, never a name or an address.
#pragma once
#include "core/json.hpp"
#include "core/trakt.hpp"
#include <algorithm>
#include <deque>
#include <string>

namespace ui4 {
class Moments {
public:
    static constexpr int ASK_AFTER = 3;                       // so many episodes went on by themselves: after that one, ask first
    void load(const std::string& text) { l.clear(); Json j; if (Json::parse(text, j)) for (auto& x : j.items) if (x.num("s") > 0) l.push_back({ x.str("k"), (int)x.num("s") }); }
    std::string save() const { std::string t = "["; for (auto& x : l) t += (t.size() > 1 ? "," : "") + ("{\"k\":" + Json::quote(x.first)) + ",\"s\":" + std::to_string(x.second) + "}"; return t + "]"; }
    /** How many seconds before the end. Short episodes: never more than an eighth of them, unless somebody showed otherwise. */
    double lead(const std::string& series, double dur) const { for (auto& x : l) if (x.first == id(series)) return x.second; return std::min(30.0, std::max(8.0, dur / 8)); }
    bool learned(const std::string& series) const { for (auto& x : l) if (x.first == id(series)) return true; return false; }
    void forget(const std::string& series) { auto k = id(series); l.erase(std::remove_if(l.begin(), l.end(), [&](auto& x) { return x.first == k; }), l.end()); }
    /** Near the end, where the credits run: going on there says something about the series. */
    static bool late(double left, double dur) { return dur > 0 && left <= std::min(300.0, dur / 4); }
    /** Somebody went on by hand, before the card was there. True: remembered. */
    bool learn(const std::string& series, double left, double dur) {
        if (!late(left, dur) || left <= lead(series, dur)) return false;
        forget(series); l.push_front({ id(series), (int)left + 3 }); if (l.size() > 200) l.pop_back(); return true;
    }
private:
    static std::string id(const std::string& series) { return base64url(sha256("next|" + series)).substr(0, 16); }
    std::deque<std::pair<std::string, int>> l;
};
}
