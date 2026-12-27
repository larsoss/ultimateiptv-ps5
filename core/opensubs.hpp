// Subtitles from OpenSubtitles.com.
#pragma once
#include "core/trakt.hpp"
namespace ui4 {
struct FoundSubtitle { long long file = 0; std::string name; };
std::vector<FoundSubtitle> findSubtitles(const Fetch& f, const std::string& key, const Title& t, const std::string& lang, std::string& error);
/** The text of the file. error "limit": no more downloads today. */
std::string getSubtitle(const Fetch& f, const std::string& key, long long file, std::string& error);
}
