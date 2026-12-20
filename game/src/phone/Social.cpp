#include "phone/Social.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::phone {

namespace {

using events::CityEvent;
using events::Kind;

constexpr size_t kMaxNews = 80;
constexpr size_t kMaxPosts = 160;      // per network
constexpr float kBannerGap = 40.0f;    // game seconds between two banners (breaking news jumps it)

// ---- The people posting --------------------------------------------------------------

enum class Who : uint8_t { Local, Scanner, Official, Influencer, Crank };
struct Account {
    const char* handle;
    const char* name;
    uint32_t color;
    Who who;
    bool verified;
};

const std::vector<Account>& accounts()
{
    static const std::vector<Account> list = {
        // The city's own feeds.
        {"@ShyTownTrib", "Shy Town Tribulation", 0x1c2433, Who::Official, true},
        {"@WGUN9", "WGUN Channel 9", 0xc8102e, Who::Official, true},
        {"@ShyTownPD", "Shy Town Police", 0x22407a, Who::Official, true},
        {"@CrookScanner", "Crook County Scanner", 0x3b3f46, Who::Scanner, false},
        {"@ShyTownFireWire", "Shy Town Fire Wire", 0xb5361f, Who::Scanner, false},
        {"@TardyAlerts", "Constantly Tardy Alerts", 0x0b6fb8, Who::Official, true},
        // People.
        {"@pilsnerpaula", "Paula Mendez", 0xd95f43, Who::Local, false},
        {"@63rdandvibes", "Dre Coleman", 0x6b4fbb, Who::Local, false},
        {"@bungalowbelt_bob", "Bob Wojcik", 0x5b7a3a, Who::Local, false},
        {"@lakeshore_lena", "Lena Park", 0x2e8fa8, Who::Local, false},
        {"@grubsfan1908", "Marty Kowal", 0x0e3386, Who::Local, false},
        {"@beefjuice_dan", "Dan Ferraro", 0x9a4a1c, Who::Local, false},
        {"@southsidesal", "Sal Vitale", 0x444b55, Who::Local, false},
        {"@nightshift_tasha", "Tasha Greene", 0xc2487e, Who::Local, false},
        {"@cabbie_ahmed", "Ahmed Qureshi", 0xe0a100, Who::Local, false},
        {"@humboldt_hector", "Hector Ruiz", 0x1f8a5e, Who::Local, false},
        {"@wickerparkwill", "Will Tran", 0x7d8c99, Who::Local, false},
        {"@austen_auntie", "Gloria Banks", 0xa23b72, Who::Local, false},
        {"@chatterham_chris", "Chris Odom", 0x3d6fb6, Who::Local, false},
        {"@logansquaremo", "Mo Haddad", 0x8c6d3f, Who::Local, false},
        {"@rogerspark_ro", "Rosalind Fry", 0x5e9c76, Who::Local, false},
        {"@dibs_enforcer", "Frank Nowak", 0x6e6e6e, Who::Local, false},
        {"@potholepatrol", "Jen Alvarez", 0xf28c28, Who::Local, false},
        {"@loopcommuter", "Priya Shah", 0x4a5fc1, Who::Local, false},
        {"@deepdishdenier", "Ethan Brooks", 0xb83b3b, Who::Local, false},
        {"@rat_alley_report", "Lou Pinkney", 0x777044, Who::Local, false},
        {"@el_rider_42", "Keisha Monroe", 0x2b9aa0, Who::Local, false},
        {"@bridgeport_bev", "Bev Kolar", 0x9b6fb0, Who::Local, false},
        {"@uptown_omar", "Omar Price", 0x1d6e8c, Who::Local, false},
        {"@lawnview_lucy", "Lucy Brennan", 0xc77d1a, Who::Local, false},
        {"@villita_vero", "Veronica Salas", 0xe2455b, Who::Local, false},
        {"@alderwatch", "Kim Szabo", 0x50616b, Who::Local, false},
        // People who know what's REALLY going on.
        {"@truth_about_pemberton", "Ray Gunderson", 0x2f2f2f, Who::Crank, false},
        {"@redlineplanwatch", "Stop The Redline Plan", 0x8b1a1a, Who::Crank, false},
        // Flexagram's regulars.
        {"@kaskaw.kayla", "Kayla Voss", 0xe86fa5, Who::Influencer, true},
        {"@shytownsnacks", "Jordan Lim", 0xf0a030, Who::Influencer, true},
        {"@lakefront.lifts", "Marcus Hale", 0x3a8dde, Who::Influencer, false},
        {"@nightowl.nadia", "Nadia Reyes", 0x8a3ffc, Who::Influencer, true},
        {"@rimsandrumors", "Tony Baptiste", 0x2c2c2c, Who::Influencer, false},
        {"@skyline.sasha", "Sasha Petrov", 0x4fb0c6, Who::Influencer, true},
        {"@beanandbrick", "Cole Avery", 0x7b5034, Who::Influencer, false},
        {"@streetwear.shy", "Andre Mills", 0xd94f30, Who::Influencer, false},
    };
    return list;
}

const Account& account(const char* handle)
{
    for (const Account& a : accounts())
        if (std::string(a.handle) == handle)
            return a;
    return accounts().front();
}

// ---- Text helpers ----------------------------------------------------------------------

std::string replaceAll(std::string s, const std::string& key, const std::string& value)
{
    for (size_t at = s.find(key); at != std::string::npos; at = s.find(key, at + value.size()))
        s.replace(at, key.size(), value);
    return s;
}

std::string clock(float hour)
{
    hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    int h = int(hour);
    const int m = std::min(59, int((hour - float(h)) * 60.0f));
    const bool pm = h >= 12;
    h %= 12;
    if (h == 0)
        h = 12;
    char buf[16];
    std::snprintf(buf, sizeof buf, "%d:%02d %s", h, m, pm ? "PM" : "AM");
    return buf;
}

// "shortly after 9 p.m.", "around midnight", "just before 6 a.m."
std::string hourPhrase(float hour)
{
    hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    const int h = int(hour);
    const float m = (hour - float(h)) * 60.0f;
    auto name = [](int h24) {
        if (h24 == 0 || h24 == 24)
            return std::string("midnight");
        if (h24 == 12)
            return std::string("noon");
        return std::to_string(h24 % 12 == 0 ? 12 : h24 % 12) + (h24 < 12 ? " a.m." : " p.m.");
    };
    if (m < 15.0f)
        return "shortly after " + name(h);
    if (m > 45.0f)
        return "just before " + name((h + 1) % 24);
    return "around " + name(h) + (m < 30.0f ? "" : "-thirty");
}

std::string capital(std::string s)
{
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = char(s[0] - 'a' + 'A');
    return s;
}

std::string lower(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return s;
}

// Text in a save line: no field or line separators.
std::string clean(const std::string& s)
{
    std::string o = s;
    for (char& c : o)
        if (c == '|' || c == '^' || c == '~' || c == '\n' || c == '\r')
            c = '/';
    return o;
}

std::vector<std::string> splitOn(const std::string& s, char sep)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}

// "a man, 20s, slim, dark hair, red hoodie..." -> the start of it, for a headline.
std::string shortSuspect(const std::string& suspect)
{
    if (suspect.empty())
        return "";
    std::string s = suspect;
    const size_t semi = s.find(';');
    if (semi != std::string::npos)
        s = s.substr(0, semi);
    // Keep it to about three details.
    int commas = 0;
    for (size_t i = 0; i < s.size(); ++i)
        if (s[i] == ',' && ++commas == 3)
            return s.substr(0, i);
    return s;
}

bool mentionsCar(const std::string& suspect) { return suspect.find(';') != std::string::npos; }

// The part after the street (the district) of a radioPlace.
std::string districtPart(const std::string& place)
{
    const size_t c = place.rfind(", ");
    return c == std::string::npos ? place : place.substr(c + 2);
}

std::string streetPart(const std::string& place)
{
    const size_t c = place.rfind(", ");
    return c == std::string::npos ? place : place.substr(0, c);
}

// The first street named ("Halsted near Madcap Street" -> "Halsted").
std::string mainStreet(const std::string& place)
{
    std::string s = streetPart(place);
    for (const char* cut : {" near ", " and "}) {
        const size_t at = s.find(cut);
        if (at != std::string::npos)
            s = s.substr(0, at);
    }
    return s;
}

