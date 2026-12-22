#pragma once
// What there was in a given year: phones to call on and film with, a number to
// dial, satellites to steer by, what a dollar bought, and what people made of
// a car in the air. Year 0 is today throughout (as in WorldSettings::year).
//
// Where each date comes from, and which are guesses: docs/springfield/SOURCES.md.

#include "ShockingEvents.h"

#include <string>
#include <vector>

namespace sandbox::era {

constexpr int kMobileCalls = 1996; // people talking on a cell phone in the street are nothing odd
constexpr int kTexting = 2003;     // ... or typing on one
constexpr int kFilming = 2008;     // a phone that films is in enough pockets to be held up
constexpr int kEmergencyNumber = 1968; // the first 911 call in the country
constexpr int kSatnav = 2002;      // a moving map with you on it
constexpr int kJogging = 1967;     // running for the fun of it
constexpr int kBottledWater = 1990;// a plastic bottle of water in the hand
constexpr int kThrowaway = 1970;   // plastic bags, printed cups and takeaway boxes in the gutter
constexpr int kLiveTrucks = 1975;  // a TV station sends a truck and goes live from the street

inline bool since(int year, int first) { return year == 0 || year >= first; }
inline bool mobileCalls(int year) { return since(year, kMobileCalls); }
inline bool texting(int year) { return since(year, kTexting); }
inline bool filming(int year) { return since(year, kFilming); }
inline bool emergencyNumber(int year) { return since(year, kEmergencyNumber); }
inline bool satnav(int year) { return since(year, kSatnav); }

// What things cost then, as a share of what they cost today (1 in year 0):
// the consumer price index. 1955 is about 0.08.
float priceLevel(int year);
// A price of today's as that year would have it: whole dollars, never less than one.
int price(int today, int year);

// A line written for today, as someone in `year` would put it: no phone, no 911.
std::string said(const char* line, int year);

// What people say about it on `date` (YYYYMMDD; 0 = today). Empty: the event's own lines do.
std::vector<const char*> lines(Shock kind, int date);

} // namespace sandbox::era
