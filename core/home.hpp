// Home Assistant, for who has it: the add-on of Ultimate IPTV can start a channel or a film here and sees what is on. The app looks for the
// add-on itself and only asks it questions, nothing on the console is open for the network. Without it everything in the app works as well.
#pragma once
#include "core/http.hpp"
#include <string>
#include <vector>
namespace ui4 {
struct Home {
    std::string address, token, id, name;                       // address: http://192.168.1.10:8765
    bool linked() const { return !address.empty() && !token.empty(); }
    bool load(const std::string& json); std::string save() const;
};
struct HomeOrder { std::string topic, text; };                  // "set_channel", "command", "vod/play", "notify"

/** Addresses of the home network, the usual places first: 192.168.1.20 -> 192.168.1.2, … */
std::vector<std::string> homeHosts(const std::string& own);
/** The address of the add-on, or empty. Asks every address of the network once, a few seconds in all. */
std::string findHome(const std::string& own, int port, const std::atomic<bool>* stop);
/** "192.168.1.10" as somebody types it -> "http://192.168.1.10:8765"; empty when it is no address. */
std::string homeAddress(std::string typed);

/** device: a number for this console that has nothing to do with the licence. */
Request homeRegister(const Home& h, const std::string& device, const std::string& version);
struct HomeAnswer { std::string code; bool linked = false; };    // code: to confirm in Home Assistant
HomeAnswer homeRegistered(const std::string& body, Home& h);
/** say: pairs of topic and JSON. wait: how many seconds the add-on may keep the question until there is an order. */
Request homeLink(const Home& h, const std::vector<HomeOrder>& say, int wait, bool bye = false);
std::vector<HomeOrder> homeOrders(const std::string& body, std::string* name = nullptr);
/** "volume 40", "pause" or {"command":"seek","value":30}. */
struct HomeCommand { std::string name, value; double number = 0; bool has = false; };
HomeCommand homeCommand(const std::string& text);

/** A name as somebody says or types it against the names in the playlist: "npo een" finds "NL | NPO 1 HD". 0..1. */
double likeness(const std::string& asked, const std::string& name);
/** The best of a list, -1 when nothing comes close; like: names that look like it, for "did you mean". */
int findName(const std::string& asked, const std::vector<const std::string*>& names, std::vector<int>* like = nullptr);
}
