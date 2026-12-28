#include "ui/canvas.hpp"
#include "core/text.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#include "third_party/stb_image.h"

namespace ui4 {
#include "ui/small.inc"
std::shared_ptr<Image> (*Image::other)(const std::string&) = nullptr;
std::shared_ptr<Image> Image::decode(const std::string& b) {
    int w, h, n;
    if (other && b.size() > 12 && b.compare(0, 4, "RIFF") == 0) return other(b);
    if (b.empty() || !stbi_info_from_memory((const stbi_uc*)b.data(), (int)b.size(), &w, &h, &n) || w > 8192 || h > 8192) return nullptr;
    stbi_uc* d = stbi_load_from_memory((const stbi_uc*)b.data(), (int)b.size(), &w, &h, &n, 4);
    if (!d) return nullptr;
    auto img = std::make_shared<Image>();
    img->w = w; img->h = h; img->px.resize((size_t)w * h);
    for (size_t i = 0; i < img->px.size(); i++) img->px[i] = (uint32_t)d[i * 4 + 3] << 24 | (uint32_t)d[i * 4] << 16 | (uint32_t)d[i * 4 + 1] << 8 | d[i * 4 + 2];
    stbi_image_free(d);
    return img;
}

struct Fonts::Face { std::string data; stbtt_fontinfo info; };
Fonts::Fonts() = default;
Fonts::~Fonts() = default;
bool Fonts::load(const std::string& dir) {
    const char* w[3] = { "400", "600", "800" };
    for (int i = 0; i < 3; i++) for (auto set : { "inter-latin", "inter-cyrillic", "inter-latin-ext", "inter-greek", "noto-arabic", "noto-symbols" }) {
        std::ifstream f(dir + "/" + set + (set == std::string("noto-symbols") ? "" : std::string("-") + w[i]) + ".ttf", std::ios::binary);
        if (!add((Weight)i, std::string(std::istreambuf_iterator<char>(f), {}))) return false;
    }
    return true;
}
bool Fonts::add(Weight w, std::string file) {
    auto face = std::make_unique<Face>();
    face->data = std::move(file);
    auto p = (const unsigned char*)face->data.data();
    if (face->data.empty() || !stbtt_InitFont(&face->info, p, stbtt_GetFontOffsetForIndex(p, 0))) return false;
    faces[w].push_back(std::move(face));
    return true;
}
const Fonts::Glyph& Fonts::glyph(uint32_t cp, Weight w, int size) {
    uint64_t key = (uint64_t)cp << 20 | (uint64_t)size << 4 | (uint64_t)w;
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    Glyph g; int how = 0;
    // Names of channels are full of decorated letters. Raised and small ones are drawn as such, from the ordinary letter.
    auto m = std::lower_bound(std::begin(SMALL), std::end(SMALL), cp, [](const Small& a, uint32_t b) { return a.from < b; });
    if (m != std::end(SMALL) && m->from == cp) { cp = m->to; how = m->how; }
    else if (cp >= 0x24B6 && cp <= 0x24E9) { cp = cp < 0x24D0 ? 'A' + cp - 0x24B6 : 'a' + cp - 0x24D0; how = 3; }
    else if (cp >= 0xFF01 && cp <= 0xFF5E) cp -= 0xFEE0;
    else if (cp >= 0x1D400 && cp < 0x1D6A4) { cp = (cp - 0x1D400) % 52; cp += cp < 26 ? 'A' : 'a' - 26; }
    else if (cp >= 0x1D7CE && cp <= 0x1D7FF) cp = '0' + (cp - 0x1D7CE) % 10;
    else if (cp >= 0x1F1E6 && cp <= 0x1F1FF) { cp = 'A' + cp - 0x1F1E6; how = 3; }                                  // flags
    else if (cp >= 0x1F130 && cp <= 0x1F189) { uint32_t n = (cp - 0x1F130) % 32; if (n < 26) cp = 'A' + n; }        // letters in a box
    else if (cp == 0x1F534 || cp == 0x1F535 || (cp >= 0x1F7E0 && cp <= 0x1F7E4)) cp = 0x25CF;
    Face* f = nullptr; int id = 0;
    for (auto& x : faces[w]) if ((id = stbtt_FindGlyphIndex(&x->info, (int)cp))) { f = x.get(); break; }
    if (!f) return cache.emplace(key, std::move(g)).first->second;                                                    // no such letter: nothing, not a box
    float s = stbtt_ScaleForMappingEmToPixels(&f->info, (float)size) * (how == 3 ? .8f : how ? .64f : 1.f);
    int adv, lsb;
    stbtt_GetGlyphHMetrics(&f->info, id, &adv, &lsb);
    g.advance = adv * s;
    if (unsigned char* b = stbtt_GetGlyphBitmap(&f->info, s, s, id, &g.w, &g.h, &g.x, &g.y)) { g.a.assign(b, b + (size_t)g.w * g.h); stbtt_FreeBitmap(b, nullptr); }
    if (how == 1) g.y -= (int)std::lround((float)size * .3f); else if (how == 2) g.y += (int)std::lround((float)size * .12f);
    return cache.emplace(key, std::move(g)).first->second;
}
float Fonts::ascent(Weight w, int size) const {
    int a, d, l;
    stbtt_GetFontVMetrics(&faces[w][0]->info, &a, &d, &l);
    return a * stbtt_ScaleForMappingEmToPixels(&faces[w][0]->info, (float)size);
}

Canvas::Canvas(int w_, int h_, Fonts& f) : w(w_), h(h_), px((size_t)w_ * h_), fonts(f) { unclip(); }
void Canvas::unclip() { cx0 = cy0 = 0; cx1 = w; cy1 = h; }
void Canvas::clip(Rect r) { cx0 = std::max(0, (int)r.x); cy0 = std::max(0, (int)r.y); cx1 = std::min(w, (int)(r.x + r.w)); cy1 = std::min(h, (int)(r.y + r.h)); }
static inline uint32_t blend(uint32_t d, const Color& c) {
    float a = c.a > 1 ? 1 : c.a, k = (1 - a);
    auto ch = [&](int s, float v) { return (uint32_t)((d >> s & 255) * k + v * 255 * a + .5f) << s; };
    return 0xFF000000u | ch(16, c.r) | ch(8, c.g) | ch(0, c.b);
}
template <class F> void Canvas::shade(Rect r, F f) {
    int x0 = std::max(cx0, (int)std::floor(r.x)), x1 = std::min(cx1, (int)std::ceil(r.x + r.w)), y0 = std::max(cy0, (int)std::floor(r.y)), y1 = std::min(cy1, (int)std::ceil(r.y + r.h));
    for (int y = y0; y < y1; y++) { uint32_t* p = &px[(size_t)y * w]; for (int x = x0; x < x1; x++) { int o = column(x); if (o < 0 || o >= w) continue; Color c = f(x + .5f, y + .5f); if (c.a > .002f) p[o] = blend(p[o], c); } }
}
void Canvas::clear(Color c) { std::fill(px.begin(), px.end(), blend(0, c)); }
static inline float sdBox(float x, float y, const Rect& r, float rad) {
    float qx = std::fabs(x - r.x - r.w / 2) - r.w / 2 + rad, qy = std::fabs(y - r.y - r.h / 2) - r.h / 2 + rad;
    float ax = std::max(qx, 0.f), ay = std::max(qy, 0.f);
    return (ax > 0 && ay > 0 ? std::sqrt(ax * ax + ay * ay) : std::max(ax, ay)) + std::min(std::max(qx, qy), 0.f) - rad;
}
static inline float edge(float d) { return std::clamp(.5f - d, 0.f, 1.f); }
void Canvas::glow(float x, float y, float rad, Color c) {
    shade({ x - rad, y - rad, rad * 2, rad * 2 }, [&](float px_, float py) { float d = 1 - std::sqrt((px_ - x) * (px_ - x) + (py - y) * (py - y)) / rad; Color k = c; k.a = d > 0 ? c.a * d * d * (3 - 2 * d) : 0; return k; });
}
void Canvas::glowIn(Rect r, float corner, float x, float y, float rad, Color c) {
    shade(r, [&](float px_, float py) { float d = 1 - std::sqrt((px_ - x) * (px_ - x) + (py - y) * (py - y)) / rad; Color k = c; k.a = d > 0 ? c.a * d * d * (3 - 2 * d) * edge(sdBox(px_, py, r, corner)) : 0; return k; });
}
void Canvas::box(Rect r, float rad, Color a, Color b) {
    shade(r, [&](float x, float y) { float t = (y - r.y) / r.h, e = edge(sdBox(x, y, r, rad)); return Color{ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, (a.a + (b.a - a.a) * t) * e }; });
}
void Canvas::border(Rect r, float rad, float bw, Color c) {
    shade({ r.x - 1, r.y - 1, r.w + 2, r.h + 2 }, [&](float x, float y) { float d = sdBox(x, y, r, rad); Color k = c; k.a *= edge(d) * edge(-d - bw); return k; });
}
void Canvas::shadow(Rect r, float rad, float blur, Color c) {
    shade({ r.x - blur, r.y - blur, r.w + 2 * blur, r.h + 2 * blur }, [&](float x, float y) { float t = std::clamp(1 - sdBox(x, y, r, rad) / blur, 0.f, 1.f); Color k = c; k.a *= t * t; return k; });
}
void Canvas::line(float x1, float y1, float x2, float y2, float lw, Color c) {
    float dx = x2 - x1, dy = y2 - y1, len = dx * dx + dy * dy, m = lw / 2 + 1;
    shade({ std::min(x1, x2) - m, std::min(y1, y2) - m, std::fabs(dx) + 2 * m, std::fabs(dy) + 2 * m }, [&](float x, float y) {
        float t = len > 0 ? std::clamp(((x - x1) * dx + (y - y1) * dy) / len, 0.f, 1.f) : 0, ex = x - x1 - dx * t, ey = y - y1 - dy * t; Color k = c; k.a *= edge(std::sqrt(ex * ex + ey * ey) - lw / 2); return k; });
}
void Canvas::triangle(float x1, float y1, float x2, float y2, float x3, float y3, Color c) {
    if (mirror && !held) { float m = std::min({ x1, x2, x3 }) + std::max({ x1, x2, x3 }); x1 = m - x1; x2 = m - x2; x3 = m - x3; }
    auto side = [](float ax, float ay, float bx, float by, float x, float y) { float dx = bx - ax, dy = by - ay; return ((x - ax) * dy - (y - ay) * dx) / std::sqrt(dx * dx + dy * dy); };
    float sign = side(x1, y1, x2, y2, x3, y3) > 0 ? -1.f : 1.f;
    float l = std::min({ x1, x2, x3 }), t = std::min({ y1, y2, y3 });
    shade({ l, t, std::max({ x1, x2, x3 }) - l, std::max({ y1, y2, y3 }) - t }, [&](float x, float y) {
        float d = std::max({ side(x1, y1, x2, y2, x, y) * sign, side(x2, y2, x3, y3, x, y) * sign, side(x3, y3, x1, y1, x, y) * sign }); Color k = c; k.a *= edge(d); return k; });
}
void Canvas::image(const Image& im, Rect r, float rad, bool cover) {
    if (!im.w || !im.h) return;
    float s = cover ? std::max(r.w / im.w, r.h / im.h) : std::min(r.w / im.w, r.h / im.h);
    float ox = r.x + (r.w - im.w * s) / 2, oy = r.y + (r.h - im.h * s) / 2;
    int step = std::max(1, (int)(1 / s));                         // large pictures: average instead of picking one pixel
    shade(r, [&](float x, float y) {
        if (mirror && !held) x = 2 * r.x + r.w - x;
        float u = (x - ox) / s, v = (y - oy) / s;
        if (u < 0 || v < 0 || u >= im.w || v >= im.h) return Color{ 0, 0, 0, 0 };
        float R = 0, G = 0, B = 0, A = 0; int n = 0;
        auto add = [&](int ix, int iy, float f) { uint32_t p = im.px[(size_t)std::clamp(iy, 0, im.h - 1) * im.w + std::clamp(ix, 0, im.w - 1)]; float a = (p >> 24) / 255.f * f; R += (p >> 16 & 255) * a; G += (p >> 8 & 255) * a; B += (p & 255) * a; A += a; };
        if (step == 1) { float fx = u - .5f, fy = v - .5f; int ix = (int)std::floor(fx), iy = (int)std::floor(fy); fx -= ix; fy -= iy; add(ix, iy, (1 - fx) * (1 - fy)); add(ix + 1, iy, fx * (1 - fy)); add(ix, iy + 1, (1 - fx) * fy); add(ix + 1, iy + 1, fx * fy); n = 1; }
        else for (int j = 0; j < step; j++) for (int i = 0; i < step; i++, n++) add((int)u + i - step / 2, (int)v + j - step / 2, 1);
        if (A <= 0) return Color{ 0, 0, 0, 0 };
        return Color{ R / A / 255, G / A / 255, B / A / 255, A / n * edge(sdBox(x, y, r, rad)) };
    });
}
void Canvas::backdrop(const Image& im, Rect r, float op, bool page) {
    if (!im.w || !im.h) return;
    float s = std::max(r.w / im.w, r.h / im.h), ox = r.x + (r.w - im.w * s) / 2, oy = r.y + (r.h - im.h * s) * (im.h > im.w ? .18f : .5f);
    shade(r, [&](float x, float y) {
        float a = page ? std::clamp((x - r.x) / (r.w * .6f), 0.f, 1.f) : std::clamp((1 - std::hypot((r.x + r.w - x) / r.w, (y - r.y) / r.h)) * 2, 0.f, 1.f); a *= op; if (a <= 0) return Color{ 0, 0, 0, 0 };
        if (mirror && !held) x = 2 * r.x + r.w - x;
        float u = (x - ox) / s - .5f, v = (y - oy) / s - .5f; int iu = (int)std::floor(u), iv = (int)std::floor(v); float fu = u - (float)iu, fv = v - (float)iv, c[3] = {};
        auto add = [&](int i, int j, float f) { uint32_t p = im.px[(size_t)std::clamp(j, 0, im.h - 1) * im.w + std::clamp(i, 0, im.w - 1)]; c[0] += (p >> 16 & 255) * f; c[1] += (p >> 8 & 255) * f; c[2] += (p & 255) * f; };
        add(iu, iv, (1 - fu) * (1 - fv)); add(iu + 1, iv, fu * (1 - fv)); add(iu, iv + 1, (1 - fu) * fv); add(iu + 1, iv + 1, fu * fv);
        return Color{ c[0] / 255, c[1] / 255, c[2] / 255, a };
    });
}
float Canvas::measure(std::string_view in, int size, Fonts::Weight wt) { const std::string s = drawOrder(in, mirror); float x = 0; for (size_t i = 0; i < s.size();) x += fonts.glyph(nextCodepoint(s, i), wt, size).advance; return x; }
float Canvas::text(float x, float base, std::string_view s, int size, Fonts::Weight wt, Color c, float maxW) {
    std::string cut;
    if (maxW > 0 && measure(s, size, wt) > maxW) {
        float room = maxW - measure("…", size, wt), used = 0; size_t end = 0;
        for (size_t i = 0; i < s.size();) { used += fonts.glyph(nextCodepoint(s, i), wt, size).advance; if (used > room) break; end = i; }
        s = cut = trim(s.substr(0, end)) + "…";
    }
    float sx = x; const std::string v = drawOrder(s, mirror); s = v; int l = cx0, e = cx1;
    if (held) { x += (float)shift; l += shift; e += shift; } else if (mirror) { x = (float)w - x - measure(s, size, wt); l = w - cx1; e = w - cx0; } float from = x;
    for (size_t i = 0; i < s.size();) {
        const auto& g = fonts.glyph(nextCodepoint(s, i), wt, size);
        int gx = (int)std::lround(x) + g.x, gy = (int)std::lround(base) + g.y;
        for (int j = std::max(0, cy0 - gy); j < g.h && gy + j < cy1; j++) for (int k = std::max(0, l - gx); k < g.w && gx + k < e; k++)
            if (uint8_t a = g.a[(size_t)j * g.w + k]) { Color q = c; q.a *= a / 255.f; auto& p = px[(size_t)(gy + j) * w + gx + k]; p = blend(p, q); }
        x += g.advance;
    }
    (void)sx; return x - from;
}
float Canvas::paragraph(float x, float base, float width, std::string_view s, int size, Fonts::Weight wt, Color c, int lh, int maxLines, bool center) {
    std::vector<std::string> lines; std::string cur;
    size_t i = 0;
    while (i < s.size() && (int)lines.size() < maxLines) {
        size_t e = std::min(s.find_first_of(" \n", i), s.size());
        std::string word(s.substr(i, e - i)), next = cur.empty() ? word : cur + " " + word;
        bool brk = e < s.size() && s[e] == '\n';
        if (!cur.empty() && measure(next, size, wt) > width) {
            if ((int)lines.size() == maxLines - 1) { lines.push_back(cur + " " + std::string(s.substr(i))); cur.clear(); break; }     // rest: cut with …
            lines.push_back(cur); next = word;
        }
        cur = next; i = e + 1;
        if (brk) { lines.push_back(cur); cur.clear(); }
    }
    if (!cur.empty() && (int)lines.size() < maxLines) lines.push_back(cur);
    for (size_t n = 0; n < lines.size(); n++) text(center ? x + std::max(0.f, (width - measure(lines[n], size, wt)) / 2) : x, base + n * lh, lines[n], size, wt, c, width);
    return (float)lines.size() * lh;
}
}
