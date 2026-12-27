// The screens of Ultimate IPTV: main menu, Live TV with categories, movies and series, details.
#pragma once
#include "core/groups.hpp"
#include "core/history.hpp"
#include "core/library.hpp"
#include "ui/canvas.hpp"
#include <functional>

namespace ui4 {
enum class Key { Up, Down, Left, Right, Ok, Back, Categories, PageUp, PageDown, Settings };
struct Play { std::string id, title, url; double from = 0; bool live = false; std::string sub, logo, name, series; int year = 0, season = -1, number = 0; };
/** kind: a line with a value, a line that left and right change, a big button with a line of text below it, only information. */
struct Setting { std::string id, label, value; enum Kind { Line, Cycle, Button, Info } kind = Line; };
struct Section { std::string title, note; std::vector<Setting> rows; int icon = 0; std::string status, qr, qrText; };
/** A big message with a code or a QR picture, over the settings. */
struct Card { bool on = false; std::string title, text, code, qr, status; };

class App {
public:
    struct Services {
        std::function<std::shared_ptr<Image>(const std::string& url)> image;     // nullptr: not there (yet)
        std::function<void(const Play&)> play;
        std::function<bool(Series&)> episodes;                                   // fill s.episodes
        std::function<const TitleInfo*(bool series, int index, bool full)> details; // nullptr: not there yet
        std::function<std::shared_ptr<Image>(const std::string& url)> wide;      // a picture for the whole screen
        std::function<long long()> now;                                          // unix seconds, local time
    };
    /** Settings: OK (0), left (-1) or right (1) on a line; a choice from a list; the card was closed. */
    std::function<void(const std::string& id, int dir)> onSetting; std::function<void(const std::string& id, int index)> onChoice; std::function<void()> onCardClosed;
    void setSettings(std::vector<Section> s) { sections = std::move(s); }
    /** ticks: more than one answer; onChoice comes for every change, and with -1 at the end. */
    void choose(std::string id, std::string title, std::vector<std::string> names, int at, std::vector<bool> ticks = {}) { ticked = std::move(ticks); choiceFirst = 0; choiceId = std::move(id); choiceTitle = std::move(title); choices = std::move(names); choiceAt = std::max(0, at); }
    void setCard(Card c) { card = std::move(c); }
    void tick(int i, bool on) { if (i < (int)ticked.size()) ticked[i] = on; }
    bool isTicked(int i) const { return i < (int)ticked.size() && ticked[i]; }
    /** The licence has ended: nothing else works until the card goes away. */
    void setWall(Card c) { wall = std::move(c); } std::function<void()> onWallCheck; bool walled() const { return wall.on; }
    void setFilter(GroupFilter live, GroupFilter films); void setLicenseText(std::string a, std::string b) { licenseA = std::move(a); licenseB = std::move(b); }
    void setClock(bool on, int hours) { clockOn = on; clockHours = hours; }
    bool openChannel(const std::string& url, Play& out);                         // the last channel, when the app starts
    /** The pointer: what lies there gets the focus (true: something changed), or is pressed. */
    bool point(float x, float y); void click(float x, float y);
    Library& library() { return lib; }
    App(Services s) : svc(std::move(s)) {}
    void setLibrary(Library l);
    void setFilms(std::vector<Movie> movies, std::vector<Series> series);   // the channels stay as they are
    void setLanguage(const std::string& code);
    void key(Key k);
    void draw(Canvas& c);
    History history;
    bool zap(int step, Play& out);                                               // the next or previous channel of this category
    bool nextEpisode(Play& out);                                                 // after the one that was playing
    enum Screen { Menu, Live, Movies, Shows, Details, Options };
    Screen screen() const { return scr; }
    std::string focusedTitle() const;
    void setSetup(std::string address, std::string status) { setupAt = std::move(address); setupStatus = std::move(status); }   // no playlist yet
    void notice(std::string text) { note = std::move(text); }                    // small message; empty = gone
    bool wantsQuit() const { return quit; }
    void refresh();                                                              // after watching: "continue watching" again
private:
    enum HitKind { HNothing, HMenu, HRail, HCats, HGroup, HChan, HPick, HTile, HButton, HEpisode, HSection, HLine, HLess, HMore, HChoice, HBack };
    struct Hit { Rect r; HitKind kind; int a, b; }; std::vector<Hit> hits; void hit(Rect r, HitKind k, int a = 0, int b = 0) { hits.push_back({ r, k, a, b }); } const Hit* at(float x, float y) const;
    void drawQr(Canvas&, const std::string&, float x, float y, float size); void index();
    struct Tile { int movie = -1, series = -1; float progress = 0; };
    struct Row { std::string title; std::vector<Tile> tiles; int focus = 0, first = 0; };
    void open(Screen s);
    void buildRows(bool shows);
    void pickGroup(int g);
    void openDetails(Tile t, Screen from);
    void playCurrent(bool fromStart);
    Play livePlay() const; Play episodePlay(bool fromStart) const;
    void keyOptions(Key k); void drawOptions(Canvas&); void drawChoices(Canvas&); void drawCard(Canvas&); void openOptions();
    void drawScreen(Canvas&); void drawMenu(Canvas&); void drawLive(Canvas&); void drawRows(Canvas&); void drawDetails(Canvas&); void drawRail(Canvas&); void drawPicker(Canvas&);
    void background(Canvas&, const Tile* about = nullptr, bool page = false); std::vector<uint32_t> behind; std::string behindKey; void clock(Canvas&, float right);
    void poster(Canvas&, const Tile&, Rect, bool focused);
    std::string t(const char* key) const;
    const std::string& tileTitle(const Tile&) const;

    Services svc; Library lib; std::string lang = "en";
    Screen scr = Menu, back = Menu;
    int menuAt = 0; std::string setupAt, setupStatus, note; bool quit = false;
    std::vector<std::string> groups; std::vector<std::vector<int>> inGroup; int group = 0, chan = 0, chanRow = 0; bool onGroups = false, picking = false; int pick = 0;
    std::vector<Row> rows; int row = 0;
    std::vector<Section> sections; int section = 0, line = 0; bool onLines = false; Screen beforeOptions = Menu; std::string choiceId, choiceTitle; std::vector<std::string> choices; std::vector<bool> ticked; int choiceAt = 0, choiceFirst = 0, pickFirst = 0; Card card, wall; GroupFilter liveFilter, filmFilter; std::string licenseA, licenseB; bool clockOn = true; int clockHours = 0;
    Tile cur; int button = 0, episode = 0, epFirst = 0; bool onEpisodes = false;
};
}
