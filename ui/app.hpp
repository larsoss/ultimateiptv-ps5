// The screens of Ultimate IPTV: main menu, Live TV with categories, movies and series, details.
#pragma once
#include "core/favorites.hpp"
#include "core/groups.hpp"
#include "core/history.hpp"
#include "core/library.hpp"
#include "ui/canvas.hpp"
#include <functional>
#include <set>

namespace ui4 {
enum class Key { Up, Down, Left, Right, Ok, Back, Categories, PageUp, PageDown, Settings, Favorite };
struct Play { std::string id, title, url; double from = 0; bool live = false; std::string sub, logo, name, series; int year = 0, season = -1, number = 0; std::string archive; Program program; };      // archive: the channel, when watching back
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
        std::function<const Programs*(int channel, bool all)> guide;             // nullptr: not there yet
        std::function<long long()> now;                                          // unix seconds, local time
        std::function<long long()> unixTime;                                     // the real ones
    };
    /** Settings: OK (0), left (-1) or right (1) on a line; a choice from a list; the card was closed. */
    std::function<void(const std::string& id, int dir)> onSetting; std::function<void(const std::string& id, int index)> onChoice; std::function<void()> onCardClosed;
    std::function<void()> onFavorites; std::function<void(const std::string& id, const std::string& name)> onPerson; std::function<void(bool series, int index)> onReviews; std::function<void(const std::string& id, const std::string& pin)> onPin; std::function<void(const std::string& title)> onForget;
    std::vector<Favorite> favorites; void favoritesChanged();                   // after changing the list from outside
    bool isFavorite(const std::string& id) const { return liked.count(id); }
    void showPerson(const std::string& name, const std::vector<int>& movies, const std::vector<int>& series);
    struct Review { std::string who, text; int rating = 0, likes = 0; }; void setReviews(std::vector<Review> r) { reviews = std::move(r); reviewsBusy = false; }
    void askPin(std::string id, std::string title) { pinId = std::move(id); pinTitle = std::move(title); pin.clear(); pinAt = 0; pinOpen = true; }
    void pointerGone() { if (railMouse) onRail = railMouse = false; }            // back to the buttons: the bar on the left does not keep hold
    void search(const std::string& text); void type(const std::string& text);
    bool playing(const std::string& url, Program& now, Program& next) const;    // what is on this channel
    void setSettings(std::vector<Section> s) { sections = std::move(s); }
    /** ticks: more than one answer; onChoice comes for every change, and with -1 at the end. */
    void choose(std::string id, std::string title, std::vector<std::string> names, int at, std::vector<bool> ticks = {}) { ticked = std::move(ticks); choiceFirst = 0; choiceId = std::move(id); choiceTitle = std::move(title); choices = std::move(names); choiceAt = std::max(0, at); }
    void setCard(Card c) { card = std::move(c); }
    bool showsCard(const std::string& code) const { return card.on && !code.empty() && card.code == code; }
    /** A message from the maker, over every screen, until it is closed. */
    void setLetter(Card c) { letter = std::move(c); } bool hasLetter() const { return letter.on; } std::function<void()> onLetterClosed;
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
    bool rtl() const { return lang == "ar"; }                                  // written from right to left: the whole screen is the other way round
    void key(Key k);
    void draw(Canvas& c);
    History history;
    bool zap(int step, Play& out);                                               // the next or previous channel of this category
    bool nextEpisode(Play& out);                                                 // after the one that was playing
    bool stepEpisode(int step, Play& out);
    bool afterThis(Play& out) const;                                            // the next one, without going there; out.logo: its picture
    /** A title by itself, as Home Assistant asks for it: opens its page, so everything after it works as usual. season -1, number 0: where the
        person was. False: that episode is not there. */
    bool openTitle(bool series, int index, bool fromStart, int season, int number, Play& out);
    std::vector<int> channels() const;                                           // everything the person can see, in the order of the list
    int liveVersion() const { return liveAt; }                                   // another number: other channels
    const GroupFilter& shownLive() const { return liveFilter; } const GroupFilter& shownFilms() const { return filmFilter; }
    enum Screen { Menu, Live, Movies, Shows, Details, Options, Search, Guide, People };
    Screen screen() const { return scr; }
    std::string focusedTitle() const;
    void setSetup(std::string address, std::string status) { setupAt = std::move(address); setupStatus = std::move(status); }   // no playlist yet
    /** No playlist has been filled in: the start is a page that explains how, until there is one or the person wants to look around first. */
    void setWelcome(bool on) { noList = on; if (!on) lookAround = false; } bool welcoming() const { return scr == Menu && (addOwn || (noList && !lookAround)); }
    /** The demo: a few free movies and channels, for who has no playlist yet. onDemo: the person wants to see it. Every screen says that it is the demo. */
    std::function<void()> onDemo; void setDemo(bool on) { if (demoOn && !on) { demoAsk = false; if (menuAt == 4) menuAt = 0; } demoOn = on; } void ownAdded() { addOwn = demoAsk = false; }
    /** After the first movie of the demo: this also works with a playlist of your own. */
    void askOwn() { demoAsk = true; demoAt = 0; } bool asksOwn() const { return demoAsk; } void startDemo() { lookAround = true; menuAt = 0; if (onDemo) onDemo(); }
    void notice(std::string text) { note = std::move(text); }                    // small message; empty = gone
    bool wantsQuit() const { return quit; }
    void refresh();                                                              // after watching: "continue watching" again
