// Providers put the country in front of a group: "NL | SPORT", "|BE| Kids", "[ALL] Netflix".
#pragma once
#include <set>
#include <string>
#include <vector>
namespace ui4 {
std::string groupCode(const std::string& group);                            // "NL", or empty
std::string countryName(const std::string& code, bool dutch);               // empty: not a country we know
/** Which groups to show. Empty: all of them. "-" stands for the groups without a country. */
struct GroupFilter {
    std::set<std::string> want, hide;                                       // hide: groups switched off one by one
    bool country(const std::string& group) const;                           // only the first choice
    std::set<std::string> lock; bool open = false;                          // behind the PIN; open: the PIN was given
    bool keep(const std::string& group) const { return country(group) && !hide.count(group) && (open || !lock.count(group)); }
    bool operator==(const GroupFilter& o) const { return want == o.want && hide == o.hide && lock == o.lock && open == o.open; }
    bool locked(const std::string& group) const { return !open && lock.count(group); }
    static bool adult(const std::string& group);
    static GroupFilter parse(const std::string& list);                      // "NL, BE"
    std::string text() const;
};
}
