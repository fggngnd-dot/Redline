#include "Calendar.h"

namespace sandbox::springfield {

namespace {

int dayNumber(const Date& d) // days since 1 March of year 0
{
    const int y = d.year - (d.month <= 2 ? 1 : 0), m = (d.month + 9) % 12;
    return y * 365 + y / 4 - y / 100 + y / 400 + (m * 306 + 5) / 10 + d.day - 1;
}

Date on(int year, int month, int day) { return Date{year, month, day, 8, 0}; }

} // namespace

int daysBetween(const Date& from, const Date& to) { return dayNumber(to) - dayNumber(from); }
int weekday(const Date& d) { return ((dayNumber(d) + 3) % 7 + 7) % 7; }
int stamp(const Date& d) { return d.year * 10000 + d.month * 100 + d.day; }
Date fromStamp(int s) { return on(s / 10000, s / 100 % 100, s % 100); }

const std::vector<TownEvent>& events()
{
    static const std::vector<TownEvent> list{
        {"cobras", "COBRA SCARE", "East St. Louis Street", on(1953, 8, 15), on(1953, 10, 25), -1, 6.0f, 20.0f, {19.5f, -1.5f}, 10,
         {
             {1, nullptr, "ODD SNAKE KILLED ON EAST OLIVE", "It reared up and spread its neck, says the man with the hoe",
              "A man working in his yard in the 1400 block of East Olive Street on Saturday came upon a snake that did not behave like "
              "one of ours. It lifted its head off the grass, flattened its neck and hissed at him. He killed it with a hoe. Neighbors who "
              "came to look could not put a name to it. The yard is a short walk from a shop that deals in wild animals, whose owner says "
              "nothing of his is missing."},
             {8, nullptr, "IT WAS A COBRA, AND THERE'S ANOTHER", "Second hooded snake in a week turns up on the same block",
              "The snake a bulldog cornered in the 1400 block of East Olive Street on Saturday was a cobra, and so, it now appears, was the "
              "one killed there a week before. Cobras come from Asia. No one can say how two of them came to be in Springfield. The "
              "nearby animal dealer says he is not short a snake. Until somebody knows how many there are, mothers on the east side are "
              "keeping children indoors and shoes are being shaken out before they are put on."},
             {16, nullptr, "TWO MORE COBRAS ON TRAFFICWAY", "Hoe accounts for one, a jack handle for the other; count is four",
              "Two cobras were killed Sunday in the 1400 block of East Trafficway, one with a hoe and the other with the handle of an "
              "automobile jack. That makes four in sixteen days, all within a few blocks. Hardware stores report a run on long-handled "
              "hoes. The health department asks people to cut their grass, clear out brush piles and carry a light after dark. There is no "
              "cobra serum in Springfield, and doctors are asking where the nearest of it may be."},
             {20, nullptr, "CITY TO SEARCH FOR COBRAS", "Serum on hand from Florida as a fifth is killed in a garage",
              "The city will search yard by yard for whatever cobras are left on the east side. A fifth was killed Thursday in a garage. "
              "Serum has come from Florida and is being kept ready; nobody has needed it. Police will go out with forked sticks, hoes and "
              "tear gas for the crawl spaces. Anyone who sees a snake is asked to keep it in sight, keep well back and call the "
              "police station, whatever the hour and whatever kind of snake it may turn out to be."},
             {26, nullptr, "GAS DRIVES COBRA FROM UNDER HOUSE", "Two in one day on St. Louis Street bring the count to seven",
              "Officers fired tear gas under a house in the 1400 block of St. Louis Street on Wednesday and killed the cobra that came out. "
              "Across the street, the animal dealer caught another alive the same day. Seven have now been accounted for. A crowd "
              "stood on the opposite sidewalk, a good many of them with garden tools. The dealer's shop has become the best known address "
              "in the city, and several neighbors have asked the council to see that it moves to another one."},
             {33, nullptr, "COBRA RUN OVER; EIGHT NOW", "Motorist gets the latest on Chestnut Street",
              "The eighth cobra met its end on Wednesday under the wheels of a car on East Chestnut. The driver took it for a length of "
              "hose until it moved. Last week's search by officers and volunteers turned up garter snakes, a blacksnake and a "
              "good deal of poison ivy, but no cobras. The nights are getting cooler, and a zoo man says a cobra will not live through "
              "an Ozarks frost. That is some comfort. The first frost is not expected here for about a month."},
             {52, nullptr, "MUSIC TRUCK CHARMS SNAKES, OR NOT", "Loudspeaker plays the east side a tune; tenth cobra is killed",
              "A truck with a loudspeaker on its roof drove slowly through the east side on Monday playing snake charmers' music, in the hope "
              "that the last of the cobras would come out to listen. One more was found and killed that day. Whether it cared for the tune "
              "is a matter of opinion, since a snake has no ears to speak of. The truck drew a long tail of children on "
              "bicycles. The count stands at ten."},
             {72, nullptr, "ELEVENTH COBRA TAKEN ALIVE", "Captive goes to the zoo; the east side puts down its hoes",
              "A cobra was caught alive on Sunday in the 1400 block of East Olive Street, where the first was killed ten weeks ago, and "
              "has gone to live at the zoo. It is the eleventh. With frost due, it is thought to be the last. No one has been bitten. "
              "No one has said, either, where eleven cobras came from. The dealer holds that they were never his. Somebody in "
              "Springfield knows better, and may tell us one day."},
             {1, "tt.event.cobras.teo", "STRANGER MAKES SHORT WORK OF COBRA", "Visitor kills it, tips no hat and leaves no name",
              "A man nobody on the east side had seen before killed a cobra there yesterday and was gone before anyone could shake his hand. "
              "Witnesses agree that he did not seem surprised to find it. They agree on little else. Some say he wore the "
              "strangest shoes they ever saw; one boy insists that he came in an automobile with no wheels on the ground, "
              "and has been sent to bed. Police would like to thank the man, and to ask how he knew where to look."},
         }},
        {"tv_night", "LIVE TV TONIGHT", "South Jefferson Avenue", on(1955, 7, 2), on(1960, 9, 24), 6, kDoorsHour, kOffAirHour, {2.1f, 0.5f}, 7,
         {
             {1, nullptr, "THE NATION WATCHES SPRINGFIELD", "Hilltop Hoedown goes out coast to coast from Jefferson Avenue",
              "They came from Tulsa, from Paducah and from Des Moines, and held up signs to say so. Saturday night's Hilltop "
              "Hoedown filled the theater on South Jefferson again, with people standing along the back wall. At half past six the red light "
              "came on and the fiddles went out live to living rooms from one coast to the other. Outside, the big television truck "
              "hummed at the curb with cables as thick as a wrist running in at the side door. The stage is dark till next Saturday."},
             {1, kStageFlag, "WHO WAS THAT MAN ON THE HOEDOWN?", "Stranger strolls on in the middle of a live broadcast",
              "Viewers from coast to coast saw a man walk out on the Hilltop Hoedown stage Saturday night who was not on the program, not in "
              "the band and, by the look of him, not from around here. The band played on. The show went out live, so there "
              "was no taking it back. The theater had calls from eleven states before the last number was over. A lady in Ohio "
              "says he is her cousin. The producer says only that if the fellow cares to come back, the square dancers "
              "are one short."},
         }},
    };
    return list;
}

const TownEvent* event(const std::string& id)
{
    for (const TownEvent& e : events())
        if (id == e.id)
            return &e;
    return nullptr;
}

bool onDay(const TownEvent& e, const Date& d)
{
    return daysBetween(e.first, d) >= 0 && daysBetween(d, e.last) >= 0 && (e.weekday < 0 || weekday(d) == e.weekday);
}

bool live(const TownEvent& e, const Date& d)
{
    const float hour = float(d.hour) + float(d.minute) / 60.0f;
    return onDay(e, d) && hour >= e.fromHour && hour < e.toHour;
}

Date latestStart(const TownEvent& e, const Date& d)
{
    if (e.weekday < 0 || daysBetween(e.first, d) < 0)
        return e.first;
    // Whole weeks on from the first one (which is on its weekday), up to today or the last.
    Date s = e.first;
    s.addDays(daysBetween(e.first, daysBetween(e.last, d) > 0 ? e.last : d) / 7 * 7);
    return s;
}

const Edition* editionFor(const TownEvent& e, const Date& today, const FlagLookup& flag)
{
    const Edition* best = nullptr;
    int bestAge = 32; // older than a month is no news
    const Date start = latestStart(e, today);
    for (const Edition& p : e.editions) {
        Date from = start;
        if (p.flag) {
            const int s = flag ? flag(p.flag) : 0;
            if (s <= 0 || (e.weekday >= 0 && s != stamp(start))) // last week's surprise is last week's news
                continue;
            from = fromStamp(s);
        }
        const int age = daysBetween(from, today) - p.day;
        if (age < 0 || age > bestAge || (age == bestAge && !p.flag))
            continue;
        best = &p;
        bestAge = age;
    }
    return best;
}

const std::vector<Cobra>& cobras()
{
    // Rows of blocks: Olive runs along line -2, Trafficway -3, St. Louis -1 and Chestnut -5, so the north side of
    // Olive is row -3 with its houses facing south (1), and its south side is row -2 facing north (0).
    static const std::vector<Cobra> list{
        {on(1953, 8, 15), {19, -3}, 1, CobraEnd::Hoe, "East Olive"},
        {on(1953, 8, 22), {20, -3}, 1, CobraEnd::Dog, "East Olive"},
        {on(1953, 8, 30), {19, -4}, 1, CobraEnd::Hoe, "East Trafficway"},
        {on(1953, 8, 30), {20, -4}, 1, CobraEnd::JackHandle, "East Trafficway"},
        {on(1953, 9, 3), {20, -2}, 0, CobraEnd::Hoe, "East Olive"},
        {on(1953, 9, 9), {19, -1}, 0, CobraEnd::CaughtByShop, "St. Louis Street"},
        {on(1953, 9, 9), {20, -1}, 0, CobraEnd::TearGas, "St. Louis Street"},
        {on(1953, 9, 16), {19, -6}, 0, CobraEnd::Car, "East Chestnut"},
        {on(1953, 10, 1), {15, -1}, 0, CobraEnd::IcePick, "St. Louis Street"},
        {on(1953, 10, 5), {18, -2}, 0, CobraEnd::Hoe, "East Olive"},
        {on(1953, 10, 25), {19, -2}, 0, CobraEnd::CaughtForZoo, "East Olive"},
    };
    return list;
}

std::string cobraFlag(int cobra) { return "tt.event.cobras." + std::to_string(cobra); }

CobraDay cobraOn(int cobra, const Date& d, const FlagLookup& flag)
{
    const Cobra& c = cobras()[size_t(cobra)];
    const int toFound = daysBetween(d, c.date);
    if (daysBetween(cobras().front().date, d) < 0)
        return CobraDay::None;
    if (toFound < 0)
        return CobraDay::Gone;
    if (const int s = flag ? flag(cobraFlag(cobra)) : 0; s > 0 && stamp(d) >= s)
        return CobraDay::Gone;
    return toFound == 0 ? CobraDay::Out : CobraDay::Hiding;
}

bool showNight(const Date& d) { return onDay(*event("tv_night"), d); }

} // namespace sandbox::springfield