private:
    Card letter; void drawOver(Canvas&, const Card&);
    enum HitKind { HNothing, HMenu, HRail, HCats, HGroup, HChan, HPick, HTile, HButton, HEpisode, HSeason, HCast, HKey, HProgram, HGuideRow, HPin, HSection, HLine, HLess, HMore, HChoice, HBack, HOwn };
    struct Hit { Rect r; HitKind kind; int a, b; }; std::vector<Hit> hits; void hit(Rect r, HitKind k, int a = 0, int b = 0) { hits.push_back({ r, k, a, b }); } const Hit* at(float x, float y) const;
    void drawWelcome(Canvas&); void drawTop(Canvas&); bool noList = false, lookAround = false, demoOn = false, addOwn = false, demoAsk = false; int demoAt = 0; void drawDemoBar(Canvas&); void drawAskOwn(Canvas&); void drawDemoPill(Canvas&, float right);
    void drawQr(Canvas&, const std::string&, float x, float y, float size); void index();
    struct Tile { int movie = -1, series = -1; float progress = 0; int channel = -1; };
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
    std::string t(const char* key) const; std::string groupName(int g) const;
    const std::string& tileTitle(const Tile&) const;

    void toggleFavorite(const Tile& x); bool heartOn(const Tile& x) const; void heart(Canvas&, float x, float y, float s, Color k); std::set<std::string> liked;
    float drawCats(Canvas&); bool keyPicking(Key k);                            // the list with groups, on live TV and in the guide
    void go(int item); void drawRowList(Canvas&, std::vector<Row>&, int row, float left, float top, int tiles, bool focused); void moveRow(Row& r, int step, int tiles); bool keyRail(Key k);
    void keySearch(Key k); void drawSearch(Canvas&); void find(); void keyGuide(Key k); void drawGuide(Canvas&); void keyPeople(Key k); void drawPeople(Canvas&); void drawReviews(Canvas&); void drawPin(Canvas&); void keyPin(Key k);
    std::vector<std::pair<int, std::string>> buttons() const;                    // of the page: 0 watch, 1 start, 2 favourite, 3 reviews, 4 forget
    bool onRail = false, railMouse = false; int railAt = 1;
    std::string query; std::vector<Row> found; int foundRow = 0, keyAt = 0; bool onFound = false; std::vector<std::string> foldLive, foldMovies, foldSeries; Screen beforeSearch = Menu;
    int guideAt = 0, guideFirst = 0; long long guideTime = 0, guideFrom = 0; Screen beforeGuide = Menu; long long clockNow() const { return svc.now ? svc.now() : 0; } long long unixNow() const; const Program* guideProgram() const;
    std::string personName; std::vector<Row> roles; int rolesRow = 0; Tile personOf; Screen personBack = Menu; bool onCast = false; int castAt = 0;
    std::vector<Review> reviews; bool reviewsOpen = false, reviewsBusy = false; int reviewAt = 0; bool pinOpen = false; std::string pinId, pinTitle, pin; int pinAt = 0;
    int liveAt = 0; Services svc; Library lib; std::string lang = "en";
    Screen scr = Menu, back = Menu;
    int menuAt = 0; std::string setupAt, setupStatus, note; bool quit = false;
    std::vector<std::string> groups; std::vector<std::vector<int>> inGroup; int group = 0, chan = 0, chanRow = 0; bool onGroups = false, picking = false; int pick = 0;
    std::vector<Row> rows; int row = 0;
    std::vector<Section> sections; int section = 0, line = 0; bool onLines = false; Screen beforeOptions = Menu; std::string choiceId, choiceTitle; std::vector<std::string> choices; std::vector<bool> ticked; int choiceAt = 0, choiceFirst = 0, pickFirst = 0; Card card, wall; GroupFilter liveFilter, filmFilter; std::string licenseA, licenseB; bool clockOn = true; int clockHours = 0;
    Tile cur; int button = 0, episode = 0, epFirst = 0; bool onEpisodes = false, onSeasons = false;
    std::vector<int> seasons() const; void toSeason(int season); void stepSeason(int step); void drawSeasons(Canvas&);
};
}
