#include "Wanted.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>

namespace sandbox {

namespace {
constexpr float kHotSeconds = 6.0f;
float searchSeconds(int stars) { return 35.0f + 15.0f * float(stars); }

// How long each detail lasts unconfirmed (seconds for its certainty to fall to ~37%).
constexpr std::array<float, kTraits> kLife = {
    900.0f, // sex
    600.0f, // build
    420.0f, // hair
    260.0f, // top
    300.0f, // bottoms
    200.0f, // shoes
    100.0f, // weapon
    170.0f, // vehicle
    200.0f, // vehicle colour
    120.0f, // vehicle state
    25.0f,  // heading
};
// How much each detail counts when officers size someone up.
constexpr std::array<float, kTraits> kWeight = {
    0.5f, // sex
    0.4f, // build
    0.5f, // hair
    1.0f, // top
    0.7f, // bottoms
    0.4f, // shoes
    0.8f, // weapon
    1.2f, // vehicle
    0.9f, // vehicle colour
    0.6f, // vehicle state
    0.0f, // heading (where to look, not who)
};
bool personTrait(Trait t) { return int(t) <= int(Trait::Weapon); }
bool vehicleTrait(Trait t) { return t == Trait::Vehicle || t == Trait::VehicleColour || t == Trait::VehicleState; }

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
    std::string who;
    for (Trait t : {Trait::Sex, Trait::Build, Trait::Hair}) {
        const std::string p = part(t);
        if (!p.empty())
            who += (who.empty() ? "" : ", ") + p;
    }
    std::string clothes;
    for (Trait t : {Trait::Top, Trait::Bottoms, Trait::Shoes}) {
        const std::string p = part(t);
        if (!p.empty())
            clothes += (clothes.empty() ? "" : ", ") + p;
    }
    std::string out = who;
    if (!clothes.empty())
        out += (out.empty() ? "" : "; ") + clothes;
    const std::string weapon = part(Trait::Weapon);
    if (!weapon.empty())
        out += (out.empty() ? "" : "; ") + std::string("armed: ") + weapon;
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
    const float h = freshness(Trait::Heading, time);
    if (h > 0.25f)
        out += (out.empty() ? "" : "; ") + get(Trait::Heading);
    return out;
}

namespace {
// "5'10\"" reads badly to a speech engine.
std::string sayable(std::string s)
{
    const size_t q = s.find("5'10\"");
    if (q != std::string::npos)
        s.replace(q, 5, "five ten");
    return s;
}
} // namespace

std::string SuspectDescription::spokenPerson(float time) const
{
    auto part = [&](Trait t) -> std::string {
        const float f = freshness(t, time);
        if (f < 0.15f || get(t).empty())
            return {};
        return (f < 0.4f || sure[size_t(t)] < 0.5f ? "possibly " : "") + sayable(get(t));
    };
    std::string out;
    auto add = [&](const std::string& p, const char* lead) {
        if (!p.empty())
            out += (out.empty() ? std::string() : std::string(", ")) + lead + p;
    };
    add(part(Trait::Sex), "");
    add(part(Trait::Build), "");
    add(part(Trait::Hair), "");
    bool wearing = false;
    for (Trait t : {Trait::Top, Trait::Bottoms, Trait::Shoes}) {
        const std::string p = part(t);
        if (p.empty())
            continue;
        // "a grey jacket", but "blue jeans", "white trainers".
        const bool single = t == Trait::Top && p.rfind("possibly ", 0) != 0;
        add((single ? "a " : "") + p, wearing ? "" : "wearing ");
        wearing = true;
    }
    add(part(Trait::Weapon), "armed with a ");
    return out;
}

std::string SuspectDescription::spokenVehicle(float time) const
{
    const float fc = freshness(Trait::VehicleColour, time), fm = freshness(Trait::Vehicle, time);
    const std::string colour = fc >= 0.15f ? get(Trait::VehicleColour) : std::string();
    const std::string model = fm >= 0.15f ? get(Trait::Vehicle) : std::string();
    if (colour.empty() && model.empty())
        return {};
    const bool unsure = (!colour.empty() && fc < 0.4f) || (!model.empty() && fm < 0.4f) ||
                        sure[size_t(Trait::Vehicle)] < 0.5f;
    std::string out = std::string(unsure ? "possibly " : "") + "a " + (colour.empty() ? model : model.empty() ? colour + " car" : colour + " " + model);
    if (freshness(Trait::VehicleState, time) >= 0.15f && !get(Trait::VehicleState).empty())
        out += ", " + get(Trait::VehicleState);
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
        // Only heard it: where, and maybe which way a car went.
        if (truth.knows(Trait::Heading))
            d.set(Trait::Heading, truth.get(Trait::Heading), 0.4f, time);
        return d;
    }
    // What can be made out from there: close up, nearly everything; across the street, the big things.
    const float clarity = std::clamp(1.15f - distance / 40.0f, 0.15f, 1.0f);
    // Bigger, brighter things first; small things only up close.
    constexpr std::array<float, kTraits> kNoticed = {
        0.95f, // sex
        0.70f, // build
        0.55f, // hair
        0.95f, // top
        0.70f, // bottoms
        0.35f, // shoes
        0.90f, // weapon
        0.75f, // vehicle (make and model: not everyone knows cars)
        0.95f, // vehicle colour
        0.60f, // vehicle state
        0.70f, // heading
    };
    // More callers: more chances that somebody noticed each thing.
    const int tries = std::clamp(callers, 1, 4);
    for (int t = 0; t < kTraits; ++t) {
        if (!truth.knows(Trait(t)))
            continue;
        if (truth.inCar && personTrait(Trait(t)) && Trait(t) != Trait::Sex && Trait(t) != Trait::Hair &&
            Trait(t) != Trait::Weapon && distance > 6.0f)
            continue; // the driver's clothes, from the pavement? Not much.
        float p = kNoticed[size_t(t)] * clarity * (t == int(Trait::Shoes) && distance > 12.0f ? 0.2f : 1.0f);
        bool noticed = false;
        for (int k = 0; k < tries && !noticed; ++k)
            noticed = chance01(mix(seed, uint32_t(k)), t) < p;
        if (noticed)
            d.set(Trait(t), truth.get(Trait(t)), std::clamp(0.35f + 0.6f * clarity, 0.3f, 0.95f), time);
    }
    return d;
}

