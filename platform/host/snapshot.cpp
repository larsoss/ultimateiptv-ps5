// Draws every screen with a playlist file and writes them as pictures: snapshot <list.m3u> <folder> [language]
#include "ui/app.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "third_party/stb_image_write.h"
using namespace ui4;
static std::string readFile(const std::string& p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
int main(int n, char** v) {
    if (n < 3) return std::puts("snapshot <list.m3u> <folder> [language]"), 2;
    Fonts fonts; if (!fonts.load("assets/fonts")) return std::puts("fonts missing"), 1;
    std::unordered_map<std::string, std::shared_ptr<Image>> pics;
    App a({ [&](const std::string& u) { auto i = pics.find(u); return i != pics.end() ? i->second : pics[u] = Image::decode(readFile(u)); }, nullptr, nullptr, nullptr, nullptr, nullptr, [] { return 20LL * 3600 + 41 * 60; }, nullptr });
    if (n > 3) a.setLanguage(v[3]);
    Library l = parseM3u(readFile(v[1])); std::printf("%zu channels, %zu movies, %zu series\n", l.live.size(), l.movies.size(), l.series.size());
    if (!l.series.empty()) { auto& e = l.series[0].episodes; a.history.setPosition(e[0].id, 2690, 2700, 9); if (e.size() > 1) a.history.setPosition(e[1].id, 900, 2700, 10); }
    if (l.movies.size() > 2) a.history.setPosition(l.movies[2].id, 3000, 6000, 8);
    a.setLibrary(l); Canvas c(1920, 1080, fonts);
    auto shot = [&](const char* name) {
        auto t = std::chrono::steady_clock::now(); a.draw(c); a.draw(c); double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / 2;
        std::vector<uint8_t> rgbs; for (int i = 0; i < 1920 * 1080; i++) { uint32_t p = c.pixels()[i]; rgbs.insert(rgbs.end(), { (uint8_t)(p >> 16), (uint8_t)(p >> 8), (uint8_t)p }); }
        stbi_write_png((std::string(v[2]) + "/" + name + ".png").c_str(), 1920, 1080, 3, rgbs.data(), 1920 * 3); std::printf("%-10s %.0f ms\n", name, ms); };
    auto K = [&](std::initializer_list<Key> k) { for (Key x : k) a.key(x); };
    shot("1-menu"); K({ Key::Ok }); shot("2-movies"); K({ Key::Ok }); shot("3-movie"); K({ Key::Back, Key::Back, Key::Right, Key::Ok }); shot("4-series"); K({ Key::Ok, Key::Down }); shot("5-episodes");
    K({ Key::Up, Key::Back, Key::Back, Key::Right, Key::Ok, Key::Right }); shot("6-live"); K({ Key::Categories }); shot("7-categories");
}
