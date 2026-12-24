#include "Hunting.h"

#include "World.h"
#include "combat/Combat.h"
#include "wild/WildCountry.h"
#include "wildlife/Ecology.h"

#include <algorithm>
#include <cctype>
#include <cmath>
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
constexpr float kDragKg = 160.0f;      // the heaviest carcass one person can drag (a big buck, a hog); elk and bears get skinned
constexpr float kSellRange = 40.0f;    // a carcass this near Earl's counter (dragged in, or in your truck outside) sells whole

// " (3-star)" for prompts.
std::string gradeTag(const wildlife::Animal& a)
{
    return a.legendary >= 0 ? std::string() : " (" + std::to_string(std::clamp(a.grade, 1, 3)) + "-star)";
}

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
        {"Hunting and fishing licence", "One season, all game in season, hook and line", 35},
        {"Hunting Rifle", ".30-06 bolt-action, 4-12x scope, 20 rounds", 650},
        {".30-06 rounds x20", "Soft-point hunting loads", 40},
        {"Bare Bones compound bow", "70 lb draw, sight, 12 broadhead arrows", 480},
        {"Broadhead arrows x12", "Carbon shafts, three-blade heads", 30},
        {"Ask Earl about the legends", "Free, and worth every penny", 0},
        {"Pay the warden's fine", "Clears your name with the DNR", 0},
        {"Spinning rod and tackle box", "7 ft rod, 12 lb line, spinners, plugs, jigs, spoons, crawlers", 140},
    };
}

GameDate Hunting::date() const
{
    GameDate d;
    if (m_day >= 1.0f) {
        // The game's one calendar (the weather's, W7): seasons, the rut and hunting all agree.
        d.dayOfYear = std::clamp(int(m_day), 1, 365);
        return d;
    }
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
    // Left too long, or chewed on (W5): the hair slips and the hide's torn.
    if (wildlife::hideSpoiled(a.decay, a.eaten))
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
    // A poor animal never makes a fine hide, however clean the shot (W7: its grade caps it),
    // and a day in the summer sun (or the truck bed) takes the shine off it.
    q = std::min(q, a.grade);
    if (a.decay > 18.0f)
        q -= 1;
    return PeltQuality(std::clamp(q, 1, 3));
}

void Hunting::step(const HuntingInput& in, const HuntingContext& ctx, std::vector<wildlife::AnimalDeath> deaths, float dt)
{
    m_time += dt;
    m_day = ctx.dayOfYear;
    // A tap of E (let go quickly) or a hold (W7: tap to drag, hold to skin).
    m_tap = false;
    if (in.interactHeld) {
        m_held += dt;
    } else {
        m_tap = m_wasHeld && m_held < 0.35f && !m_spent;
        m_held = 0.0f;
        m_spent = false;
    }
    m_wasHeld = in.interactHeld;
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
    // The rod (W8): by the water it takes E and the hands; nothing to skin while it's out.
    bool fishing = false;
    if (!m_storeOpen && ctx.world && ctx.wildlife && !m_dragging) {
        fishing = m_fishing.step(in.fishing, *ctx.world, ctx.wildlife->fishes(), ctx.player, ctx.playerYaw, ctx.onFoot, m_licence,
                                 dt);
        if (!m_fishing.prompt().empty() && (fishing || m_prompt.empty()))
            m_prompt = m_fishing.prompt();
        const std::string m = m_fishing.takeMessage();
        if (!m.empty())
            say(m);
        if (m_fishing.fine > 0) {
            m_fine += m_fishing.fine;
            m_fishing.fine = 0;
        }
    }
    if (!m_storeOpen && !fishing)
        skinning(in, ctx, dt);
    m_sense = in.sense && ctx.onFoot;
    m_trackTimer -= dt;
    if (m_sense && m_trackTimer <= 0.0f) {
        readTracks(ctx);
        studyAnimal(ctx);
        m_trackTimer = 0.25f;
    } else if (!m_sense) {
        m_trackReading.clear();
        m_study.clear();
    }
}

