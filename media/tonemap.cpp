#include "media/tonemap.hpp"
#include <algorithm>
#include <cmath>

namespace ui4 {
Crew::Crew(int n) {
    for (int i = 1; i < n; i++) threads.emplace_back([this, i, n] {
        int seen = 0;
        while (true) {
            const std::function<void(int, int)>* f; { std::unique_lock l(m); cv.wait(l, [&] { return stop || turn != seen; }); if (stop) return; seen = turn; f = job; }
            (*f)(i, n); { std::lock_guard l(m); if (!--busy) done.notify_one(); }
        } });
}
Crew::~Crew() { { std::lock_guard l(m); stop = true; } cv.notify_all(); for (auto& t : threads) t.join(); }
void Crew::run(const std::function<void(int, int)>& f) {
    const int n = (int)threads.size() + 1; { std::lock_guard l(m); job = &f; busy = n - 1; turn++; } cv.notify_all();
    f(0, n); std::unique_lock l(m); done.wait(l, [&] { return !busy; });
}

/** 1 is white of a normal film (203 nits). Up to the knee nothing changes, above it bright light is squeezed in softly. */
static double squeeze(double x) { const double knee = .55; return x <= knee ? x : knee + (1 - knee) * (1 - std::exp(-(x - knee) / (1 - knee))); }
ToneMap::ToneMap(Kind k) {
    for (int i = 0; i < 1024; i++) {
        double e = std::clamp((i - 64) / 876.0, 0.0, 1.0), x, seen;       // x: light in the scene of the colours, seen: how bright it is on the screen
        if (k == PQ) { double p = std::pow(e, 1 / 78.84375); x = 10000 * std::pow(std::max(p - .8359375, 0.0) / (18.8515625 - 18.6875 * p), 1 / .1593017578125) / 203; seen = x; }
        else { x = e <= .5 ? e * e / 3 : (std::exp((e - .55991073) / .17883277) + .28466892) / 12; seen = 1000 * std::pow(x, 1.2) / 203; }
        light[i] = (float)x; gain[i] = x > 1e-9 ? (float)(squeeze(seen) / x) : k == PQ ? 1.f : 0.f;
    }
    for (int i = 0; i <= 4096; i++) out8[i] = (uint8_t)std::lround(255 * std::pow(i / 4096.0, 2 / 2.2));       // of the square root, so dark parts stay smooth
}
void ToneMap::rows(const uint8_t* const src[3], const int stride[3], int w, int from, int to, uint32_t* out, int pitch, bool blueFirst) const {
    const int rs = blueFirst ? 16 : 0, bs = 16 - rs;
    for (int y = from; y < to; y++) {
        auto* Y = (const uint16_t*)(src[0] + (size_t)y * stride[0]); auto* U = (const uint16_t*)(src[1] + (size_t)y * stride[1]); auto* V = (const uint16_t*)(src[2] + (size_t)y * stride[2]); uint32_t* o = out + (size_t)y * pitch;
        for (int x = 0; x < w; x++) {
            int l = Y[x], u = (int)U[x] - 512, v = (int)V[x] - 512;         // colour is spread over 896 steps, brightness over 876; * 65536
            int r = std::clamp(l + ((94482 * v + 32768) >> 16), 0, 1023), g = std::clamp(l - ((10543 * u + 36609 * v + 32768) >> 16), 0, 1023), b = std::clamp(l + ((120548 * u + 32768) >> 16), 0, 1023);
            float k = gain[std::max(r, std::max(g, b))], R = light[r] * k, G = light[g] * k, B = light[b] * k;
            float c[3] = { 1.6605f * R - .5876f * G - .0728f * B, -.1246f * R + 1.1329f * G - .0083f * B, -.0182f * R - .1006f * G + 1.1187f * B };
            for (float& z : c) z = std::sqrt(std::min(std::max(z, 0.f), 1.f)) * 4096.f + .5f;
            o[x] = 0xFF000000u | (uint32_t)out8[(int)c[0]] << rs | (uint32_t)out8[(int)c[1]] << 8 | (uint32_t)out8[(int)c[2]] << bs;
        }
    }
}
}
