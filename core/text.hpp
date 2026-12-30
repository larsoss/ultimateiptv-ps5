// Text helpers: case-insensitive matching, UTF-8, titles.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ui4 {
std::string trim(std::string_view s);
std::string lower(std::string_view s);                       // ASCII + Latin-1 letters in UTF-8
bool endsWith(std::string_view s, std::string_view end);
/** Arabic: the letters joined and in the order they are drawn, from left to right. Other text stays as it is. */
/** fromRight: a line on a screen in Arabic. A line that starts in Arabic is one as well. */
std::string drawOrder(std::string_view s, bool fromRight = false);
uint32_t nextCodepoint(std::string_view s, size_t& i);       // advances i; 0xFFFD for broken bytes
std::string titleKey(std::string_view title);                // "The Matrix (1999)" -> "matrix": same title, other copy
struct Episode { int season = 0, number = 0; std::string series; };
bool parseEpisode(std::string_view title, Episode& out);     // "Show S01E02 Name"
/** What the episode itself is called: "Show (2020) S01E02 - Name" is "Name", and nothing when only the series and the number are there. */
std::string episodeName(std::string_view title, std::string_view series);
int yearOf(std::string_view title);                          // "(1999)" -> 1999, otherwise 0
std::string withoutYear(std::string_view title);
}
