// The licence of this device: a code from ultimateiptvapp.com, free or paid. Without internet the last answer counts.
#pragma once
#include "core/trakt.hpp"
namespace ui4 {
struct License {
    enum Status { Unknown, Trial, Active, Expired };
    std::string code, status, ended, url, price6, price12, priceLife; long long trialEnds = 0, paidUntil = 0, offset = 0, checked = 0; bool tester = false, free = false;     // times in milliseconds
    bool take(const std::string& answer, long long nowMs);          // an answer of the server
    bool load(const std::string& json); std::string save() const;
    Status state(long long nowMs) const;
    int daysLeft(long long nowMs) const;
};
Request licenseRequest(const License& l, const std::string& deviceId, const std::string& version);
}
