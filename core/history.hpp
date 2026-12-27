// What was watched on this device: positions, and which series still have something to watch.
#pragma once
#include "core/library.hpp"
#include <algorithm>
#include <ctime>
#include <map>

namespace ui4 {
class History {
public:
    struct Mark { double pos = 0, dur = 0; long long at = 0; bool seen = false; };
    void setPosition(const std::string& id, double posSec, double durSec, long long now);
    double resumeAt(const std::string& id) const;               // seconds; 0 = from the start
    double progress(const std::string& id) const;               // 0..1
    bool seen(const std::string& id) const;
    /** Episode to continue with, or -1: nothing started, or everything after the last watched one is seen. A new season in the
        playlist gives the series an answer again. Specials (season 0) do not count. */
    int nextEpisode(const Series& s) const;
    long long lastWatched(const Series& s) const;
    /** Series the user watches: also after a restart, when their episodes are not loaded yet. */
    void follow(const std::string& series, long long now) { auto& m = marks["show:" + series]; m.at = std::max(m.at, now); }
    std::vector<std::string> followed() const;                  // newest first
    void setSeen(const std::string& id, long long at);          // seen somewhere else; never overwrites something newer
    void setElsewhere(const std::string& id, double pos, double dur, long long at);
    bool knows(const std::string& id) const { return marks.count(id); }
    void forget(const std::string& id) { marks.erase(id); }
    void stopAt(const std::string& id) { auto i = marks.find(id); if (i != marks.end() && !i->second.seen) marks.erase(i); }
    /** Out of "continue watching", until something of it is watched again. */
    void dismiss(const std::string& series) { marks["gone:" + series] = { 0, 0, (long long)std::time(nullptr), false }; }
    bool dismissed(const Series& s) const { auto i = marks.find("gone:" + s.id); return i != marks.end() && i->second.at >= lastWatched(s); }
    std::string save() const;
    bool load(std::string_view json);
private:
    std::map<std::string, Mark> marks;
};
}
