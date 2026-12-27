// The screens of Ultimate IPTV: main menu, Live TV with categories, movies and series, details.
#pragma once
#include "core/history.hpp"
#include "core/library.hpp"
#include "ui/canvas.hpp"
#include <functional>

namespace ui4 {
enum class Key { Up, Down, Left, Right, Ok, Back, Categories, PageUp, PageDown };
struct Play { std::string id, title, url; double from = 0; bool live = false; std::string sub, logo; };

class App {
public:
    struct Services {
        std::function<std::shared_ptr<Image>(const std::string& url)> image;     // nullptr: not there (yet)
        std::function<void(const Play&)> play;
        std::function<bool(Series&)> episodes;                                   // fill s.episodes
        std::function<long long()> now;                                          // unix seconds, local time
    };
    App(Services s) : svc(std::move(s)) {}
    void setLibrary(Library l);
    void setFilms(std::vector<Movie> movies, std::vector<Series> series);   // the channels stay as they are
    void setLanguage(const std::string& code);
    void key(Key k);
    void draw(Canvas& c);
    History history;
    bool zap(int step, Play& out);                                               // the next or previous channel of this category
    bool nextEpisode(Play& out);                                                 // after the one that was playing
    enum Screen { Menu, Live, Movies, Shows, Details };
    Screen screen() const { return scr; }
    std::string focusedTitle() const;
    void setSetup(std::string address, std::string status) { setupAt = std::move(address); setupStatus = std::move(status); }   // no playlist yet
    void notice(std::string text) { note = std::move(text); }                    // small message; empty = gone
    bool wantsQuit() const { return quit; }
    void refresh();                                                              // after watching: "continue watching" again
private:
    struct Tile { int movie = -1, series = -1; float progress = 0; };
    struct Row { std::string title; std::vector<Tile> tiles; int focus = 0, first = 0; };
    void open(Screen s);
    void buildRows(bool shows);
    void pickGroup(int g);
    void openDetails(Tile t, Screen from);
    void playCurrent(bool fromStart);
    Play livePlay() const; Play episodePlay(bool fromStart) const;
    void drawScreen(Canvas&); void drawMenu(Canvas&); void drawLive(Canvas&); void drawRows(Canvas&); void drawDetails(Canvas&); void drawRail(Canvas&); void drawPicker(Canvas&);
    void background(Canvas&); void clock(Canvas&, float right);
    void poster(Canvas&, const Tile&, Rect, bool focused);
    std::string t(const char* key) const;
    const std::string& tileTitle(const Tile&) const;

    Services svc; Library lib; std::string lang = "en";
    Screen scr = Menu, back = Menu;
    int menuAt = 0; std::string setupAt, setupStatus, note; bool quit = false;
    std::vector<std::string> groups; std::vector<std::vector<int>> inGroup; int group = 0, chan = 0, chanRow = 0; bool onGroups = false, picking = false; int pick = 0;
    std::vector<Row> rows; int row = 0;
    Tile cur; int button = 0, episode = 0, epFirst = 0; bool onEpisodes = false;
};
}
