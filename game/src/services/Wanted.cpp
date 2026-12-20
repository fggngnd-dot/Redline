#include "Wanted.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <string>
#include <vector>

namespace sandbox {

namespace {
constexpr float kHotSeconds = 6.0f;
float searchSeconds(int stars) { return 35.0f + 15.0f * float(stars); }

// How long each detail lasts unconfirmed (seconds for its certainty to fall to ~37%).
constexpr std::array<float, kTraits> kLife = {
    900.0f, // sex
    700.0f, // age
    600.0f, // build
    600.0f, // height
    420.0f, // hair
    300.0f, // facial hair
    800.0f, // marks (a face tattoo sticks in the mind)
    260.0f, // top
    240.0f, // shirt
    300.0f, // bottoms
    200.0f, // shoes
    150.0f, // carrying
    100.0f, // weapon
    170.0f, // vehicle
    200.0f, // vehicle colour
    120.0f, // vehicle state
    240.0f, // plate
    25.0f,  // heading
    25.0f,  // street
};
// How much each detail counts when officers size someone up.
constexpr std::array<float, kTraits> kWeight = {
    0.5f, // sex
    0.2f, // age
    0.4f, // build
    0.3f, // height
    0.5f, // hair
    0.2f, // facial hair
    0.9f, // marks
    1.0f, // top
    0.5f, // shirt
    0.7f, // bottoms
    0.4f, // shoes
    0.9f, // carrying (a duffel bag stands out)
    0.8f, // weapon
    1.2f, // vehicle
    0.9f, // vehicle colour
    0.6f, // vehicle state
    1.5f, // plate
    0.0f, // heading (where to look, not who)
    0.0f, // street
};
bool personTrait(Trait t) { return int(t) <= int(Trait::Weapon); }
bool vehicleTrait(Trait t)
{
    return t == Trait::Vehicle || t == Trait::VehicleColour || t == Trait::VehicleState || t == Trait::Plate;
}
// Visible on a driver through the windscreen.
bool seenInCar(Trait t)
{
    return t == Trait::Sex || t == Trait::Hair || t == Trait::FacialHair || t == Trait::Age || t == Trait::Top || t == Trait::Marks;
}
// The marks as separate things ("a tattoo on his neck, a black eye").
std::vector<std::string> markList(const std::string& v)
{
    std::vector<std::string> out;
    size_t at = 0;
    while (at < v.size()) {
        size_t comma = v.find(", ", at);
        if (comma == std::string::npos)
            comma = v.size();
        if (comma > at)
            out.push_back(v.substr(at, comma - at));
        at = comma + 2;
    }
    return out;
}
bool movement(Trait t) { return t == Trait::Heading || t == Trait::Street; }

uint32_t mix(uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h;
}
float chance01(uint32_t seed, int what) { return float(mix(seed, uint32_t(what) * 7919u) & 0xFFFFu) / 65535.0f; }
} // namespace

// ---- The description -------------------------------------------------------------

void SuspectDescription::set(Trait t, const std::string& v, float sureness, float time)
{
    value[size_t(t)] = v;
    sure[size_t(t)] = sureness;
    when[size_t(t)] = time;
}

float SuspectDescription::freshness(Trait t, float time) const
{
    if (!knows(t))
        return 0.0f;
    return sure[size_t(t)] * std::exp(-std::max(0.0f, time - when[size_t(t)]) / kLife[size_t(t)]);
}

bool SuspectDescription::empty() const
{
    for (const std::string& v : value)
        if (!v.empty())
            return false;
    return true;
}

std::string SuspectDescription::person(float time) const
{
    auto part = [&](Trait t) -> std::string {
        const float f = freshness(t, time);
        if (f < 0.15f)
            return {};
        return get(t) + (f < 0.4f ? "?" : "");
    };
    auto join = [](std::string& out, const std::string& p, const char* sep) {
        if (!p.empty())
            out += (out.empty() ? "" : sep) + p;
    };
    std::string who;
    for (Trait t : {Trait::Sex, Trait::Age, Trait::Build, Trait::Height, Trait::Hair, Trait::FacialHair, Trait::Marks})
        join(who, part(t), ", ");
    std::string clothes;
    for (Trait t : {Trait::Top, Trait::Shirt, Trait::Bottoms, Trait::Shoes})
        join(clothes, part(t), ", ");
    std::string out = who;
    join(out, clothes, "; ");
    if (const std::string c = part(Trait::Carrying); !c.empty())
        join(out, "carrying " + c, "; ");
    if (const std::string w = part(Trait::Weapon); !w.empty())
        join(out, "armed: " + w, "; ");
    return out;
}

std::string SuspectDescription::vehicle(float time) const
{
    auto part = [&](Trait t) -> std::string {
        const float f = freshness(t, time);
        if (f < 0.15f)
            return {};
        return get(t) + (f < 0.4f ? "?" : "");
    };
    const std::string colour = part(Trait::VehicleColour), model = part(Trait::Vehicle), state = part(Trait::VehicleState);
    if (colour.empty() && model.empty())
        return {};
    std::string out = colour.empty() ? model : model.empty() ? colour + " car" : colour + " " + model;
    if (const std::string plate = part(Trait::Plate); !plate.empty())
        out += ", plate " + plate + (inCar && plate.size() < 7 ? "..." : "");
    if (!state.empty())
        out += " (" + state + ")";
    return out;
}

std::string SuspectDescription::text(float time) const
{
    const std::string p = person(time), v = vehicle(time);
    std::string out = p;
    if (!v.empty())
        out += (out.empty() ? "in a " : "; in a ") + v;
    if (freshness(Trait::Heading, time) > 0.25f)
        out += (out.empty() ? "" : "; ") + std::string("heading ") + get(Trait::Heading);
    return out;
}

SuspectDescription witnessed(const SuspectDescription& truth, float distance, bool saw, int callers, uint32_t seed,
                             float time)
{
    SuspectDescription d;
    d.inCar = truth.inCar;
    d.carId = truth.carId;
    d.carModel = truth.carModel;
    if (!saw) {
        // Only heard it: maybe which way a car went, by the sound of it.
        if (truth.knows(Trait::Heading) && truth.inCar)
            d.set(Trait::Heading, truth.get(Trait::Heading), 0.4f, time);
        return d;
    }
    // What can be made out from there: close up, nearly everything; across the street, the big things.
    const float clarity = std::clamp(1.15f - distance / 40.0f, 0.15f, 1.0f);
    // Bigger, brighter things first; small things only up close.
    constexpr std::array<float, kTraits> kNoticed = {
        0.95f, // sex
        0.55f, // age
        0.70f, // build
        0.45f, // height
        0.60f, // hair
        0.30f, // facial hair
        0.80f, // marks (what people remember first)
        0.95f, // top
        0.55f, // shirt (under a jacket)
        0.70f, // bottoms
        0.35f, // shoes
        0.85f, // carrying
        0.90f, // weapon
        0.75f, // vehicle (make and model: not everyone knows cars)
        0.95f, // vehicle colour
        0.60f, // vehicle state
        0.50f, // plate
        0.70f, // heading
        0.60f, // street
    };
    // More callers: more chances that somebody noticed each thing.
    const int tries = std::clamp(callers, 1, 4);
    for (int t = 0; t < kTraits; ++t) {
        const Trait tr = Trait(t);
        if (!truth.knows(tr))
            continue;
        if (truth.inCar && personTrait(tr) && !seenInCar(tr) && Trait(t) != Trait::Weapon && distance > 6.0f)
            continue; // the driver's jeans, from the pavement? No.
        float p = kNoticed[size_t(t)] * clarity;
        if ((tr == Trait::Shoes || tr == Trait::FacialHair) && distance > 12.0f)
            p *= 0.2f;
        if (tr == Trait::Marks && distance > 10.0f)
            p *= 0.45f; // a neck tattoo from across the street: maybe
        if (tr == Trait::Plate && distance > 25.0f)
            p = 0.0f;
        bool noticed = false;
        for (int k = 0; k < tries && !noticed; ++k)
            noticed = chance01(mix(seed, uint32_t(k)), t) < p;
        if (!noticed)
            continue;
        std::string v = truth.get(tr);
        if (tr == Trait::Plate) {
            // As much as they could read, from the start: all of it up close, a couple of characters from across the street.
            const size_t chars = distance < 6.0f ? v.size() : distance < 12.0f ? 4 : distance < 18.0f ? 3 : 2;
            v = v.substr(0, std::min(chars, v.size()));
        }
        d.set(tr, v, std::clamp(0.35f + 0.6f * clarity, 0.3f, 0.95f), time);
    }
    return d;
}

// ---- The wanted level --------------------------------------------------------------

float WantedLevel::heatFor(int stars)
{
    // Six stars: the army. Only a long, bloody spree gets there (no single crime is above
    // five): roughly a five-star manhunt that keeps going, officers shot, more killed.
    static const float kHeat[kMaxStars + 1] = {0.0f, 1.0f, 3.0f, 6.0f, 12.0f, 22.0f, 48.0f};
    return kHeat[std::clamp(stars, 0, kMaxStars)];
}

void WantedLevel::absorb(const SuspectDescription& r, float time)
{
    if (r.inCar || r.knows(Trait::Vehicle) || r.knows(Trait::VehicleColour)) {
        m_description.inCar = r.inCar;
        m_description.carId = r.carId;
        m_description.carModel = r.carModel;
    }
    for (int t = 0; t < kTraits; ++t) {
        const Trait tr = Trait(t);
        if (!r.knows(tr))
            continue;
        const float mine = m_description.freshness(tr, time), theirs = r.freshness(tr, time);
        if (tr == Trait::Plate && m_description.knows(tr)) {
            // Partial plates: one that starts like the other one agrees with it (and the longer one wins).
            const std::string& a = m_description.get(tr);
            const std::string& b = r.get(tr);
            const bool agree = a.compare(0, std::min(a.size(), b.size()), b, 0, std::min(a.size(), b.size())) == 0;
            if (agree) {
                m_description.set(tr, b.size() > a.size() ? b : a, 1.0f - (1.0f - mine) * (1.0f - theirs), time);
                continue;
            }
        }
        if (m_description.get(tr) == r.get(tr)) {
            // Agreed: surer.
            m_description.set(tr, r.get(tr), 1.0f - (1.0f - mine) * (1.0f - theirs), time);
        } else if (theirs >= mine * 0.8f) {
            // Something new (a new car, the gun put away): the newer report wins.
            m_description.set(tr, r.get(tr), theirs, time);
        } else {
            // Conflicting reports: less sure of what they had.
            m_description.sure[size_t(t)] *= 0.8f;
        }
    }
}

void WantedLevel::crime(int stars, const glm::vec3& where, float time, const SuspectDescription& description, bool seen)
{
    stars = std::clamp(stars, 1, 5);
    // Somebody they know well: the manhunt starts a star higher.
    if (m_stars == 0 && notoriety >= 0.5f && stars >= 2)
        stars = std::min(5, stars + 1);
    if (stars > m_stars || seen || time - m_lastCrime > 2.0f)
        m_lastKnown = where;
    // The heat ramps with every crime: worse crimes count for far more, seen by an officer
    // counts more, and a long record makes all of it count for more.
    if (time - m_lastCrime > 1.5f || stars > 2) {
        m_heat += std::pow(float(stars), 1.6f) * (seen ? 1.6f : 1.0f) * (1.0f + std::clamp(notoriety, 0.0f, 1.0f));
        ++m_crimes;
    }
    m_heat = std::max(m_heat, heatFor(stars));
    int level = 0;
    for (int s = 1; s <= kMaxStars; ++s)
        if (m_heat >= heatFor(s))
            level = s;
    m_stars = std::max({m_stars, stars, level});
    m_lastCrime = time;
    m_lastSeen = std::max(m_lastSeen, seen ? time : time - kHotSeconds); // a call places you, but not "right now"
    absorb(description, time);
    m_coolStep = 0.0f;
}

void WantedLevel::sighting(const glm::vec3& where, float time, const SuspectDescription& description)
{
    if (!active())
        return;
    m_lastKnown = where;
    m_lastSeen = time;
    absorb(description, time);
    m_coolStep = 0.0f;
}

void WantedLevel::update(float time, float dt)
{
    if (!active())
        return;
    if (searchLeft(time) > 0.0f)
        return;
    // Search over: a star goes every few seconds while you stay out of sight.
    m_coolStep += dt;
    if (m_coolStep > 6.0f) {
        m_coolStep = 0.0f;
        --m_stars;
        m_heat = std::min(m_heat, heatFor(m_stars));
        if (m_stars == 0) {
            m_description = {};
            m_heat = 0.0f;
            m_crimes = 0;
        }
    }
}

void WantedLevel::clear()
{
    const float n = notoriety;
    *this = WantedLevel{};
    notoriety = n; // the record outlives the manhunt
}

float WantedLevel::searchRadius(float time) const
{
    const float gone = std::max(0.0f, time - m_lastSeen - kHotSeconds);
    return std::min(30.0f + gone * 4.5f, 320.0f);
}

float WantedLevel::confidence(float time) const
{
    if (!active())
        return 0.0f;
    // The best few details carry the description.
    std::array<float, kTraits> f{};
    for (int t = 0; t < kTraits; ++t)
        f[size_t(t)] = movement(Trait(t)) ? 0.0f : m_description.freshness(Trait(t), time);
    std::sort(f.begin(), f.end(), std::greater<float>());
    return (f[0] + f[1] + f[2]) / 3.0f;
}

float WantedLevel::searchLeft(float time) const
{
    return std::max(0.0f, searchSeconds(m_stars) - (time - std::max({m_lastSeen, m_lastCrime, m_searchFrom})));
}

float WantedLevel::match(const SuspectDescription& now, float time) const
{
    if (!active())
        return 0.0f;
    const SuspectDescription& d = m_description;
    // The very car they're after.
    if (now.inCar && d.inCar && now.carId == d.carId && d.freshness(Trait::Vehicle, time) + d.freshness(Trait::VehicleColour, time) > 0.3f)
        return 1.0f;
    float agree = 0.0f, against = 0.0f, known = 0.0f;
    for (int t = 0; t < kTraits; ++t) {
        const Trait tr = Trait(t);
        const float f = d.freshness(tr, time) * kWeight[size_t(t)];
        if (f <= 0.0f)
            continue;
        if (vehicleTrait(tr) && !now.inCar)
            continue; // looking for a car; this is someone on foot (they may have ditched it: the person still counts)
        if (personTrait(tr) && now.inCar && !seenInCar(tr) && tr != Trait::Carrying)
            continue; // can't see a driver's jeans from the road
        if (movement(tr))
            continue;
        if (tr == Trait::Carrying && !now.knows(tr))
            continue; // dumped the bag: they still might be the one
        if ((tr == Trait::Weapon || tr == Trait::VehicleState) && !now.knows(tr))
            continue; // put away: neither for nor against
        known += f;
        if (tr == Trait::Marks) {
            // Each reported mark that still shows counts for; covered or gone counts against.
            const std::vector<std::string> said = markList(d.get(tr)), shown = markList(now.get(tr));
            int found = 0;
            for (const std::string& m : said)
                found += std::find(shown.begin(), shown.end(), m) != shown.end() ? 1 : 0;
            const float share = said.empty() ? 0.0f : float(found) / float(said.size());
            agree += f * share;
            against += f * (1.0f - share);
            continue;
        }
        if (tr == Trait::Plate ? now.get(tr).rfind(d.get(tr), 0) == 0 : now.get(tr) == d.get(tr))
            agree += f;
        else
            against += f;
    }
    if (known < 1e-3f)
        return 0.15f; // nothing to go on but being in the area
    const float score = (agree - 0.8f * against) / known; // -0.8 .. 1
    const float coverage = std::min(1.0f, known / 1.8f);  // a vague description fits lots of people
    return std::clamp((0.2f + 0.8f * score) * (0.4f + 0.6f * coverage), 0.0f, 1.0f);
}

const char* colourName(const glm::vec3& c)
{
    // Back to sRGB-ish for judging the colour.
    const glm::vec3 s = glm::pow(glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)), glm::vec3(1.0f / 2.2f));
    const float hi = std::max({s.r, s.g, s.b}), lo = std::min({s.r, s.g, s.b});
    const float sat = hi > 0.01f ? (hi - lo) / hi : 0.0f;
    if (sat < 0.18f) {
        if (hi > 0.85f) return "white";
        if (hi > 0.55f) return "silver";
        if (hi > 0.25f) return "grey";
        return "black";
    }
    const bool dark = hi < 0.45f;
    if (s.r >= s.g && s.r >= s.b) {
        if (s.g > s.r * 0.75f) return dark ? "olive" : "yellow";
        if (s.g > s.r * 0.42f) return dark ? "brown" : "orange";
        return dark ? "dark red" : "red";
    }
    if (s.g >= s.r && s.g >= s.b)
        return dark ? "dark green" : "green";
    return dark ? "dark blue" : "blue";
}

const char* compassName(float dx, float dz)
{
    // North is -Z, east is +X.
    static const char* kNames[8] = {"north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest"};
    const float a = std::atan2(dx, -dz); // 0 north, clockwise
    const int i = int(std::floor(a / (3.14159265f / 4.0f) + 0.5f));
    return kNames[size_t(((i % 8) + 8) % 8)];
}

} // namespace sandbox
