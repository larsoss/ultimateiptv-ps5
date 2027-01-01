#include "ui/osd.hpp"
#include "core/text.hpp"
#include <algorithm>
#include <cmath>

namespace ui4 {
namespace { const Color ACCENT = rgb(0xFF9A4D), DARK = rgb(0x1A0F08), WHITE = rgb(0xF6F1EC), SOFT = rgb(0xC9BEB4); }
std::string timeText(double s) { long long n = std::max(0LL, (long long)s); char b[32]; if (n >= 3600) std::snprintf(b, sizeof b, "%lld:%02lld:%02lld", n / 3600, n / 60 % 60, n % 60); else std::snprintf(b, sizeof b, "%lld:%02lld", n / 60, n % 60); return b; }
std::vector<int> trackOrder(const std::vector<std::pair<std::string, std::string>>& l, int chosen, const std::string& own, const std::string& app) {
    std::vector<int> o; for (int i = 0; i < (int)l.size(); i++) o.push_back(i);
    auto rank = [&](int i) { if (i == chosen) return -1; auto& c = l[i].first; int r = c.empty() ? 4 : c == own ? 0 : c == app ? 1 : c == "en" ? 2 : 4; return r * 2 + (lower(l[i].second).find("forced") != std::string::npos); };
    std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return rank(a) < rank(b); }); return o;
}
std::string languageName(const std::string& c) {
    static const char* N[][2] = { { "nl", "Nederlands" }, { "en", "English" }, { "de", "Deutsch" }, { "fr", "Français" }, { "es", "Español" }, { "it", "Italiano" }, { "tr", "Türkçe" }, { "pt", "Português" }, { "pl", "Polski" }, { "ar", "Arabic" }, { "ru", "Русский" }, { "sv", "Svenska" }, { "no", "Norsk" }, { "da", "Dansk" }, { "fi", "Suomi" },
        { "ro", "Română" }, { "el", "Greek" }, { "hu", "Magyar" }, { "cs", "Čeština" }, { "ja", "Japanese" }, { "ko", "Korean" }, { "zh", "Chinese" }, { "uk", "Українська" }, { "hr", "Hrvatski" }, { "sr", "Srpski" }, { "bg", "Български" }, { "he", "Hebrew" }, { "hi", "Hindi" }, { "qaa", "Original" } };
    for (auto& n : N) if (c == n[0]) return n[1];
    return c;
}
void overlay(uint32_t* dst, int pitch, bool blueFirst, const uint32_t* px, int x, int y, int w, int h) {
    int x0 = std::max(0, -x), x1 = std::min(w, 1920 - x);
    for (int j = std::max(0, -y); j < std::min(h, 1080 - y); j++) {
        uint32_t* d = dst + (size_t)(y + j) * pitch + x; const uint32_t* s = px + (size_t)j * w;
        for (int i = x0; i < x1; i++) {
            uint32_t v = s[i], k = 256 - (v >> 24) - (v >> 31), o = d[i];
            if (!blueFirst) v = (v & 0xFF00FF00) | (v >> 16 & 255) | (v & 255) << 16;
            d[i] = 0xFF000000u | (((((o & 0xFF00FF) * k) >> 8) & 0xFF00FF) + (v & 0xFF00FF)) | ((((((o >> 8) & 255) * k) >> 8) + (v >> 8 & 255)) << 8);
        }
    }
}
bool Layer::update(const std::string& k, const std::function<void(Canvas&)>& draw) {
    if (visible && k == key) return false;
    key = k; visible = true;
    // on white and on black: the difference is how much of the picture shines through
    c.clear(rgb(0xFFFFFF)); draw(c); white.assign(c.pixels(), c.pixels() + px.size()); c.clear(rgb(0)); draw(c);
    int w = c.width(); rows.assign((size_t)c.height(), { w, 0 });
    for (int j = 0; j < c.height(); j++) for (int i = 0; i < w; i++) {
        size_t n = (size_t)j * w + i; uint32_t b = c.pixels()[n]; int a = 255 - std::clamp((int)(white[n] >> 8 & 255) - (int)(b >> 8 & 255), 0, 255);
        a = std::max({ a, (int)(b >> 16 & 255), (int)(b >> 8 & 255), (int)(b & 255) }); px[n] = (uint32_t)a << 24 | (b & 0xFFFFFF);
        if (px[n]) { rows[j].first = std::min(rows[j].first, i); rows[j].second = i + 1; }
    }
    return true;
}
void Layer::over(uint32_t* dst, int pitch, bool blueFirst) const {
    if (!visible) return;
    for (int j = 0; j < c.height(); j++) if (rows[j].second > rows[j].first) overlay(dst, pitch, blueFirst, px.data() + (size_t)j * c.width() + rows[j].first, x + rows[j].first, y + j, rows[j].second - rows[j].first, 1);
}
void drawBar(Canvas& c, const Osd& o) {
    c.box({ 0, 0, 1920, 300 }, 0, rgb(0, 0), rgb(0, .88f)); float x = 90;
    if (o.logo) { c.box({ 90, 84, 170, 110 }, 18, rgb(0xFFFFFF, .10f)); c.image(*o.logo, { 104, 96, 142, 86 }, 6, false); x = 290; }
    float y = o.dur > 0 ? 120 : 140;
    c.text(x, y, o.title, 46, Fonts::ExtraBold, WHITE, 960); if (!o.sub.empty()) c.text(x, y + 42, o.sub, 25, Fonts::Regular, SOFT, 960);
    c.text(1830 - c.measure(o.clock, 34, Fonts::SemiBold), y - 4, o.clock, 34, Fonts::SemiBold, WHITE);
    if (o.live) { float w = c.measure("LIVE", 22, Fonts::ExtraBold) + 54; Rect r{ 1830 - w, y + 18, w, 38 }; c.box(r, 19, ACCENT); c.box({ r.x + 16, r.y + 14, 10, 10 }, 5, DARK); c.text(r.x + 36, r.y + 27, "LIVE", 22, Fonts::ExtraBold, DARK); }
    if (!o.tracks.empty()) { Rect r{ 1280, y - 42, 380, 56 }; if (o.onTracks) c.shadow(r, 28, 24, rgb(0xE8772E, .5f)); c.box(r, 28, o.onTracks ? ACCENT : rgb(0xFFFFFF, .14f)); float w = c.measure(o.tracks, 23, Fonts::SemiBold); c.text(r.x + r.w / 2 - w / 2, r.y + 36, o.tracks, 23, Fonts::SemiBold, o.onTracks ? DARK : WHITE); }
    if (o.dur <= 0 && o.on >= 0) { c.box({ x, y + 74, 760, 8 }, 4, rgb(0xFFFFFF, .25f)); c.box({ x, y + 74, 760 * std::min(1.f, o.on), 8 }, 4, ACCENT); }
    if (o.dur <= 0) return;
    float f = (float)std::clamp(o.pos / o.dur, 0.0, 1.0); Rect t{ 250, 218, 1420, 12 };
    if (o.paused) { c.box({ 92, 202, 13, 44 }, 4, WHITE); c.box({ 115, 202, 13, 44 }, 4, WHITE); } else c.triangle(92, 202, 92, 246, 130, 224, WHITE);
    std::string a = timeText(o.pos), b = timeText(o.dur); c.text(232 - c.measure(a, 26, Fonts::SemiBold), 234, a, 26, Fonts::SemiBold, WHITE); c.text(1690, 234, b, 26, Fonts::SemiBold, SOFT);
    c.box(t, 6, rgb(0xFFFFFF, .28f)); c.box({ t.x, t.y, std::max(12.f, t.w * f), t.h }, 6, ACCENT); c.box({ t.x + t.w * f - 15, t.y - 9, 30, 30 }, 15, WHITE);
}
void drawPointer(Canvas& c) {
    auto shape = [&](float o, Color k) { c.triangle(6 - o, 6 - o * 2.2f, 6 - o, 44 + o * 2, 20, 33, k); c.triangle(6 - o, 6 - o * 2.2f, 20, 33, 36 + o * 2, 33 + o, k); c.line(19, 32, 26, 48, 6 + o * 2, k); };
    shape(3, rgb(0x1A0F08)); shape(0, rgb(0xFFFFFF));
}
void drawBusy(Canvas& c, const Osd& o) {
    if (o.busy) for (int i = 0; i < 12; i++) { float a = (float)i / 12 * 6.2831853f; int age = (o.spin - i + 24) % 12; c.box({ 450 + std::sin(a) * 42 - 7, 80 - std::cos(a) * 42 - 7, 14, 14 }, 7, rgb(0xFF9A4D, 1.f - age * .075f)); }
    if (o.message.empty()) return;
    float w = std::min(860.f, c.measure(o.message, 30, Fonts::SemiBold) + 80); Rect r{ 450 - w / 2, 166, w, 70 }; c.box(r, 35, rgb(0x1A1310, .88f)); c.border(r, 35, 2, rgb(0xFFFFFF, .16f)); c.text(r.x + 40, r.y + 45, o.message, 30, Fonts::SemiBold, WHITE, w - 70);
}
void drawToast(Canvas& c, const std::string& text) {
    float w = std::min(580.f, c.measure(text, 30, Fonts::SemiBold)); int lines = w < 580 ? 1 : (int)std::min(5.f, std::ceil(c.measure(text, 30, Fonts::SemiBold) / 540)); Rect r{ 680 - w - 72, 20, w + 72, 44 + lines * 40.f };
    c.box(r, 26, rgb(0x1A1310, .93f)); c.border(r, 26, 2, rgb(0xFFFFFF, .16f)); c.box({ r.x + 18, r.y + 20, 6, r.h - 40 }, 3, ACCENT);
    if (lines == 1) c.text(r.x + 42, r.y + 52, text, 30, Fonts::SemiBold, WHITE, w + 10); else c.paragraph(r.x + 42, r.y + 52, 590, text, 30, Fonts::SemiBold, WHITE, 40, 5);
}
void drawNext(Canvas& c, const NextCard& n) {
    Rect r{ 20, 20, 680, 250 }; c.box(r, 26, rgb(0x1C1714, .96f)); c.border(r, 26, 2, rgb(0xFFFFFF, .16f));
    Rect p{ 44, 44, 196, 110 }; c.box(p, 14, rgb(0x3A2C22));
    if (n.picture) c.image(*n.picture, p, 14, true); else { c.triangle(122, 78, 122, 120, 154, 99, ACCENT); c.box({ 160, 78, 6, 42 }, 3, ACCENT); }
    c.text(262, 72, n.when, 23, Fonts::SemiBold, rgb(0xFFB27A), 410);
    if (n.title.empty()) c.text(262, 114, n.number, 30, Fonts::ExtraBold, WHITE, 410); else { c.text(262, 108, n.title, 28, Fonts::ExtraBold, WHITE, 410); c.text(262, 142, n.number, 23, Fonts::Regular, SOFT, 410); }
    for (int i = 0; i < 2; i++) {
        Rect b{ 44 + i * 323.f, 176, 309, 60 }; bool f = n.at == i; const std::string& t = i ? n.no : n.yes; c.box(b, 30, f ? ACCENT : rgb(0xFFFFFF, .10f));
        float w = std::min(280.f, c.measure(t, 24, Fonts::SemiBold)); c.text(b.x + (b.w - w) / 2, b.y + 39, t, 24, Fonts::SemiBold, f ? DARK : WHITE, 285);
    }
    c.box({ 46, 252, 628, 6 }, 3, rgb(0xFFFFFF, .12f)); if (n.done > 0) c.box({ 46, 252, std::max(6.f, 628 * std::min(1.f, n.done)), 6 }, 3, ACCENT);
}
void drawTracks(Canvas& c, const OsdMenu& m) {
    int n = (int)m.lines.size(), first = m.first, shown = std::min(n, OsdMenu::SHOWN);
    Rect p{ 20, 20, 600, 40 + shown * 64.f }; c.box(p, 26, rgb(0x1A1512, .95f)); c.border(p, 26, 2, rgb(0xFFFFFF, .14f));
    for (int i = first; i < first + shown; i++) {
        auto& l = m.lines[i]; float y = p.y + 20 + (i - first) * 64.f; bool f = i == m.at;
        if (l.head) { c.text(p.x + 34, y + 44, l.text, 24, Fonts::ExtraBold, ACCENT, 530); continue; }
        if (f) c.box({ p.x + 16, y + 2, p.w - 32, 60 }, 16, ACCENT);
        if (l.on) c.box({ p.x + 34, y + 25, 14, 14 }, 7, f ? DARK : ACCENT);
        c.text(p.x + 64, y + 42, l.text, 27, l.on ? Fonts::SemiBold : Fonts::Regular, f ? DARK : WHITE, 500);
    }
    if (n > shown) { float th = p.h - 60, k = std::max(40.f, th * shown / (float)n); c.box({ p.x + p.w - 13, p.y + 30 + (th - k) * (float)first / (float)(n - shown), 5, k }, 2, rgb(0xFFFFFF, .35f)); }
}
void drawSubtitle(Canvas& c, const std::string& text, int size, bool box) {
    std::vector<std::string> lines; for (size_t i = 0; i <= text.size();) {
        size_t e = std::min(text.find('\n', i), text.size()); std::string l = trim(text.substr(i, e - i)); i = e + 1;
        while (c.measure(l, size, Fonts::SemiBold) > 1600) { size_t cut = l.size(); do cut = l.rfind(' ', cut - 1); while (cut != std::string::npos && cut > 0 && c.measure(l.substr(0, cut), size, Fonts::SemiBold) > 1600); if (cut == std::string::npos || !cut) break; lines.push_back(l.substr(0, cut)); l = l.substr(cut + 1); }
        if (!l.empty()) lines.push_back(l);
    }
    if (lines.size() > 4) lines.resize(4);
    for (size_t i = 0; i < lines.size(); i++) {
        float x = 960 - c.measure(lines[i], size, Fonts::SemiBold) / 2, y = 316 - (float)(lines.size() - 1 - i) * size * 1.3f;
        if (box) { float w = c.measure(lines[i], size, Fonts::SemiBold); c.box({ x - 18, y - size * .98f, w + 36, size * 1.32f }, 6, rgb(0, .72f)); }
        for (int dy = -3; dy <= 3; dy += 3) for (int dx = -3; dx <= 3; dx += 3) if (dx || dy) c.text(x + dx, y + dy, lines[i], size, Fonts::SemiBold, rgb(0));
        c.text(x, y, lines[i], size, Fonts::SemiBold, rgb(0xFFFFFF));
    }
}
}