const char* crimeNoun(Kind k)
{
    switch (k) {
    case Kind::Shooting: return "shooting";
    case Kind::Gunpoint: return "armed confrontation";
    case Kind::Fight: return "assault";
    case Kind::Carjacking: return "carjacking";
    case Kind::HitAndRun: return "hit-and-run";
    case Kind::Crash: return "crash";
    case Kind::Robbery: return "armed robbery";
    case Kind::Manhunt: return "manhunt";
    case Kind::Shootout: return "shootout with police";
    case Kind::Arrest: return "arrest";
    case Kind::Escape: return "escape";
    case Kind::Killed: return "deadly standoff";
    case Kind::Explosion: return "explosion";
    case Kind::Army: return "Guard deployment";
    case Kind::Sighting: return "sighting";
    case Kind::Fire: return "fire";
    default: return "incident";
    }
}

// ---- What people post ------------------------------------------------------------------

// Witnesses, within a minute or two. {street} {district} {place}
const std::vector<const char*>& witnessLines(Kind k)
{
    static const std::vector<const char*> shooting = {
        "just heard like six shots on {street}. everybody get inside",
        "those were NOT fireworks. {district} stay in tonight",
        "gunshots near {street} again. I am so tired",
        "Shots fired by {street}, people running everywhere. Pray for whoever that was",
        "heard pop pop pop from my kitchen in {district}. dog is under the bed",
        "is anyone else hearing shots around {street} or am I losing it",
        "my whole block in {district} just hit the floor. what is going on",
    };
    static const std::vector<const char*> gunpoint = {
        "some guy waving a gun around on {street} rn. stay away",
        "Dude just pulled a piece on {street} in broad daylight. {district} is wild",
        "everybody on {street} just scattered, guy with a gun. calling it in",
        "saw a man with a gun near {street}. cops better hurry",
        "cannot believe what I just saw on {street}. a GUN. at {hour}",
    };
    static const std::vector<const char*> fight = {
        "full on fistfight on {street} lmao somebody's going to the hospital",
        "two guys throwing hands outside the 7-Elevated on {street}",
        "a man just got knocked OUT on {street}. {district} on a {day}",
        "watched a guy get absolutely rocked near {street}. no words",
        "there's a fight on {street} and the whole block is filming instead of helping",
        "dude got jumped on {street}, somebody call an ambulance",
    };
    static const std::vector<const char*> carjacking = {
        "some guy just YANKED a driver out of their car on {street}",
        "carjacking on {street}. right in front of me. they took off in it",
        "watched someone get pulled out of their car in {district}. lock your doors y'all",
        "guy hopped in somebody's car at the light on {street} and floored it",
    };
    static const std::vector<const char*> hitandrun = {
        "car just hit someone on {street} and KEPT GOING",
        "hit and run on {street}. they didn't even slow down. somebody get the plate",
        "a person got run down by a car in {district}. driver gone. absolutely sick",
        "someone's lying in the street on {street}, the car just drove off",
    };
    static const std::vector<const char*> crash = {
        "massive crash on {street}, glass everywhere",
        "two cars just smashed into each other at {street}. everyone ok?",
        "car wreck in {district}, traffic backed up for blocks",
        "just watched someone total their car on {street}. how do you even do that",
    };
    static const std::vector<const char*> robbery = {
        "something going down at a store on {street}, cops pulling up",
        "alarm going off nonstop on {street} and cops with rifles out. robbery??",
        "they just robbed a place on {street}. I was in line for a coffee",
        "whole block of {street} taped off. heard it was a holdup",
    };
    static const std::vector<const char*> explosion = {
        "WHAT WAS THAT. huge boom in {district}, my windows shook",
        "explosion near {street}. there's black smoke everywhere",
        "something just blew up in {district}. like actually blew up",
        "a car just exploded on {street} I'm shaking",
    };
    static const std::vector<const char*> fire = {
        "big fire on {street}, smoke you can see from the Loop",
        "fire trucks screaming down {street}. something's burning bad",
        "you can smell the smoke all over {district}",
    };
    static const std::vector<const char*> shootout = {
        "cops are shooting it out with someone on {street}. GET DOWN",
        "officer down?? the radio is going crazy about {district}",
        "every cop in the city is headed for {street} right now",
    };
    static const std::vector<const char*> arrest = {
        "they got him!! cops just tackled a guy on {street}",
        "whoever they were chasing just got cuffed on {street}. like 15 squad cars",
        "it's over. they arrested somebody in {district}, whole block came out to watch",
    };
    static const std::vector<const char*> killed = {
        "cops just shot somebody on {street}. it's bad",
        "I think it's over in {district}. ambulance is just sitting there. not rushing",
    };
    static const std::vector<const char*> escape = {
        "helicopter finally left {district}. guess they lost him",
        "cops packing up in {district}. so did they get him or not",
        "3 hours of sirens in {district} and nobody got arrested? ok",
    };
    static const std::vector<const char*> none = {};
    switch (k) {
    case Kind::Shooting: return shooting;
    case Kind::Gunpoint: return gunpoint;
    case Kind::Fight: return fight;
    case Kind::Carjacking: return carjacking;
    case Kind::HitAndRun: return hitandrun;
    case Kind::Crash: return crash;
    case Kind::Robbery: return robbery;
    case Kind::Explosion: return explosion;
    case Kind::Fire: return fire;
    case Kind::Shootout: return shootout;
    case Kind::Arrest: return arrest;
    case Kind::Killed: return killed;
    case Kind::Escape: return escape;
    default: return none;
    }
}

// The scanner accounts, relaying the police radio. {desc} {stars}
const std::vector<const char*>& scannerLines(Kind k)
{
    static const std::vector<const char*> manhunt = {
        "Units converging on {district}. Suspect described as {desc}.",
        "SPD searching the area of {street} for a suspect: {desc}. Avoid the area.",
        "Multiple units responding to {district}. Air support requested. Suspect: {desc}.",
        "Perimeter being set up around {street}. Suspect last seen {heading}.",
    };
    static const std::vector<const char*> army = {
        "This is not a drill: National Guard convoy reported on {street}. Shelter in place in {district}.",
        "Fort Ironclad units deployed in Shy Town. Military vehicles in {district}.",
    };
    static const std::vector<const char*> shootout = {
        "OFFICER DOWN call in {district}. All available units.",
        "Shots fired at officers near {street}. Every unit in the district rolling.",
    };
    static const std::vector<const char*> sighting = {
        "Officers checking a social media post that places the suspect near {street}.",
        "Units redirected to {district} after the suspect was spotted online. Yes, really.",
    };
    static const std::vector<const char*> arrest = {
        "Suspect in custody in {district}. Units clearing.",
    };
    static const std::vector<const char*> escape = {
        "Search in {district} called off. Suspect not located.",
    };
    static const std::vector<const char*> fire = {
        "Still and box alarm, {street}. Engines responding.",
        "Working fire reported in {district}. Avoid {street}.",
    };
    static const std::vector<const char*> none = {};
    switch (k) {
    case Kind::Manhunt: return manhunt;
    case Kind::Army: return army;
    case Kind::Shootout: return shootout;
    case Kind::Sighting: return sighting;
    case Kind::Arrest: return arrest;
    case Kind::Escape: return escape;
    case Kind::Fire:
    case Kind::Explosion: return fire;
    default: return none;
    }
}

