#include "timetravel/Era.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace sandbox::era {

float priceLevel(int year)
{
    // CPI-U, annual averages, 1982-84 = 100 (Federal Reserve Bank of Minneapolis, from the BLS).
    static const struct {
        int year;
        float index;
    } table[] = {{1913, 9.9f},   {1920, 20.0f},  {1925, 17.5f},  {1930, 16.7f},  {1935, 13.7f},  {1940, 14.0f},  {1945, 18.0f},
                 {1947, 22.3f},  {1950, 24.1f},  {1955, 26.8f},  {1960, 29.6f},  {1965, 31.5f},  {1970, 38.8f},  {1975, 53.8f},
                 {1980, 82.4f},  {1985, 107.6f}, {1990, 130.7f}, {1995, 152.4f}, {2000, 172.2f}, {2005, 195.3f}, {2010, 218.1f},
                 {2015, 237.0f}, {2020, 258.8f}, {2024, 313.7f}, {2025, 321.9f}, {2026, 333.2f}};
    const float now = std::rbegin(table)->index;
    if (year == 0 || year >= std::rbegin(table)->year)
        return 1.0f; // (the years to come: nobody knows)
    if (year <= table[0].year)
        return table[0].index / now;
    const auto* b = std::upper_bound(std::begin(table), std::end(table), year, [](int y, const auto& row) { return y < row.year; });
    const auto* a = b - 1;
    const float t = float(year - a->year) / float(b->year - a->year);
    return (a->index + (b->index - a->index) * t) / now;
}

int price(int today, int year)
{
    return today <= 0 ? today : std::max(1, int(std::lround(float(today) * priceLevel(year))));
}

std::string said(const char* line, int year)
{
    // (The street events' own lines, encounters/EncounterLines.cpp, that lean on a phone.)
    static const struct {
        const char* today;
        const char* before;
    } swaps[] = {
        {"Wallet. Phone. Now.", "Wallet. Watch. Now. Don't make me ask twice."},
        {"I'm calling 911!", "Somebody ring for an ambulance! Stay with him!"},
        {"Yes, someone collapsed", "Somebody fetch a doctor! He's down on the sidewalk!"},
        {"My phone's dead, my car's dead.", "My car's dead. Can you drive me to a station?"},
        {"My phone! You're", "My billfold! You're robbing me? I asked you for help!"},
        {"My phone's dead, my friends", "My friends left me. Can you drive me home? I'll pay you."},
        {"911: ", "Police: "},
    };
    if (!mobileCalls(year))
        for (const auto& s : swaps)
            if (const size_t n = std::strlen(s.today); std::strncmp(line, s.today, n) == 0) {
                if (std::strcmp(s.today, "911: ") != 0)
                    return s.before;
                if (!emergencyNumber(year))
                    return s.before + std::string(line + n);
            }
    return line;
}

std::vector<const char*> lines(Shock kind, int date)
{
    const int d = date == 0 ? 99991231 : date;
    if (kind == Shock::FlyingCar) {
        if (d < 19381030) // before a radio play put Martians in New Jersey
            return {"Lord have mercy.", "It's an airship!", "Where are its wings?", "It's the end of the world!", "There's a man in it!"};
        if (d < 19411207)
            return {"It's the Martians! Like on the radio!", "Where are its wings?", "What's holding it up?", "Get in the house!"};
        if (d < 19450902)
            return {"Air raid!", "Is it one of ours?", "Find a warden!", "Get off the street!", "Where are its wings?"};
        if (d < 19470626) // the papers' new word for it
            return {"What's holding it up?", "Is it one of ours?", "Where are its wings?", "Is it the Army's?"};
        if (d < 19650101) {
            std::vector<const char*> v{"It's a flying saucer!", "It's one of them saucers!", "Somebody call the Air Force!", "Get the kids inside!",
                                       "Is it the Russians?", "It hasn't got any wings!", "Just like in the pictures!", "I'm never touching another drop."};
            if (d >= 19550823) // Kelly, Kentucky, a day's drive away, had been in the papers
                v.push_back("They had little men land in Kentucky!");
            return v;
        }
        if (d < 20000101)
            return {"It's a UFO!", "Is that NASA's?", "Somebody call the Air Force!", "Tell me you see that too.", "It's got a license plate!"};
        return {"Are you getting this?", "That is not a drone.", "Is this for a movie?", "No way. No way!", "It's flying. That car is flying.",
                "Tell me you're filming."};
    }
    if (kind == Shock::OutOfNowhere) {
        if (d < 20000101)
            return {"Where'd that come from?", "Was that lightning?", "It came out of thin air!", "Did you see that?", "My ears are ringing!"};
        return {"What was that?!", "Did that car just appear?", "Where did it come from?", "My ears are ringing.", "Did anybody get that?"};
    }
    if (kind == Shock::OddCar) {
        if (d < 19300101)
            return {"What kind of a motorcar is that?", "Where's the running board?", "Must be a racing machine.", "It's awful low."};
        if (d < 19420101)
            return {"What make is that?", "Must be a racing car.", "It's awful low.", "Bet that cost a farm or two."};
        if (d < 19650101) // the makers' touring shows had cars from the future on turntables
            return {"What in the Sam Hill is that?", "Must be one of those dream cars.", "Where's all the chrome?", "Is it foreign?",
                    "Look how low it sits.", "What are those things on the wheels?"};
        if (d < 20000101)
            return {"What is that thing?", "Is that a kit car?", "It looks like a spaceship.", "How do you get in it?"};
        return {"What is that, a concept car?", "Who's driving that?", "It looks like a spaceship.", "I've never seen one of those."};
    }
    return {};
}

} // namespace sandbox::era
