#include "core/history.hpp"
#include "core/json.hpp"
#include <algorithm>
#include <cstdlib>

namespace ui4 {
void History::setPosition(const std::string& id, double pos, double dur, long long now) {
    bool done = dur > 0 && (pos >= dur * 0.95 || dur - pos < 90);
    auto it = marks.find(id);
    if (!done && pos < 30 && it == marks.end()) return;                         // only just started
    bool again = it != marks.end() && it->second.seen && pos < 30;              // opened once more: still seen
    marks[id] = { done ? 0 : pos, dur, now, done || again };
}
double History::resumeAt(const std::string& id) const { auto i = marks.find(id); return i != marks.end() && i->second.pos >= 30 ? i->second.pos : 0; }
bool History::seen(const std::string& id) const { auto i = marks.find(id); return i != marks.end() && i->second.seen; }
double History::progress(const std::string& id) const {
    auto i = marks.find(id);
    if (i == marks.end()) return 0;
    if (i->second.seen && i->second.pos <= 0) return 1;
    return i->second.dur > 0 ? std::min(1.0, i->second.pos / i->second.dur) : 0;
}
int History::nextEpisode(const Series& s) const {
    int last = -1; long long at = -1; int newest = -1;
    for (int i = 0; i < (int)s.episodes.size(); i++) {
        auto m = marks.find(s.episodes[i].id);
        if (m == marks.end()) continue;
        if (m->second.at >= at) { at = m->second.at; newest = i; }
        if (m->second.seen && s.episodes[i].season != 0) last = i;
    }
    if (newest < 0) return -1;
    if (resumeAt(s.episodes[newest].id) > 0) return newest;
    for (int i = last + 1; i < (int)s.episodes.size(); i++) if (s.episodes[i].season != 0 && !seen(s.episodes[i].id)) return i;
    return -1;
}
long long History::lastWatched(const Series& s) const {
    long long at = 0;
    for (auto& e : s.episodes) { auto m = marks.find(e.id); if (m != marks.end()) at = std::max(at, m->second.at); }
    return at;
}
std::vector<std::string> History::followed() const {
    std::vector<std::pair<long long, std::string>> l; for (auto i = marks.lower_bound("show:"); i != marks.end() && i->first.rfind("show:", 0) == 0; ++i) l.push_back({ i->second.at, i->first.substr(5) });
    std::sort(l.rbegin(), l.rend()); std::vector<std::string> r; for (auto& x : l) r.push_back(x.second); return r;
}
void History::setSeen(const std::string& id, long long at) { auto i = marks.find(id); if (i == marks.end() || (!i->second.seen && i->second.at < at)) marks[id] = { 0, 0, at, true }; }
void History::setElsewhere(const std::string& id, double pos, double dur, long long at) { auto i = marks.find(id); if (dur > 0 && pos >= 30 && (i == marks.end() || i->second.at < at)) marks[id] = { pos, dur, at, false }; }
std::string History::save() const {
    std::string o = "{";
    for (auto& [id, m] : marks) {
        if (o.size() > 1) o += ",\n";
        o += Json::quote(id) + ":[" + std::to_string((long long)m.pos) + "," + std::to_string((long long)m.dur) + "," + std::to_string(m.at) + "," + (m.seen ? "1" : "0") + "]";
    }
    return o + "}";
}
bool History::load(std::string_view t) {
    Json j;
    if (!Json::parse(t, j) || j.type != Json::Object) return false;
    marks.clear();
    for (auto& [id, v] : j.fields) if (v.items.size() == 4)
        marks[id] = { std::atof(v.items[0].text.c_str()), std::atof(v.items[1].text.c_str()), std::atoll(v.items[2].text.c_str()), v.items[3].text == "1" };
    return true;
}
}
