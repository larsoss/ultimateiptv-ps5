// How the app reaches the provider: the name it gives itself, and the spare addresses of the same provider. Everything in the app keeps the
// first address, so favourites and what was watched do not depend on the server that happens to answer.
#pragma once
#include <mutex>
#include <string>
#include <vector>

namespace ui4 {
class Provider {
public:
    static constexpr int NAMES = 3;
    static const char* shown(int i);                                    // for the settings
    /** main: any address of the provider; spare: addresses with spaces, commas or lines between them. */
    void servers(const std::string& main, const std::string& spare);
    int count() const { std::lock_guard l(m); return (int)bases.size(); }
    int server() const { std::lock_guard l(m); return at; }
    void server(int i) { std::lock_guard l(m); at = bases.empty() ? 0 : i % (int)bases.size(); }
    std::string route(const std::string& url) const;                    // the same address, on the server in use

    void choose(int name, int worked) { std::lock_guard l(m); fixed = name >= 0 && name < NAMES ? name : -1; now = good = fixed >= 0 ? fixed : worked >= 0 && worked < NAMES ? worked : 0; }     // name -1: find out
    bool automatic() const { std::lock_guard l(m); return fixed < 0; }
    int name() const { std::lock_guard l(m); return now; }
    void name(int i) { std::lock_guard l(m); if (fixed < 0) now = i % NAMES; }
    void works() { std::lock_guard l(m); good = now; }                  // the provider gave what was asked
    int worked() const { std::lock_guard l(m); return good; }
    std::string agent() const;
private:
    mutable std::mutex m; std::vector<std::string> bases; int at = 0, fixed = -1, now = 0, good = 0;
};
extern Provider provider;
/** "http://host:port" of an address, or empty. */
std::string baseOf(std::string url);
/** Another name may help: the server answered, but does not want us. Not for "not found" and "too many requests". */
inline bool turnedAway(int status) { return status >= 400 && status < 500 && status != 404 && status != 429; }
}
