#include "Hunting.h"

#include "World.h"
#include "combat/Combat.h"
#include "wild/WildCountry.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::hunting {

using wildlife::Animal;
using wildlife::AnimalState;
using wildlife::SpeciesId;
using wildlife::SpeciesInfo;

namespace {

constexpr float kDaySeconds = 1440.0f; // a game day: 24 real minutes
constexpr int kMaxPelts = 10;          // what fits over your shoulders and in the truck bed
constexpr float kWardenHeat = 180.0f;
constexpr int kPoachingFine = 250;

const int kMonthStart[13] = {1, 32, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366};
const char* const kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// Day `d` (1..365) between `from` and `to` inclusive, wrapping over New Year.
bool between(int d, int from, int to)
{
    return from <= to ? d >= from && d <= to : d >= from || d <= to;
}

struct Season {
    int from, to; // days of the year; from = 0: never open (protected)
    const char* label;
};

// Kaskaw's hunting seasons (the regulations booklet Earl keeps by the till).
Season seasonOf(SpeciesId s)
{
    switch (s) {
    case SpeciesId::Whitetail: return {274, 15, "Oct 1 - Jan 15"};
    case SpeciesId::Elk: return {244, 334, "Sep 1 - Nov 30"};
    case SpeciesId::BlackBear: return {258, 304, "Sep 15 - Oct 31"};
    case SpeciesId::Cottontail: return {244, 59, "Sep 1 - Feb 28"};
    case SpeciesId::Wolf: return {0, 0, "protected"};
    case SpeciesId::MuleDeer: return {274, 15, "Oct 1 - Jan 15"};
    case SpeciesId::Moose: return {258, 304, "Sep 15 - Oct 31"};
    case SpeciesId::Pronghorn: return {274, 304, "Oct 1 - Oct 31"};
    case SpeciesId::Bison: return {274, 334, "Oct 1 - Nov 30"};
    case SpeciesId::Bighorn: return {244, 304, "Sep 1 - Oct 31"};
    case SpeciesId::MountainGoat: return {244, 304, "Sep 1 - Oct 31"};
    case SpeciesId::Grizzly:
    case SpeciesId::Cougar:
    case SpeciesId::Lynx:
    case SpeciesId::Wolverine:
    case SpeciesId::Otter:
    case SpeciesId::Alligator: return {0, 0, "protected"};
    case SpeciesId::Bobcat: return {305, 46, "Nov 1 - Feb 15"};
    case SpeciesId::Raccoon:
    case SpeciesId::GrayFox:
    case SpeciesId::Opossum:
    case SpeciesId::Skunk:
    case SpeciesId::Beaver:
    case SpeciesId::Badger: return {305, 46, "Nov 1 - Feb 15"}; // the trapping season
    default: return {1, 365, "all year"};
    }
}

std::string compass(glm::vec2 dir)
{
    static const char* const names[8] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
    // North is -Z, east is +X.
    const float a = std::atan2(dir.x, -dir.y);
    int i = int(std::lround(a / (3.14159265f / 4.0f)));
    i = ((i % 8) + 8) % 8;
    return names[i];
}

std::string lower(std::string s)
{
    for (char& c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// A goose for someone's oven, hawk feathers on the black market, crow feathers for fly-tying.
int birdValue(wildlife::BirdKind k) { return wildlife::birdInfo(k).value; }

} // namespace

const char* qualityName(PeltQuality q)
{
    switch (q) {
    case PeltQuality::Poor: return "poor";
    case PeltQuality::Good: return "good";
    default: return "perfect";
    }
}

std::string Pelt::name() const
{
    if (bird)
        return std::string(wildlife::birdName(birdKind)) + (wildlife::birdInfo(birdKind).food ? " (dressed)" : " feathers");
    if (snake)
        return std::string(wildlife::snakeName(snakeKind)) + " skin";
    if (legendary >= 0)
        return std::string(wildlife::legendary(legendary).name) + " pelt";
    return std::string(wildlife::species(species).peltName) + " (" + qualityName(quality) + ")";
}

const char* GameDate::monthName() const
{
    for (int m = 0; m < 12; ++m)
        if (dayOfYear < kMonthStart[m + 1])
            return kMonths[m];
    return kMonths[11];
}

int GameDate::dayOfMonth() const
{
    for (int m = 0; m < 12; ++m)
        if (dayOfYear < kMonthStart[m + 1])
            return dayOfYear - kMonthStart[m] + 1;
    return 31;
}

Hunting::Hunting()
{
    m_items = {
        {"Sell pelts", "Earl buys every hide you carry", 0},
        {"Hunting licence", "One season, all game in season", 35},
        {"Hunting Rifle", ".30-06 bolt-action, 4-12x scope, 20 rounds", 650},
        {".30-06 rounds x20", "Soft-point hunting loads", 40},
        {"Bare Bones compound bow", "70 lb draw, sight, 12 broadhead arrows", 480},
        {"Broadhead arrows x12", "Carbon shafts, three-blade heads", 30},
        {"Ask Earl about the legends", "Free, and worth every penny", 0},
        {"Pay the warden's fine", "Clears your name with the DNR", 0},
    };
}

GameDate Hunting::date() const
{
    GameDate d;
    if (m_calendarDay >= 0.0f) {
        d.dayOfYear = std::clamp(int(m_calendarDay) + 1, 1, 365);
        return d;
    }
    const int day = int(m_startDay + m_time / kDaySeconds);
    d.dayOfYear = (day - 1) % 365 + 1;
    return d;
}

bool Hunting::inSeason(SpeciesId s, std::string* why) const
{
    const Season season = seasonOf(s);
    if (season.from == 0) {
        if (why)
            *why = std::string(wildlife::species(s).plural) + " are protected in Kaskaw";
        return false;
    }
    if (!between(date().dayOfYear, season.from, season.to)) {
        if (why)
            *why = std::string(wildlife::species(s).name) + " season is " + season.label;
        return false;
    }
    if (!m_licence && wildlife::species(s).gameClass > 0) {
        if (why)
            *why = "no hunting licence";
        return false;
    }
    return true;
}

std::string Hunting::seasonsToday() const
{
    std::string open;
    for (int i = 0; i < wildlife::kSpeciesCount; ++i) {
        const Season season = seasonOf(SpeciesId(i));
        if (season.from == 0 || season.from == 1)
            continue; // protected, or open all year: not news
        if (between(date().dayOfYear, season.from, season.to)) {
            if (!open.empty())
                open += ", ";
            open += wildlife::species(i).plural;
        }
    }
    return open.empty() ? "only varmints in season" : "open: " + open;
}

int Hunting::peltsValue() const
{
    int v = 0;
    for (const Pelt& p : m_pelts)
        v += p.poached ? p.value / 2 : p.value;
    return v;
}

void Hunting::say(const std::string& text, bool important)
{
    m_messages.push_back({text, m_time, important});
    while (m_messages.size() > 5)
        m_messages.pop_front();
}

void Hunting::playerHurt(float damage, SpeciesId by, const char* what)
{
    m_health = std::max(0.0f, m_health - damage);
    m_sinceHurt = 0.0f;
    if (m_health <= 0.0f)
        mauled();
    else if (what && damage >= 2.5f)
        say(std::string("The ") + lower(what) + " bit you!" +
                (std::string(what) != "Black rat snake" && std::string(what) != "Burmese python" ? " Venom is in your blood." : ""),
            true);
    else if (!what && damage >= 20.0f)
        say(std::string("The ") + lower(wildlife::species(by).name) + " tore into you!", true);
}

void Hunting::mauled()
{
    // No death and hospital yet: you come round, shaken, with a little health.
    say("You were mauled. You come round a while later, shaking.", true);
    m_health = 30.0f;
    m_sinceHurt = 0.0f;
}

PeltQuality Hunting::judge(const Animal& a, const SpeciesInfo& s) const
{
    if (a.roadkill)
        return PeltQuality::Poor;
    using combat::WeaponClass;
    const WeaponClass w = a.killedWith;
    // The right tool for the game: rifles and bows for deer and up, a
    // shotgun or bow for small game. Anything else tears the hide.
    int q = 3;
    if (s.gameClass == 2) {
        if (w == WeaponClass::Shotgun || w == WeaponClass::Smg || w == WeaponClass::Handgun || w == WeaponClass::Melee)
            q = 1;
    } else if (s.gameClass == 1) {
        if (w == WeaponClass::Shotgun || w == WeaponClass::Smg || w == WeaponClass::Melee)
            q = 2;
    } else {
        if (w == WeaponClass::Rifle || w == WeaponClass::Smg)
            q = 1;
    }
    if (a.hits >= 4)
        q -= 2;
    else if (a.hits >= 2 && !a.cleanKill)
        q -= 1;
    return PeltQuality(std::clamp(q, 1, 3));
}

void Hunting::step(const HuntingInput& in, const HuntingContext& ctx, std::vector<wildlife::AnimalDeath> deaths, float dt)
{
    m_time += dt;
    m_sinceHurt += dt;
    if (m_sinceHurt > 6.0f && m_health < 100.0f)
        m_health = std::min(100.0f, m_health + 4.0f * dt);
    while (!m_messages.empty() && m_time - m_messages.front().time > 9.0f)
        m_messages.pop_front();
    if (m_wardenHeat > 0.0f) {
        m_wardenHeat = std::max(0.0f, m_wardenHeat - dt);
        if (m_wardenHeat == 0.0f && m_fine > 0)
            say("The warden gave up the search. The fine still stands at Ironback Outdoor.");
    }

    // What the player killed: the law, and the legends.
    for (const wildlife::AnimalDeath& d : deaths) {
        if (!d.byPlayer || (d.animal & (wildlife::WildlifeSystem::kBirdBit | wildlife::WildlifeSystem::kSnakeBit)))
            continue; // birds and snakes: judged when picked up
        m_kills[size_t(d.species)]++;
        if (d.legendary >= 0) {
            m_legendaryTaken[size_t(d.legendary)] = true;
            say(std::string("You brought down ") + wildlife::legendary(d.legendary).name + "!", true);
        }
        std::string why;
        if (!inSeason(d.species, &why)) {
            m_poached.push_back(d.animal);
            // The Department of Natural Resources has ears in these hills:
            // a shot near a trail, a stand or a cabin gets reported.
            bool heard = false;
            if (ctx.world) {
                const glm::vec2 at(d.where.x, d.where.z);
                for (const wild::Poi& p : wild::wildCountry(*ctx.world).pois())
                    if (p.kind != wild::PoiKind::Mine && p.kind != wild::PoiKind::Bigfoot &&
                        glm::distance(p.position, at) < 900.0f)
                        heard = true;
            }
            if (heard) {
                m_wardenHeat = kWardenHeat;
                m_fine += kPoachingFine;
                say("Poaching (" + why + "). A game warden is on the way: $" + std::to_string(kPoachingFine) + " fine.",
                    true);
            } else {
                say("Poached (" + why + "). Nobody heard... this time.");
            }
        }
    }

    legendaries(ctx, dt);
    m_prompt.clear();
    m_progress = 0.0f;
    store(in, ctx);
    if (!m_storeOpen)
        skinning(in, ctx, dt);
    m_sense = in.sense && ctx.onFoot;
    m_trackTimer -= dt;
    if (m_sense && m_trackTimer <= 0.0f) {
        readTracks(ctx);
        m_trackTimer = 0.25f;
    } else if (!m_sense) {
        m_trackReading.clear();
    }
}

void Hunting::skinning(const HuntingInput& in, const HuntingContext& ctx, float dt)
{
    if (!ctx.wildlife || !ctx.onFoot)
        return;
    // The nearest carcass at your feet.
    Animal* best = nullptr;
    float bestD = 2.6f;
    for (const auto& ap : ctx.wildlife->animals()) {
        Animal& a = *ap;
        if (a.state != AnimalState::Dead || a.skinned)
            continue;
        const float d = glm::distance(a.bones[wildlife::Chest].position, ctx.player + glm::vec3(0, 0.3f, 0));
        const float reach = 1.6f + wildlife::species(a.species).bodyLength * 0.5f;
        if (d < std::min(bestD, reach)) {
            best = &a;
            bestD = d;
        }
    }
    if (best) {
        const SpeciesInfo& s = wildlife::species(best->species);
        const std::string what = best->legendary >= 0 ? wildlife::legendary(best->legendary).name
                                                      : "the " + lower(s.name);
        if (int(m_pelts.size()) >= kMaxPelts) {
            m_prompt = "You can't carry another pelt: sell at Ironback Outdoor";
            return;
        }
        const float duration = s.gameClass == 2 ? 3.5f : s.gameClass == 1 ? 2.5f : 1.5f;
        if (m_skinning != best->id) {
            m_skinning = best->id;
            m_skinTime = 0.0f;
        }
        if (in.interactHeld) {
            m_skinTime += dt;
            m_prompt = "Skinning " + what + "...";
            m_progress = std::min(1.0f, m_skinTime / duration);
            if (m_skinTime >= duration) {
                Pelt p;
                p.species = best->species;
                p.legendary = best->legendary;
                p.quality = best->legendary >= 0 ? PeltQuality::Perfect : judge(*best, s);
                p.poached = std::find(m_poached.begin(), m_poached.end(), best->id) != m_poached.end();
                const int base = best->legendary >= 0 ? wildlife::legendary(best->legendary).peltValue : s.peltValue;
                const float mult = p.quality == PeltQuality::Perfect ? 1.0f : p.quality == PeltQuality::Good ? 0.6f : 0.25f;
                p.value = int(std::lround(float(base) * mult)) + (best->roadkill ? 0 : s.meatValue / 2);
                best->skinned = true;
                m_pelts.push_back(p);
                say("Skinned: " + p.name() + ", worth $" + std::to_string(p.poached ? p.value / 2 : p.value) +
                    (p.poached ? " (poached: only under the counter)" : ""));
                m_skinning = 0;
                m_skinTime = 0.0f;
            }
        } else {
            m_skinTime = 0.0f;
            m_prompt = "Hold E to skin " + what;
        }
        return;
    }
    m_skinning = 0;
    m_skinTime = 0.0f;
    // A bird on the ground.
    for (const wildlife::Bird& b : ctx.wildlife->birds()) {
        if (!b.dead || glm::distance(b.position, ctx.player) > 2.2f || b.position.y > ctx.player.y + 1.0f)
            continue;
        if (int(m_pelts.size()) >= kMaxPelts) {
            m_prompt = "You can't carry any more";
            return;
        }
        m_prompt = std::string("Press E to pick up the ") + lower(wildlife::birdName(b.kind));
        if (in.interact) {
            Pelt p;
            p.bird = true;
            p.birdKind = b.kind;
            p.value = birdValue(b.kind);
            // Hawks, eagles, owls and herons are protected; geese, ducks, turkeys and pheasants have a season;
            // crows, parakeets and Big Ernie's escapees are fair game all year.
            const int day = date().dayOfYear;
            const wildlife::BirdInfo& bi = wildlife::birdInfo(b.kind);
            p.poached = bi.protectedBird || (bi.seasonFrom != 0 && !(between(day, bi.seasonFrom, bi.seasonTo) && m_licence));
            m_pelts.push_back(p);
            say("Picked up: " + p.name() + (p.poached ? " (not legal to take)" : ""));
            ctx.wildlife->removeBird(b.id);
        }
        return;
    }
    // A dead snake: its skin.
    for (const wildlife::Snake& sn : ctx.wildlife->snakes()) {
        if (sn.state != wildlife::SnakeState::Dead || glm::distance(sn.points[size_t(wildlife::kSnakePoints / 2)], ctx.player) > 2.4f)
            continue;
        if (int(m_pelts.size()) >= kMaxPelts) {
            m_prompt = "You can't carry any more";
            return;
        }
        m_prompt = std::string("Press E to skin the ") + lower(wildlife::snakeName(sn.kind));
        if (in.interact) {
            Pelt p;
            p.snake = true;
            p.snakeKind = sn.kind;
            p.value = wildlife::snakeInfo(sn.kind).value;
            m_pelts.push_back(p);
            say("Skinned: " + p.name() + ", worth $" + std::to_string(p.value));
            ctx.wildlife->removeSnake(sn.id);
        }
        return;
    }
}

void Hunting::store(const HuntingInput& in, const HuntingContext& ctx)
{
    if (!ctx.world) {
        m_storeOpen = false;
        return;
    }
    const glm::vec3 counter = wild::wildCountry(*ctx.world).storeCounter();
    const float d = glm::distance(counter, ctx.player + glm::vec3(0, 1.0f, 0));
    if (!ctx.onFoot || d > 4.5f) {
        if (m_storeOpen)
            say("\"Come back now, y'hear. Mind the bears.\"");
        m_storeOpen = false;
        return;
    }
    if (!m_storeOpen) {
        m_prompt = "Press E to talk to Earl at the counter";
        if (in.interact) {
            m_storeOpen = true;
            say(m_fine > 0 ? "\"Warden was in asking about you. Just so you know.\""
                           : "\"Welcome to Ironback Outdoor! Everything for the outdoorsman, nothing for the fish.\"");
        }
        return;
    }
    if (in.menuClose || in.interact) {
        m_storeOpen = false;
        return;
    }
    m_prompt = "1-8 to buy or sell, E to leave the counter";
    if (in.menuPick >= 0 && in.menuPick < int(m_items.size()))
        buy(in.menuPick, ctx);
}

void Hunting::buy(int index, const HuntingContext& ctx)
{
    auto pay = [&](int price) {
        if (m_cash < price) {
            say("\"That's $" + std::to_string(price) + ", friend. Come back when you've sold a few hides.\"");
            return false;
        }
        m_cash -= price;
        return true;
    };
    combat::Combat* c = ctx.combat;
    switch (index) {
    case 0: {
        if (m_pelts.empty()) {
            say("\"You got nothing to sell. Go shoot something. In season.\"");
            return;
        }
        int legal = 0, under = 0;
        for (const Pelt& p : m_pelts)
            (p.poached ? under : legal) += p.poached ? p.value / 2 : p.value;
        m_cash += legal + under;
        say("Sold " + std::to_string(m_pelts.size()) + (m_pelts.size() == 1 ? " pelt" : " pelts") + " for $" +
                std::to_string(legal + under) + (under > 0 ? " ($" + std::to_string(under) + " under the counter)" : ""),
            true);
        m_pelts.clear();
        break;
    }
    case 1:
        if (m_licence) {
            say("\"You already got one. Laminated, even.\"");
        } else if (pay(m_items[1].price)) {
            m_licence = true;
            say("Bought a Kaskaw hunting licence. " + seasonsToday(), true);
        }
        break;
    case 2:
        if (c && c->owned(combat::WeaponId::HuntingRifle)) {
            say("\"You've got the Wimpchester already. Buy some rounds.\"");
        } else if (c && pay(m_items[2].price)) {
            c->give(combat::WeaponId::HuntingRifle, 20);
            c->select(combat::WeaponId::HuntingRifle);
            say("Bought the Hunting Rifle. Right mouse to look through the scope.", true);
        }
        break;
    case 3:
        if (c && !c->owned(combat::WeaponId::HuntingRifle))
            say("\"Rounds won't do you much good without the rifle.\"");
        else if (c && pay(m_items[3].price)) {
            c->give(combat::WeaponId::HuntingRifle, 20);
            say("Bought 20 rounds of .30-06.");
        }
        break;
    case 4:
        if (c && c->owned(combat::WeaponId::Bow)) {
            say("\"One bow's plenty. Arrows are by the door.\"");
        } else if (c && pay(m_items[4].price)) {
            c->give(combat::WeaponId::Bow, 12);
            c->select(combat::WeaponId::Bow);
            say("Bought the Bare Bones compound bow. Quiet: animals barely hear it.", true);
        }
        break;
    case 5:
        if (c && !c->owned(combat::WeaponId::Bow))
            say("\"Arrows without a bow is just darts, son.\"");
        else if (c && pay(m_items[5].price)) {
            c->give(combat::WeaponId::Bow, 12);
            say("Bought 12 broadhead arrows.");
        }
        break;
    case 6: {
        static const char* const tales[] = {
            "\"Old Ironjaw. Bear big as a truck, took three bullets in '09 and walked off. Lives up by his den in the "
            "high timber.\"",
            "\"The Kessick Ghost: an elk white as a sheet. Shows up at that meadow up the valley, never when you're "
            "looking.\"",
        };
        for (int i = 0; i < wildlife::kLegendaryCount; ++i)
            m_legendaryKnown[size_t(i)] = true;
        say(tales[size_t(m_taleIndex % 2)], true);
        m_taleIndex++;
        say("The legendary animals' haunts are marked on your compass.");
        break;
    }
    case 7:
        if (m_fine <= 0)
            say("\"You don't owe the state a dime. Yet.\"");
        else if (pay(m_fine)) {
            say("Paid the $" + std::to_string(m_fine) + " poaching fine. The warden calls off the search.", true);
            m_fine = 0;
            m_wardenHeat = 0.0f;
        }
        break;
    default: break;
    }
}

void Hunting::readTracks(const HuntingContext& ctx)
{
    m_trackReading.clear();
    if (!ctx.wildlife)
        return;
    const glm::vec2 me(ctx.player.x, ctx.player.z);
    const wildlife::TrackPrint* best = nullptr;
    float bestD = 5.0f;
    bool blood = false;
    for (const wildlife::TrackPrint& t : ctx.wildlife->tracks()) {
        const float d = glm::distance(t.position, me);
        if (t.blood && d < 5.0f)
            blood = true;
        if (!t.blood && d < bestD) {
            best = &t;
            bestD = d;
        }
    }
    if (!best) {
        m_trackReading = blood ? "Blood on the ground. Something's hit." : "No tracks here.";
        return;
    }
    const SpeciesInfo& s = wildlife::species(best->species);
    const float age = ctx.wildlife->time() - best->time;
    std::string old = age < 60.0f ? "fresh" : age < 300.0f ? std::to_string(int(age / 60.0f)) + " min old" : "old";
    // Which way: from the next print of the same animal, else the print's own heading.
    glm::vec2 dir(std::sin(best->yaw), std::cos(best->yaw));
    float gap = 0.0f;
    for (const wildlife::TrackPrint& t : ctx.wildlife->tracks())
        if (t.animal == best->animal && !t.blood && t.time > best->time) {
            dir = t.position - best->position;
            gap = glm::length(dir);
            break;
        }
    const char* pace = gap > 2.2f * s.shoulderHeight ? "running" : gap > 0.0f ? "walking" : "";
    m_trackReading = std::string(s.name) + ", " + old + ", " + pace + (pace[0] ? " " : "") + compass(dir);
    if (blood)
        m_trackReading += " - blood trail";
}

void Hunting::legendaries(const HuntingContext& ctx, float dt)
{
    if (!ctx.world || !ctx.wildlife)
        return;
    const wild::WildCountry& wc = wild::wildCountry(*ctx.world);
    if (!m_areasFound) {
        m_areasFound = true;
        if (const wild::Poi* den = wc.find(wild::PoiKind::BearDen))
            m_legendaryArea[0] = {den->position.x, 0.0f, den->position.y};
        if (const wild::Poi* meadow = wc.find(wild::PoiKind::ElkMeadow))
            m_legendaryArea[1] = {meadow->position.x, 0.0f, meadow->position.y};
    }
    for (float& c : m_legendaryCooldown)
        c = std::max(0.0f, c - dt);
    const glm::vec2 me(ctx.player.x, ctx.player.z);
    for (int i = 0; i < wildlife::kLegendaryCount; ++i) {
        if (m_legendaryTaken[size_t(i)])
            continue;
        const glm::vec2 area(m_legendaryArea[size_t(i)].x, m_legendaryArea[size_t(i)].z);
        if (area == glm::vec2(0.0f))
            continue;
        const float d = glm::distance(me, area);
        if (d < 900.0f && !m_legendaryHinted[size_t(i)]) {
            m_legendaryHinted[size_t(i)] = true;
            say(i == 0 ? "Claw marks high on the pines. This is Ironjaw's country."
                       : "Pale hair caught on the bark. The Ghost has been through here.",
                true);
        }
        if (d > 650.0f || m_legendaryCooldown[size_t(i)] > 0.0f)
            continue;
        bool alive = false;
        for (const auto& ap : ctx.wildlife->animals())
            alive = alive || ap->legendary == i;
        if (!alive) {
            // Somewhere in the area, out of sight.
            const float a = float(i) * 2.1f + m_time * 0.37f;
            const glm::vec2 at = area + glm::vec2(std::cos(a), std::sin(a)) * 70.0f;
            ctx.wildlife->spawnLegendary(*ctx.world, i, at);
            m_legendaryCooldown[size_t(i)] = 120.0f;
        }
    }
}

void Hunting::save(std::ostream& out) const
{
    for (const Pelt& p : m_pelts)
        out << "hunt pelt " << int(p.species) << " " << int(p.quality) << " " << p.legendary << " " << int(p.poached) << " "
            << int(p.bird) << " " << int(p.birdKind) << " " << int(p.snake) << " " << int(p.snakeKind) << " " << p.value << "\n";
    for (int i = 0; i < wildlife::kSpeciesCount; ++i)
        if (m_kills[size_t(i)] > 0)
            out << "hunt kills " << i << " " << m_kills[size_t(i)] << "\n";
    for (int i = 0; i < wildlife::kLegendaryCount; ++i)
        if (m_legendaryTaken[size_t(i)] || m_legendaryKnown[size_t(i)])
            out << "hunt legendary " << i << " " << int(m_legendaryTaken[size_t(i)]) << " " << int(m_legendaryKnown[size_t(i)]) << "\n";
}

bool Hunting::loadLine(const std::string& line)
{
    if (line.rfind("hunt ", 0) != 0)
        return false;
    std::istringstream s(line.substr(5));
    std::string what;
    s >> what;
    if (what == "pelt") {
        int species = 0, quality = 2, poached = 0, bird = 0, birdKind = 0, snake = 0, snakeKind = 0;
        Pelt p;
        if (s >> species >> quality >> p.legendary >> poached >> bird >> birdKind >> snake >> snakeKind >> p.value &&
            species >= 0 && species < wildlife::kSpeciesCount) {
            p.species = wildlife::SpeciesId(species);
            p.quality = PeltQuality(std::clamp(quality, 1, 3));
            p.poached = poached != 0;
            p.bird = bird != 0;
            p.birdKind = wildlife::BirdKind(birdKind);
            p.snake = snake != 0;
            p.snakeKind = wildlife::SnakeKind(snakeKind);
            m_pelts.push_back(p);
        }
    } else if (what == "kills") {
        int i = 0, n = 0;
        if (s >> i >> n && i >= 0 && i < wildlife::kSpeciesCount)
            m_kills[size_t(i)] = n;
    } else if (what == "legendary") {
        int i = 0, taken = 0, known = 0;
        if (s >> i >> taken >> known && i >= 0 && i < wildlife::kLegendaryCount) {
            m_legendaryTaken[size_t(i)] = taken != 0;
            m_legendaryKnown[size_t(i)] = known != 0;
        }
    }
    return true;
}

void Hunting::clearProgress()
{
    m_pelts.clear();
    m_kills.fill(0);
    m_legendaryTaken.fill(false);
    m_legendaryKnown.fill(false);
    m_legendaryHinted.fill(false);
    m_wardenHeat = 0.0f;
    m_fine = 0;
    m_poached.clear();
}

} // namespace sandbox::hunting
