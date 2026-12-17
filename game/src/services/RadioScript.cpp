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

std::string describeSuspect(const SuspectDescription& d, float time, uint32_t seed)
{
    const Who w = whoOf(d, time);
    std::string out;

    // Who: sex, age, build, height.
    std::vector<std::string> body;
    if (const std::string b = detail(d, Trait::Build, time); !b.empty())
        body.push_back(b);
    if (d.usable(Trait::Height, time))
        body.push_back(std::string(d.shaky(Trait::Height, time) ? "possibly " : "") + "about " + spokenHeight(d.get(Trait::Height)));
    std::string age;
    if (d.usable(Trait::Age, time))
        age = std::string(d.shaky(Trait::Age, time) ? "possibly " : "") + "in " + w.his() + " " + d.get(Trait::Age);
    if (w.known || !body.empty() || !age.empty()) {
        std::string who = w.known ? std::string(d.shaky(Trait::Sex, time) ? "possibly a " : "a ") + d.get(Trait::Sex) : "";
        if (!age.empty())
            who += (who.empty() ? "" : " ") + age;
        std::vector<std::string> parts;
        if (!who.empty())
            parts.push_back(who);
        parts.insert(parts.end(), body.begin(), body.end());
        std::string lead = pick(mix(seed, 1), {"Suspect is described as ", "Suspect is ", "Caller describes the suspect as ",
                                               "We're looking for "});
        if (who.empty())
            lead = "Suspect is ";
        std::string line = lead + join(parts, ", ");
        if (who.empty() && !body.empty() && line.find("Suspect is medium") != std::string::npos)
            line = "Suspect is of " + join(parts, ", ");
        out += line + ". ";
    }

    // Hair and face.
    const std::string hair = detail(d, Trait::Hair, time), face = detail(d, Trait::FacialHair, time);
    if (!hair.empty() || !face.empty()) {
        std::vector<std::string> parts;
        if (!hair.empty())
            parts.push_back(hair);
        if (!face.empty())
            parts.push_back(face);
        if (mix(seed, 2) % 2u == 0u)
            out += capitalised(std::string(w.he()) + (w.known ? " has " : " has ")) + join(parts) + ". ";
        else
            out += capitalised(join(parts)) + ". ";
    }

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
    if (!clothes.empty()) {
        const uint32_t k = mix(seed, 3) % 3u;
        const std::string lead = k == 0 ? std::string(w.hes()) + " wearing " : k == 1 ? std::string(w.heWas()) + " last seen wearing "
                                                                                    : std::string(w.hes()) + " dressed in ";
        out += capitalised(lead) + join(clothes) + ". ";
    }

    // What they're carrying.
    if (const std::string c = detail(d, Trait::Carrying, time); !c.empty())
        out += std::string(pick(mix(seed, 4), {"Suspect is carrying ", "Be advised, suspect is carrying ",
                                               "Suspect was seen carrying "})) +
               withArticle(c) + ". ";

    // The weapon.
    if (const std::string wpn = detail(d, Trait::Weapon, time); !wpn.empty())
        out += std::string(pick(mix(seed, 5), {"Suspect is armed with ", "Caller reports the suspect has ",
                                               "Suspect is believed to be armed with "})) +
               withArticle(wpn) + ". " + pick(mix(seed, 6), {"Use caution.", "Approach with caution.", "Officers use caution."}) + " ";
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

std::string describeVehicle(const SuspectDescription& d, float time, uint32_t seed)
{
    const std::string colour = d.usable(Trait::VehicleColour, time) ? d.get(Trait::VehicleColour) : std::string();
    const std::string model = d.usable(Trait::Vehicle, time) ? d.get(Trait::Vehicle) : std::string();
    if (colour.empty() && model.empty())
        return {};
    const bool unsure = (!colour.empty() && d.shaky(Trait::VehicleColour, time)) || (!model.empty() && d.shaky(Trait::Vehicle, time));
    std::string car = colour.empty() ? model : model.empty() ? colour + " vehicle" : colour + " " + model;
    std::string out = std::string(pick(mix(seed, 11), {"Suspect vehicle is ", "Suspect is driving ", "Vehicle is "})) +
                      (unsure ? "possibly " : "") + withArticle(car);
    if (d.usable(Trait::Plate, time)) {
        const std::string& plate = d.get(Trait::Plate);
        if (plate.size() >= 7)
            out += ", Kaskaw plate " + phoneticPlate(plate);
        else
            out += ", partial plate " + phoneticPlate(plate);
    }
    out += ".";
    if (const std::string s = detail(d, Trait::VehicleState, time); !s.empty()) {
        if (s.find("stolen") != std::string::npos)
            out += " Vehicle was just taken in a carjacking.";
        else if (s.find("flat") != std::string::npos)
            out += " Vehicle is running on a flat tire.";
        else if (s.find("smashed") != std::string::npos)
            out += " Vehicle has heavy front end damage.";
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
    std::string out = pick(mix(seed, 21), {"Last seen ", "Suspect was last seen ", "Last known direction, "});
    if (d.inCar)
        out += heading ? d.get(Trait::Heading) + "bound" : std::string("on");
    else
        out += heading ? "on foot, running " + d.get(Trait::Heading) : std::string("on foot");
    if (!onStreet.empty())
        out += (d.inCar && heading ? " on " : " on ") + onStreet;
    if (!toward.empty() && heading)
        out += " toward " + toward;
    return out + ".";
}

std::string crimeCall(const std::string& what, const std::string& place, const SuspectDescription& d, float time, uint32_t seed)
{
    std::string crime = what;
    for (char& c : crime)
        if (c == ':')
            c = ',';
    if (crime.rfind("a ", 0) == 0 || crime.rfind("someone", 0) == 0)
        crime = "report of " + crime;
    if (crime.find("armed robbery at") != std::string::npos)
        crime.replace(crime.find("armed robbery at"), 16, "armed robbery in progress at");
    std::string out = std::string(pick(mix(seed, 31), {"All units, ", "Any unit in the area, ", "Attention all units, "})) + crime;
    if (!place.empty())
        out += (crime.find(" at ") == std::string::npos ? ", " : ", near ") + place;
    out += ".";
    const std::string s = describeSuspect(d, time, seed), v = describeVehicle(d, time, seed), m = describeMovement(d, time, seed);
    if (s.empty() && v.empty() && m.empty())
        out += pick(mix(seed, 32), {" No suspect description at this time.", " No further description at this time."});
    for (const std::string& part : {s, v, m})
        if (!part.empty())
            out += " " + part;
    return out;
}

std::string descriptionUpdate(const SuspectDescription& d, float time, uint32_t seed)
{
    std::string out = pick(mix(seed, 41), {"All units, updated description.", "All units, be advised, updated suspect information.",
                                           "Update on the suspect."});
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

} // namespace sandbox::radio
