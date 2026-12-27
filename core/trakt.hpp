// Trakt: signing in with a code, telling what is being watched, and reading what was watched elsewhere. No secret needed (PKCE).
#pragma once
#include "core/http.hpp"
#include "core/json.hpp"
#include "core/library.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ui4 {
using Fetch = std::function<HttpAnswer(const Request&)>;

/** What Trakt needs to know about a title. season < 0: a movie. */
struct Title { std::string name; int year = 0, season = -1, episode = 0; };
/** "[ALL] The Fix (2026) 4K" -> "The Fix", 2026: without the marks providers add. */
Title cleanTitle(const std::string& name, int year = 0);
std::string sha256(const std::string& s);                       // 32 bytes
std::string base64url(const std::string& bytes);
long long isoTime(const std::string& s);                        // "2026-12-27T13:00:00.000Z" -> unix seconds, 0 when unreadable

class Trakt {
public:
    Trakt(std::string clientId, Fetch f, std::function<long long()> now) : id(std::move(clientId)), fetch(std::move(f)), now(std::move(now)) {}
    bool load(const std::string& json);
    std::string save() const;
    bool linked() const { return !access.empty(); }
    const std::string& user() const { return name; }

    struct Login { std::string code, url, device, verifier; int every = 5; long long until = 0; };
    bool begin(Login& l, std::string& error);
    enum Poll { Wait, Linked, Expired, Denied, Retry };
    Poll poll(const Login& l);
    void unlink();

    enum Action { Start, Pause, Stop };
    bool scrobble(Action a, const Title& t, double percent);
    struct Watched {
        std::map<std::string, long long> movies;                                        // titleKey|year -> when
        struct Show { std::string title; int year = 0; long long at = 0, id = 0; std::set<std::pair<int, int>> episodes; };
        std::vector<Show> shows;                                                        // newest first
        struct Half { Title title; double percent = 0; int minutes = 0; long long at = 0; };
        std::vector<Half> half;                                                         // paused somewhere else
    };
    /** Description in the language of the app, main cast with photos, the IMDb rating. No sign-in needed. pictures: only what the header needs. */
    bool details(const Title& t, const std::string& lang, TitleInfo& d, bool pictures);
    struct Liked { bool movie; long long id; std::string title; int year; };
    bool favorites(std::vector<Liked>& out);
    int like(bool on, const std::vector<Liked>& l);                                     // HTTP status; 420: the list is full
    long long number(const Title& t) { return find(t); }
    struct Role { bool movie; std::string title; int year; };
    std::vector<Role> roles(const std::string& person);                                 // where somebody plays in
    struct Review { std::string who, text; int rating = 0, likes = 0; bool spoiler = false; };
    std::vector<Review> reviews(const Title& t);
    bool watched(Watched& out, int showsWithEpisodes = 25);
private:
    HttpAnswer call(const std::string& method, const std::string& url, const std::string& body, bool auth);
    bool fresh();
    long long find(const Title& t);
    void keep(const Json& j);
    std::string id, access, refresh, name; long long expires = 0; std::map<std::string, long long> known; Fetch fetch; std::function<long long()> now;
};
}
