#pragma once
// The empire's phone apps (they plug into Teo's Plumm Ego through phone::PhoneApp):
//
//   * Zellout: Shy Town's real-estate app. Listings by kind (homes,
//     safehouses, garages for rent, businesses, nightclubs, and the
//     off-market deals nobody advertises), sorted nearest, cheapest or
//     dearest; a page per place with what it costs, what it keeps, what it
//     earns and washes; buy, sell, wash money there, GPS to it.
//   * Chased: the bank. Checking (clean), cash on you, the dirty stash, net
//     worth; deposits and withdrawals at a branch; recent activity; the
//     Internal Revenue Circus's interest in you.

#include <memory>

namespace sandbox::phone { class PhoneApp; }

namespace sandbox::empire {

class Empire;

std::unique_ptr<phone::PhoneApp> makeZellout(Empire& empire);
std::unique_ptr<phone::PhoneApp> makeChased(Empire& empire);

} // namespace sandbox::empire