void Hunting::skinning(const HuntingInput& in, const HuntingContext& ctx, float dt)
{
    if (!ctx.wildlife)
        return;
    if (!ctx.onFoot) {
        // Got in a car (or fell): let go of whatever you were dragging.
        if (m_dragging)
            if (Animal* a = ctx.wildlife->find(m_dragging))
                a->hauledBy = 0;
        m_dragging = 0;
        m_burden = 0.0f;
        return;
    }
    if (hauling(in, ctx, dt))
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
        // Too far gone to bother with (W5).
        const wildlife::CarcassStage stage = wildlife::carcassStage(best->decay);
        if (stage >= wildlife::CarcassStage::Remains || best->eaten > 0.6f) {
            m_prompt = std::string("Nothing worth taking: ") + what + " is " +
                       (best->eaten > 0.6f ? "mostly eaten" : wildlife::carcassStageName(stage));
            return;
        }
        const bool spoiled = wildlife::meatSpoiled(best->decay);
        const std::string state = best->eaten > 0.08f ? " (chewed on)"
                                  : stage == wildlife::CarcassStage::Fresh ? (spoiled ? " (meat turning)" : "")
                                                                           : std::string(" (") + wildlife::carcassStageName(stage) + ")";
        const float duration = s.gameClass == 2 ? 3.5f : s.gameClass == 1 ? 2.5f : 1.5f;
        if (m_skinning != best->id) {
            m_skinning = best->id;
            m_skinTime = 0.0f;
        }
        // Small enough to drag whole (W7): a tap of E takes hold of it by the antlers or the legs.
        const float kg = ctx.wildlife->carcassKg(*best);
        const bool draggable = kg <= kDragKg && best->legendary < 0;
        // Field dressing (W7): anything deer-sized gets gutted first while it's fresh. It sheds
        // about a fifth of its weight, cools and keeps longer, and Earl pays more for the meat.
        const bool dressable = !best->dressed && kg >= wildlife::kDressMinKg && stage == wildlife::CarcassStage::Fresh &&
                               !spoiled && best->eaten < 0.08f;
        if (draggable && m_tap) {
            m_dragging = best->id;
            best->hauledBy = 1;
            m_skinning = 0;
            m_skinTime = 0.0f;
            say("You take hold of " + what + (s.horns == wildlife::Horns::Antlers ? " by the antlers." : ".") +
                " Haul it to your truck or to Earl's counter.");
            return;
        }
        if (m_spent) {
            m_prompt = "Field dressed: let go of E, then hold it again to skin";
        } else if (dressable && in.interactHeld && (m_held > 0.35f || !draggable)) {
            const float dressTime = s.gameClass == 2 ? 4.5f : 3.0f;
            m_skinTime += dt;
            m_prompt = "Field dressing " + what + "...";
            m_progress = std::min(1.0f, m_skinTime / dressTime);
            if (m_skinTime >= dressTime) {
                best->dressed = true;
                say("Field dressed " + what + ": the guts are out, it's lighter to haul and it'll keep longer.");
                m_skinning = 0;
                m_skinTime = 0.0f;
                m_spent = true; // let go of E before the skinning starts
            }
        } else if (in.interactHeld && (m_held > 0.35f || !draggable) && !dressable) {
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
                const int meat = best->roadkill || spoiled ? 0 : int(std::lround(float(s.meatValue / 2) * (1.0f - best->eaten)));
                p.value = int(std::lround(float(base) * mult)) + meat;
                best->skinned = true;
                m_pelts.push_back(p);
                say("Skinned: " + p.name() + ", worth $" + std::to_string(p.poached ? p.value / 2 : p.value) +
                    (p.poached ? " (poached: only under the counter)" : ""));
                m_skinning = 0;
                m_skinTime = 0.0f;
            }
        } else {
            if (!in.interactHeld)
                m_skinTime = 0.0f;
            m_prompt = std::string(dressable ? "Hold E to field dress " : "Hold E to skin ") + what + state + gradeTag(*best) +
                       (best->dressed ? " (dressed)" : "") + (draggable ? ", tap E to drag it whole" : "");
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
    m_prompt = "1-9 to buy or sell, E to leave the counter";
    if (in.menuPick >= 0 && in.menuPick < int(m_items.size()))
        buy(in.menuPick, ctx);
    sellCarcasses(ctx, false); // what's out front, for the menu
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
        // Whole carcasses first: in your truck out front, or dragged in to the counter (W7).
        const int whole = sellCarcasses(ctx);
        m_cash += whole;
        // The creel (W8): Earl buys fish by the pound for the cooler.
        if (!m_fishing.creel.empty()) {
            const int fish = m_fishing.creelValue();
            m_cash += fish;
            say("Earl weighed out " + std::to_string(m_fishing.creel.size()) + (m_fishing.creel.size() == 1 ? " fish" : " fish") +
                    " for $" + std::to_string(fish),
                true);
            m_fishing.creel.clear();
            if (m_pelts.empty())
                return;
        }
        if (m_pelts.empty()) {
            if (whole == 0)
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
    case 8:
        if (m_fishing.owned) {
            say("\"You got a rod. Go wet a line: the lake, the tarns up top, any creek.\"");
        } else if (pay(m_items[8].price)) {
            m_fishing.owned = true;
            say("Bought a spinning rod and a tackle box. By the water, E gets the rod out; the mouse wheel changes lures.", true);
        }
        break;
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

// ---- Hauling (W7) ----------------------------------------------------------------------------

bool Hunting::hauling(const HuntingInput& in, const HuntingContext& ctx, float dt)
{
    (void)dt;
    m_burden = 0.0f;
    const float yaw = ctx.playerYaw;
    const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw));
    // The nearest tailgate within reach.
    const TruckBed* bed = nullptr;
    float bedD = 2.8f;
    for (const TruckBed& b : ctx.beds) {
        const float d = glm::distance(glm::vec2(b.tail.x, b.tail.z), glm::vec2(ctx.player.x, ctx.player.z));
        if (d < bedD) {
            bedD = d;
            bed = &b;
        }
    }
    auto inBed = [&](const TruckBed& b, float* kg) {
        int n = 0;
        if (kg)
            *kg = 0.0f;
        for (const auto& ap : ctx.wildlife->animals())
            if (ap->inCar == b.car && ap->state == AnimalState::Dead) {
                ++n;
                if (kg)
                    *kg += ctx.wildlife->carcassKg(*ap);
            }
        return n;
    };
    if (m_dragging) {
        Animal* a = ctx.wildlife->find(m_dragging);
        if (!a || a->state != AnimalState::Dead || a->inCar) {
            m_dragging = 0;
            return false;
        }
        const SpeciesInfo& s = wildlife::species(a->species);
        const float kg = ctx.wildlife->carcassKg(*a);
        m_burden = std::clamp(kg / kDragKg, 0.15f, 1.0f);
        // Head first behind you, sliding over the ground.
        const float reach = 0.7f + s.bodyLength * 0.45f;
        const glm::vec3 at = ctx.player - fwd * reach;
        if (ctx.world)
            ctx.wildlife->layCarcass(*ctx.world, a->id, at, yaw, true);
        const std::string what = "the " + lower(s.name);
        if (bed) {
            float load = 0.0f;
            const int n = inBed(*bed, &load);
            const bool room = n < 4 && load + kg < 450.0f;
            m_prompt = room ? "Press E to load " + what + " into the truck bed" : "The truck bed's full: press E to drop " + what;
            if (in.interact) {
                if (room) {
                    // Laid along the bed, head to the tailgate, side by side with what's there.
                    const glm::vec3 right = bed->carRotation * glm::vec3(1.0f, 0.0f, 0.0f);
                    const glm::vec3 along = bed->carRotation * glm::vec3(0.0f, 0.0f, 1.0f);
                    const float side = n == 0 ? 0.0f : (n % 2 == 1 ? 1.0f : -1.0f) * bed->width * 0.22f;
                    const float lie = std::max(0.12f, a->bones[wildlife::Chest].position.y -
                                                          (ctx.world ? ctx.world->groundHeight(glm::vec2(a->bones[wildlife::Chest].position.x,
                                                                                                         a->bones[wildlife::Chest].position.z))
                                                                     : 0.0f));
                    const glm::vec3 spot = bed->centre + right * side + along * (n >= 2 ? 0.25f : 0.0f) + glm::vec3(0.0f, lie, 0.0f);
                    const float headYaw = std::atan2(-along.x, -along.z);
                    ctx.wildlife->layCarcass(*ctx.world, a->id, spot, headYaw, false);
                    ctx.wildlife->attachCarcass(a->id, bed->car, bed->carPosition, bed->carRotation);
                    a->hauledBy = 0;
                    m_dragging = 0;
                    m_burden = 0.0f;
                    say("Loaded " + what + " into the truck bed" + (a->decay < 6.0f ? ". Get it to Earl before it turns." : "."));
                } else {
                    a->hauledBy = 0;
                    m_dragging = 0;
                    m_burden = 0.0f;
                }
            }
        } else {
            m_prompt = "Dragging " + what + gradeTag(*a) + ": press E to let go";
            if (in.interact) {
                a->hauledBy = 0;
                m_dragging = 0;
                m_burden = 0.0f;
            }
        }
        return true;
    }
    // At a tailgate with something in the bed: take it out.
    if (bed && inBed(*bed, nullptr) > 0) {
        Animal* last = nullptr;
        for (const auto& ap : ctx.wildlife->animals())
            if (ap->inCar == bed->car && ap->state == AnimalState::Dead)
                last = ap.get();
        if (last) {
            const std::string what = "the " + lower(wildlife::species(last->species).name);
            m_prompt = "Press E to take " + what + " out of the truck bed";
            if (in.interact) {
                ctx.wildlife->detachCarcass(last->id);
                last->hauledBy = 1;
                m_dragging = last->id;
            }
            return true;
        }
    }
    return false;
}

