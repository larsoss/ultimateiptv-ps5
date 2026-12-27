// Favourites, kept on this device and, with Trakt, the same on every device. Nothing is added that is not in the playlist.
#pragma once
#include "core/trakt.hpp"
#include <map>
#include <set>
namespace ui4 {
struct Favorite { enum Kind { Channel, Movie, Show } kind = Movie; std::string id, title; int year = 0; };
std::string saveFavorites(const std::vector<Favorite>& l);
std::vector<Favorite> loadFavorites(const std::string& json);
/** What was on both sides the last time: so it is clear whether something was added or taken away. */
struct FavoriteState {
    std::string user; std::set<std::string> known; std::map<std::string, long long> ids;                       // "movie123"; id here -> number at Trakt
    std::string save() const; void load(const std::string& json);
};
struct FavoriteChange { std::vector<std::string> remove; std::vector<Trakt::Liked> find; bool full = false; };
/** On the thread of Trakt. stored: there is a list here (an empty list after installing again must not empty Trakt). False: no answer. */
bool syncFavorites(Trakt& t, const std::vector<Favorite>& local, bool stored, FavoriteState& s, FavoriteChange& out);
}
