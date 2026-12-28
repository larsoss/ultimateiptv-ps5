// Draws the screens into a plain 32-bit picture (0xAARRGGBB). The platform only has to put that picture on the TV.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ui4 {
struct Color { float r, g, b, a; };
constexpr Color rgb(uint32_t hex, float a = 1) { return { (hex >> 16 & 255) / 255.f, (hex >> 8 & 255) / 255.f, (hex & 255) / 255.f, a }; }
struct Rect { float x, y, w, h; };
struct Image { int w = 0, h = 0; std::vector<uint32_t> px; static std::shared_ptr<Image> decode(const std::string& bytes);
    static std::shared_ptr<Image> (*other)(const std::string& bytes); };              // for kinds stb does not know (WebP); may be empty

class Fonts {
public:
    enum Weight { Regular, SemiBold, ExtraBold };
    bool load(const std::string& dir);
    bool add(Weight w, std::string fontFile);            // contents of a .ttf; latin first, then cyrillic
    struct Glyph { int w = 0, h = 0, x = 0, y = 0; float advance = 0; std::vector<uint8_t> a; };
    const Glyph& glyph(uint32_t cp, Weight w, int size);
    float ascent(Weight w, int size) const;
    Fonts(); ~Fonts();
private:
    struct Face;
    std::vector<std::unique_ptr<Face>> faces[3];             // latin first, then cyrillic
    std::unordered_map<uint64_t, Glyph> cache;
};

class Canvas {
public:
    Canvas(int w, int h, Fonts& f);
    int width() const { return w; }
    int height() const { return h; }
    const uint32_t* pixels() const { return px.data(); }
    void clear(Color c);
    void clip(Rect r); void unclip();
    /** Arabic: everything is drawn the other way round, from the right. Letters, pictures and triangles (play) keep their own direction. */
    void fromRight(bool on) { mirror = on; held = false; }
    /** What is in this box goes to its place on the other side, but is not turned round itself (a QR code). */
    void asIs(const Rect* r) { held = mirror && r; if (r) shift = (int)((float)w - 2 * r->x - r->w); }
    void glow(float cx, float cy, float radius, Color c);                                  // soft round light
    void glowIn(Rect r, float corner, float cx, float cy, float radius, Color c);          // the same, inside a rounded box
    void box(Rect r, float radius, Color top, Color bottom);                               // vertical gradient
    void box(Rect r, float radius, Color c) { box(r, radius, c, c); }
    void border(Rect r, float radius, float width, Color c);
    void shadow(Rect r, float radius, float blur, Color c);
    void line(float x1, float y1, float x2, float y2, float width, Color c);               // round ends
    void triangle(float x1, float y1, float x2, float y2, float x3, float y3, Color c);
    void image(const Image& img, Rect r, float radius, bool cover);
    /** A wide picture that fades away: round from the top right corner, or (page) from the left. */
    void backdrop(const Image& img, Rect r, float opacity, bool page);
    void keep(std::vector<uint32_t>& to) const { to = px; } void put(const std::vector<uint32_t>& from) { px = from; }
    /** Returns the width. maxWidth > 0: shortened with "…". */
    float text(float x, float baseline, std::string_view s, int size, Fonts::Weight w, Color c, float maxWidth = 0);
    float measure(std::string_view s, int size, Fonts::Weight w);
    /** At most maxLines lines, broken between words. Returns the height. */
    float paragraph(float x, float baseline, float width, std::string_view s, int size, Fonts::Weight w, Color c, int lineHeight, int maxLines, bool center = false);
private:
    template <class F> void shade(Rect bounds, F cover);     // cover(x, y) -> Color with alpha
    int w, h; std::vector<uint32_t> px; Fonts& fonts; int cx0, cy0, cx1, cy1; bool mirror = false, held = false; int shift = 0;
    int column(int x) const { return held ? x + shift : mirror ? w - 1 - x : x; }
};
}