void Hunting::studyAnimal(const HuntingContext& ctx)
{
    // The hunter's eye on what you're facing: the nearest animal in a narrow cone.
    m_study.clear();
    if (!ctx.wildlife)
        return;
    const glm::vec2 me(ctx.player.x, ctx.player.z), f(std::sin(ctx.playerYaw), std::cos(ctx.playerYaw));
    const Animal* best = nullptr;
    float bestD = 140.0f;
    for (const auto& ap : ctx.wildlife->animals()) {
        const Animal& a = *ap;
        if (a.state == AnimalState::Dead)
            continue;
        const glm::vec2 to = glm::vec2(a.position.x, a.position.z) - me;
        const float d = glm::length(to);
        if (d < 1.0f || d > bestD || glm::dot(to / d, f) < 0.975f)
            continue;
        best = &a;
        bestD = d;
    }
    if (!best)
        return;
    const SpeciesInfo& s = wildlife::species(best->species);
    std::string what = best->legendary >= 0 ? std::string(wildlife::legendary(best->legendary).name)
                                            : std::to_string(std::clamp(best->grade, 1, 3)) + "-star " + lower(s.name) +
                                                  (best->young > 0.05f ? " (young)" : best->male ? " (male)" : " (female)");
    std::string why;
    if (!inSeason(best->species, &why))
        what += " - " + why;
    m_study = what + ", " + std::to_string(int(bestD)) + " m";
}

