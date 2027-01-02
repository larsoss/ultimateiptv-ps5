// The licence of this device: a code from ultimateiptvapp.com, free or paid. Without internet the last answer counts.
#pragma once
#include "core/trakt.hpp"
namespace ui4 {
struct License {
    enum Status { Unknown, Trial, Active, Expired };
    std::string code, status, ended, url, price6, price12, priceLife, latest; long long trialEnds = 0, paidUntil = 0, offset = 0, checked = 0, notice = 0; bool tester = false, free = false, waits = false;     // times in milliseconds; waits: the trial starts with the first playlist
    bool take(const std::string& answer, long long nowMs);          // an answer of the server
    bool load(const std::string& json); std::string save() const;
    Status state(long long nowMs) const;
    int daysLeft(long long nowMs) const;
};
/** Is a (0.6.10) a later version than b (0.6.9)? */
bool laterVersion(const std::string& a, const std::string& b);
/** Has something been paid? Only asks, for a licence that has a code: often, so that a payment is seen at once. */
Request paidRequest(const License& l);
/** The maker left a message for this device (License::notice): fetch it, or say that it has been read. Only the device itself gets the text. */
/** Tells one step of the day, see usage.hpp. */
Request useRequest(const std::string& id, int step, bool trakt);
Request noticeRequest(const std::string& deviceId, long long read = 0);
/** hasList: a playlist has been loaded. Only yes or no, so that the free trial does not run before there is something to watch. */
Request licenseRequest(const License& l, const std::string& deviceId, const std::string& version, bool hasList = true, bool demo = false);          // demo: looked at the demo, still without a playlist
}
