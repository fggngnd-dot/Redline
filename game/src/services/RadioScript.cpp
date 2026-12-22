#include "RadioScript.h"

#include <cstring>

#include <cctype>
#include <initializer_list>
#include <vector>

namespace sandbox::radio {

namespace {

uint32_t mix(uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h;
}

const char* kDigits[10] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
// The phonetic alphabet police radios use in the US.
const char* kLetters[26] = {"Adam",  "Boy",    "Charles", "David", "Edward", "Frank", "George", "Henry",  "Ida",
                            "John",  "King",   "Lincoln", "Mary",  "Nora",   "Ocean", "Paul",   "Queen",  "Robert",
                            "Sam",   "Tom",    "Union",   "Victor", "William", "X-ray", "Young", "Zebra"};

std::string capitalised(std::string s)
{
    if (!s.empty())
        s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

bool startsWithVowelSound(const std::string& s)
{
    if (s.empty())
        return false;
    const char c = char(std::tolower(static_cast<unsigned char>(s[0])));
    return c == 'a' || c == 'e' || c == 'i' || c == 'o' || (c == 'u' && s.rfind("uni", 0) != 0);
}

// Clothes that come in pairs take no "a": "blue jeans", "white sneakers".
bool plural(const std::string& item)
{
    for (const char* w : {"jeans", "pants", "trousers", "shorts", "sneakers", "trainers", "boots", "shoes", "sweatpants", "slacks"})
        if (item.size() >= std::string(w).size() && item.compare(item.size() - std::string(w).size(), std::string::npos, w) == 0)
            return true;
    return false;
}

std::string withArticle(const std::string& item)
{
    if (item.empty() || plural(item) || item.rfind("a ", 0) == 0 || item.rfind("an ", 0) == 0)
        return item;
    return (startsWithVowelSound(item) ? "an " : "a ") + item;
}

std::string join(const std::vector<std::string>& parts, const char* lastJoin = " and ")
{
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        const bool commaList = std::string(lastJoin) == ", ";
        if (i > 0)
            out += i + 1 == parts.size() && !commaList ? (parts.size() > 2 ? std::string(",") + lastJoin : std::string(lastJoin)) : ", ";
        out += parts[i];
    }
    return out;
}

struct Who {
    bool known = false, female = false;
    const char* he() const { return !known ? "the suspect" : female ? "she" : "he"; }
    const char* his() const { return !known ? "their" : female ? "her" : "his"; }
    const char* hes() const { return !known ? "the suspect is" : female ? "she's" : "he's"; }
    const char* heWas() const { return !known ? "the suspect was" : female ? "she was" : "he was"; }
};

Who whoOf(const SuspectDescription& d, float time)
{
    Who w;
    if (d.usable(Trait::Sex, time)) {
        w.known = true;
        w.female = d.get(Trait::Sex) == "female";
    }
    return w;
}

// The detail if it's worth saying, with "possibly" in front if it's shaky.
std::string detail(const SuspectDescription& d, Trait t, float time)
{
    if (!d.usable(t, time) || d.get(t).empty())
        return {};
    return (d.shaky(t, time) ? "possibly " : "") + d.get(t);
}

} // namespace

const char* pick(uint32_t seed, std::initializer_list<const char*> options)
{
    const uint32_t i = mix(seed, uint32_t(options.size())) % uint32_t(options.size());
    return *(options.begin() + i);
}

std::string capitalisedPlace(const std::string& place) { return capitalised(place); }

std::string phoneticPlate(const std::string& plate)
{
    std::vector<std::string> parts;
    for (char ch : plate) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isdigit(c))
            parts.push_back(kDigits[c - '0']);
        else if (std::isalpha(c))
            parts.push_back(kLetters[std::toupper(c) - 'A']);
    }
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i)
        out += (i ? ", " : "") + parts[i];
    return out;
}