// ---- The wanted level --------------------------------------------------------------

float WantedLevel::heatFor(int stars)
{
    static const float kHeat[6] = {0.0f, 1.0f, 3.0f, 6.0f, 12.0f, 22.0f};
    return kHeat[std::clamp(stars, 0, 5)];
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
    if (stars > m_stars || seen || time - m_lastCrime > 2.0f)
        m_lastKnown = where;
    // The heat ramps with every crime: worse crimes count for far more, and seen by an officer counts double.
    if (time - m_lastCrime > 1.5f || stars > 2) {
        m_heat += std::pow(float(stars), 1.6f) * (seen ? 1.6f : 1.0f);
        ++m_crimes;
    }
    m_heat = std::max(m_heat, heatFor(stars));
    int level = 0;
    for (int s = 1; s <= 5; ++s)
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
    *this = WantedLevel{};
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
        f[size_t(t)] = Trait(t) == Trait::Heading ? 0.0f : m_description.freshness(Trait(t), time);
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
        if (personTrait(tr) && now.inCar && tr != Trait::Sex && tr != Trait::Hair)
            continue; // can't see a driver's clothes from the road
        if ((tr == Trait::Weapon || tr == Trait::VehicleState) && !now.knows(tr))
            continue; // put away: neither for nor against
        known += f;
        if (now.get(tr) == d.get(tr))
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
