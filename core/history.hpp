// What was watched on this device: positions, and which series still have something to watch.
#pragma once
#include "core/library.hpp"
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
    std::string save() const;
    bool load(std::string_view json);
private:
    std::map<std::string, Mark> marks;
};
}