// The rest of the city, going on about its day.
struct Chatter {
    const char* text;
    int when; // 0 any, 1 morning (6-10), 2 midday (11-15), 3 evening (16-21), 4 late night (22-4)
    const char* weather; // "" any, else a word that must be in SocialContext::weather ("rain", "snow"...), "cold", "hot"
};
const std::vector<Chatter>& chatterLines()
{
    static const std::vector<Chatter> list = {
        {"Constantly Tardy Authority bus just drove past me with the sign saying NOT IN SERVICE. third one", 1, ""},
        {"the Ryland Expressway at this hour is a punishment from god", 1, ""},
        {"El stopped between stations for 20 minutes. no announcement. love this city", 1, ""},
        {"Drunkin' Donuts line is out the door and it's 7 AM. who ARE you people", 1, ""},
        {"got a $75 parking ticket at 7:58. sign says 8. the Dept of Fine-ance never sleeps", 1, ""},
        {"Kennerly inbound is a parking lot. again. forever", 1, ""},
        {"Portly's beef, dipped, hot peppers. lunch is solved", 2, ""},
        {"whoever keeps leaving the Bureau of Rodent Relations flyers in my door: the rats are winning", 2, ""},
        {"pothole on Devour Avenue just ate my hubcap. it's living there now", 0, ""},
        {"if you put ketchup on a Shy Town hot dog I will see you in court", 0, ""},
        {"the Grubs are gonna break my heart again this year and I'm gonna let them", 0, ""},
        {"Stox fans and Grubs fans should never be in the same bar. learned that tonight", 3, ""},
        {"Bullies won!! horns going all over the West Side", 3, ""},
        {"Bores lost by 3. I'm not okay. nobody in this city is okay", 3, ""},
        {"third construction crew on my block this month. what are they BUILDING", 2, ""},
        {"my alderman's office: closed. his car outside Portly's: open", 2, ""},
        {"Sterling Pemberton bought ANOTHER block in Pilsner. who is stopping this man", 0, ""},
        {"every time Pemberton says 'revitalization' a family gets an eviction notice", 0, ""},
        {"sunset over the lake tonight is unreal. I forgive this city for everything", 3, ""},
        {"3 AM in Shy Town hits different", 4, ""},
        {"why is there a guy walking a cat on a leash down Halsted at 2 AM. respect", 4, ""},
        {"bar closes at 2, the hot dog stand closes at 3, I close at 4", 4, ""},
        {"sirens every 10 minutes tonight. what is going on out there", 4, ""},
        {"neighbor's car alarm has been going for 40 minutes. I know your name, Greg", 4, ""},
        {"the El at night: half the car asleep, one guy eating soup", 4, ""},
        {"it's raining sideways. Lake Kaskaw said no", 0, "rain"},
        {"forgot my umbrella. didn't matter, the wind would've taken it", 0, "rain"},
        {"Lower Wacky Drive is the only dry street in the city rn", 0, "rain"},
        {"thunder just shook my whole two-flat", 0, "storm"},
        {"the sky over the lake is a color I don't like", 0, "storm"},
        {"lake effect snow: 2 inches on my side of the street, nothing on the other", 0, "lake effect"},
        {"snow's coming down hard. dibs chairs are out. the war begins", 0, "snow"},
        {"to whoever moved my dibs chair: I have your plate", 0, "snow"},
        {"salt trucks finally on my street. it's a miracle", 0, "snow"},
        {"can't see the end of the block. blizzard mode activated", 0, "blizzard"},
        {"so cold my car door froze shut. took the El. the El was also frozen", 0, "cold"},
        {"wind chill is a lie the city tells to keep us humble", 0, "cold"},
        {"hydrant's open on my street, every kid in the neighborhood is out", 0, "hot"},
        {"too hot to exist. heading to the lakefront like everyone else", 0, "hot"},
        {"fog so thick on Lake Shore you can't see the Fears Tower", 0, "fog"},
        {"the top of Wheelie's Tower is gone. fog ate it", 0, "fog"},
        {"perfect day. 100% lakefront path weather", 0, "clear"},
        {"grey again. Shy Town sky has two settings and this is one of them", 0, "overcast"},
        {"someone parked across two spaces at Jewel-Oh-No and I'm writing them a letter", 2, ""},
        {"the line at the Secretary of State facility is a multi-generational experience", 1, ""},
        {"Home Deposit on a Saturday is a contact sport", 2, ""},
        {"new place on Mildew Avenue charges $19 for toast. Wicker Park is over", 2, ""},
        {"watched a coyote trot down my alley like he pays rent", 4, ""},
        {"rats in my alley are big enough to ride now", 0, ""},
        {"just a reminder that deep dish is a casserole", 0, ""},
        {"the Bean, but make it a Bean emoji. no wait we don't have that", 2, ""},
        {"Channel 9 really sent a reporter to stand in the wind for 3 minutes to tell us it's windy", 0, ""},
        {"my landlord said the heat's 'on the way'. it's been on the way since October", 0, "cold"},
        {"cops just blew through the light on Western with no sirens. normal day", 0, ""},
        {"love how this city has 9 months of winter and 3 months of construction", 0, ""},
    };
    return list;
}

// Teo's own lines (Compose). {district} {street}
struct TeoLine {
    const char* text;
    int need; // 0 any, 1 wanted (risky), 2 near one of his crimes (risky), 3 driving, 4 late night, 5 rain/snow
};
const std::vector<TeoLine>& teoLines()
{
    static const std::vector<TeoLine> list = {
        {"Ma texted me 'did you eat' four times today. I'm 30", 0},
        {"Portly's beef, dipped hot. no notes", 0},
        {"somebody in {district} has played the same song for two hours. I know every word now", 0},
        {"the Grubs are going to ruin my life again and I'm here for it", 0},
        {"just walked past a guy arguing with a pigeon in {district}. pigeon was winning", 0},
        {"Shy Town, I love you, but your potholes are a hate crime", 0},
        {"if anyone needs me I'll be in {district} minding my business", 0},
        {"cops in this city couldn't find their own shoes lol", 1},
        {"anybody know a good spot to lay low in {district}? asking for a friend", 1},
        {"don't believe everything Channel 9 tells you", 1},
        {"helicopter's been following the wrong guy for twenty minutes. not me tho", 1},
        {"something crazy just went down in {district}. I'm out of here", 2},
        {"cop cars everywhere on {street}. glad I'm just passing through", 2},
        {"wild night in {district} and it isn't even over", 2},
        {"traffic on the Ryland is a crime scene. not literally. probably", 3},
        {"Shy Town drivers will cut you off and then wave like you're friends", 3},
        {"stuck behind a Tardy Authority bus. it's my life now", 3},
        {"3 AM in {district} and the city is still wide awake", 4},
        {"can't sleep. the El sounds like the ocean if you squint", 4},
        {"this weather is personal", 5},
        {"Lake Kaskaw sending everything it's got today", 5},
    };
    return list;
}

// Comments on Teo's posts.
const std::vector<const char*>& commentLines(bool hot)
{
    static const std::vector<const char*> normal = {
        "real", "this guy gets it", "lmao", "facts", "who asked", "W", "say less", "that's so {district} of you",
        "ok but where", "this is the most Shy Town thing I've read today", "you good?", "lol same",
    };
    static const std::vector<const char*> heat = {
        "bro the news is literally describing you rn",
        "isn't that the guy from Channel 9??",
        "delete this",
        "the jacket. THE JACKET. delete this",
        "my guy the cops have Flexagram too",
        "posting from the scene is crazy work",
        "screenshotted",
        "sir this is evidence",
    };
    return hot ? heat : normal;
}

const std::vector<const char*>& flexComments(bool hot)
{
    static const std::vector<const char*> normal = {
        "fire", "W fit", "who took this", "the lighting!!", "is that {district}??", "ok model", "clean",
        "we need more of these", "the city looks good on you", "lowkey iconic", "this filter tho",
    };
    static const std::vector<const char*> heat = {
        "wait isn't that where the thing happened",
        "bro the news is looking for someone in that exact fit",
        "posting this tonight of all nights??",
        "the cops are in the comments I can feel it",
        "delete. this. now.",
        "screenshotted for the detectives",
    };
    return hot ? heat : normal;
}

// NPC Flexagram posts: the picture and its caption.
struct FlexLine {
    const char* handle;
    Art art;
    const char* caption;
};
const std::vector<FlexLine>& flexLines()
{
    static const std::vector<FlexLine> list = {
        {"@skyline.sasha", Art::Skyline, "blue hour from the Addled Planetarium. never gets old"},
        {"@skyline.sasha", Art::Lakefront, "Lake Kaskaw doing that thing again"},
        {"@skyline.sasha", Art::Skyline, "Wheelie's Tower poking through the clouds"},
        {"@shytownsnacks", Art::Food, "Portly's Italian beef, dipped. 10/10, I'd get sauce on my shirt again"},
        {"@shytownsnacks", Art::Food, "hot dog, dragged through the garden. NO ketchup. we have rules here"},
        {"@shytownsnacks", Art::Food, "the hot dog cart on 26th in La Villita. reason I live here"},
        {"@lakefront.lifts", Art::Gym, "5 AM on the lakefront. the city is mine"},
        {"@lakefront.lifts", Art::Gym, "leg day. the stairs at Untied Station will be a problem"},
        {"@nightowl.nadia", Art::Neon, "Lincoln Squared after dark. you know where to find me"},
        {"@nightowl.nadia", Art::Neon, "last call is a suggestion"},
        {"@rimsandrumors", Art::Car, "spotted at a light on Devour Avenue. owner pls dm"},
        {"@rimsandrumors", Art::Car, "the paint on this thing in the sun. I need to sit down"},
        {"@beanandbrick", Art::Coffee, "oat cortado and a bungalow view. Sunday"},
        {"@beanandbrick", Art::Coffee, "new roaster in Pilsner. go before Pemberton buys it"},
        {"@streetwear.shy", Art::Street, "fit check on Mildew Avenue"},
        {"@streetwear.shy", Art::Street, "the El tracks are the best backdrop in the world"},
        {"@kaskaw.kayla", Art::Lakefront, "beach day at Okay-Coke Island. no notes"},
        {"@kaskaw.kayla", Art::Skyline, "rooftop season in Shy Town. you coming?"},
        {"@kaskaw.kayla", Art::Coffee, "morning routine (it's 2 PM)"},
    };
    return list;
}

