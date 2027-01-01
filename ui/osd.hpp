// What lies over the picture while watching: the bar, the menu for sound and subtitles, subtitles.
#pragma once
#include "ui/canvas.hpp"
#include <functional>
#include <vector>

namespace ui4 {
struct Osd {
    std::string title, sub, clock, message, tracks, lang = "en";
    std::shared_ptr<Image> logo;
    double pos = 0, dur = 0; bool live = false, paused = false, busy = false; bool onTracks = false; float on = -1;             // on: how far the programme is
    int spin = 0;                                                               // 0..11, for the circle
};
struct OsdMenu { struct Line { std::string text; bool head = false, on = false; }; std::vector<Line> lines; int at = 0, first = 0; static constexpr int SHOWN = 13; void show() { int n = (int)lines.size(); first = std::max(0, std::min(std::max(at - SHOWN + 1, std::min(first, at)), n - SHOWN)); } };
/** The card for the next episode, near the end of this one. */
struct NextCard { std::string when, number, title, yes, no; std::shared_ptr<Image> picture; int at = 0; float done = 0; };
std::string timeText(double seconds);
/** In which order tracks are shown: the chosen one, your language, the language of the app, English, then as they are in the file. Forced ones after full ones.
    Each track is its language and its name. */
std::vector<int> trackOrder(const std::vector<std::pair<std::string, std::string>>& tracks, int chosen, const std::string& own, const std::string& app);
std::string languageName(const std::string& code);                              // "nl" -> "Nederlands"

/** A see-through layer: drawn once, then laid over every picture. */
class Layer {
public:
    Layer(int x, int y, int w, int h, Fonts& f) : c(w, h, f), px((size_t)w * h), x(x), y(y) {}
    /** Draws again only when key changed. */
    bool update(const std::string& key, const std::function<void(Canvas&)>& draw);
    bool hide() { bool was = visible; visible = false; key.clear(); return was; }
    void move(int top) { y = top; } void place(int left, int top) { x = left; y = top; }
    void over(uint32_t* dst, int pitch, bool blueFirst) const;                  // dst: a 1920x1080 picture
private:
    Canvas c; std::vector<uint32_t> px, white; std::string key; int x, y; bool visible = false; std::vector<std::pair<int, int>> rows;
};
void overlay(uint32_t* dst, int pitch, bool blueFirst, const uint32_t* px, int x, int y, int w, int h);        // px: colour already multiplied by alpha
void drawBar(Canvas& c, const Osd& o);              // 1920x300
void drawPointer(Canvas& c);                        // 60x60, the tip at 6,6
void drawBusy(Canvas& c, const Osd& o);             // 900x260: circle and message
void drawTracks(Canvas& c, const OsdMenu& m);       // 640x900
void drawToast(Canvas& c, const std::string& text); // 700x260: a small message, at the top right
void drawNext(Canvas& c, const NextCard& n);         // 720x290: at the bottom right
void drawSubtitle(Canvas& c, const std::string& text, int size = 46, bool box = false);       // 1920x340
}
