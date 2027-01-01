// Are the credits running? Looks at a small grey copy of the picture: black, with thin bright lines of text. Once a second is enough.
// A wrong guess costs nothing: it only brings the card for the next episode a bit early. The same rules are in the TV app (js/credits.js).
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace ui4 {
class Credits {
public:
    static constexpr int W = 256, H = 144, NEED = 5;
    /** 1: looks like credits; 0: only black, no answer; -1: something else. */
    static int judge(const std::vector<uint8_t>& p) {
        const int n = W * H; int black = 0, text = 0, edge = 0; if ((int)p.size() < n) return -1;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int v = p[y * W + x]; if (v <= 22) black++; else if (v >= 85) { text++; if (x + 2 < W && v - p[y * W + x + 2] >= 45) edge++; } }
        if (black < n * .72) return -1;
        if (text < n * .001) return black > n * .97 ? 0 : -1;
        return text < n * .18 && edge > text * .16 ? 1 : -1;                // a lamp or a face at night is a blob, text is not
    }
    /** px: 1920x1080, four bytes each. */
    static std::vector<uint8_t> grey(const uint32_t* px) {
        std::vector<uint8_t> o((size_t)W * H);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            unsigned s = 0; const int sy = y * 1080 / H, sx = x * 1920 / W;
            for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) { uint32_t v = px[(sy + 1 + j * 2) * 1920 + sx + 1 + i * 2]; s += ((v & 255) + 2 * (v >> 8 & 255) + (v >> 16 & 255)) / 4; }
            o[(size_t)y * W + x] = (uint8_t)(s / 9);
        }
        return o;
    }
    bool look(const std::vector<uint8_t>& p) { int r = judge(p); score = r > 0 ? score + 1 : r < 0 ? std::max(0, score - 3) : score; return score >= NEED; }
    void reset() { score = 0; }
private:
    int score = 0;
};
}