template <class T>
const T& pick(const std::vector<T>& v, uint32_t r)
{
    return v[size_t(r % uint32_t(v.size()))];
}

int stableHash(const std::string& s)
{
    uint32_t h = 2166136261u;
    for (char c : s) {
        h ^= uint8_t(c);
        h *= 16777619u;
    }
    return int(h & 0x7fffffff);
}

} // namespace

const char* outletName(Outlet o) { return o == Outlet::Channel9 ? "WGUN CHANNEL 9" : "SHY TOWN TRIBULATION"; }
std::string districtOf(const std::string& place) { return districtPart(place); }
std::string streetOf(const std::string& place) { return streetPart(place); }

Social::Social() = default;

uint32_t Social::rnd()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return m_seed;
}

// ---- Reading the log ---------------------------------------------------------------------

void Social::readLog(const events::CityEventLog& log, const SocialContext& ctx)
{
    if (log.version() == m_seenVersion)
        return;
    m_seenVersion = log.version();
    for (const CityEvent& e : log.events()) {
        if (ctx.time - e.updated > 1800.0f)
            continue; // old news (a loaded game's log)
        // How big it is now: manhunts by stars, the rest by severity and how many called.
        const int level = e.kind == Kind::Manhunt ? e.stars : e.severity * 10 + std::min(e.callers, 9);
        auto it = std::find_if(m_covered.begin(), m_covered.end(), [&](const auto& c) { return c.first == e.id; });
        const bool fresh = it == m_covered.end();
        if (!fresh && it->second >= level)
            continue;
        const int before = fresh ? -1 : it->second;
        if (fresh)
            m_covered.push_back({e.id, level});
        else
            it->second = level;
        auto later = [&](float lo, float hi, int what) {
            Pending p;
            p.at = ctx.time + lo + (hi - lo) * rndf();
            p.event = e.id;
            p.what = what;
            p.variant = int(rnd() % 1000u);
            m_pending.push_back(p);
        };
        switch (e.kind) {
        case Kind::Manhunt:
            // The scanners pick it up at once; Channel 9 goes live at three stars and on every star after.
            if (fresh || e.stars > before)
                later(5.0f, 30.0f, 3);
            if (e.stars >= 3 && (fresh || e.stars > before))
                later(30.0f, 90.0f, 1);
            if (e.stars >= 4 && fresh)
                later(20.0f, 80.0f, 0); // the helicopter over the roofs
            break;
        case Kind::Army:
            later(2.0f, 10.0f, 3);
            later(10.0f, 40.0f, 1);
            later(240.0f, 480.0f, 2);
            break;
        case Kind::Arrest:
        case Kind::Escape:
        case Kind::Killed:
            if (!fresh)
                break;
            later(10.0f, 40.0f, 3);
            if (e.kind != Kind::Escape || e.stars >= 3)
                later(20.0f, 100.0f, 0);
            if (e.stars >= 4 || e.kind == Kind::Killed)
                later(40.0f, 120.0f, 1);
            if (e.stars >= 2)
                later(300.0f, 720.0f, 2);
            break;
        case Kind::Sighting:
            if (fresh)
                later(15.0f, 60.0f, 3);
            break;
        case Kind::Crash:
            if (fresh && (e.severity >= 2 || rnd() % 3u == 0u))
                later(20.0f, 90.0f, 0);
            break;
        default: {
            // A crime, a blast, a fire: the witnesses first...
            if (fresh) {
                const int posts = e.kind == Kind::Fight && e.severity <= 1 ? int(rnd() % 2u) : 1 + int(rnd() % 2u) + (e.callers >= 3 ? 1 : 0);
                for (int i = 0; i < posts; ++i)
                    later(12.0f + 35.0f * float(i), 70.0f + 50.0f * float(i), 0);
                if (e.kind == Kind::Shootout || e.kind == Kind::Fire || e.kind == Kind::Explosion)
                    later(5.0f, 25.0f, 3);
                if (e.player && e.severity >= 3 && rnd() % 3u == 0u)
                    later(60.0f, 200.0f, 4); // somebody's photo from the scene
            }
            // ...Channel 9 for the big ones (and when more and more people call)...
            if ((fresh && e.severity >= 3) || (!fresh && before < 30 && e.severity * 10 + std::min(e.callers, 9) >= 33))
                later(50.0f, 150.0f, 1);
            // ...and the paper's story hours later.
            if (fresh && e.severity >= 2)
                later(240.0f, 720.0f, 2);
            break;
        }
        }
    }
    if (m_covered.size() > 600)
        m_covered.erase(m_covered.begin(), m_covered.begin() + 200);
}

// ---- Publishing ---------------------------------------------------------------------------

Post& Social::addPost(Post p)
{
    p.id = m_nextId++;
    if (p.net == Network::Squawk)
        ++m_newSquawks;
    else
        ++m_newFlex;
    m_posts.push_back(std::move(p));
    // Each network keeps its newest kMaxPosts (Teo's own stay longer).
    for (Network n : {Network::Squawk, Network::Flexagram}) {
        size_t count = 0;
        for (const Post& q : m_posts)
            count += q.net == n;
        for (auto it = m_posts.begin(); count > kMaxPosts && it != m_posts.end();) {
            if (it->net == n && !it->teo) {
                it = m_posts.erase(it);
                --count;
            } else {
                ++it;
            }
        }
    }
    return m_posts.back();
}

void Social::addStory(NewsStory s, Phone& phone, const SocialContext& ctx)
{
    s.id = m_nextId++;
    s.time = ctx.time;
    s.when = (ctx.date.empty() ? "" : ctx.date + ", ") + clock(ctx.hour);
    const bool banner = s.breaking || (s.severity >= 3 && ctx.time - m_lastBanner > kBannerGap);
    if (banner && !phone.settings.doNotDisturb && !m_quiet) {
        phone.notify(s.breaking ? "WGUN CHANNEL 9" : "TRIBULATION", (s.breaking ? "BREAKING: " : "") + s.headline,
                     phone.settings.silent);
        m_lastBanner = ctx.time;
    }
    m_news.push_back(std::move(s));
    if (m_news.size() > kMaxNews)
        m_news.erase(m_news.begin());
    if (m_open >= int(m_news.size()))
        m_open = -1;
}

