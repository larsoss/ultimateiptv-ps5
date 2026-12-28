// Setting up with a phone over the website, for where the app may not have a page of its own on the network. What is filled in stays there
// only until the app fetches it.
#pragma once
#include <string>
#include <vector>
namespace ui4 {
struct PhonePage { std::string id, secret, url; };
struct PhoneAnswer { std::string url, user, pass, groups, osKey, backup; bool xtream = false, same = false;     // same: the playlist stays as it is
    };
std::string phoneRequest(const std::string& lang, bool hasList, bool hasKey, bool hasBackup = false);     // body for POST …/api/v1/setup; never the playlist itself
bool phonePage(const std::string& answer, PhonePage& p);
std::vector<PhoneAnswer> phoneAnswers(const std::string& answer);
}
