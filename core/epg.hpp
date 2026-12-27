// The TV guide: from the provider per channel, or from an XMLTV file.
#pragma once
#include "core/json.hpp"
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>
namespace ui4 {
struct Program { long long start = 0, end = 0, local = 0; std::string title, text; bool archive = false; };      // unix seconds; local: the start on the clock of the server
using Programs = std::vector<Program>;
Programs parseEpg(const Json& answer);                                                      // get_short_epg, get_simple_data_table
void parseXmltv(std::string_view xml, const std::set<std::string>& ids, long long from, long long to, std::map<std::string, Programs>& out);
const Program* programAt(const Programs& l, long long t);                                   // nullptr: nothing known
std::string base64(const std::string& s);                                                   // decodes
/** Watching back: an address of the channel -> the same channel, from minute `skip` of a programme. Empty: not possible. */
std::string archiveUrl(const std::string& channel, const Program& p, int skip);
}