void Social::publish(const Pending& p, const events::CityEventLog& log, const SocialContext& ctx, Phone& phone)
{
    const CityEvent* e = log.find(p.event);
    if (!e)
        return;
    uint32_t r = uint32_t(p.variant) * 2654435761u + e->id;
    const std::string district = districtPart(e->place), street = mainStreet(e->place);
    const std::string desc = !e->look.empty() ? "a " + e->look : e->suspect.empty() ? "no description yet" : shortSuspect(e->suspect);
    auto fill = [&](std::string t) {
        t = replaceAll(t, "{street}", street.empty() ? district : street);
        t = replaceAll(t, "{district}", district);
        t = replaceAll(t, "{place}", e->place);
        t = replaceAll(t, "{desc}", desc);
        t = replaceAll(t, "{hour}", clock(e->hour));
        t = replaceAll(t, "{day}", "weeknight");
        const size_t heading = e->suspect.find("heading ");
        t = replaceAll(t, "{heading}", heading == std::string::npos ? "on " + street : e->suspect.substr(heading));
        return t;
    };

    switch (p.what) {
    case 0: { // a witness (or a local who heard about it)
        const auto& lines = witnessLines(e->kind == Kind::Manhunt ? Kind::Shootout : e->kind);
        std::string text;
        if (e->kind == Kind::Manhunt)
            text = pick(std::vector<const char*>{"helicopter's been circling {district} for 20 minutes. what happened??",
                                                 "cops blocking every street around {street}. somebody's in big trouble",
                                                 "never seen this many squad cars in {district}. stay inside"},
                        r);
        else if (!lines.empty())
            text = pick(lines, r);
        if (text.empty())
            return;
        // A local who lives round there (or anyone).
        std::vector<const Account*> locals;
        for (const Account& a : accounts())
            if (a.who == Who::Local)
                locals.push_back(&a);
        const Account& a = *locals[size_t((r >> 8) % uint32_t(locals.size()))];
        Post post;
        post.net = Network::Squawk;
        post.handle = a.handle;
        post.name = a.name;
        post.color = a.color;
        post.text = fill(text);
        post.time = ctx.time;
        post.when = clock(ctx.hour);
        post.event = e->id;
        post.place = e->place;
        post.likes = 3 + int(r % 40u) * std::max(1, e->severity);
        post.reposts = post.likes / (4 + int(r % 5u));
        addPost(std::move(post));
        break;
    }
    case 3: { // the scanner accounts
        const auto& lines = scannerLines(e->kind);
        if (lines.empty())
            return;
        const Account& a = account(e->kind == Kind::Fire || e->kind == Kind::Explosion ? "@ShyTownFireWire" : "@CrookScanner");
        Post post;
        post.net = Network::Squawk;
        post.handle = a.handle;
        post.name = a.name;
        post.color = a.color;
        std::string text = fill(pick(lines, r));
        if (e->kind == Kind::Manhunt)
            text = "[" + std::to_string(e->stars) + " STARS] " + text;
        post.text = text;
        post.time = ctx.time;
        post.when = clock(ctx.hour);
        post.event = e->id;
        post.place = e->place;
        post.likes = 20 + int(r % 200u);
        post.reposts = post.likes / 3;
        addPost(std::move(post));
        break;
    }
    case 4: { // somebody's photo from the scene, on Flexagram
        const Account& a = account(pick(std::vector<const char*>{"@nightowl.nadia", "@streetwear.shy", "@skyline.sasha"}, r));
        Post post;
        post.net = Network::Flexagram;
        post.handle = a.handle;
        post.name = a.name;
        post.color = a.color;
        post.verified = a.verified;
        post.art = Art::Street;
        post.artSeed = r | 1u; // odd: police lights in the picture
        post.text = fill(pick(std::vector<const char*>{"cops everywhere on {street} tonight. stay safe {district}",
                                                       "this was my walk home. {district} what happened",
                                                       "lights on {street}. not the good kind"},
                              r >> 3));
        post.time = ctx.time;
        post.when = clock(ctx.hour);
        post.event = e->id;
        post.place = e->place;
        post.likes = 80 + int(r % 900u);
        addPost(std::move(post));
        break;
    }
    case 1: { // Channel 9 breaking news
        NewsStory s;
        s.outlet = Outlet::Channel9;
        s.breaking = true;
        s.event = e->id;
        s.place = district;
        s.severity = std::max(3, e->severity);
        s.aboutTeo = e->player;
        s.byline = "WGUN Channel 9 News";
        switch (e->kind) {
        case Kind::Manhunt:
            s.headline = e->stars >= 5 ? "Massive police manhunt under way in " + district
                                       : "Police hunt suspect in " + district;
            s.dek = "LIVE: Officers searching the area of " + streetPart(e->place) + ". Suspect described as " + desc + ".";
            break;
        case Kind::Army:
            s.headline = "National Guard deployed on Shy Town streets";
            s.dek = "LIVE: Troops from Fort Ironclad have joined the hunt for a suspect in " + district + ".";
            break;
        case Kind::Arrest:
            s.headline = "Suspect in custody after manhunt in " + district;
            s.dek = "Police say the search that had " + district + " locked down is over.";
            break;
        case Kind::Killed:
            s.headline = "Suspect dead after standoff with police in " + district;
            s.dek = "The suspect in a manhunt across " + district + " was killed, police say.";
            break;
        case Kind::Escape:
            s.headline = "Police call off search in " + district;
            s.dek = "The suspect is still at large.";
            break;
        default:
            s.headline = capital(crimeNoun(e->kind)) + " in " + district + (e->callers >= 4 ? ": many 911 calls" : "");
            s.dek = "Police and paramedics are on scene near " + streetPart(e->place) + "." +
                    (e->suspect.empty() ? "" : " Witnesses describe " + desc + ".");
            break;
        }
        s.body = {s.dek, "WGUN Channel 9 has a crew on the way. This is a developing story; refresh for updates.",
                  "Avoid the area if you can. If you saw something, call 911."};
        addStory(std::move(s), phone, ctx);
        break;
    }
    case 2: { // the Tribulation's story
        NewsStory s;
        s.outlet = Outlet::Tribulation;
        s.event = e->id;
        s.place = district;
        s.severity = e->severity;
        s.aboutTeo = e->player;
        static const char* reporters[] = {"Marisa Okonkwo", "Dale Pruszynski", "Andrea Villanueva", "Terrence Ashby", "Yuki Haraldsen",
                                          "Bernadette Kuo"};
        s.byline = std::string("By ") + reporters[r % 6u] + ", Tribulation staff";
        const std::string when = hourPhrase(e->hour);
        const std::string callers = e->callers <= 1 ? "A caller" : std::to_string(e->callers) + " people";
        const std::string sus = e->suspect.empty() ? "" : "Police describe the suspect as " + e->suspect + ".";
        static const char* spokes[] = {"Officer Dana Kowalczyk", "Sgt. Luis Terrazas", "Lt. Margo Eberhardt"};
        static const char* alders[] = {"Ald. Rita Szymanski", "Ald. Desmond Pollard", "Ald. Frank Lo Bianco", "Ald. Imani Washburn"};
        const std::string spoke = spokes[(r >> 4) % 3u];
        const std::string alder = alders[(r >> 6) % 4u];
        const char* alderSaid = ((r >> 6) % 4u == 0u || (r >> 6) % 4u == 3u) ? "she" : "he";
        // A neighbour's quote.
        static const char* neighbours[] = {"Gloria Banks, 61, who has lived on the block for 30 years",
                                           "Hector Ruiz, who runs a shop nearby",
                                           "a nurse coming off a night shift who asked not to be named",
                                           "Will Tran, 27, who saw it from a bus stop",
                                           "a man walking his dog who gave only his first name, Sal"};
        const std::string neighbour = neighbours[(r >> 9) % 5u];
        static const char* quotes[] = {"You hear things around here, but not like that. Not this close.",
                                       "Everybody just froze. Then everybody ran.",
                                       "I called my daughter and told her to stay at her friend's tonight.",
                                       "This used to be a quiet block. It still is, most days.",
                                       "I've seen a lot in this city. That was something else."};
        std::string quote = quotes[(r >> 12) % 5u];
        if (!quote.empty() && quote.back() == '.')
            quote.back() = ','; // "...this close," said
        switch (e->kind) {
        case Kind::Arrest:
            s.headline = "Suspect arrested after " + std::string(e->stars >= 4 ? "hours-long manhunt" : "police search") + " in " + district;
            s.dek = "A suspect wanted at " + std::to_string(e->stars) + " stars' worth of police response was taken into custody near " +
                    streetPart(e->place) + ".";
            s.body = {"Police arrested a suspect " + when + " near " + streetPart(e->place) + ", ending a search that had drawn " +
                          (e->stars >= 4 ? "dozens of squad cars and a police helicopter" : "squad cars from across the district") + ".",
                      e->suspect.empty() ? "Police have not released a description." : "The suspect matched the description police had broadcast: " + e->suspect + ".",
                      spoke + ", a police spokesperson, said charges were pending and the suspect was being held at the 1st District station.",
                      "\"" + std::string(quote) + "\" said " + neighbour + "."};
            break;
        case Kind::Escape:
            s.headline = "Police search in " + district + " ends without an arrest";
            s.dek = "The suspect slipped away after a search that tied up " + district + " for hours.";
            s.body = {"Police called off their search for a suspect in " + district + " " + when + ", after officers lost track of the person near " +
                          streetPart(e->place) + ".",
                      e->suspect.empty() ? "No description has been released." : "Police are asking anyone who sees someone matching this description to call 911: " + e->suspect + ".",
                      spoke + " said detectives would review camera footage and social media posts from the area.",
                      alder + ", whose ward includes much of " + district + ", called the search \"a lot of sirens and not a lot of answers.\""};
            break;
        case Kind::Killed:
            s.headline = "Suspect killed by police after manhunt in " + district;
            s.dek = "Police say the suspect, wanted in a string of violent crimes, was shot near " + streetPart(e->place) + ".";
            s.body = {"A suspect was killed " + when + " near " + streetPart(e->place) + " after a manhunt that drew officers from across the city.",
                      spoke + " said the Civilian Office of Police Unaccountability would review the use of force, as it does in every police shooting.",
                      "\"" + std::string(quote) + "\" said " + neighbour + "."};
            break;
        case Kind::Army:
            s.headline = "Guard troops on city streets as manhunt escalates";
            s.dek = "The governor sent soldiers from Fort Ironclad after a suspect overwhelmed police in " + district + ".";
            s.body = {"For the first time in years, National Guard vehicles rolled through Shy Town " + when + ", joining a police manhunt in " + district + ".",
                      e->suspect.empty() ? "" : "Officials described the suspect as " + e->suspect + ".",
                      alder + " said residents should stay indoors. \"I never thought I'd see Humvees on " + mainStreet(e->place) + ",\" " +
                          std::string(alderSaid) + " said.",
                      "Developer Sterling Pemberton, whose Pemberton Development owns several lots in the area, said in a statement that the city \"needs order before it can have progress.\""};
            break;
        default: {
            const std::string noun = crimeNoun(e->kind);
            const std::string what = e->what.empty() ? noun : e->what;
            if (e->kind == Kind::Robbery)
                s.headline = "Armed robbery " + std::string(e->severity >= 5 ? "hits bank vault" : "rattles shop") + " in " + district;
            else if (e->kind == Kind::Fire)
                s.headline = "Fire tears through building in " + district;
            else if (e->kind == Kind::Explosion)
                s.headline = "Explosion rocks " + district;
            else if (!e->look.empty())
                s.headline = "Police seek " + e->look + " after " + noun + " in " + district;
            else
                s.headline = capital(noun) + " on " + mainStreet(e->place) + " leaves " + district + " shaken";
            s.dek = capital(what) + " near " + streetPart(e->place) + " " + when + ", police said.";
            s.body = {callers + " called 911 " + when + " to report " + what + " near " + streetPart(e->place) + " in " + district + ".",
                      sus.empty() ? "Police have not released a description of anyone involved." : sus,
                      spoke + ", a spokesperson for the Shy Town Police Department, said detectives were canvassing the area and asked anyone with video to come forward.",
                      "\"" + std::string(quote) + "\" said " + neighbour + "."};
            if (e->severity >= 3)
                s.body.push_back(alder + " said the " + noun + " was \"exactly why " + district +
                                 " needs more than promises from City Hall and Pemberton Development.\"");
            if (e->kind == Kind::Fire || e->kind == Kind::Explosion)
                s.body.push_back("The Shy Town Fire Department said the cause is under investigation.");
            break;
        }
        }
        s.body.erase(std::remove(s.body.begin(), s.body.end(), std::string()), s.body.end());
        s.body.push_back("Anyone with information is asked to call Crook County Crime Stoppers at (312) 555-8477.");
        addStory(std::move(s), phone, ctx);
        break;
    }
    default: break;
    }
}

