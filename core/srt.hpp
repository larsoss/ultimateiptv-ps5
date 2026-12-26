// Subtitles: .srt and .vtt.
#pragma once
#include <string>
#include <string_view>
#include <vector>
namespace ui4 {
struct Cue { int from = 0, to = 0; std::string text; };     // milliseconds
std::vector<Cue> parseSubtitles(std::string_view text);
const Cue* cueAt(const std::vector<Cue>& cues, int ms);
}
