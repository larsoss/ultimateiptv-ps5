#include "core/favorites.hpp"
#include "core/text.hpp"
namespace ui4 {
std::string saveFavorites(const std::vector<Favorite>& l) { std::string o = "["; for (auto& f : l) o += (o.size() > 1 ? ",\n[" : "[") + std::to_string((int)f.kind) + "," + Json::quote(f.id) + "," + Json::quote(f.title) + "," + std::to_string(f.year) + "]"; return o + "]"; }
std::vector<Favorite> loadFavorites(const std::string& s) { std::vector<Favorite> l; Json j; if (Json::parse(s, j)) for (auto& x : j.items) if (x.items.size() == 4) l.push_back({ (Favorite::Kind)std::atoi(x.items[0].text.c_str()), x.items[1].text, x.items[2].text, std::atoi(x.items[3].text.c_str()) }); return l; }
std::string FavoriteState::save() const { std::string o = "{\"user\":" + Json::quote(user) + ",\"known\":["; bool f = true; for (auto& k : known) { o += (f ? "" : ",") + Json::quote(k); f = false; } o += "],\"ids\":{"; f = true; for (auto& i : ids) { o += (f ? "" : ",") + Json::quote(i.first) + ":" + std::to_string(i.second); f = false; } return o + "}}"; }
void FavoriteState::load(const std::string& s) { *this = {}; Json j; if (!Json::parse(s, j)) return; user = j.str("user"); for (auto& k : j["known"].items) known.insert(k.text); for (auto& i : j["ids"].fields) ids[i.first] = std::atoll(i.second.text.c_str()); }
bool syncFavorites(Trakt& t, const std::vector<Favorite>& local, bool stored, FavoriteState& s, FavoriteChange& out) {
    std::vector<Trakt::Liked> there; if (!t.favorites(there)) return false;
    if (s.user != t.user()) { s.user = t.user(); s.known.clear(); }
    if (!stored) s.known.clear();
    auto key = [](bool movie, long long n) { return (movie ? "movie" : "show") + std::to_string(n); };
    std::map<std::string, const Trakt::Liked*> remote; for (auto& r : there) remote[key(r.movie, r.id)] = &r;
    std::set<std::string> here, known; std::vector<Trakt::Liked> add, drop;
    for (auto& f : local) {
        if (f.kind == Favorite::Channel) continue;
        bool movie = f.kind == Favorite::Movie; long long n = 0; Title c = cleanTitle(f.title, f.year); if (!movie) c.season = 1;
        if (auto i = s.ids.find(f.id); i != s.ids.end()) n = i->second;
        else { for (auto& r : there) if (r.movie == movie && titleKey(r.title) == titleKey(c.name) && (!c.year || !r.year || std::abs(c.year - r.year) <= 1)) n = r.id; if (!n) n = t.number(c); if (n) s.ids[f.id] = n; }
        if (!n) continue;                                                                    // Trakt does not know it: stays only here
        std::string k = key(movie, n);
        if (remote.count(k)) { here.insert(k); continue; }
        if (s.known.count(k)) { out.remove.push_back(f.id); continue; }                      // taken away on another device
        if (here.insert(k).second) add.push_back({ movie, n, "", 0 });
    }
    for (auto& r : there) { std::string k = key(r.movie, r.id); if (here.count(k)) known.insert(k); else if (s.known.count(k)) drop.push_back(r); else out.find.push_back(r); }
    if (!add.empty()) { int st = t.like(true, add); if (st == 420 || st == 499) out.full = true; else if (st >= 200 && st < 300) for (auto& a : add) known.insert(key(a.movie, a.id)); }
    if (!drop.empty()) { int st = t.like(false, drop); if (st < 200 || st >= 300) for (auto& d : drop) known.insert(key(d.movie, d.id)); }                  // again next time
    s.known = known; return true;
}
}