void Social::chatter(const SocialContext& ctx, Phone& phone)
{
    (void)phone;
    const int h = int(std::fmod(ctx.hour + 24.0f, 24.0f));
    const int slot = h >= 6 && h <= 10 ? 1 : h >= 11 && h <= 15 ? 2 : h >= 16 && h <= 21 ? 3 : 4;
    std::vector<const Chatter*> ok;
    for (const Chatter& c : chatterLines()) {
        if (c.when != 0 && c.when != slot)
            continue;
        const std::string w = c.weather;
        if (w == "cold" && ctx.temperature > 0.0f)
            continue;
        if (w == "hot" && ctx.temperature < 29.0f)
            continue;
        if (!w.empty() && w != "cold" && w != "hot" && ctx.weather.find(w) == std::string::npos)
            continue;
        ok.push_back(&c);
    }
    if (ok.empty())
        return;
    const Chatter& c = *ok[rnd() % uint32_t(ok.size())];
    // Don't say the same thing twice in a row of posts.
    for (auto it = m_posts.rbegin(); it != m_posts.rend() && it - m_posts.rbegin() < 12; ++it)
        if (it->text == c.text)
            return;
    std::vector<const Account*> people;
    for (const Account& a : accounts())
        if (a.who == Who::Local || (a.who == Who::Crank && std::string(c.text).find("Pemberton") != std::string::npos))
            people.push_back(&a);
    if (std::string(c.text).find("Tardy") != std::string::npos && rnd() % 4u == 0u)
        people = {&account("@TardyAlerts")};
    const Account& a = *people[rnd() % uint32_t(people.size())];
    Post p;
    p.net = Network::Squawk;
    p.handle = a.handle;
    p.name = a.name;
    p.color = a.color;
    p.verified = a.verified;
    p.text = c.text;
    if (a.handle == std::string("@TardyAlerts"))
        p.text = "Service alert: Red Line trains are running with delays due to an earlier signal problem. We apologize for the inconvenience.";
    p.time = ctx.time;
    p.when = clock(ctx.hour);
    p.likes = int(rnd() % 300u);
    p.reposts = p.likes / (3 + int(rnd() % 8u));
    addPost(std::move(p));
}

void Social::influencer(const SocialContext& ctx)
{
    const FlexLine& f = pick(flexLines(), rnd());
    for (auto it = m_posts.rbegin(); it != m_posts.rend() && it - m_posts.rbegin() < 10; ++it)
        if (it->text == f.caption)
            return;
    const Account& a = account(f.handle);
    Post p;
    p.net = Network::Flexagram;
    p.handle = a.handle;
    p.name = a.name;
    p.color = a.color;
    p.verified = a.verified;
    p.art = f.art;
    p.artSeed = (rnd() & ~1u) | 2u; // even: no police lights
    p.text = f.caption;
    p.time = ctx.time;
    p.when = clock(ctx.hour);
    p.likes = 400 + int(rnd() % 9000u);
    addPost(std::move(p));
}

// ---- Teo's posts ----------------------------------------------------------------------------

void Social::refreshCompose(const SocialContext& ctx, const events::CityEventLog& log)
{
    m_compose.clear();
    const bool near = log.playerCrimeNear(ctx.teo, 220.0f, ctx.time, 600.0f) != nullptr;
    const int h = int(std::fmod(ctx.hour + 24.0f, 24.0f));
    const bool late = h >= 23 || h <= 4;
    const bool wet = ctx.weather.find("rain") != std::string::npos || ctx.weather.find("snow") != std::string::npos ||
                     ctx.weather.find("storm") != std::string::npos || ctx.weather.find("blizzard") != std::string::npos;
    std::vector<const TeoLine*> risky, normal;
    for (const TeoLine& l : teoLines()) {
        if (l.need == 1 && ctx.wanted > 0)
            risky.push_back(&l);
        else if (l.need == 2 && near)
            risky.push_back(&l);
        else if (l.need == 0 || (l.need == 3 && ctx.driving) || (l.need == 4 && late) || (l.need == 5 && wet))
            normal.push_back(&l);
    }
    const std::string district = districtPart(ctx.place), street = mainStreet(ctx.place);
    auto fill = [&](const char* t) { return replaceAll(replaceAll(t, "{district}", district), "{street}", street); };
    uint32_t r = rnd();
    // One or two of the risky ones on top (they're the fun ones), then the rest.
    for (int i = 0; i < 2 && !risky.empty(); ++i) {
        const size_t k = (r >> (i * 5)) % risky.size();
        m_compose.push_back(fill(risky[k]->text));
        risky.erase(risky.begin() + long(k));
    }
    // Weather/late/driving lines first when they fit.
    std::stable_sort(normal.begin(), normal.end(), [](const TeoLine* a, const TeoLine* b) { return a->need > b->need; });
    size_t start = 0;
    for (; start < normal.size() && normal[start]->need != 0; ++start)
        if (m_compose.size() < 3)
            m_compose.push_back(fill(normal[start]->text));
    std::vector<const TeoLine*> any(normal.begin() + long(start), normal.end());
    while (m_compose.size() < 4 && !any.empty()) {
        const size_t k = rnd() % any.size();
        m_compose.push_back(fill(any[k]->text));
        any.erase(any.begin() + long(k));
    }
    m_composeAt = ctx.time;
}