int Hunting::carcassValue(const Animal& a) const
{
    const SpeciesInfo& s = wildlife::species(a.species);
    const PeltQuality q = a.legendary >= 0 ? PeltQuality::Perfect : judge(a, s);
    const int base = a.legendary >= 0 ? wildlife::legendary(a.legendary).peltValue : s.peltValue;
    const float mult = q == PeltQuality::Perfect ? 1.0f : q == PeltQuality::Good ? 0.6f : 0.25f;
    // Whole, the meat comes too (Earl has a cooler and a butcher's block out back), as long as
    // it hasn't turned and wasn't run over.
    const bool spoiled = wildlife::meatSpoiled(a.decay);
    // Gutted in the field, the meat's cleaner and cooler: Earl pays a bit more for it.
    const int meat = a.roadkill || spoiled ? 0
                                           : int(std::lround(float(s.meatValue) * (1.0f - a.eaten) * (a.dressed ? 1.15f : 1.0f)));
    return int(std::lround(float(base) * mult)) + meat;
}

int Hunting::sellCarcasses(const HuntingContext& ctx, bool sell)
{
    if (!sell)
        m_carcassOffer = {};
    if (!ctx.wildlife || !ctx.world)
        return 0;
    const glm::vec3 counter = wild::wildCountry(*ctx.world).storeCounter();
    std::vector<uint32_t> sold;
    int total = 0, count = 0;
    for (const auto& ap : ctx.wildlife->animals()) {
        const Animal& a = *ap;
        if (a.state != AnimalState::Dead || a.skinned || wildlife::carcassStage(a.decay) >= wildlife::CarcassStage::Remains)
            continue;
        if (glm::distance(glm::vec2(a.position.x, a.position.z), glm::vec2(counter.x, counter.z)) > kSellRange)
            continue;
        if (!a.inCar && a.hauledBy == 0 && !a.killedByPlayer)
            continue; // (not someone else's roadkill that happens to be lying in the lot)
        const bool poached = std::find(m_poached.begin(), m_poached.end(), a.id) != m_poached.end();
        const int v = carcassValue(a);
        total += poached ? v / 2 : v;
        ++count;
        sold.push_back(a.id);
    }
    if (!sell) {
        // Just looking (the counter's open): what Earl would give, for the menu.
        m_carcassOffer.count = count;
        m_carcassOffer.value = total;
        return total;
    }
    for (uint32_t id : sold) {
        if (id == m_dragging) {
            m_dragging = 0;
            m_burden = 0.0f;
        }
        ctx.wildlife->removeCarcass(id);
    }
    if (count > 0)
        say("Earl took " + std::to_string(count) + (count == 1 ? " carcass" : " carcasses") + " off your hands for $" +
                std::to_string(total),
            true);
    return total;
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

} // namespace sandbox::hunting
