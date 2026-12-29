// Ultimate IPTV for PlayStation 5
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <string>
#include "json.hpp"

namespace ui4 {
/** How long is watched on a day, and is Trakt linked: only as a total on the website, never with this console, never what is watched.
 *  Every step is told once a day. 0: used with a playlist; 1 to 4: watched for 1, 10, 60, 180 minutes; 5: Trakt linked during the day. */
struct Usage {
    std::string day; double seconds = 0; int sent = 0; bool trakt = false;                              // trakt: linked at step 0, for the whole day
    void load(const std::string& s) { Json j; if (!Json::parse(s, j)) return; day = j.str("day"); seconds = (double)j.num("seconds"); sent = (int)j.num("sent"); trakt = j.num("trakt"); }
    std::string save() const { return "{\"day\":" + Json::quote(day) + ",\"seconds\":" + std::to_string((long long)seconds) + ",\"sent\":" + std::to_string(sent) + ",\"trakt\":" + (trakt ? "1" : "0") + "}"; }
    void add(const std::string& today, double s, bool linked) { if (day != today) { *this = {}; day = today; } if (s > 0) seconds += std::min(s, 15.0); if (!(sent & 1)) trakt = linked; }
    /** What to tell now; -1: nothing. */
    int step(bool linked) const {
        static constexpr int MINUTES[5] = { 0, 1, 10, 60, 180 };
        for (int i = 0; i < 5; i++) if (!(sent >> i & 1) && seconds >= MINUTES[i] * 60) return i;
        return linked && !trakt && !(sent >> 5 & 1) ? 5 : -1;
    }
    void told(int step) { sent |= 1 << step; }
};
}