void Social::postTeo(Network net, const std::string& text, const SocialContext& ctx, const events::CityEventLog& log, SocialOutput& out)
{
    Post p;
    p.net = net;
    p.handle = kTeoHandle;
    p.name = "Teo Marisol";
    p.color = 0x2f6f9f;
    p.teo = true;
    p.text = text;
    p.time = ctx.time;
    p.when = clock(ctx.hour);
    p.place = ctx.place;
    const bool wanted = ctx.wanted > 0;
    bool fromScene = false;
    glm::vec3 where = ctx.teo;
    if (net == Network::Flexagram) {
        p.photo = m_pendingPhoto.file;
        p.place = m_pendingPhoto.place.empty() ? ctx.place : m_pendingPhoto.place;
        // A photo near one of his crimes, around when it happened, puts him there.
        if (m_pendingPhoto.located) {
            const glm::vec3 at(m_pendingPhoto.x, 0.0f, m_pendingPhoto.z);
            const float shotAt = m_pendingPhoto.takenAt;
            for (const CityEvent& e : log.events()) {
                if (!e.player || !events::isCrime(e.kind))
                    continue;
                const glm::vec2 d(e.position.x - at.x, e.position.z - at.z);
                if (glm::dot(d, d) < 160.0f * 160.0f && shotAt > e.time - 120.0f && shotAt < e.time + 900.0f) {
                    fromScene = true;
                    where = at;
                    p.event = e.id;
                }
            }
        }
    } else {
        const CityEvent* near = log.playerCrimeNear(ctx.teo, 220.0f, ctx.time, 600.0f);
        if (near) {
            fromScene = true;
            p.event = near->id;
        }
    }
    const bool hot = wanted || fromScene;
    // How far it goes: his followers, and far more when it's about what everyone's talking about.
    const int followers = net == Network::Squawk ? m_squawkFollowers : m_flexFollowers;
    float target = 4.0f + float(followers) * (net == Network::Squawk ? 0.08f : 0.3f);
    if (net == Network::Flexagram) {
        if (m_pendingPhoto.selfie)
            target *= 1.35f;
        if (m_pendingPhoto.filter != 0)
            target *= 1.15f;
    }
    if (hot)
        target *= 3.0f;
    target *= 0.7f + 0.7f * rndf();
    p.likesTarget = target;
    p.likes = 0;
    addPost(std::move(p));
    if (net == Network::Squawk)
        m_newSquawks = 0;
    else
        m_newFlex = 0;
    if (hot) {
        Sighting s;
        s.where = where;
        s.source = net == Network::Squawk ? "a Squawk post" : "a Flexagram photo";
        out.sightings.push_back(s);
        m_toast = "Your post is getting attention. Not all of it friendly.";
        m_toastUntil = ctx.time + 120.0f;
    }
}

void Social::growTeoPosts(const SocialContext& ctx, Phone& phone, float dt)
{
    for (Post& p : m_posts) {
        if (!p.teo || p.likes >= int(p.likesTarget))
            continue;
        const float age = ctx.time - p.time;
        if (age < 0.0f)
            continue;
        // Most of them come in the first game hour or two.
        const float want = p.likesTarget * (1.0f - std::exp(-age / 140.0f));
        const int before = p.likes;
        p.likes = std::max(p.likes, int(want));
        p.reposts = p.net == Network::Squawk ? p.likes / 6 : 0;
        if (p.likes > before) {
            // Followers come with the likes.
            int& f = p.net == Network::Squawk ? m_squawkFollowers : m_flexFollowers;
            f += (p.likes / 9) - (before / 9);
            // A comment now and then.
            const bool hot = p.event != 0;
            if (p.comments.size() < 6 && (p.likes / 6) > int(p.comments.size()) && rnd() % 3u == 0u) {
                const auto& lines = p.net == Network::Squawk ? commentLines(hot) : flexComments(hot);
                std::vector<const Account*> people;
                for (const Account& a : accounts())
                    if (a.who == Who::Local || a.who == Who::Influencer)
                        people.push_back(&a);
                const Account& a = *people[rnd() % uint32_t(people.size())];
                const std::string text = replaceAll(pick(lines, rnd()), "{district}", districtPart(p.place));
                p.comments.push_back({a.handle, text});
                if (!phone.settings.doNotDisturb && ctx.time - m_lastBanner > kBannerGap) {
                    phone.notify(p.net == Network::Squawk ? "Squawk" : "Flexagram", std::string(a.handle) + ": " + text, true);
                    m_lastBanner = ctx.time;
                }
            }
            for (int milestone : {25, 100, 500, 1000, 5000})
                if (before < milestone && p.likes >= milestone && !phone.settings.doNotDisturb) {
                    phone.notify(p.net == Network::Squawk ? "Squawk" : "Flexagram",
                                 "Your " + std::string(p.net == Network::Squawk ? "post" : "photo") + " hit " + std::to_string(milestone) + " likes",
                                 true);
                    m_lastBanner = ctx.time;
                }
        }
    }
    (void)dt;
}

// ---- The step ---------------------------------------------------------------------------------

void Social::step(const events::CityEventLog& log, const SocialContext& ctx, Phone& phone, SocialOutput& out)
{
    const float dt = m_lastTime < 0.0f ? 0.0f : std::max(0.0f, ctx.time - m_lastTime);
    m_lastTime = ctx.time;
    m_log = &log;
    m_ctx = ctx;
    for (Sighting& s : m_sightings)
        out.sightings.push_back(std::move(s));
    m_sightings.clear();

    readLog(log, ctx);
    // What's due goes out, in order.
    std::stable_sort(m_pending.begin(), m_pending.end(), [](const Pending& a, const Pending& b) { return a.at < b.at; });
    size_t done = 0;
    for (; done < m_pending.size() && m_pending[done].at <= ctx.time; ++done)
        publish(m_pending[done], log, ctx, phone);
    m_pending.erase(m_pending.begin(), m_pending.begin() + long(done));

    if (ctx.time >= m_nextChatter) {
        chatter(ctx, phone);
        m_nextChatter = ctx.time + 70.0f + 160.0f * rndf();
    }
    if (ctx.time >= m_nextInfluencer) {
        influencer(ctx);
        m_nextInfluencer = ctx.time + 220.0f + 360.0f * rndf();
    }
    growTeoPosts(ctx, phone, dt);

    // Seen: the badges clear while the app is open.
    if (phone.up()) {
        if (phone.screen() == Screen::Squawk || phone.screen() == Screen::Compose)
            m_newSquawks = 0;
        if (phone.screen() == Screen::Flexagram)
            m_newFlex = 0;
    }
    if (!m_toast.empty() && ctx.time > m_toastUntil)
        m_toast.clear();
}

void Social::publishAllForTest(const events::CityEventLog& log, const SocialContext& ctx, Phone& phone)
{
    readLog(log, ctx);
    std::stable_sort(m_pending.begin(), m_pending.end(), [](const Pending& a, const Pending& b) { return a.at < b.at; });
    m_quiet = true; // no banners over the screenshot
    for (const Pending& p : m_pending)
        publish(p, log, ctx, phone);
    m_quiet = false;
    m_pending.clear();
}

void Social::seedForTest(const SocialContext& ctx, int posts)
{
    SocialContext c = ctx;
    Phone none;
    for (int i = 0; i < posts; ++i) {
        c.time = ctx.time - float(posts - i) * 40.0f;
        c.hour = ctx.hour - float(posts - i) * 0.33f;
        if (i % 3 == 2)
            influencer(c);
        else
            chatter(c, none);
    }
}

// ---- Screens ------------------------------------------------------------------------------------

std::vector<const Post*> Social::feed(Network n) const
{
    std::vector<const Post*> out;
    for (auto it = m_posts.rbegin(); it != m_posts.rend(); ++it)
        if (it->net == n)
            out.push_back(&*it);
    return out;
}

const NewsStory* Social::openStory() const
{
    return m_open >= 0 && m_open < int(m_news.size()) ? &m_news[size_t(m_open)] : nullptr;
}

int Social::unreadNews() const
{
    int n = 0;
    for (const NewsStory& s : m_news)
        n += !s.read;
    return n;
}

int Social::teoPosts(Network n) const
{
    int c = 0;
    for (const Post& p : m_posts)
        c += p.teo && p.net == n;
    return c;
}

int Social::itemCount(Screen s) const
{
    switch (s) {
    case Screen::News: return int(m_news.size());
    case Screen::Article: {
        const NewsStory* st = openStory();
        return st ? int(st->body.size()) + 1 : 0;
    }
    case Screen::Squawk: return 1 + int(std::min<size_t>(40, feed(Network::Squawk).size()));
    case Screen::Compose: return int(m_compose.size());
    case Screen::Flexagram: return 1 + int(std::min<size_t>(30, feed(Network::Flexagram).size()));
    case Screen::Caption: return int(m_captions.size());
    default: return 0;
    }
}

