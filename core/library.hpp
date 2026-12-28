// The playlist of the user: live channels, movies and series, from an M3U list or an Xtream Codes account.
#pragma once
#include "core/epg.hpp"
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ui4 {
struct Channel { std::string name, group, logo, epgId, url; int archiveDays = 0; };
struct Movie { std::string id, title, group, poster, url; int year = 0; long long added = 0; };
struct EpisodeItem { std::string id, title, url; int season = 0, number = 0; std::string still; };
/** What the page of a movie or series shows. */
struct TitleInfo { std::string plot, genre, backdrop, rating, ratingFrom; int minutes = 0; struct Person { std::string name, role, photo, id; }; std::vector<Person> cast; bool full = false; };
struct Series { std::string id, title, group, poster; int year = 0; std::vector<EpisodeItem> episodes; bool loaded = true; long long added = 0; };

struct Library {
    std::vector<Channel> live;
    std::vector<Movie> movies;
    std::vector<Series> series;
    std::string epgUrl;
    std::vector<std::string> liveGroups() const;                        // in the order of the list
};

/** http: body of an address; ok=false when it did not answer. */
using HttpGet = std::function<std::string(const std::string& url, bool& ok)>;

Library parseM3u(std::string_view text);

class Xtream {
public:
    Xtream(std::string server, std::string user, std::string pass, HttpGet get);
    bool load(Library& out, std::string& error);                        // channels, movies, series (without episodes)
    bool loadLive(Library& out, std::string& error);
    void loadFilms(Library& out);
    bool loadGuide(const std::string& channelUrl, bool all, Programs& out);          // all: every day the provider has
    bool loadDetails(bool series, const std::string& id, TitleInfo& out);
    bool loadEpisodes(Series& s, std::string& error);
private:
    std::string api(const std::string& action) const;
    bool fetch(const std::string& action, struct Json& out, std::string& error);
    std::unordered_map<std::string, std::string> names(const char* action);
    std::string base, user, pass;
    HttpGet get;
};
/** A playlist link of an Xtream server (…/get.php?username=…&password=…): those servers answer much faster over their API. */
bool xtreamLink(const std::string& url, std::string& server, std::string& user, std::string& pass);
std::string urlEncode(std::string_view s);
std::string wideTmdb(std::string url);                                 // a TMDB picture in the size of the screen
}