std::string spokenHeight(const std::string& height)
{
    // "5'10\"" -> "five foot ten"
    const size_t q = height.find('\'');
    if (q == std::string::npos)
        return height;
    const int feet = std::atoi(height.substr(0, q).c_str());
    const int inches = std::atoi(height.substr(q + 1).c_str());
    static const char* kNumbers[12] = {"", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven"};
    if (feet < 1 || feet > 9 || inches < 0 || inches > 11)
        return height;
    return std::string(kNumbers[feet]) + " foot" + (inches ? std::string(" ") + kNumbers[inches] : std::string());
}

// The way scanner dispatchers read a suspect out: short clipped sentences, one
// thing at a time (who, hair and face, clothes top to bottom, what they carry,
// the weapon), each a beat on its own so it can be taken down. Nothing is left
// out; only the filler words are.
std::string describeSuspect(const SuspectDescription& d, float time, uint32_t seed)
{
    const Who w = whoOf(d, time);
    std::vector<std::string> sentences;

    // Who: sex and age, then build and height.
    std::string who;
    if (w.known)
        who = std::string(d.shaky(Trait::Sex, time) ? "possibly " : "") + d.get(Trait::Sex);
    if (d.usable(Trait::Age, time))
        who += (who.empty() ? "" : ", ") + std::string(d.shaky(Trait::Age, time) ? "possibly " : "") + "in " + w.his() + " " +
               d.get(Trait::Age);
    std::vector<std::string> body;
    if (const std::string b = detail(d, Trait::Build, time); !b.empty())
        body.push_back(b);
    if (d.usable(Trait::Height, time))
        body.push_back(std::string(d.shaky(Trait::Height, time) ? "possibly " : "") + "about " + spokenHeight(d.get(Trait::Height)));
    if (!who.empty()) {
        const uint32_t k = mix(seed, 1) % (w.known ? 3u : 2u);
        sentences.push_back(k == 0 ? "Suspect is " + std::string(w.known ? (d.shaky(Trait::Sex, time) ? "" : "a ") : "") + who
                            : k == 1 ? "Suspect, " + who
                                     : "Looking for " + std::string(w.known && !d.shaky(Trait::Sex, time) ? "a " : "") + who);
        if (!body.empty())
            sentences.push_back(capitalised(join(body, ", ")));
    } else if (!body.empty()) {
        sentences.push_back("Suspect is " + join(body, ", "));
    }

    // Hair and face.
    std::vector<std::string> head;
    for (Trait t : {Trait::Hair, Trait::FacialHair, Trait::Marks})
        if (const std::string h = detail(d, t, time); !h.empty())
            head.push_back(h);
    if (!head.empty())
        sentences.push_back(capitalised(join(head, ", ")));

    // Clothes, top to bottom.
    std::vector<std::string> clothes;
    const std::string top = detail(d, Trait::Top, time), shirt = detail(d, Trait::Shirt, time);
    if (!top.empty() && !shirt.empty())
        clothes.push_back(withArticle(top) + " over " + withArticle(shirt));
    else if (!top.empty())
        clothes.push_back(withArticle(top));
    else if (!shirt.empty())
        clothes.push_back(withArticle(shirt));
    for (Trait t : {Trait::Bottoms, Trait::Shoes})
        if (const std::string c = detail(d, t, time); !c.empty())
            clothes.push_back(withArticle(c));
    if (!clothes.empty())
        sentences.push_back(std::string(pick(mix(seed, 3), {"Wearing ", "Last seen wearing ", "Dressed in "})) + join(clothes, ", "));

    // What they're carrying, and the weapon.
    if (const std::string c = detail(d, Trait::Carrying, time); !c.empty())
        sentences.push_back(std::string(pick(mix(seed, 4), {"Carrying ", "Seen carrying "})) + withArticle(c));
    if (const std::string wpn = detail(d, Trait::Weapon, time); !wpn.empty())
        sentences.push_back(std::string(pick(mix(seed, 5), {"Armed with ", "Suspect is armed with ", "Caller reports "})) + withArticle(wpn));

    std::string out;
    for (const std::string& line : sentences)
        out += (out.empty() ? "" : " ") + line + ".";
    return out;
}

std::string describeVehicle(const SuspectDescription& d, float time, uint32_t seed)
{
    const std::string colour = d.usable(Trait::VehicleColour, time) ? d.get(Trait::VehicleColour) : std::string();
    const std::string model = d.usable(Trait::Vehicle, time) ? d.get(Trait::Vehicle) : std::string();
    if (colour.empty() && model.empty())
        return {};
    const bool unsure = (!colour.empty() && d.shaky(Trait::VehicleColour, time)) || (!model.empty() && d.shaky(Trait::Vehicle, time));
    const std::string car = colour.empty() ? model : model.empty() ? colour + " vehicle" : colour + " " + model;
    std::string out = std::string(pick(mix(seed, 11), {"Vehicle is ", "Suspect vehicle, ", "In "})) + (unsure ? "possibly " : "") +
                      withArticle(car) + ".";
    if (d.usable(Trait::Plate, time)) {
        const std::string& plate = d.get(Trait::Plate);
        out += (plate.size() >= 7 ? " Kaskaw plate " : " Partial plate ") + phoneticPlate(plate) + ".";
    }
    if (const std::string s = detail(d, Trait::VehicleState, time); !s.empty()) {
        if (s.find("stolen") != std::string::npos)
            out += " Vehicle was just taken in a carjacking.";
        else if (s.find("flat") != std::string::npos)
            out += " Running on a flat tire.";
        else if (s.find("smashed") != std::string::npos)
            out += " Heavy front end damage.";
        else
            out += " Vehicle is " + s + ".";
    }
    return out;
}

std::string describeMovement(const SuspectDescription& d, float time, uint32_t seed)
{
    const bool heading = d.usable(Trait::Heading, time);
    const bool street = d.usable(Trait::Street, time);
    if (!heading && !street)
        return {};
    std::string onStreet, toward;
    if (street) {
        const std::string& v = d.get(Trait::Street);
        const size_t bar = v.find('|');
        onStreet = v.substr(0, bar);
        if (bar != std::string::npos)
            toward = v.substr(bar + 1);
    }
    std::string out = pick(mix(seed, 21), {"Last seen ", "Suspect last seen ", "Last known, "});
    if (d.inCar)
        out += heading ? d.get(Trait::Heading) + "bound" : std::string("driving");
    else
        out += heading ? "on foot, heading " + d.get(Trait::Heading) : std::string("on foot");
    if (!onStreet.empty())
        out += " on " + onStreet;
    if (!toward.empty() && heading)
        out += ", toward " + toward;
    return out + ".";
}

CallCode callCode(const std::string& what)
{
    auto has = [&](const char* part) { return what.find(part) != std::string::npos; };
    if (has("robbery") || has("hold-up") || has("stick-up"))
        return {"two-eleven", "armed robbery", true, true};
    if (has("carjacking"))
        return {"two-fifteen", "carjacking", false, true};
    if (has("shots fired"))
        return {"ten seventy-one", "shots fired", false, true};
    if (has("someone shot"))
        return {"two-forty-five", "shooting, victim down", false, true};
    if (has("stabbed"))
        return {"two-forty-five", "stabbing", false, true};
    if (has("with a bat") || has("smashed into"))
        return {"two-forty-five", "assault with a deadly weapon", true, true};
    if (has("gun around") || has("with a gun"))
        return {"four-seventeen", "person with a gun", false, true};
    if (has("with a weapon"))
        return {"four-seventeen", "person brandishing a weapon", false, true};
    if (has("beaten") || has("thrown to the ground") || has("attacking"))
        return {"two-forty-two", "assault", true, false};
    if (has("fight"))
        return {"four-fifteen", "fight", true, false};
    if (has("hit-and-run"))
        return {"twenty-oh-oh-one", "hit and run, pedestrian struck", false, true};
    if (has("prowler"))
        return {"four-fifty-nine", "possible burglary, prowler on the property", true, false};
    if (has("creeping"))
        return {"", "suspicious person", false, false};
    return {"", what, false, false};
}

std::string crimeCall(const std::string& what, const std::string& place, const SuspectDescription& d, float time, uint32_t seed)
{
    // How it came in ("silent alarm: ...", "caught on a security camera: ...") and where it is ("... at Union Lake Bank").
    std::string source, body = what;
    if (const size_t colon = body.find(':'); colon != std::string::npos) {
        source = body.substr(0, colon);
        body = body.substr(colon + 1);
        while (!body.empty() && body.front() == ' ')
            body.erase(body.begin());
    }
    std::string at;
    if (const size_t a = body.find(" at "); a != std::string::npos)
        at = body.substr(a + 4);
    const CallCode code = callCode(body);

    // Who it's for: the district's cars by name, or everyone.
    std::string district = place;
    if (const size_t comma = place.rfind(", "); comma != std::string::npos)
        district = place.substr(comma + 2);
    else
        district.clear();
    if (district.rfind("The ", 0) == 0)
        district = district.substr(4);
    std::string out;
    const uint32_t h = mix(seed, 31) % 4u;
    out = h == 0 || district.empty() ? "All units." : h == 1 ? "Attention, " + district + " units." : h == 2 ? district + " units." : "Any unit in the area.";

    // The call: the code first, then the plain words, then where.
    if (!source.empty())
        out += " " + capitalised(source) + ".";
    std::string call;
    if (!code.code.empty())
        call = std::string(pick(mix(seed, 32), {"We have a ", "Report of a "})) + code.code + ", " + code.plain;
    else
        call = "Report of " + (code.plain.rfind("a ", 0) == 0 || code.plain.rfind("someone", 0) == 0 ? code.plain : withArticle(code.plain));
    if (code.inProgress)
        call += " in progress";
    if (!at.empty())
        call += ", " + at;
    out += " " + call + ".";
    if (!place.empty())
        out += " " + capitalised(at.empty() ? place : "near " + place) + ".";

    // Everything known about the suspect.
    const std::string s = describeSuspect(d, time, seed), v = describeVehicle(d, time, seed), m = describeMovement(d, time, seed);
    if (s.empty() && v.empty() && m.empty())
        out += pick(mix(seed, 33), {" No suspect description at this time.", " No further description at this time."});
    for (const std::string& part : {s, v, m})
        if (!part.empty())
            out += " " + part;

    // How to roll.
    const bool armed = d.usable(Trait::Weapon, time);
    if (armed || code.serious)
        out += " " + std::string(pick(mix(seed, 34), {"Code three.", "Proceed with caution.", "Code three, use caution.",
                                                       "Units respond code three."}));
    else
        out += " " + std::string(pick(mix(seed, 34), {"Units respond.", "Please investigate.", "Unit to respond, code two."}));
    return out;
}

std::string descriptionUpdate(const SuspectDescription& d, float time, uint32_t seed)
{
    std::string out = pick(mix(seed, 41), {"All units, updated description.", "All units, be advised. Updated suspect information.",
                                           "Update on the suspect.", "More on the suspect, from witnesses.",
                                           "Units, we've got a better description.", "Callers are adding to the description."});
    for (const std::string& part : {describeSuspect(d, time, seed), describeVehicle(d, time, seed), describeMovement(d, time, seed)})
        if (!part.empty())
            out += " " + part;
    return out;
}

std::string sayable(const std::string& text)
{
    // Checked against the voice's own phonemes: these came out garbled as written.
    static const std::pair<const char*, const char*> kRespell[] = {
        {"Michigain", "Michigan"}, {"Hurin'", "Hurrin'"},       {"Laramie", "Lara-mee"},
        {"Ruse-evelt", "Rooza-velt"}, {"Fullofit", "Full-of-it"}, {"P.D.", "P D"},
        {" Ave ", " Avenue "},   {" Ave.", " Avenue."},       {" Ave,", " Avenue,"},
    };
    std::string out = text;
    for (const auto& [from, to] : kRespell)
        for (size_t at = out.find(from); at != std::string::npos; at = out.find(from, at + std::strlen(to)))
            out.replace(at, std::strlen(from), to);
    return out;
}

namespace {
void replaceAll(std::string& s, const std::string& from, const std::string& to)
{
    for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size()))
        s.replace(at, from.size(), to);
}
bool startsWith(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
} // namespace