void Social::select(Phone& phone, Screen s, int row, const PhoneContext& ctx, PhoneOutput& out)
{
    (void)ctx;
    switch (s) {
    case Screen::News: {
        // The list is newest first.
        const int i = int(m_news.size()) - 1 - row;
        if (i >= 0 && i < int(m_news.size())) {
            m_open = i;
            m_news[size_t(i)].read = true;
            phone.showScreen(Screen::Article);
            out.sounds.push_back(PhoneSound::Tap);
        }
        break;
    }
    case Screen::Squawk:
        if (row == 0) {
            if (m_log)
                refreshCompose(m_ctx, *m_log);
            phone.showScreen(Screen::Compose);
        } else {
            const auto list = feed(Network::Squawk);
            if (row - 1 < int(list.size())) {
                Post& p = const_cast<Post&>(*list[size_t(row - 1)]);
                if (!p.teo) {
                    p.liked = !p.liked;
                    p.likes += p.liked ? 1 : -1;
                }
            }
        }
        out.sounds.push_back(PhoneSound::Tap);
        break;
    case Screen::Compose:
        if (row < int(m_compose.size()) && m_log) {
            SocialOutput so;
            postTeo(Network::Squawk, m_compose[size_t(row)], m_ctx, *m_log, so);
            for (Sighting& x : so.sightings)
                m_sightings.push_back(std::move(x));
            phone.jumpTo(Screen::Squawk);
            out.sounds.push_back(PhoneSound::Notify);
        }
        break;
    case Screen::Flexagram:
        if (row == 0) {
            phone.showScreen(Screen::Gallery); // pick a photo to post
        } else {
            const auto list = feed(Network::Flexagram);
            if (row - 1 < int(list.size())) {
                Post& p = const_cast<Post&>(*list[size_t(row - 1)]);
                if (!p.teo) {
                    p.liked = !p.liked;
                    p.likes += p.liked ? 1 : -1;
                }
            }
        }
        out.sounds.push_back(PhoneSound::Tap);
        break;
    case Screen::Caption:
        if (row < int(m_captions.size()) && m_log && !m_pendingPhoto.file.empty()) {
            SocialOutput so;
            postTeo(Network::Flexagram, m_captions[size_t(row)], m_ctx, *m_log, so);
            for (Sighting& x : so.sightings)
                m_sightings.push_back(std::move(x));
            phone.markPosted(m_pendingPhoto.file);
            m_pendingPhoto = Photo{};
            phone.jumpTo(Screen::Flexagram);
            out.sounds.push_back(PhoneSound::Notify);
        }
        break;
    default: break;
    }
}

void Social::beginPhotoPost(Phone& phone, const Photo& photo)
{
    m_pendingPhoto = photo;
    m_captions.clear();
    const std::string district = districtPart(photo.place);
    bool scene = false;
    if (m_log && photo.located)
        for (const CityEvent& e : m_log->events()) {
            const glm::vec2 d(e.position.x - photo.x, e.position.z - photo.z);
            if (e.player && events::isCrime(e.kind) && glm::dot(d, d) < 160.0f * 160.0f && photo.takenAt > e.time - 120.0f &&
                photo.takenAt < e.time + 900.0f)
                scene = true;
        }
    if (scene)
        m_captions.push_back("wild night in " + district + ". you had to be there");
    if (photo.selfie) {
        m_captions.push_back("me, " + district + ", no regrets");
        m_captions.push_back("fit check. Shy Town edition");
    } else {
        m_captions.push_back(district + " looking like a movie tonight");
        m_captions.push_back("this city, man");
    }
    if (m_ctx.hour >= 22.0f || m_ctx.hour < 4.0f)
        m_captions.push_back("out late again. don't tell Ma");
    else if (m_ctx.weather.find("rain") != std::string::npos || m_ctx.weather.find("snow") != std::string::npos)
        m_captions.push_back("weather's trying it today");
    else
        m_captions.push_back("just a regular day in Shy Town");
    if (m_captions.size() < 4)
        m_captions.push_back("no caption needed");
    phone.showScreen(Screen::Caption);
}

// ---- Saving ----------------------------------------------------------------------------------------

void Social::save(std::ostream& out) const
{
    out << "social state " << m_squawkFollowers << ' ' << m_flexFollowers << ' ' << m_nextId << ' ' << m_seed << '\n';
    for (const NewsStory& s : m_news) {
        out << "social story " << s.id << ' ' << s.event << ' ' << int(s.outlet) << ' ' << int(s.breaking) << ' ' << s.time << ' '
            << s.severity << ' ' << int(s.aboutTeo) << ' ' << int(s.read) << ' ' << clean(s.headline) << '|' << clean(s.dek) << '|'
            << clean(s.byline) << '|' << clean(s.when) << '|' << clean(s.place) << '|';
        for (size_t i = 0; i < s.body.size(); ++i)
            out << (i ? "^" : "") << clean(s.body[i]);
        out << '\n';
    }
    for (const Post& p : m_posts) {
        out << "social post " << p.id << ' ' << int(p.net) << ' ' << p.color << ' ' << int(p.verified) << ' ' << p.time << ' '
            << p.event << ' ' << int(p.teo) << ' ' << int(p.art) << ' ' << p.artSeed << ' ' << p.likes << ' ' << p.reposts << ' '
            << p.likesTarget << ' ' << int(p.liked) << ' ' << clean(p.handle) << '|' << clean(p.name) << '|' << clean(p.text) << '|'
            << clean(p.when) << '|' << clean(p.photo) << '|' << clean(p.place) << '|';
        for (size_t i = 0; i < p.comments.size(); ++i)
            out << (i ? "^" : "") << clean(p.comments[i].first) << '~' << clean(p.comments[i].second);
        out << '\n';
    }
}

bool Social::loadLine(const std::string& line)
{
    if (line.rfind("social ", 0) != 0)
        return false;
    std::istringstream in(line.substr(7));
    std::string what;
    in >> what;
    auto rest = [&in]() {
        std::string r;
        std::getline(in, r);
        if (!r.empty() && r[0] == ' ')
            r.erase(0, 1);
        return splitOn(r, '|');
    };
    if (what == "state") {
        // The start of a saved game's feeds: they replace this session's.
        m_news.clear();
        m_posts.clear();
        m_pending.clear();
        m_covered.clear();
        m_open = -1;
        in >> m_squawkFollowers >> m_flexFollowers >> m_nextId >> m_seed;
        if (m_seed == 0)
            m_seed = 0x5eed1u;
        m_nextId = std::max<uint32_t>(1, m_nextId);
    } else if (what == "story") {
        NewsStory s;
        int outlet = 0, breaking = 0, teo = 0, read = 0;
        if (!(in >> s.id >> s.event >> outlet >> breaking >> s.time >> s.severity >> teo >> read))
            return true;
        s.outlet = Outlet(std::clamp(outlet, 0, 1));
        s.breaking = breaking != 0;
        s.aboutTeo = teo != 0;
        s.read = read != 0;
        const auto f = rest();
        if (f.size() < 6)
            return true;
        s.headline = f[0];
        s.dek = f[1];
        s.byline = f[2];
        s.when = f[3];
        s.place = f[4];
        s.body = splitOn(f[5], '^');
        m_news.push_back(std::move(s));
        if (m_news.size() > kMaxNews)
            m_news.erase(m_news.begin());
        // Already covered: don't run it again.
        if (m_news.back().event)
            m_covered.push_back({m_news.back().event, 1000});
    } else if (what == "post") {
        Post p;
        int net = 0, verified = 0, teo = 0, art = 0, liked = 0;
        if (!(in >> p.id >> net >> p.color >> verified >> p.time >> p.event >> teo >> art >> p.artSeed >> p.likes >> p.reposts >>
              p.likesTarget >> liked))
            return true;
        p.net = Network(std::clamp(net, 0, 1));
        p.verified = verified != 0;
        p.teo = teo != 0;
        p.art = Art(std::clamp(art, 0, int(Art::Count)));
        p.liked = liked != 0;
        const auto f = rest();
        if (f.size() < 7)
            return true;
        p.handle = f[0];
        p.name = f[1];
        p.text = f[2];
        p.when = f[3];
        p.photo = f[4];
        p.place = f[5];
        if (!f[6].empty())
            for (const std::string& c : splitOn(f[6], '^')) {
                const size_t t = c.find('~');
                if (t != std::string::npos)
                    p.comments.push_back({c.substr(0, t), c.substr(t + 1)});
            }
        if (p.event)
            m_covered.push_back({p.event, 1000});
        m_posts.push_back(std::move(p));
    }
    return true;
}

} // namespace sandbox::phone