std::string relayed(const std::string& callsign, const std::string& unitText)
{
    std::string t = unitText;
    // Peel the radio etiquette off the front: "Dispatch, Squad 12, copy. ..."
    for (bool again = true; again;) {
        again = false;
        for (const std::string& p : {std::string("Dispatch, "), std::string("Dispatch: "), callsign + ", ", callsign + ". ", callsign,
                                     std::string("copy, "), std::string("Copy, "), std::string("copy. "), std::string("Copy. "), std::string(", ")})
            if (!p.empty() && startsWith(t, p)) {
                t.erase(0, p.size());
                again = true;
            }
    }
    // Their first person becomes her third person.
    static const std::pair<const char*, const char*> kSwap[] = {
        {"I'm going to", "they're going to"}, {"I'm ", "they're "}, {"I've got", "they've got"}, {"I've ", "they've "},
        {"I have ", "they have "}, {"I don't ", "they don't "}, {"I can't ", "they can't "}, {"so we don't spoil the track", "so the track isn't spoiled"}, {"I'll ", "they'll "}, {"my partner", "their partner"}, {"We're ", "They're "},
        {"we're ", "they're "}, {"We've ", "They've "}, {"we've ", "they've "}, {"We'll ", "They'll "}, {"we'll ", "they'll "},
        {"we lost", "they lost"}, {"We lost", "They lost"}, {"We have ", "They have "}, {"we have ", "they have "},
        {"Get me a", "They need a"}, {"get me a", "they need a"}, {"Need EMS", "Needs EMS"}, {"Show me ", ""}, {"show me ", ""},
        {"Step it up!", "Requesting backup!"}, {" me ", " them "}, {"Is dispatch down?", ""},
    };
    for (const auto& [from, to] : kSwap)
        replaceAll(t, from, to);
    while (!t.empty() && (t.back() == ' ' || t.back() == ','))
        t.pop_back();
    if (t.empty())
        return callsign + ".";
    // Short fragments read as status ("en route."), the rest as "<unit> advises".
    t[0] = char(std::tolower(static_cast<unsigned char>(t[0])));
    if (startsWith(t, "they're "))
        return callsign + " is " + t.substr(8);
    if (startsWith(t, "they've got "))
        return callsign + " has " + t.substr(12);
    if (startsWith(t, "they've "))
        return callsign + " has " + t.substr(8);
    if (startsWith(t, "en route") || startsWith(t, "responding") || startsWith(t, "on scene") || startsWith(t, "transporting") ||
        startsWith(t, "out at") || startsWith(t, "still in pursuit") || startsWith(t, "in pursuit"))
        return callsign + ", " + t;
    return callsign + " advises, " + t;
}

std::string withoutAck(const std::string& text)
{
    for (const char* lead : {"Copy, ", "Ten-four, "}) {
        if (!startsWith(text, lead))
            continue;
        std::string rest = text.substr(std::strlen(lead));
        for (const char* who : {"Squad ", "K9 ", "Unit "}) {
            if (!startsWith(rest, who))
                continue;
            const size_t end = rest.find_first_of(".!?");
            if (end == std::string::npos)
                return {};
            size_t next = end + 1;
            while (next < rest.size() && rest[next] == ' ')
                ++next;
            return rest.substr(next);
        }
    }
    return text;
}

} // namespace sandbox::radio
