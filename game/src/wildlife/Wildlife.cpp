#include "Wildlife.h"

#include "Ecology.h"
#include "Rhythms.h"
#include "Roadside.h"
#include "BirdParts.h"

#include "Cars.h"
#include "World.h"
#include "wild/WildCountry.h"

#include <redline/Log.h>
#include <redline/physics/Vehicle.h>

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::wildlife {

namespace {

constexpr float kPi = 3.14159265f;

float wrapAngle(float a)
{
    while (a > kPi)
        a -= 2.0f * kPi;
    while (a < -kPi)
        a += 2.0f * kPi;
    return a;
}

float approach(float v, float target, float rate)
{
    return v < target ? std::min(v + rate, target) : std::max(v - rate, target);
}

glm::vec2 flat(const glm::vec3& v) { return {v.x, v.z}; }
glm::vec2 heading(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }
float yawOf(glm::vec2 d) { return std::atan2(d.x, d.y); }

const LegendaryInfo kLegendaries[kLegendaryCount] = {
    {"Old Ironjaw", "A black bear the size of a pickup truck. Ate a park ranger's lunch, and the ranger's truck.",
     SpeciesId::BlackBear, 1.45f, glm::vec3(1.6f, 1.25f, 1.0f), false, 0, 3.0f, 1200},
    {"The Kessick Ghost", "A white bull elk seen at dawn in the high meadows. Some say it isn't there at all.",
     SpeciesId::Elk, 1.1f, glm::vec3(1.0f), true, 7, 1.6f, 1500},
};


} // namespace

const char* stateName(AnimalState s)
{
    switch (s) {
    case AnimalState::Graze: return "grazing";
    case AnimalState::Wander: return "wandering";
    case AnimalState::Alert: return "alert";
    case AnimalState::Flee: return "fleeing";
    case AnimalState::Stalk: return "stalking";
    case AnimalState::Chase: return "chasing";
    case AnimalState::Attack: return "attacking";
    case AnimalState::Feed: return "feeding";
    case AnimalState::Retreat: return "backing off";
    case AnimalState::Dead: return "dead";
    case AnimalState::Rest: return "bedded down";
    case AnimalState::Spar: return "sparring";
    case AnimalState::Freeze: return "frozen in the lights";
    }
    return "?";
}

const LegendaryInfo& legendary(int index) { return kLegendaries[std::clamp(index, 0, kLegendaryCount - 1)]; }

WildlifeSystem::WildlifeSystem(redline::physics::PhysicsWorld& physics) : m_physics(physics) {}

WildlifeSystem::~WildlifeSystem() { clear(); }

void WildlifeSystem::clear()
{
    m_animals.clear(); // ragdolls leave the physics world with them
    m_birds.clear();
    m_flocks.clear();
    m_snakes.clear();
    m_fishes.clear();
    m_venom = 0.0f;
    m_tracks.clear();
    m_attacks.clear();
    m_deaths.clear();
    m_firstSpawn = true;
}

Animal* WildlifeSystem::find(uint32_t id)
{
    for (auto& a : m_animals)
        if (a->id == id)
            return a.get();
    return nullptr;
}

const Animal* WildlifeSystem::find(uint32_t id) const
{
    for (const auto& a : m_animals)
        if (a->id == id)
            return a.get();
    return nullptr;
}

Bird* WildlifeSystem::findBird(uint32_t id)
{
    for (Bird& b : m_birds)
        if (b.id == id)
            return &b;
    return nullptr;
}

int WildlifeSystem::buildFor(SpeciesId species, bool male, int legend, float young)
{
    // Young ones come in a few sizes (W4), so the meshes are shared between litters.
    young = young > 0.0f ? std::round(std::clamp(young, 0.0f, 0.7f) * 20.0f) / 20.0f : 0.0f;
    // Antlers by the calendar (W4), in tenths. Legendary racks are always out (they're the story).
    bool velvet = false;
    float antlers = seasons() && legend < 0 ? antlerGrowth(species, m_day, velvet) : 1.0f;
    antlers = std::round(antlers * 10.0f) / 10.0f;
    for (size_t i = 0; i < m_builds.size(); ++i) {
        const AnimalBuild& b = *m_builds[i];
        if (b.look.species == species && b.look.male == male && b.legendary == legend && b.look.young == young &&
            b.look.antlerGrowth == antlers && b.look.velvet == velvet)
            return int(i);
    }
    auto b = std::make_unique<AnimalBuild>();
    b->look.species = species;
    b->look.male = male;
    b->look.young = young;
    b->look.scale = 1.0f - young;
    b->look.antlerGrowth = antlers;
    b->look.velvet = velvet;
    b->look.seed = uint32_t(m_builds.size() * 7919u + 13u);
    b->legendary = legend;
    if (legend >= 0) {
        const LegendaryInfo& L = legendary(legend);
        b->look.scale = L.scale;
        b->look.tint = L.tint;
        b->look.albino = L.albino;
        b->look.antlerPoints = L.antlerPoints;
    } else {
        b->look.antlerPoints = species == SpeciesId::Elk ? 6 : species == SpeciesId::MuleDeer ? 5 : 4;
    }
    b->skeleton = AnimalSkeleton(b->look);
    b->ragdoll = std::make_unique<AnimalRagdollSettings>(b->skeleton);
    m_builds.push_back(std::move(b));
    return int(m_builds.size() - 1);
}

// ---------------------------------------------------------------------------
// Where animals live

bool WildlifeSystem::walkable(const World& world, glm::vec2 p, float townLimit) const
{
    const Island& island = world.island();
    const float h = island.heightAt(p);
    const float dens = world.density(p);
    // (Town ground is built flat at street level, a little above the lake: W6.)
    if (h < (dens > 0.06f && townLimit > 0.06f ? -0.5f : 0.35f) || island.inlandWater(p))
        return false;
    if (glm::length(island.slopeAt(p)) > 1.15f)
        return false;
    if (dens > 0.06f) {
        if (dens > townLimit)
            return false; // most keep out of towns
        // The town kinds (W6): the parks, the riverbanks and the lakefront, the sidewalks and
        // parkways and the streets themselves; never through a building.
        const int bx = world.blockX(p.x), bz = world.blockZ(p.y);
        const BlockKind k = world.blockKind(bx, bz);
        if (k == BlockKind::Water || (k == BlockKind::Shore && island.shoreDistance(p) < 3.0f))
            return false;
        if (k != BlockKind::Park && k != BlockKind::Shore && k != BlockKind::River && k != BlockKind::Corridor) {
            const float pitch = world.pitch(), rw = world.roadWidth(), sw = world.settings().sidewalkWidth + 1.0f;
            const glm::vec2 local = p - world.origin() - glm::vec2(float(bx), float(bz)) * pitch;
            if (!(local.x < rw + sw || local.y < rw + sw || local.x > pitch - sw || local.y > pitch - sw))
                return false;
        }
    }
    const float bs = world.pitch() * float(world.blocksPerSide());
    const glm::vec2 rel = p - world.origin();
    return rel.x > 10.0f && rel.y > 10.0f && rel.x < bs - 10.0f && rel.y < bs - 10.0f;
}

float WildlifeSystem::townLimit(const Animal& a) const
{
    return a.urban ? std::max(0.06f, townDensityLimit(a.species)) : 0.06f;
}

float WildlifeSystem::remoteness(const World& world, glm::vec2 p) const
{
    // How far into the back country: 0 at a town's edge, 1 a good walk from the nearest one.
    float nearest = 1e9f;
    for (const Settlement& st : world.settlements())
        nearest = std::min(nearest, glm::distance(st.centre, p) - st.radius);
    return std::clamp((nearest - 700.0f) / 1300.0f, 0.0f, 1.0f);
}

float WildlifeSystem::habitat(const World& world, SpeciesId id, glm::vec2 p) const
{
    const SpeciesInfo& s = species(id);
    const Island& island = world.island();
    const float forest = wild::forestCover(world, p);
    const float m = island.mountainAmount(p);
    const float h = island.heightAt(p);
    float score = s.likesForest * forest + s.likesOpen * (1.0f - forest);
    score *= m > 0.25f ? s.likesMountains : (1.0f - 0.6f * s.likesMountains * s.likesMountains);
    const RiverInfo r = island.river(p);
    const bool nearWater = r.distance < r.halfWidth + 220.0f || island.inlandWater(p + glm::vec2(25.0f, 0.0f)) ||
                           island.inlandWater(p - glm::vec2(25.0f, 0.0f)) || island.inlandWater(p + glm::vec2(0.0f, 25.0f)) ||
                           island.inlandWater(p - glm::vec2(0.0f, 25.0f)) || island.shoreDistance(p) < 120.0f;
    if (nearWater)
        score *= 1.0f + s.likesWater;
    else if (s.likesWater >= 0.95f)
        score *= 0.03f; // gators, hippos, beavers and otters stay by the water
    const bool highCountry = id == SpeciesId::Elk || id == SpeciesId::Wolf || id == SpeciesId::Bighorn ||
                             id == SpeciesId::MountainGoat || id == SpeciesId::SnowLeopard || id == SpeciesId::Grizzly ||
                             id == SpeciesId::Lynx || id == SpeciesId::Wolverine || id == SpeciesId::Llama;
    if (h > 470.0f && !highCountry)
        score *= 0.1f;
    if (s.likesMountains >= 0.95f && m < 0.3f)
        score *= 0.05f; // wolves, goats, bighorn, snow leopards keep to the Ironbacks
    if ((id == SpeciesId::BlackBear || id == SpeciesId::Cougar || id == SpeciesId::Porcupine || id == SpeciesId::Squirrel) &&
        forest < 0.35f)
        score *= 0.2f;
    if (s.sprawl && h > 300.0f)
        score *= 0.05f; // cold-blooded: the lowlands
    // Big Ernie's escapees only live out in the back country, far from any town.
    if (s.exotic)
        score *= remoteness(world, p);
    // The seasons (W4). Elk, mule deer and bighorn summer high and walk down to the valleys when
    // the snow comes; whitetail yard up in thick cover in deep snow.
    if (seasons()) {
        const Rhythm& r = rhythm(id);
        const float pull = winterPull(m_day, m_snow);
        if (r.descends) {
            if (h > 330.0f)
                score *= 1.0f - 0.85f * pull;
            else if (h < 230.0f)
                score *= 0.55f + 0.45f * pull + 0.8f * pull;
        }
        if (r.yards && m_snow > 0.25f)
            score *= 0.25f + 1.5f * forest;
    }
    return std::max(score, 0.0f) * s.spawnWeight;
}

float WildlifeSystem::presence(SpeciesId id) const
{
    if (!seasons())
        return 1.0f;
    const float asleep = dormant(id, m_day, m_air);
    // Bedded deer are still there to be stumbled on; a fox asleep in its earth at noon isn't.
    const float busy = m_hour < 0.0f ? 1.0f : activityAt(id, m_hour, m_day);
    const Rhythm& r = rhythm(id);
    const float hidden = r.activity == Activity::Nocturnal ? 0.25f + 0.75f * busy : 0.6f + 0.4f * busy;
    return (1.0f - asleep) * hidden;
}

void WildlifeSystem::autoSpawnAround(const World& world, const glm::vec3& player)
{
    int living = 0;
    for (const auto& a : m_animals)
        if (a->state != AnimalState::Dead)
            ++living;
    for (int attempt = 0; attempt < 6 && living < maxAnimals; ++attempt) {
        const float minR = m_firstSpawn ? 35.0f : 150.0f;
        const float ang = randRange(0.0f, 2.0f * kPi);
        const float r = std::sqrt(randRange(minR * minR, spawnRadius * spawnRadius));
        const glm::vec2 p = flat(player) + glm::vec2(std::cos(ang), std::sin(ang)) * r;
        if (!walkable(world, p) || world.blockKind(world.blockX(p.x), world.blockZ(p.y)) != BlockKind::Rural)
            continue;
        float weights[kSpeciesCount], total = 0.0f;
        for (int s = 0; s < kSpeciesCount; ++s) {
            weights[s] = habitat(world, SpeciesId(s), p) * presence(SpeciesId(s));
            total += weights[s];
        }
        if (total <= 0.01f)
            continue;
        float pick = randRange(0.0f, total);
        int chosen = 0;
        for (int s = 0; s < kSpeciesCount; ++s) {
            pick -= weights[s];
            if (pick <= 0.0f) {
                chosen = s;
                break;
            }
        }
        const SpeciesInfo& info = species(chosen);
        const int count = info.groupMin + int(rand01() * float(info.groupMax - info.groupMin + 1) * 0.999f);
        spawnGroup(world, SpeciesId(chosen), p, std::min(count, maxAnimals - living));
        living += count;
    }
}

uint32_t WildlifeSystem::spawn(const World& world, SpeciesId id, const glm::vec2& at, float yaw, bool male, int group, int legend)
{
    auto a = std::make_unique<Animal>();
    a->id = m_nextId++;
    a->species = id;
    a->male = male;
    a->legendary = legend;
    a->build = buildFor(id, male, legend);
    a->group = group;
    const SpeciesInfo& s = species(id);
    a->maxHealth = a->health = s.health * (male ? 1.15f : 1.0f) * (legend >= 0 ? legendary(legend).healthMultiplier : 1.0f);
    a->position = {at.x, world.groundHeight(at), at.y};
    a->yaw = yaw;
    a->goal = at;
    a->motion.phase = rand01();
    a->motion.time = randRange(0.0f, 100.0f);
    a->stateTime = randRange(0.0f, 4.0f);
    a->state = rand01() < 0.6f ? AnimalState::Graze : AnimalState::Wander;
    a->senseTimer = rand01() * 0.25f;
    a->lastSeen = m_time;
    a->home = at;
    a->homeRange = rhythm(id).homeRange;
    // How fine an animal (W7): most are ordinary, a few are something special; an old male in
    // his prime more often than a doe.
    {
        const float r = rand01() + (male ? 0.08f : 0.0f);
        a->grade = legend >= 0 ? 3 : r < 0.45f ? 1 : r < 0.85f ? 2 : 3;
    }
    if (m_hour >= 0.0f) {
        // Out of its hours, most of its kind are bedded or lying up (W4).
        a->activity = activityAt(id, m_hour, std::max(m_day, 1.0f));
        if (a->activity < 0.35f && !s.sprawl && !s.hopper && rand01() < 0.97f - a->activity) {
            a->state = AnimalState::Rest;
            a->stateTime = randRange(0.0f, 60.0f);
            a->motion.rest = 1.0f;
        }
    }
    pose(world, *a, 0.0f);
    a->previous = a->bones;
    const uint32_t id32 = a->id;
    m_animals.push_back(std::move(a));
    return id32;
}

void WildlifeSystem::spawnGroup(const World& world, SpeciesId id, const glm::vec2& at, int count)
{
    const int group = m_nextGroup++;
    const float yaw = randRange(-kPi, kPi);
    const SpeciesInfo& si = species(id);
    const bool antlered = si.horns == Horns::Antlers || si.horns == Horns::Palmate || si.mane == Mane::Lion ||
                          si.horns == Horns::Curl;
    // Who's in the group depends on the season (W4).
    enum class Mix { Usual, LoneMale, Bachelors, Harem } mix = Mix::Usual;
    if (seasons() && antlered && si.groupMax > 1) {
        const float rut = rutAt(id, m_day);
        const float born = daysSinceBirth(id, m_day);
        if (rut > 0.3f && (id == SpeciesId::Elk || id == SpeciesId::Bighorn || id == SpeciesId::Bison)) {
            mix = Mix::Harem; // a herd bull with his cows, or rams following the ewes
            count = std::min(count + 2 + int(rand01() * 4.0f), si.groupMax + 6);
        } else if (rut > 0.25f && rand01() < 0.35f + 0.3f * rut) {
            mix = Mix::LoneMale; // a buck cruising for does on his own
            count = 1;
        } else if (born > -40.0f && born < 100.0f && rand01() < 0.3f) {
            mix = Mix::Bachelors; // summer: the bucks keep to themselves in velvet
            count = std::clamp(count, 2, 4);
        }
        // Deep snow: whitetail yard up together.
        if (rhythm(id).yards && m_snow > 0.3f && mix == Mix::Usual)
            count = std::min(count * 2, si.groupMax * 3);
    }
    const float youngDays = seasons() ? youngAge(id, m_day) : -1.0f;
    for (int i = 0; i < std::max(count, 1); ++i) {
        glm::vec2 p = at;
        if (i > 0)
            for (int t = 0; t < 6; ++t) {
                const glm::vec2 q = at + glm::vec2(randRange(-9.0f, 9.0f), randRange(-9.0f, 9.0f)) * (si.bodyLength + 0.5f);
                if (walkable(world, q)) {
                    p = q;
                    break;
                }
            }
        // Herds: one antlered male among the females; packs: a mix.
        bool male = rand01() < 0.5f;
        if (antlered)
            male = (i == 0 && rand01() < 0.55f) || (count == 1 && rand01() < 0.5f);
        if (mix == Mix::LoneMale || mix == Mix::Bachelors || (mix == Mix::Harem && i == 0))
            male = true;
        else if (mix == Mix::Harem)
            male = false;
        const uint32_t who = spawn(world, id, p, yaw + randRange(-0.6f, 0.6f), male, group);
        Animal* a = find(who);
        if (i == 0)
            a->leader = true;
        // Mothers with this year's young at heel (W4): fawns, calves, cubs, pups, piglets.
        const Rhythm& r = rhythm(id);
        const bool packYoung = si.temperament == Temperament::Predator; // a pack's pups tag along with anyone
        if (youngDays >= 0.0f && (!male || packYoung) && a->legendary < 0 && rand01() < (packYoung ? 0.35f : 0.7f)) {
            const int litter = 1 + int(rand01() * float(r.litterMax) * 0.999f);
            for (int k = 0; k < litter; ++k)
                spawnYoung(world, *a, youngDays + randRange(-6.0f, 6.0f));
        }
    }
}

uint32_t WildlifeSystem::spawnYoung(const World& world, const Animal& mother, float ageDays)
{
    const float scale = youngScale(mother.species, std::max(ageDays, 0.0f));
    const glm::vec2 at = flat(mother.position) + glm::vec2(randRange(-1.5f, 1.5f), randRange(-1.5f, 1.5f));
    auto a = std::make_unique<Animal>();
    a->id = m_nextId++;
    a->species = mother.species;
    a->male = rand01() < 0.5f;
    a->young = 1.0f - scale;
    a->build = buildFor(a->species, a->male, -1, a->young);
    a->group = mother.group;
    a->mother = mother.id;
    const SpeciesInfo& s = species(a->species);
    a->maxHealth = a->health = s.health * scale * scale;
    a->position = {at.x, world.groundHeight(at), at.y};
    a->yaw = mother.yaw + randRange(-0.5f, 0.5f);
    a->goal = at;
    a->home = mother.home;
    a->homeRange = mother.homeRange;
    a->motion.phase = rand01();
    a->motion.time = randRange(0.0f, 100.0f);
    a->state = mother.state == AnimalState::Rest ? AnimalState::Rest : AnimalState::Graze;
    a->motion.rest = mother.motion.rest;
    a->senseTimer = rand01() * 0.25f;
    a->lastSeen = m_time;
    a->activity = mother.activity;
    pose(world, *a, 0.0f);
    a->previous = a->bones;
    const uint32_t id32 = a->id;
    m_animals.push_back(std::move(a));
    return id32;
}

uint32_t WildlifeSystem::spawnLegendary(const World& world, int which, const glm::vec2& at)
{
    for (const auto& a : m_animals)
        if (a->legendary == which && a->state != AnimalState::Dead)
            return a->id; // only one of each
    const LegendaryInfo& L = legendary(which);
    const uint32_t id = spawn(world, L.species, at, randRange(-kPi, kPi), true, m_nextGroup++, which);
    find(id)->leader = true;
    redline::log::info(std::string("Legendary animal about: ") + L.name);
    return id;
}

void WildlifeSystem::spawnShowcase(const World& world, const glm::vec3& centre, float yaw, int page)
{
    // Side on to the viewer, in a row (or a few rows when showing everything), males unless marked.
    using S = SpeciesId;
    struct Pick {
        S s;
        bool male;
    };
    static const std::vector<Pick> kPages[] = {
        {{S::Cottontail, true}, {S::Squirrel, true}, {S::Jackrabbit, true}, {S::Groundhog, true}, {S::Opossum, true},
         {S::Skunk, true}, {S::Raccoon, true}, {S::Armadillo, true}, {S::Porcupine, true}, {S::Beaver, true}, {S::Otter, true},
         {S::Badger, true}, {S::RedFox, true}, {S::GrayFox, true}, {S::SnappingTurtle, true}, {S::Iguana, true}},
        {{S::Coyote, true}, {S::Bobcat, true}, {S::Lynx, true}, {S::Wolverine, true}, {S::Wolf, true}, {S::Cougar, true},
         {S::Whitetail, true}, {S::MuleDeer, true}, {S::Pronghorn, true}, {S::Bighorn, true}, {S::MountainGoat, true},
         {S::Boar, false}, {S::BlackBear, true}, {S::Grizzly, true}},
        {{S::Whitetail, false}, {S::Elk, true}, {S::Moose, true}, {S::Bison, true}, {S::WildHorse, true}, {S::Burro, true},
         {S::Alligator, true}},
        {{S::Tiger, true}, {S::Lion, true}, {S::Lion, false}, {S::Jaguar, true}, {S::SnowLeopard, true}, {S::Hyena, true},
         {S::Komodo, true}, {S::Crocodile, true}},
        {{S::Kangaroo, true}, {S::Capybara, true}, {S::Llama, true}, {S::Zebra, true}, {S::Camel, true}, {S::Giraffe, true},
         {S::WaterBuffalo, true}, {S::Rhino, true}, {S::Hippo, true}, {S::Elephant, true}},
    };
    constexpr int kPageCount = int(sizeof(kPages) / sizeof(kPages[0]));
    std::vector<std::vector<Pick>> rows;
    if (page >= 0 && page < kPageCount) {
        rows.push_back(kPages[page]);
    } else if (page == -2) { // the original eight, as before
        rows.push_back({{S::Cottontail, true}, {S::RedFox, true}, {S::Coyote, true}, {S::Whitetail, true}, {S::Elk, true},
                        {S::BlackBear, true}, {S::Wolf, true}, {S::Boar, false}, {S::Whitetail, false}});
    } else {
        for (const auto& p : kPages)
            rows.push_back(p);
    }
    const glm::vec2 along = heading(yaw + kPi * 0.5f);
    const glm::vec2 back = heading(yaw);
    float rowOffset = 0.0f;
    for (const auto& row : rows) {
        auto lengthOf = [](S s) {
            const SpeciesInfo& i = species(s);
            return i.bodyLength + i.headLength + i.neckLength * std::cos(i.neckAngle) * 0.8f +
                   (i.sprawl || i.tail == TailKind::Thick ? i.tailLength * 0.9f : 0.2f);
        };
        float total = 0.0f;
        for (const Pick& p : row)
            total += lengthOf(p.s) * 1.15f + 0.9f;
        float x = -total * 0.5f;
        float deepest = 0.0f;
        for (const Pick& p : row) {
            const float w = lengthOf(p.s) * 1.15f + 0.9f;
            x += w * 0.5f;
            const glm::vec2 at = flat(centre) + along * x + back * rowOffset;
            const uint32_t id = spawn(world, p.s, at, yaw + kPi * 0.5f, p.male, m_nextGroup++);
            Animal* a = find(id);
            a->state = AnimalState::Graze;
            a->posing = true;
            x += w * 0.5f;
            deepest = std::max(deepest, species(p.s).bodyWidth * 2.0f + 2.0f);
        }
        rowOffset += deepest + 4.0f;
    }
}

// ---------------------------------------------------------------------------
// The step

void WildlifeSystem::step(const World& world, const WildlifeInputs& in, float dt)
{
    m_time += dt;
    m_hour = in.hour;
    m_day = in.dayOfYear;
    m_air = in.airC;
    m_snow = in.snowDepth;
    // The wind wanders slowly round the compass.
    m_windAngle += (std::sin(m_time * 0.013f) * 0.6f + std::sin(m_time * 0.0047f + 1.0f) * 0.4f) * 0.02f * dt;
    const float windSpeed = 2.5f + 1.8f * std::sin(m_time * 0.021f + 0.5f);
    m_wind = glm::vec2(std::cos(m_windAngle), std::sin(m_windAngle)) * windSpeed;

    if (!enabled) {
        if (!m_animals.empty() || !m_birds.empty())
            clear();
        return;
    }
    m_spawnTimer -= dt;
    if (autoSpawn && m_spawnTimer <= 0.0f) {
        autoSpawnAround(world, in.player);
        m_firstSpawn = false;
        m_spawnTimer = 0.5f;
    }
    // Roads and towns (W6): what's lying dead by the road, and who lives in town.
    if (autoSpawn && seasons()) {
        m_roadkillTimer -= dt;
        if (roadkill && m_roadkillTimer <= 0.0f) {
            seedRoadkill(world, in.player);
            m_roadkillTimer = 1.5f;
        }
        m_townTimer -= dt;
        if (townWildlife && m_townTimer <= 0.0f) {
            autoSpawnTown(world, in.player);
            m_townTimer = 2.0f;
        }
    }

    // How loud and how visible the player is.
    const float pSpeed = in.playerInCar ? 0.0f : glm::length(glm::vec2(in.playerVelocity.x, in.playerVelocity.z));
    m_playerNoise = in.playerInCar ? 0.8f : std::clamp(pSpeed / 6.0f, 0.0f, 1.0f);
    m_playerVisibility = in.playerInCar ? 1.0f : pSpeed < 0.3f ? 0.35f : pSpeed < 2.2f ? 0.6f : 1.0f;

    for (auto& ap : m_animals) {
        Animal& a = *ap;
        a.previous = a.bones;
        if (a.state == AnimalState::Dead) {
            a.deadTime += dt;
            // Rotting (W5): a game hour of decay at 20 C per game hour, faster in the heat,
            // next to nothing frozen.
            // Field dressed, the body heat gets out and the gut bacteria are gone: it keeps
            // a good deal longer (W7).
            a.decay += dt / kGameHourSeconds * decayRate(seasons() ? m_air : 12.0f) * (a.dressed ? 0.6f : 1.0f);
            continue;
        }
        if (a.posing) {
            a.speed = 0.0f;
            pose(world, a, dt);
            continue;
        }
        // The hour and the season (W4).
        a.activity = m_hour >= 0.0f ? activityAt(a.species, m_hour, std::max(m_day, 1.0f)) : 0.75f;
        a.rut = seasons() && a.male && a.mother == 0 && a.legendary < 0 ? rutAt(a.species, m_day) : 0.0f;
        // Cars first (W6): an animal caught in the lights freezes before it thinks about the engine noise.
        watchTraffic(world, a, in, dt);
        think(world, a, in, dt);
        move(world, a, dt);
        pose(world, a, dt);
        hitByCars(a, in);
        // Wounds.
        if (a.bleed > 0.0f && a.state != AnimalState::Dead) {
            a.health -= a.bleed * dt;
            a.bloodTimer -= dt;
            if (a.bloodTimer <= 0.0f) {
                a.bloodTimer = 0.5f;
                TrackPrint t;
                t.position = flat(a.position) + glm::vec2(randRange(-0.3f, 0.3f), randRange(-0.3f, 0.3f));
                t.time = m_time;
                t.blood = true;
                t.size = 0.06f + 0.05f * std::min(a.bleed, 4.0f);
                t.species = a.species;
                t.animal = a.id;
                m_tracks.push_back(t);
            }
            if (a.health <= 0.0f)
                kill(a, glm::vec3(0.0f), Chest, a.position, in.player);
        }
    }

    // Tidy up: far away, or long dead.
    int carcasses = 0;
    for (const auto& a : m_animals)
        carcasses += a->state == AnimalState::Dead ? 1 : 0;
    for (size_t i = 0; i < m_animals.size();) {
        Animal& a = *m_animals[i];
        const float d = glm::distance(flat(a.position), flat(in.player));
        if (d < despawnRadius * 0.6f)
            a.lastSeen = m_time;
        bool remove = d > despawnRadius && (a.legendary < 0 || d > despawnRadius * 2.0f);
        // Gone to its den for the winter (or out of the cold), out of the player's sight (W4).
        if (seasons() && a.state != AnimalState::Dead && d > 160.0f && a.legendary < 0 &&
            dormant(a.species, m_day, m_air) > 0.6f)
            remove = true;
        // A young one that has lost its mother doesn't last long out of sight.
        if (a.mother != 0 && d > 200.0f && !find(a.mother))
            remove = true;
        // Carcasses stay where they fell until they've rotted away or been picked clean
        // (W5), unless the player is long gone or there are too many to keep.
        if (a.state == AnimalState::Dead) {
            const bool kept = a.inCar != 0 || a.hauledBy != 0; // in your truck, or being dragged (W7)
            remove = (d > 2500.0f && !kept) || carcassStage(a.decay) == CarcassStage::Gone ||
                     (a.eaten > 0.98f && a.decay > kBonesHours * 0.5f) ||
                     (carcasses > maxCarcasses && d > 200.0f && a.deadTime > 120.0f && !kept);
            if (remove)
                --carcasses;
        }
        if (remove) {
            m_animals.erase(m_animals.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    while (!m_tracks.empty() && (m_tracks.size() > 4000 || m_time - m_tracks.front().time > 900.0f))
        m_tracks.pop_front();

    stepCarcasses(world, in, dt);
    stepBirds(world, in, dt);
    stepSnakes(world, in, dt);
    if (in.noise && !in.noise->recent.empty())
        m_heardUpTo = in.noise->recent.back().time;
}

void WildlifeSystem::setState(Animal& a, AnimalState s)
{
    if (a.state == s)
        return;
    if (a.state == AnimalState::Freeze)
        a.lightsOf = 0;
    a.state = s;
    a.stateTime = 0.0f;
    a.fleeDir = glm::vec2(0.0f); // (a bolt from a car sets its own after this)
    if (s != AnimalState::Wander && s != AnimalState::Freeze)
        a.crossing = false;
    a.hesitate = 0.0f;
}

void WildlifeSystem::alarmGroup(const Animal& a, const glm::vec3& threat, bool player)
{
    if (a.group < 0)
        return;
    for (auto& op : m_animals) {
        Animal& o = *op;
        if (&o == &a || o.group != a.group || o.state == AnimalState::Dead)
            continue;
        if (glm::distance(o.position, a.position) > 70.0f)
            continue;
        const Temperament t = species(o.species).temperament;
        if (t == Temperament::Prey || t == Temperament::Skittish) {
            o.threat = threat;
            o.threatIsPlayer = player;
            if (o.state != AnimalState::Flee)
                setState(o, AnimalState::Flee);
        }
    }
}

void WildlifeSystem::think(const World& world, Animal& a, const WildlifeInputs& in, float dt)
{
    const SpeciesInfo& s = species(a.species);
    a.stateTime += dt;
    a.attackCooldown -= dt;
    a.sinceNoticed += dt;
    const glm::vec2 me = flat(a.position);
    const glm::vec2 toPlayer = flat(in.player) - me;
    const float dPlayer = glm::length(toPlayer);
    const bool legendaryBear = a.legendary == 0;
    const bool ghost = a.legendary == 1;

    // --- Senses (four times a second) ---
    a.senseTimer -= dt;
    bool noticed = false, scared = false, shot = false;
    if (a.senseTimer <= 0.0f) {
        a.senseTimer = 0.25f;
        const float cover = wild::forestCover(world, me);
        // A buck deep in the rut has one thing on his mind (W4): he'll walk right past you.
        const float careless = 1.0f - 0.4f * a.rut;
        float sight = s.sight * m_playerVisibility * (1.0f - 0.45f * cover) * (ghost ? 1.5f : 1.0f) * careless;
        // Bedded down in the grass it sees less, and trusts lying still (W4).
        if (a.state == AnimalState::Rest)
            sight *= 0.6f;
        const glm::vec2 fwd = heading(a.yaw);
        const bool inView = dPlayer < 0.25f * s.sight || glm::dot(fwd, toPlayer / std::max(dPlayer, 0.01f)) > -0.35f;
        const bool seen = dPlayer < sight && inView && !in.playerDown;
        const bool heard = dPlayer < s.hearing * m_playerNoise * careless;
        const glm::vec2 windDir = glm::length(m_wind) > 0.01f ? glm::normalize(m_wind) : glm::vec2(1, 0);
        const bool smelled = !in.playerInCar && dPlayer < s.smell && dPlayer > 0.5f && glm::dot(-toPlayer / dPlayer, windDir) > 0.6f;
        if (in.noise) {
            const combat::Gunshot* g = in.noise->heardShot(a.position, 1.0f);
            if (g && g->time > m_heardUpTo - 0.0001 && g->weapon != combat::WeaponClass::Melee)
                shot = true;
            if (g && in.noise->now - g->time < 0.6)
                shot = true;
        }
        noticed = seen || heard || smelled || shot;
        if (noticed) {
            a.sinceNoticed = 0.0f;
            a.threat = in.player;
            a.threatIsPlayer = true;
        }
        // A car is a car to them, not a hunter: wild animals live beside roads and only bolt from
        // one close by (or from its lights bearing down: watchTraffic). Seeing or hearing a car
        // far off makes them look up, not run.
        scared = shot || (seen && dPlayer < sight * 0.45f && !in.playerInCar) || (smelled && dPlayer < s.smell * 0.45f) ||
                 (heard && dPlayer < s.hearing * 0.4f && !in.playerInCar) || (in.playerInCar && dPlayer < 25.0f && glm::length(in.playerVelocity) > 4.0f);
        // Prey also watch for predators on the hunt.
        if (s.temperament == Temperament::Prey || s.temperament == Temperament::Skittish) {
            for (const auto& op : m_animals) {
                const Animal& o = *op;
                if (o.state != AnimalState::Stalk && o.state != AnimalState::Chase && o.state != AnimalState::Attack)
                    continue;
                if (o.target != a.id && glm::distance(o.position, a.position) > s.sight * 0.5f)
                    continue;
                if (glm::distance(o.position, a.position) < s.sight * 0.8f) {
                    a.threat = o.position;
                    a.threatIsPlayer = false;
                    scared = true;
                }
            }
        }
    }
    const glm::vec2 toThreat = flat(a.threat) - me;
    const float dThreat = glm::length(toThreat);

    // Helper: pick a fresh spot nearby (herd members stay near their leader, young at their mother's
    // heel). W4: inside the animal's home range; when it's feeding time, out toward the open and the
    // edges where the food is, and when it's time to lie up, into thick cover.
    Animal* mum = a.mother ? find(a.mother) : nullptr;
    if (mum && mum->state == AnimalState::Dead)
        mum = nullptr;
    auto newGoal = [&](float range) {
        glm::vec2 centre = me;
        if (mum) {
            centre = flat(mum->position);
            range = std::min(range, 2.5f + 2.0f * (1.0f - a.young));
        } else if (a.group >= 0 && !a.leader && a.rut < 0.3f) {
            for (const auto& op : m_animals)
                if (op->group == a.group && op->leader && op->state != AnimalState::Dead)
                    centre = flat(op->position);
        }
        // Wandered off its range: head back toward the middle of it.
        const glm::vec2 fromHome = centre - a.home;
        const float out = glm::length(fromHome);
        if (!mum && out > a.homeRange)
            centre -= fromHome / out * std::min(range, out - a.homeRange * 0.8f);
        const bool feeding = a.activity > 0.4f;
        float best = -1e9f;
        glm::vec2 pick = me;
        for (int t = 0; t < 6; ++t) {
            const glm::vec2 g = centre + glm::vec2(randRange(-range, range), randRange(-range, range));
            if (!walkable(world, g, townLimit(a)))
                continue;
            if (a.urban && onRoad(world, g, 0.5f))
                continue; // in town it crosses the street, it doesn't stop in it (W6)
            float score = rand01() * 0.5f;
            if (!mum && seasons()) {
                const float cover = wild::forestCover(world, g);
                // Food at the edges and in the open; beds in the thick stuff.
                score += feeding ? (s.likesOpen * (1.0f - cover) + 0.6f * (1.0f - std::abs(cover - 0.45f) * 2.0f)) * 0.8f
                                 : cover * 1.2f;
            }
            if (score > best) {
                best = score;
                pick = g;
            }
        }
        a.goal = best > -1e8f ? pick : me;
    };

    // Scavengers at a carcass (W5).
    const bool scavengerHandled = a.scavenging && scavenge(world, a, in, noticed, scared, dt);
    // Rutting males and sparring (W4).
    if (a.state == AnimalState::Spar) {
        rutAndSpar(world, a, noticed, scared);
        if (a.state == AnimalState::Flee)
            alarmGroup(a, a.threat, a.threatIsPlayer);
    }
    // Young ones act like prey whatever they'll grow into: a cub runs up a tree, it doesn't charge.
    const Temperament temper = a.mother ? Temperament::Prey : s.temperament;
    // A mother with young near her is quick to defend them.
    bool guarding = false;
    if (!a.mother && seasons() && youngAge(a.species, m_day) >= 0.0f)
        for (const auto& op : m_animals)
            if (op->mother == a.id && op->state != AnimalState::Dead) {
                guarding = true;
                break;
            }

    // Frozen in a car's lights: watchTraffic() decides when it bolts (W6).
    if (!scavengerHandled && a.state != AnimalState::Spar && a.state != AnimalState::Freeze)
    switch (temper) {
    case Temperament::Prey:
    case Temperament::Skittish: {
        switch (a.state) {
        case AnimalState::Graze:
        case AnimalState::Wander:
            if (scared) {
                setState(a, AnimalState::Flee);
                alarmGroup(a, a.threat, a.threatIsPlayer);
            } else if (noticed) {
                setState(a, AnimalState::Alert);
            } else if (a.stateTime > 0.0f) {
                // Fox and coyote: a rabbit nearby is dinner.
                if (s.temperament == Temperament::Skittish && a.stateTime > 3.0f) {
                    for (const auto& op : m_animals)
                        if (smallPrey(op->species) && op.get() != &a && op->state != AnimalState::Dead &&
                            species(op->species).massKg < s.massKg * 0.8f && glm::distance(op->position, a.position) < 45.0f) {
                            a.target = op->id;
                            a.targetPlayer = false;
                            setState(a, AnimalState::Chase);
                            break;
                        }
                    if (a.state == AnimalState::Chase)
                        break;
                }
                // A young one keeps close: if its mother has moved off, it trots after her, and
                // when she beds down, so does it.
                if (mum) {
                    if (mum->state == AnimalState::Rest && glm::distance(me, flat(mum->position)) < 6.0f) {
                        setState(a, AnimalState::Rest);
                        break;
                    }
                    if (glm::distance(me, flat(mum->position)) > 7.0f) {
                        a.goal = flat(mum->position);
                        if (a.state != AnimalState::Wander)
                            setState(a, AnimalState::Wander);
                        break;
                    }
                }
                // In the rut a buck goes looking for does and squares up to other bucks (W4).
                if (a.rut > 0.2f) {
                    rutAndSpar(world, a, noticed, scared);
                    if (a.state == AnimalState::Spar)
                        break;
                }
                if (a.state == AnimalState::Graze && a.stateTime > randRange(6.0f, 40.0f) * (1.0f - 0.6f * a.rut)) {
                    // Now and then, full of grazing, it beds down for a while (W3); out of its
                    // hours (the middle of the day for deer) it mostly lies up (W4).
                    const float bed = std::clamp(0.08f + 0.85f * (1.0f - a.activity) - 0.5f * a.rut, 0.05f, 0.9f);
                    if (!s.sprawl && !s.hopper && randRange(0.0f, 1.0f) < bed) {
                        if (seasons() && a.activity < 0.4f && wild::forestCover(world, me) < 0.4f && !mum) {
                            newGoal(60.0f); // into cover first
                            setState(a, AnimalState::Wander);
                        } else {
                            setState(a, AnimalState::Rest);
                        }
                    } else {
                        newGoal((a.leader || a.group < 0 ? 35.0f : 12.0f) * (1.0f + 2.5f * a.rut));
                        setState(a, AnimalState::Wander);
                        // Now and then the next spot is over the road (W6): deer most at dusk in
                        // November, possums and raccoons on warm nights, turtles in June.
                        if (!mum && (a.leader || a.group < 0) && a.roadDistance < 160.0f &&
                            rand01() < crossingChance(a.species, m_hour, m_day) * (1.0f + a.rut))
                            roadCrossingGoal(world, a);
                    }
                } else if (a.state == AnimalState::Wander && glm::distance(me, a.goal) < 1.5f) {
                    setState(a, AnimalState::Graze);
                } else if (a.state == AnimalState::Wander && a.stateTime > (a.crossing ? 80.0f : 25.0f)) {
                    setState(a, AnimalState::Graze);
                }
            }
            break;
        case AnimalState::Rest:
            // Bedded: up and away if scared, up to look if something is noticed, else up
            // again after a minute or few.
            if (scared) {
                setState(a, AnimalState::Flee);
                alarmGroup(a, a.threat, a.threatIsPlayer);
            } else if (noticed) {
                setState(a, AnimalState::Alert);
            } else if (a.stateTime > (40.0f + float(a.id % 7u) * 18.0f) * (a.activity < 0.35f ? 5.0f : 1.0f) &&
                       !(mum && mum->state == AnimalState::Rest)) {
                setState(a, AnimalState::Graze);
            } else if (mum && mum->state != AnimalState::Rest && mum->motion.rest < 0.5f) {
                setState(a, AnimalState::Wander); // up and after her
                a.goal = flat(mum->position);
            }
            break;
        case AnimalState::Alert:
            if (scared || (a.sinceNoticed < 0.3f && a.stateTime > randRange(2.5f, 5.0f) && dThreat < s.sight * 0.7f)) {
                setState(a, AnimalState::Flee);
                alarmGroup(a, a.threat, a.threatIsPlayer);
            } else if (a.sinceNoticed > 5.0f) {
                setState(a, AnimalState::Graze);
            }
            break;
        case AnimalState::Flee:
            if (glm::length(a.fleeDir) > 0.1f && a.stateTime > 2.5f + float(a.id % 5u) * 0.5f) {
                // Bolted from a car: a few bounds, then it stops to look back (W6).
                setState(a, AnimalState::Alert);
                a.sinceNoticed = 2.5f;
            } else if (dThreat > std::max(s.sight * 1.7f, 150.0f) && a.stateTime > 6.0f) {
                setState(a, AnimalState::Alert);
                a.sinceNoticed = 2.0f;
            } else if (a.stateTime > 40.0f) {
                setState(a, AnimalState::Wander);
                newGoal(40.0f);
            }
            break;
        case AnimalState::Chase: {
            Animal* prey = find(a.target);
            if (!prey || prey->state == AnimalState::Dead || a.stateTime > 14.0f || scared) {
                setState(a, scared ? AnimalState::Flee : AnimalState::Wander);
                newGoal(20.0f);
                break;
            }
            if (glm::distance(prey->position, a.position) < s.bodyLength * 0.8f + 0.4f) {
                prey->killedByPlayer = false;
                kill(*prey, glm::vec3(0.0f, 2.0f, 0.0f) * 0.0f, Neck, prey->position, in.player);
                setState(a, AnimalState::Feed);
            }
            break;
        }
        case AnimalState::Feed:
            if (scared || a.stateTime > 30.0f)
                setState(a, scared ? AnimalState::Flee : AnimalState::Wander);
            break;
        default: setState(a, AnimalState::Graze); break;
        }
        break;
    }
    case Temperament::Predator: { // wolves
        // The pack hunts what the leader picks.
        Animal* leader = nullptr;
        int packSize = 0;
        for (const auto& op : m_animals)
            if (op->group == a.group && op->state != AnimalState::Dead) {
                ++packSize;
                if (op->leader)
                    leader = op.get();
            }
        // A pack of three is bold; so is a big cat on its own (its aggression).
        const bool bold = (packSize >= 3 || s.aggression >= 0.5f) && a.health > a.maxHealth * 0.5f;
        const float engage = packSize >= 3 ? 24.0f : 8.0f + 40.0f * s.aggression; // how close before it comes for you
        const float reach = 1.1f + build(a.build).skeleton.length() * 0.6f;
        switch (a.state) {
        case AnimalState::Graze:
        case AnimalState::Wander:
        case AnimalState::Alert: {
            if (shot && dPlayer < 60.0f && !bold) {
                a.threat = in.player;
                setState(a, AnimalState::Flee);
                break;
            }
            if (!in.playerInCar && !in.playerDown && dPlayer < engage && noticed && bold) {
                a.targetPlayer = true;
                // A cat stalks in close first; a pack just comes.
                setState(a, packSize >= 3 || dPlayer < 20.0f ? AnimalState::Chase : AnimalState::Stalk);
                for (const auto& op : m_animals)
                    if (op->group == a.group && op->state != AnimalState::Dead && op.get() != &a) {
                        op->targetPlayer = true;
                        setState(*op, AnimalState::Chase);
                    }
                break;
            }
            // Out of its hours the pack lies up (W4); the leader settles first and the rest follow.
            if (a.state == AnimalState::Wander && !noticed && a.activity < 0.3f && a.stateTime > 15.0f &&
                (a.leader || (leader && leader->state == AnimalState::Rest)) && !s.sprawl) {
                setState(a, AnimalState::Rest);
                break;
            }
            // A bold big cat that has had a good look at you, out in its hunting hours, starts to
            // stalk you from further off (W4: by day it's more likely to slip away).
            if (a.state == AnimalState::Alert && !in.playerInCar && !in.playerDown && bold && s.aggression >= 0.5f &&
                a.sinceNoticed < 4.0f && a.threatIsPlayer && dPlayer < 70.0f && a.activity > 0.5f && a.stateTime > 1.5f) {
                a.targetPlayer = true;
                setState(a, AnimalState::Stalk);
                break;
            }
            if (a.leader && a.stateTime > 8.0f && a.activity > 0.25f) {
                // Look for prey.
                Animal* best = nullptr;
                float bestD = 170.0f;
                for (const auto& op : m_animals) {
                    const SpeciesId k = op->species;
                    if (op->state == AnimalState::Dead || op.get() == &a || species(k).temperament != Temperament::Prey ||
                        op->legendary >= 0)
                        continue;
                    // Nothing far too big for the hunters to bring down (no lion takes on a giraffe alone).
                    if (species(k).massKg > s.massKg * float(std::max(packSize, 1)) * 2.5f || species(k).massKg < s.massKg * 0.05f)
                        continue;
                    const float d = glm::distance(op->position, a.position);
                    if (d < bestD) {
                        bestD = d;
                        best = op.get();
                    }
                }
                if (best) {
                    for (const auto& op : m_animals)
                        if (op->group == a.group && op->state != AnimalState::Dead) {
                            op->target = best->id;
                            op->targetPlayer = false;
                            setState(*op, AnimalState::Stalk);
                        }
                    break;
                }
                if (a.stateTime > 20.0f) {
                    newGoal(90.0f);
                    setState(a, AnimalState::Wander);
                    a.stateTime = 8.0f - 12.0f; // look again later
                }
            }
            if (!a.leader && leader && glm::distance(flat(leader->position), a.goal) > 12.0f)
                a.goal = flat(leader->position) + glm::vec2(randRange(-8.0f, 8.0f), randRange(-8.0f, 8.0f));
            if (a.state == AnimalState::Alert && a.sinceNoticed > 4.0f)
                setState(a, AnimalState::Wander);
            else if (a.state != AnimalState::Alert && noticed && dPlayer < 70.0f)
                setState(a, AnimalState::Alert);
            break;
        }
        case AnimalState::Rest:
            if (shot || (noticed && dPlayer < 40.0f)) {
                setState(a, AnimalState::Alert);
            } else if (a.activity > 0.45f && a.stateTime > 30.0f + float(a.id % 5u) * 10.0f) {
                newGoal(90.0f);
                setState(a, AnimalState::Wander);
            }
            break;
        case AnimalState::Stalk:
        case AnimalState::Chase: {
            if (shot && !bold) {
                a.threat = in.player;
                setState(a, AnimalState::Flee);
                break;
            }
            if (a.targetPlayer) {
                if (in.playerInCar || in.playerDown || dPlayer > 60.0f || a.stateTime > 30.0f) {
                    a.targetPlayer = false;
                    setState(a, AnimalState::Retreat);
                    a.threat = in.player;
                    break;
                }
                if (a.state == AnimalState::Stalk && dPlayer < 20.0f)
                    setState(a, AnimalState::Chase);
                if (dPlayer < reach) {
                    setState(a, AnimalState::Attack);
                }
                break;
            }
            Animal* prey = find(a.target);
            if (!prey || prey->state == AnimalState::Dead) {
                if (prey && glm::distance(prey->position, a.position) < 25.0f)
                    setState(a, AnimalState::Feed);
                else
                    setState(a, AnimalState::Wander);
                break;
            }
            const float d = glm::distance(prey->position, a.position);
            if (a.state == AnimalState::Stalk && d < 50.0f)
                setState(a, AnimalState::Chase);
            if (a.state == AnimalState::Chase && d < 1.6f + species(prey->species).bodyLength * 0.4f) {
                prey->killedByPlayer = false;
                kill(*prey, glm::vec3(0.0f), Neck, prey->position, in.player);
                for (const auto& op : m_animals)
                    if (op->group == a.group && op->state != AnimalState::Dead)
                        setState(*op, AnimalState::Feed);
            }
            if (a.stateTime > 45.0f)
                setState(a, AnimalState::Wander);
            break;
        }
        case AnimalState::Attack:
            if (in.playerDown || in.playerInCar) {
                a.targetPlayer = false;
                setState(a, AnimalState::Retreat);
                a.threat = in.player;
            } else if (dPlayer > reach + 0.7f) {
                setState(a, AnimalState::Chase);
            } else if (a.attackCooldown <= 0.0f) {
                a.attackCooldown = randRange(0.9f, 1.4f);
                AnimalAttack hit;
                hit.animal = a.id;
                hit.species = a.species;
                hit.damage = std::clamp(s.massKg * 0.18f, 6.0f, 45.0f);
                hit.push = glm::vec3(-toPlayer.x, 0.0f, -toPlayer.y) / std::max(dPlayer, 0.1f) * -40.0f;
                hit.knockDown = s.massKg > 80.0f && rand01() < 0.5f; // a big cat bowls you over
                m_attacks.push_back(hit);
            }
            break;
        case AnimalState::Feed:
            if (scared && !bold)
                setState(a, AnimalState::Flee);
            else if (a.stateTime > 50.0f)
                setState(a, AnimalState::Wander);
            break;
        case AnimalState::Flee:
            if (a.stateTime > 10.0f && dThreat > 120.0f)
                setState(a, AnimalState::Wander);
            break;
        case AnimalState::Retreat:
            if (a.stateTime > 8.0f)
                setState(a, AnimalState::Wander);
            break;
        default: setState(a, AnimalState::Wander); break;
        }
        break;
    }
    case Temperament::Defensive: { // bears and boar
        const bool bear = s.rears;
        // How close you can get before it charges: a skunk lets you near, a bull elephant doesn't.
        float space = s.massKg < 20.0f ? 4.0f : std::clamp(6.0f + 6.0f * std::sqrt(s.massKg / 100.0f), 6.0f, 30.0f);
        if (bear)
            space = 15.0f;
        if (legendaryBear)
            space = 45.0f;
        if (guarding)
            space *= 1.8f; // a sow with cubs (W4)
        const float reach = (bear ? 1.4f : 0.9f) + build(a.build).skeleton.length() * 0.6f;
        const float chaseLimit = std::max(40.0f, space * 2.5f);
        switch (a.state) {
        case AnimalState::Graze:
        case AnimalState::Wander:
            if (!in.playerInCar && !in.playerDown && ((noticed && dPlayer < space) || (legendaryBear && noticed && dPlayer < 60.0f))) {
                a.targetPlayer = true;
                setState(a, bear ? AnimalState::Alert : AnimalState::Chase);
            } else if (shot && dPlayer < 80.0f && !legendaryBear) {
                a.threat = in.player;
                setState(a, AnimalState::Flee);
            } else if (a.rut > 0.2f && (rutAndSpar(world, a, noticed, scared), a.state == AnimalState::Spar)) {
                break;
            } else if (a.state == AnimalState::Graze && a.stateTime > randRange(10.0f, 40.0f)) {
                // Out of its hours it lies up (W4).
                if (!s.sprawl && rand01() < 0.85f - a.activity) {
                    setState(a, AnimalState::Rest);
                } else {
                    newGoal(30.0f);
                    setState(a, AnimalState::Wander);
                }
            } else if (a.state == AnimalState::Wander && (glm::distance(me, a.goal) < 1.5f || a.stateTime > 30.0f)) {
                setState(a, AnimalState::Graze);
            }
            break;
        case AnimalState::Alert: // a bear stands up to look, then charges (or thinks better of it)
            if (a.stateTime > 1.8f) {
                if (legendaryBear || dPlayer < space * 0.8f || rand01() < 0.6f)
                    setState(a, AnimalState::Chase);
                else
                    setState(a, AnimalState::Retreat);
            }
            break;
        case AnimalState::Chase:
            if (in.playerInCar || in.playerDown || dPlayer > (legendaryBear ? 90.0f : chaseLimit) || a.stateTime > 20.0f) {
                setState(a, AnimalState::Retreat);
                a.threat = in.player;
            } else if (dPlayer < reach) {
                setState(a, AnimalState::Attack);
            }
            break;
        case AnimalState::Attack:
            if (in.playerDown || in.playerInCar) {
                setState(a, AnimalState::Retreat);
                a.threat = in.player;
            } else if (dPlayer > reach + 1.0f) {
                setState(a, AnimalState::Chase);
            } else if (a.attackCooldown <= 0.0f && a.stateTime > 0.25f) {
                a.attackCooldown = bear ? 1.6f : 1.2f;
                AnimalAttack hit;
                hit.animal = a.id;
                hit.species = a.species;
                // A boar's slash, a bear's swipe, a moose's kick, a bull elephant's charge.
                hit.damage = std::clamp(s.massKg * 0.12f + 6.0f, 4.0f, 70.0f) * (bear ? 1.3f : 1.0f) * (legendaryBear ? 1.6f : 1.0f);
                const glm::vec2 dir = dPlayer > 0.01f ? toPlayer / dPlayer : heading(a.yaw);
                hit.push = glm::vec3(dir.x, 0.35f, dir.y) * (6.0f + std::min(s.massKg / 100.0f, 10.0f));
                hit.knockDown = s.massKg > 25.0f;
                m_attacks.push_back(hit);
            }
            break;
        case AnimalState::Retreat:
            if (a.stateTime > 12.0f) {
                newGoal(40.0f);
                setState(a, AnimalState::Wander);
            }
            break;
        case AnimalState::Rest:
            if (!in.playerInCar && !in.playerDown && noticed && dPlayer < space * 1.2f) {
                a.targetPlayer = true;
                setState(a, bear ? AnimalState::Alert : AnimalState::Chase);
            } else if (scared || (noticed && dPlayer < space * 3.0f)) {
                setState(a, AnimalState::Alert);
            } else if (a.activity > 0.4f && a.stateTime > 60.0f + float(a.id % 7u) * 15.0f) {
                setState(a, AnimalState::Graze);
            }
            break;
        case AnimalState::Flee:
            if (a.stateTime > 10.0f && dThreat > 100.0f)
                setState(a, AnimalState::Wander);
            break;
        default: setState(a, AnimalState::Graze); break;
        }
        // Badly hurt: run for it.
        if (a.health < a.maxHealth * 0.3f && a.state != AnimalState::Flee && !legendaryBear) {
            a.threat = in.player;
            setState(a, AnimalState::Flee);
        }
        break;
    }
    }

    // --- What that means for the legs: a heading and a speed ---
    glm::vec2 want = heading(a.yaw);
    float speed = 0.0f;
    const float hurtFactor = 1.0f - 0.55f * a.limp;
    switch (a.state) {
    case AnimalState::Graze: speed = 0.15f; break;
    case AnimalState::Rest: speed = 0.0f; break;
    case AnimalState::Wander:
    case AnimalState::Retreat: {
        glm::vec2 to = a.goal - me;
        if (a.state == AnimalState::Retreat)
            to = -toThreat;
        if (glm::length(to) > 0.5f)
            want = glm::normalize(to);
        speed = s.walkSpeed * (a.state == AnimalState::Retreat ? 1.2f : 1.0f);
        if (a.group >= 0 && !a.leader && glm::length(to) > 25.0f)
            speed = s.trotSpeed;
        // Out in the open on the pavement it doesn't dawdle, unless it stops to look (W6).
        if (a.crossing && a.paved)
            speed = std::max(speed, 0.5f * (s.walkSpeed + s.trotSpeed));
        if (a.hesitate > 0.0f) {
            speed = 0.0f;
            want = heading(a.yaw);
        }
        // A young one trots to catch up with its mother (W4).
        if (mum && a.state == AnimalState::Wander) {
            const float d = glm::distance(me, flat(mum->position));
            if (d > 4.0f)
                speed = std::max(speed, std::min(s.trotSpeed, mum->speed + 0.4f * d));
        }
        break;
    }
    case AnimalState::Alert:
    case AnimalState::Freeze:
        if (dThreat > 0.1f)
            want = toThreat / dThreat;
        speed = 0.0f;
        break;
    case AnimalState::Flee: {
        const bool bolt = glm::length(a.fleeDir) > 0.1f;
        if (bolt)
            want = a.fleeDir; // from a car: where it chose to go, right or wrong (W6)
        else if (dThreat > 0.1f)
            want = -toThreat / dThreat;
        // Zig a little, like a startled deer.
        const float zig = std::sin(m_time * 1.3f + float(a.id)) * (bolt ? 0.15f : 0.45f);
        want = glm::vec2(want.x * std::cos(zig) - want.y * std::sin(zig), want.x * std::sin(zig) + want.y * std::cos(zig));
        speed = s.runSpeed * (0.85f + 0.15f * std::sin(float(a.id))) * hurtFactor;
        // A fawn or calf runs with its mother, tucked in behind her (W4).
        if (mum && mum->state == AnimalState::Flee) {
            const glm::vec2 to = flat(mum->position) - heading(mum->yaw) * 1.5f - me;
            if (glm::length(to) > 0.3f)
                want = glm::normalize(to);
            speed = std::min(speed, mum->speed + std::min(glm::length(to), 4.0f));
        }
        break;
    }
    case AnimalState::Stalk:
    case AnimalState::Chase: {
        glm::vec2 targetPos = flat(in.player);
        if (!a.targetPlayer)
            if (const Animal* prey = find(a.target))
                targetPos = flat(prey->position) + heading(prey->yaw) * prey->speed * 0.6f; // cut it off
        const glm::vec2 to = targetPos - me;
        if (glm::length(to) > 0.1f)
            want = glm::normalize(to);
        // Pack members fan out a little.
        if (a.group >= 0 && !a.leader) {
            const float fan = (float(a.id % 5) - 2.0f) * 0.12f;
            want = glm::vec2(want.x * std::cos(fan) - want.y * std::sin(fan), want.x * std::sin(fan) + want.y * std::cos(fan));
        }
        speed = a.state == AnimalState::Stalk ? s.trotSpeed : s.runSpeed * 0.92f * hurtFactor;
        break;
    }
    case AnimalState::Attack:
        if (dPlayer > 0.1f)
            want = toPlayer / dPlayer;
        speed = dPlayer > 1.2f ? s.walkSpeed : 0.0f;
        break;
    case AnimalState::Feed: speed = 0.0f; break;
    case AnimalState::Spar: {
        // Face the rival and lean in; rams back off and charge.
        if (const Animal* r = find(a.rival)) {
            const glm::vec2 to = flat(r->position) - me;
            const float d = glm::length(to);
            if (d > 0.05f)
                want = to / d;
            const float contact = sparGap(build(a.build).skeleton);
            const bool rams = s.horns == Horns::Curl || s.horns == Horns::Bison || s.horns == Horns::Spike;
            if (rams) {
                const float cyc = std::fmod(a.stateTime, 7.0f);
                speed = cyc < 2.5f ? -s.walkSpeed * 0.8f : cyc < 3.5f ? 0.0f : (d > contact ? s.trotSpeed * 1.2f : 0.0f);
            } else {
                // Locked together: a shove one way, then the other.
                speed = d > contact * 1.05f ? s.walkSpeed * 0.7f
                      : d < contact * 0.92f ? -0.4f
                                            : 0.6f * std::sin(a.motion.time * 1.3f + float(a.id));
            }
        }
        break;
    }
    case AnimalState::Dead: break;
    }
    a.targetSpeed = speed;
    // Turn toward where it wants to go, checking the ground ahead.
    if (speed > 0.3f) {
        const float look = std::clamp(speed * 1.2f, 3.0f, 14.0f);
        if (!walkable(world, me + want * look, townLimit(a))) {
            const float tries[] = {0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f, 2.4f, -2.4f, kPi};
            for (float t : tries) {
                const glm::vec2 w(want.x * std::cos(t) - want.y * std::sin(t), want.x * std::sin(t) + want.y * std::cos(t));
                if (walkable(world, me + w * look, townLimit(a))) {
                    want = w;
                    break;
                }
            }
        }
    }
    const float desiredYaw = yawOf(want);
    const float maxTurn = (speed > s.trotSpeed ? 2.2f : 3.2f) * dt;
    const float delta = std::clamp(wrapAngle(desiredYaw - a.yaw), -maxTurn, maxTurn);
    a.turn = delta / std::max(dt, 1e-4f);
    a.yaw = wrapAngle(a.yaw + delta);
}

// ---------------------------------------------------------------------------
// Wildlife W5: carcasses and scavengers

void WildlifeSystem::stepCarcasses(const World& world, const WildlifeInputs& in, float dt)
{
    // Whatever's feeding at a carcass eats from it: wolves at their kill, a coyote that
    // found your deer, a bear that smelled it from a mile off.
    for (auto& ep : m_animals) {
        Animal& e = *ep;
        if (e.state != AnimalState::Feed)
            continue;
        Animal* best = nullptr;
        float bestD = 2.2f + species(e.species).bodyLength;
        for (auto& cp : m_animals) {
            Animal& c = *cp;
            if (c.state != AnimalState::Dead || c.eaten >= 1.0f || &c == &e)
                continue;
            const float d = glm::distance(flat(c.position), flat(e.position));
            if (d < bestD) {
                bestD = d;
                best = &c;
            }
        }
        if (!best)
            continue;
        const float meat = carcassMeat(best->species, build(best->build).skeleton.mass());
        const float bite = eatRate(e.species) * dt / kGameHourSeconds;
        best->eaten = std::min(1.0f, best->eaten + bite / meat);
        e.ate += bite;
    }
    // Carrion birds pecking at it.
    for (const Flock& f : m_flocks)
        if (f.carcass && f.landing)
            if (Animal* c = find(f.carcass)) {
                int down = 0;
                for (const Bird& b : m_birds)
                    if (b.landed && !b.dead && glm::distance(flat(b.position), flat(c->position)) < 6.0f &&
                        &m_flocks[size_t(b.flock)] == &f)
                        ++down;
                const float meat = carcassMeat(c->species, build(c->build).skeleton.mass());
                const float perBird = f.kind == BirdKind::Vulture ? 0.6f : f.kind == BirdKind::BaldEagle ? 0.5f : 0.12f;
                c->eaten = std::min(1.0f, c->eaten + float(down) * perBird * dt / kGameHourSeconds / meat);
            }

    // Now and then, something comes to the carcasses near the player.
    m_scavengeTimer -= dt;
    if (!scavengers || m_scavengeTimer > 0.0f)
        return;
    m_scavengeTimer = randRange(10.0f, 20.0f);
    int living = 0;
    for (const auto& a : m_animals)
        living += a->state != AnimalState::Dead ? 1 : 0;
    const glm::vec2 pp = flat(in.player);
    for (auto& cp : m_animals) {
        Animal& c = *cp;
        if (c.state != AnimalState::Dead || c.eaten > 0.92f || c.ragdoll || c.inCar || c.hauledBy)
            continue;
        const CarcassStage stage = carcassStage(c.decay);
        if (stage >= CarcassStage::Remains)
            continue;
        const glm::vec2 at = flat(c.position);
        if (glm::distance(at, pp) > scavengeRange || species(c.species).massKg < 1.5f)
            continue;
        // Birds by day: vultures soon find it by the smell; crows and eagles by sight.
        bool hasBirds = false;
        for (const Flock& f : m_flocks)
            hasBirds = hasBirds || f.carcass == c.id;
        if (!hasBirds && c.decay > 1.0f && rand01() < 0.4f) {
            const CarrionBirds cb = carrionBirds(seasons() ? m_day : -1.0f, m_hour, c.decay, rand01());
            if (cb.count > 0 && int(m_flocks.size()) < maxFlocks + 3) {
                const float ang = randRange(0.0f, 2.0f * kPi);
                spawnFlock(world, cb.kind, at + glm::vec2(std::cos(ang), std::sin(ang)) * 120.0f, cb.count, false);
                m_flocks.back().carcass = c.id;
            }
        }
        // A scavenger on four legs: one at a time per carcass (or a pack of wolves).
        int visiting = 0;
        for (const auto& op : m_animals)
            visiting += op->scavenging == c.id && op->state != AnimalState::Dead ? 1 : 0;
        if (visiting > 0 || living >= maxAnimals || rand01() > 0.3f)
            continue;
        float weights[kSpeciesCount], total = 0.0f;
        for (int k = 0; k < kSpeciesCount; ++k) {
            weights[k] = 0.0f;
            const SpeciesId sp = SpeciesId(k);
            if (!scavenges(sp))
                continue;
            // Who's about at this hour, in this country (a bear smells a ripe one from far off).
            const float ripe = sp == SpeciesId::BlackBear || sp == SpeciesId::Grizzly ? std::min(1.0f, 0.2f + c.decay / 24.0f) : 1.0f;
            weights[k] = habitat(world, sp, at) * presence(sp) * ripe;
            if (m_hour >= 0.0f)
                weights[k] *= 0.2f + activityAt(sp, m_hour, std::max(m_day, 1.0f));
            total += weights[k];
        }
        if (total <= 1e-4f)
            continue;
        float pick = randRange(0.0f, total);
        SpeciesId chosen = SpeciesId::Coyote;
        for (int k = 0; k < kSpeciesCount; ++k) {
            pick -= weights[k];
            if (pick <= 0.0f && weights[k] > 0.0f) {
                chosen = SpeciesId(k);
                break;
            }
        }
        // It comes in from the far side, away from the player, out of sight.
        glm::vec2 away = at - pp;
        away = glm::length(away) > 1.0f ? glm::normalize(away) : glm::vec2(1.0f, 0.0f);
        glm::vec2 from = at;
        for (int t = 0; t < 8; ++t) {
            const float turn = randRange(-1.1f, 1.1f);
            const glm::vec2 dir(away.x * std::cos(turn) - away.y * std::sin(turn), away.x * std::sin(turn) + away.y * std::cos(turn));
            const glm::vec2 q = at + dir * randRange(140.0f, 220.0f);
            if (walkable(world, q)) {
                from = q;
                break;
            }
        }
        if (from == at)
            continue;
        const int pack = chosen == SpeciesId::Wolf ? 2 + int(rand01() * 3.0f) : 1;
        const int group = m_nextGroup++;
        for (int i = 0; i < pack && living < maxAnimals; ++i, ++living) {
            const glm::vec2 p = from + glm::vec2(randRange(-6.0f, 6.0f), randRange(-6.0f, 6.0f));
            const uint32_t id = spawn(world, chosen, walkable(world, p) ? p : from, yawOf(at - from), rand01() < 0.5f, group);
            Animal* s = find(id);
            s->leader = i == 0;
            s->scavenging = c.id;
            s->state = AnimalState::Wander;
            s->motion.rest = 0.0f;
            s->goal = at;
        }
    }
}

bool WildlifeSystem::scavenge(const World& world, Animal& a, const WildlifeInputs& in, bool noticed, bool scared, float dt)
{
    (void)world;
    (void)dt;
    Animal* c = find(a.scavenging);
    const SpeciesInfo& s = species(a.species);
    const bool done = !c || c->state != AnimalState::Dead || c->eaten > 0.97f ||
                      a.ate > eatRate(a.species) * 2.5f; // full: a good meal
    if (done) {
        a.scavenging = 0;
        a.ate = 0.0f;
        if (a.state == AnimalState::Feed || a.state == AnimalState::Wander) {
            setState(a, AnimalState::Wander);
            a.goal = flat(a.position) + glm::vec2(randRange(-120.0f, 120.0f), randRange(-120.0f, 120.0f));
        }
        return false;
    }
    if (a.state != AnimalState::Wander && a.state != AnimalState::Feed && a.state != AnimalState::Graze)
        return false; // busy being scared, or fighting: the usual rules
    const float dPlayer = glm::distance(flat(a.position), flat(in.player));
    // A bear on a carcass guards it: come close and it comes for you. The rest give it up.
    if (s.temperament == Temperament::Defensive && noticed && dPlayer < (s.rears ? 35.0f : 18.0f) && !in.playerInCar) {
        a.targetPlayer = true;
        setState(a, s.rears ? AnimalState::Alert : AnimalState::Chase);
        return true;
    }
    if (scared || (noticed && dPlayer < s.sight * 0.5f)) {
        a.threat = in.player;
        a.threatIsPlayer = true;
        setState(a, AnimalState::Flee);
        return true;
    }
    const glm::vec2 at = flat(c->position);
    const float reach = 0.9f + s.bodyLength * 0.55f + species(c->species).bodyLength * 0.3f;
    const float d = glm::distance(flat(a.position), at);
    if (d > reach) {
        // Pack members spread round it rather than queue up.
        const float fan = float(a.id % 7u) * 0.9f;
        a.goal = at + glm::vec2(std::cos(fan), std::sin(fan)) * (reach * 0.6f);
        if (a.state != AnimalState::Wander)
            setState(a, AnimalState::Wander);
    } else if (a.state != AnimalState::Feed) {
        setState(a, AnimalState::Feed);
        a.yaw = yawOf(at - flat(a.position));
    }
    return true;
}

float WildlifeSystem::sparGap(const AnimalSkeleton& sk)
{
    // Heads down the snout sits about level with the chest front; the foreheads (and the antler bases)
    // meet a hand's width apart, so twice the reach of the skull, less the tuck.
    const glm::vec3 head = sk.joint(Head), snout = sk.end(Head);
    return 2.0f * (head.z * 0.92f + std::max(snout.z - head.z, 0.0f) * 0.35f + sk.radius(Head) * 0.4f);
}

// Wildlife W4: the rut. A male in the rut roams wide after the females of his kind and squares up
// to the other males he meets. Deer, elk and moose lock antlers and shove; rams and bison back off
// and run at each other. Most fights end with the smaller one giving way and running off.
void WildlifeSystem::rutAndSpar(const World& world, Animal& a, bool noticed, bool scared)
{
    (void)world;
    const SpeciesInfo& s = species(a.species);
    const Rhythm& r = rhythm(a.species);
    if (a.state == AnimalState::Spar) {
        Animal* rival = find(a.rival);
        if (scared) {
            setState(a, AnimalState::Flee);
            a.rival = 0;
            return;
        }
        if (noticed && a.sinceNoticed < 0.01f && glm::distance(a.position, a.threat) < s.sight * 0.35f) {
            setState(a, AnimalState::Alert);
            a.rival = 0;
            return;
        }
        if (!rival || rival->state != AnimalState::Spar || rival->rival != a.id) {
            setState(a, AnimalState::Graze);
            a.rival = 0;
            return;
        }
        // A ram's clash: the moment they meet at a run.
        const float contact = sparGap(build(a.build).skeleton);
        if (a.speed > s.walkSpeed && glm::distance(a.position, rival->position) < contact * 1.05f) {
            ++a.clashes;
            a.speed = -1.0f; // knocked back
            a.motion.lunge = 1.0f;
        }
        // Settle it: the lower id decides for both.
        const float length = 9.0f + float((a.id + rival->id) % 6u) * 3.0f;
        if (a.id < rival->id && a.stateTime > length) {
            const float mine = a.maxHealth * (0.7f + 0.6f * rand01()) * (a.health / a.maxHealth);
            const float theirs = rival->maxHealth * (0.7f + 0.6f * rand01()) * (rival->health / rival->maxHealth);
            Animal& loser = mine < theirs ? a : *rival;
            Animal& winner = mine < theirs ? *rival : a;
            loser.threat = winner.position;
            loser.threatIsPlayer = false;
            setState(loser, AnimalState::Flee);
            setState(winner, AnimalState::Graze);
            loser.rival = winner.rival = 0;
        }
        return;
    }
    if (a.mother || a.rut < 0.2f)
        return;
    if (a.senseTimer < 0.2499f)
        return; // look about four times a second
    const glm::vec2 me = flat(a.position);
    // Another male in the rut close by: square up.
    if (r.rutFights) {
        for (const auto& op : m_animals) {
            Animal& o = *op;
            if (&o == &a || o.species != a.species || !o.male || o.mother || o.rut < 0.2f || o.legendary >= 0)
                continue;
            if (o.state != AnimalState::Graze && o.state != AnimalState::Wander && o.state != AnimalState::Alert)
                continue;
            if (glm::distance(me, flat(o.position)) > 22.0f)
                continue;
            if (rand01() > 0.12f * (a.rut + o.rut))
                continue;
            setState(a, AnimalState::Spar);
            setState(o, AnimalState::Spar);
            a.rival = o.id;
            o.rival = a.id;
            a.clashes = o.clashes = 0;
            return;
        }
    }
    // Otherwise: off after the nearest female of his kind.
    const Animal* best = nullptr;
    float bestD = 140.0f;
    for (const auto& op : m_animals) {
        const Animal& o = *op;
        if (o.species != a.species || o.male || o.mother || o.state == AnimalState::Dead)
            continue;
        const float d = glm::distance(me, flat(o.position));
        if (d < bestD && d > 3.0f) {
            bestD = d;
            best = &o;
        }
    }
    if (best && rand01() < 0.25f) {
        a.goal = flat(best->position) - heading(best->yaw) * 3.0f; // following her nose to tail
        if (a.state != AnimalState::Wander)
            setState(a, AnimalState::Wander);
    }
}

void WildlifeSystem::move(const World& world, Animal& a, float dt)
{
    const SpeciesInfo& s = species(a.species);
    const float accel = a.targetSpeed > a.speed ? (s.runSpeed > 10.0f ? 7.0f : 5.0f) : 10.0f;
    a.speed = approach(a.speed, a.targetSpeed, accel * dt);
    if (std::abs(a.speed) <= 0.001f)
        return; // (negative: backing off, a ram squaring up for another run, W4)
    const glm::vec2 from = flat(a.position);
    glm::vec2 to = from + heading(a.yaw) * a.speed * dt;
    if (!walkable(world, to, townLimit(a))) {
        // Blocked (water, a cliff, a town): stop and turn round next step.
        a.speed *= 0.5f;
        to = from;
        a.yaw = wrapAngle(a.yaw + 0.08f);
    }
    // Keep a body's length apart from others (herds don't stack).
    for (const auto& op : m_animals) {
        const Animal& o = *op;
        if (&o == &a || o.state == AnimalState::Dead)
            continue;
        const glm::vec2 d = to - flat(o.position);
        const float minD = (s.bodyLength + species(o.species).bodyLength) * 0.45f;
        const float len = glm::length(d);
        if (len < minD && len > 1e-3f)
            to += d / len * (minD - len) * 0.5f;
    }
    a.position = {to.x, world.groundHeight(to), to.y};
    dropPrints(a, glm::distance(from, to));
}

void WildlifeSystem::dropPrints(Animal& a, float travelled)
{
    const AnimalSkeleton& sk = build(a.build).skeleton;
    a.strideTravel += travelled;
    const float gap = std::max(0.25f, sk.info().stride * sk.size() * 0.5f);
    while (a.strideTravel > gap) {
        a.strideTravel -= gap;
        a.printLeft = !a.printLeft;
        TrackPrint t;
        const glm::vec2 side = heading(a.yaw + kPi * 0.5f) * (sk.info().bodyWidth * sk.size() * 0.3f) * (a.printLeft ? 1.0f : -1.0f);
        t.position = flat(a.position) + side;
        t.yaw = a.yaw;
        t.time = m_time;
        t.species = a.species;
        t.size = std::max(0.05f, sk.radius(FrontFootL) * 2.6f);
        t.animal = a.id;
        m_tracks.push_back(t);
    }
}

void WildlifeSystem::pose(const World& world, Animal& a, float dt)
{
    const AnimalSkeleton& sk = build(a.build).skeleton;
    const SpeciesInfo& s = sk.info();
    AnimalMotion& m = a.motion;
    m.time += dt;
    m.speed = a.speed;
    m.turn = a.turn;
    const Gait gait = gaitFor(s, a.speed);
    float stride = s.stride * sk.size();
    if (gait == Gait::Trot)
        stride *= 1.45f;
    else if (gait == Gait::Gallop || gait == Gait::Bound)
        stride *= 2.5f;
    m.phase += a.speed / std::max(stride, 0.1f) * dt;
    m.phase -= std::floor(m.phase);

    // Head and tail.
    float graze = 0.0f, alert = 0.0f, tail = 0.0f, lunge = 0.0f, rear = 0.0f, look = 0.0f;
    switch (a.state) {
    case AnimalState::Graze:
    case AnimalState::Feed: {
        // Heads down most of the time, up every so often to chew and look round.
        const float cycle = std::sin(m.time * 0.45f + float(a.id)) + std::sin(m.time * 0.17f + float(a.id) * 2.0f);
        graze = cycle > -0.6f ? 1.0f : 0.0f;
        break;
    }
    case AnimalState::Alert:
    case AnimalState::Freeze: {
        alert = 1.0f;
        const glm::vec2 to = flat(a.threat) - flat(a.position);
        look = wrapAngle(yawOf(to) - a.yaw);
        tail = s.tail == TailKind::Flag ? 0.35f : 0.0f;
        if (s.rears && a.targetPlayer)
            rear = std::min(a.stateTime / 0.6f, 1.0f) * (a.stateTime < 1.4f ? 1.0f : std::max(0.0f, 1.0f - (a.stateTime - 1.4f) / 0.4f));
        break;
    }
    case AnimalState::Flee: tail = s.tail == TailKind::Flag ? 1.0f : 0.3f; alert = 0.5f; break;
    case AnimalState::Attack: {
        const float t = std::clamp(1.0f - a.attackCooldown / 0.4f, 0.0f, 1.0f);
        lunge = a.attackCooldown > 0.0f ? std::sin(t * kPi) : 0.0f;
        if (s.rears)
            rear = 0.55f * lunge;
        tail = s.tail == TailKind::Bushy || s.tail == TailKind::Long ? 0.6f : 0.0f;
        break;
    }
    case AnimalState::Chase:
    case AnimalState::Stalk: tail = s.tail == TailKind::Bushy ? 0.2f : 0.0f; alert = 0.3f; break;
    case AnimalState::Spar: lunge = a.speed < -0.3f ? 0.5f : 0.0f; tail = 0.2f; break; // rocked back by a clash
    default: break;
    }
    m.spar = approach(m.spar, a.state == AnimalState::Spar ? 1.0f : 0.0f, dt * 2.5f);
    const float rate = 3.0f * dt;
    m.graze = approach(m.graze, graze, rate);
    // Bedding down is slow and careful; getting up in a hurry is quick (W3).
    m.rest = approach(m.rest, a.state == AnimalState::Rest ? 1.0f : 0.0f, dt * (a.state == AnimalState::Rest ? 0.7f : 2.8f));
    if (m.rest > 0.0f)
        graze = 0.0f, m.graze = std::min(m.graze, 1.0f - m.rest);
    // Every minute or so at ease, a shake of the head at the flies (W3).
    {
        const bool easy = (a.state == AnimalState::Graze || a.state == AnimalState::Rest || a.state == AnimalState::Wander) &&
                          a.hesitate <= 0.0f;
        const float cycle = std::fmod(m.time + float(a.id % 29u) * 3.1f, 53.0f);
        m.shake = easy && cycle < 0.9f ? std::sin(cycle / 0.9f * kPi) : 0.0f;
    }
    m.alert = approach(m.alert, alert, rate * 1.5f);
    m.tailUp = approach(m.tailUp, tail, rate * 2.0f);
    m.lunge = lunge;
    m.rear = approach(m.rear, rear, rate * 1.5f);
    m.headYaw = approach(m.headYaw, std::clamp(look, -1.2f, 1.2f), rate);

    // Tilt to the ground: pitch from front and back, roll from side to side.
    const glm::vec2 p = flat(a.position), f = heading(a.yaw), side(f.y, -f.x);
    const float half = sk.length() * 0.45f, wid = std::max(0.15f, sk.info().bodyWidth * sk.size() * 0.4f);
    const float hf = world.groundHeight(p + f * half), hb = world.groundHeight(p - f * half);
    const float hl = world.groundHeight(p - side * wid), hr = world.groundHeight(p + side * wid);
    const float pitch = std::atan2(hf - hb, 2.0f * half);
    const float roll = std::atan2(hl - hr, 2.0f * wid) * 0.5f;
    const glm::quat target = glm::angleAxis(a.yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(-pitch, glm::vec3(1, 0, 0)) *
                             glm::angleAxis(roll, glm::vec3(0, 0, 1));
    a.facing = dt > 0.0f ? glm::slerp(a.facing, target, std::min(1.0f, 10.0f * dt)) : target;
    AnimalPose pz;
    animate(sk, m, pz);
    const glm::vec3 feet(p.x, std::min(world.groundHeight(p), std::min(hf, hb)) + 0.0f, p.y);
    const glm::vec3 base(feet.x, (hf + hb) * 0.5f, feet.z);
    poseToWorld(sk, pz, base, a.facing, a.bones);
    if (m.rest < 0.05f)
        plantFeet(sk, base, a.facing, [&](float x, float z) { return world.groundHeight(glm::vec2(x, z)); }, a.bones);
}

// ---------------------------------------------------------------------------
// Wildlife W6: roads and towns

bool WildlifeSystem::roadCrossingGoal(const World& world, Animal& a)
{
    const glm::vec2 me = flat(a.position);
    const RoadSpot r = nearestRoad(world, me, 160.0f);
    if (!r.found)
        return false;
    const glm::vec2 perp(r.along.y, -r.along.x);
    const float lateral = glm::dot(me - r.point, perp);
    if (std::abs(lateral) < r.halfWidth + 1.0f)
        return false; // already on it
    // Over at a slant, the way deer do, to well clear of the far verge.
    const glm::vec2 over = r.point + r.along * randRange(-35.0f, 35.0f);
    const float side = lateral > 0.0f ? -1.0f : 1.0f;
    for (int t = 0; t < 4; ++t) {
        const glm::vec2 goal = over + perp * side * (r.halfWidth + randRange(12.0f, 55.0f)) + r.along * randRange(-15.0f, 15.0f);
        if (!walkable(world, goal, townLimit(a)))
            continue;
        a.goal = goal;
        a.crossing = true;
        a.hesitated = false;
        return true;
    }
    return false;
}

void WildlifeSystem::watchTraffic(const World& world, Animal& a, const WildlifeInputs& in, float dt)
{
    if (a.state == AnimalState::Dead)
        return;
    const glm::vec2 me = flat(a.position);
    // Where the road is (a few times a second: it doesn't move).
    a.roadTimer -= dt;
    if (a.roadTimer <= 0.0f) {
        a.roadTimer = 0.2f + 0.1f * rand01();
        const RoadSpot r = nearestRoad(world, me, 160.0f);
        a.paved = false;
        a.roadDistance = 1e9f;
        if (r.found) {
            const glm::vec2 perp(r.along.y, -r.along.x);
            a.roadDistance = std::abs(glm::dot(me - r.point, perp));
            a.paved = a.roadDistance < r.halfWidth + 0.3f;
            a.roadPoint = r.point;
            a.roadAlong = r.along;
            a.roadHalf = r.halfWidth;
        }
    }
    a.onRoad = a.paved ? a.onRoad + dt : 0.0f;
    a.hesitate = std::max(0.0f, a.hesitate - dt);
    // Out on the pavement for the first time this crossing: a moment to stop and look.
    if (a.crossing && a.paved && !a.hesitated && a.state == AnimalState::Wander) {
        a.hesitated = true;
        if (rand01() < 0.3f)
            a.hesitate = randRange(1.2f, 4.5f);
    }
    if (a.crossing && a.state == AnimalState::Wander && glm::distance(me, a.goal) < 2.0f)
        a.crossing = false;
    // A bolt from a car is a few bounds, whatever kind of animal: then it looks for its next spot.
    if (a.state == AnimalState::Flee && glm::length(a.fleeDir) > 0.1f && a.stateTime > 4.5f) {
        const glm::vec2 on = me + a.fleeDir * 12.0f;
        setState(a, AnimalState::Wander);
        a.goal = walkable(world, on, townLimit(a)) ? on : me;
    }
    if (!in.cars || a.posing || a.legendary >= 0)
        return;
    const bool nearRoad = a.paved || a.roadDistance < a.roadHalf + 10.0f;
    if (!nearRoad && a.state != AnimalState::Freeze)
        return;
    if (a.state == AnimalState::Attack || a.state == AnimalState::Spar || a.state == AnimalState::Chase)
        return;
    const SpeciesInfo& s = species(a.species);
    const AnimalSkeleton& sk = build(a.build).skeleton;
    const float day = std::max(m_day, 1.0f);
    const bool night = m_hour >= 0.0f && (m_hour < sunrise(day) - 0.4f || m_hour > sunset(day) + 0.4f);

    // The car bearing down on it soonest.
    const Car* worst = nullptr;
    float worstT = 1e9f, worstLat = 0.0f, worstSpeed = 0.0f;
    glm::vec2 worstFwd{0.0f, 1.0f};
    bool worstBeam = false;
    for (const auto& c : in.cars->cars()) {
        if (!c->vehicle || !c->driven)
            continue;
        const glm::vec3 v = c->vehicle->state().velocity;
        const glm::vec2 v2(v.x, v.z);
        const float speed = glm::length(v2);
        const glm::vec3 cp = c->current.position;
        if (std::abs(cp.y - a.position.y) > 4.0f)
            continue;
        const glm::vec2 rel = me - flat(cp);
        if (glm::dot(rel, rel) > 110.0f * 110.0f)
            continue;
        if (a.state == AnimalState::Freeze && c->id == a.lightsOf && speed < 2.0f) {
            // The car that froze it has stopped: it comes to, and goes on.
            if (a.stateTime > 1.5f) {
                setState(a, AnimalState::Wander);
                a.goal = a.crossing ? a.goal : me + heading(a.yaw) * 15.0f;
            }
            continue;
        }
        if (speed < 3.0f) {
            // A car waiting on it close by (engine idling, a tap of the horn): after a while it gives
            // way and steps off the road, so traffic isn't held up behind it for good.
            if (a.paved && a.onRoad > 8.0f && glm::dot(rel, rel) < 14.0f * 14.0f &&
                (a.state == AnimalState::Wander || a.state == AnimalState::Graze || a.state == AnimalState::Rest ||
                 a.state == AnimalState::Freeze || a.state == AnimalState::Alert)) {
                const glm::vec2 perp(a.roadAlong.y, -a.roadAlong.x);
                const float side = glm::dot(me - a.roadPoint, perp) >= 0.0f ? 1.0f : -1.0f;
                const glm::vec2 off = a.roadPoint + perp * side * (a.roadHalf + 6.0f) + a.roadAlong * randRange(-3.0f, 3.0f);
                setState(a, AnimalState::Wander);
                a.crossing = false;
                a.hesitate = 0.0f;
                a.goal = walkable(world, off, townLimit(a)) ? off : a.roadPoint - perp * side * (a.roadHalf + 6.0f);
                a.onRoad = 0.0f;
            }
            continue;
        }
        const glm::vec2 fwd = v2 / speed;
        const float along = glm::dot(rel, fwd);
        const float lat = glm::dot(rel, glm::vec2(fwd.y, -fwd.x));
        if (along < -2.0f || along > 95.0f)
            continue;
        const float t = std::max(along, 0.0f) / speed;
        // Low beams light about 50-60 m of road and spread a few metres to each side.
        const bool beam = c->headlights && night && along < 70.0f && std::abs(lat) < 2.5f + along * 0.1f;
        const bool path = std::abs(lat) < 1.6f + sk.radius(Chest) + 0.6f;
        if (!(beam || (path && t < 4.0f) || std::abs(lat) < 7.0f))
            continue;
        if (t < worstT) {
            worst = c.get();
            worstT = t;
            worstLat = lat;
            worstSpeed = speed;
            worstFwd = fwd;
            worstBeam = beam;
        }
    }
    const bool runs = s.temperament == Temperament::Prey || s.temperament == Temperament::Skittish || s.massKg < 200.0f ||
                      freezesInLights(a.species);
    auto bolt = [&](glm::vec2 dir) {
        setState(a, AnimalState::Flee);
        a.fleeDir = glm::normalize(dir);
        if (worst) {
            a.threat = worst->current.position;
            a.threatIsPlayer = false;
        }
    };
    if (a.state == AnimalState::Freeze) {
        if (!worst || worstT > 8.0f) {
            // Lights gone by (or never came on): it comes to and goes on.
            if (a.stateTime > 1.0f)
                setState(a, a.crossing ? AnimalState::Wander : AnimalState::Alert);
            return;
        }
        a.threat = worst->current.position; // stares into the lights
        a.threatIsPlayer = false;
        const bool lastMoment = worstT < 0.9f && rand01() < 6.0f * dt;
        if (a.stateTime > a.frozenFor || lastMoment) {
            // Which way it goes is anyone's guess: on across, back the way it came, or straight
            // down the road in the beam ahead of the car.
            const glm::vec2 side(worstFwd.y, -worstFwd.x);
            glm::vec2 across = a.crossing ? glm::normalize(a.goal - me) : side * (worstLat >= 0.0f ? 1.0f : -1.0f);
            if (glm::length(across) < 0.1f)
                across = side;
            const float r = rand01();
            bolt(r < 0.45f ? across : r < 0.78f ? -across : worstFwd + across * 0.25f);
            if (a.state == AnimalState::Flee)
                alarmGroup(a, a.threat, false);
            // The rest of a group lost in the lights follow the first one's lead.
            for (auto& op : m_animals)
                if (op->group == a.group && a.group >= 0 && op.get() != &a && op->state == AnimalState::Flee &&
                    glm::distance(op->position, a.position) < 40.0f)
                    op->fleeDir = a.fleeDir;
        }
        return;
    }
    if (!worst || !runs || a.state == AnimalState::Flee)
        return;
    const glm::vec2 side(worstFwd.y, -worstFwd.x);
    const glm::vec2 away = side * (worstLat >= 0.0f ? 1.0f : -1.0f);
    // Caught in the lights at night: deer, rabbits, possums and the like stand and stare.
    if (worstBeam && worstT < 7.0f && freezesInLights(a.species) && (a.paved || a.roadDistance < a.roadHalf + 4.0f)) {
        if (rand01() < 0.75f) {
            setState(a, AnimalState::Freeze);
            a.lightsOf = worst->id;
            a.frozenFor = randRange(0.8f, 4.0f);
            a.threat = worst->current.position;
            a.threatIsPlayer = false;
            alarmGroupFreeze(a);
        } else {
            bolt(rand01() < 0.6f ? away : -away);
        }
        return;
    }
    // A car coming at it: out of the way, usually away from it, but now and then a deer
    // darts the wrong way, across the front of the car.
    if (a.paved && std::abs(worstLat) < 4.0f && worstT < 3.0f) {
        bolt(rand01() < 0.75f ? away + worstFwd * 0.2f : -away + worstFwd * 0.3f);
        return;
    }
    // On the verge as a car roars past: most shy off; a deer now and then jumps out into it.
    if (!a.paved && worstT < 1.6f && std::abs(worstLat) < a.roadHalf + 6.0f && worstSpeed > 12.0f) {
        const bool deer = a.species == SpeciesId::Whitetail || a.species == SpeciesId::MuleDeer;
        const float wrong = deer ? 0.12f : 0.03f;
        bolt(rand01() < wrong ? -away : away);
    }
}

void WildlifeSystem::alarmGroupFreeze(const Animal& a)
{
    // "Where there's one, there's more": the rest of the group stop dead too.
    if (a.group < 0)
        return;
    for (auto& op : m_animals) {
        Animal& o = *op;
        if (&o == &a || o.group != a.group || o.state == AnimalState::Dead || o.state == AnimalState::Freeze)
            continue;
        if (glm::distance(o.position, a.position) > 35.0f || !freezesInLights(o.species))
            continue;
        setState(o, AnimalState::Freeze);
        o.lightsOf = a.lightsOf;
        o.frozenFor = a.frozenFor + randRange(0.3f, 2.5f);
        o.threat = a.threat;
        o.threatIsPlayer = false;
    }
}

uint32_t WildlifeSystem::spawnCarcass(const World& world, SpeciesId sp, const glm::vec2& at, float yaw, float decay, float eaten,
                                      bool road)
{
    const float keep = ragdollRange;
    ragdollRange = 0.0f; // it fell long before anyone was here to see
    const uint32_t id = spawn(world, sp, at, yaw, rand01() < 0.5f);
    Animal* a = find(id);
    if (!a) {
        ragdollRange = keep;
        return 0;
    }
    a->roadkill = road;
    a->speed = 0.0f;
    const size_t deaths = m_deaths.size();
    kill(*a, glm::vec3(0.0f), Chest, a->position, a->position + glm::vec3(1e5f, 0.0f, 0.0f));
    m_deaths.resize(deaths); // (not news: nobody saw it die)
    a->decay = decay;
    a->eaten = eaten;
    a->deadTime = 600.0f;
    ragdollRange = keep;
    return id;
}

void WildlifeSystem::seedRoadkill(const World& world, const glm::vec3& player)
{
    // Every stretch of road near the player gets its share of what's been hit there lately,
    // once; how much depends on the season and how busy the road is.
    int dead = 0;
    for (const auto& a : m_animals)
        if (a->state == AnimalState::Dead && a->roadkill && glm::distance(flat(a->position), flat(player)) < 900.0f)
            ++dead;
    if (dead >= maxRoadkill)
        return;
    const float ang = randRange(0.0f, 2.0f * kPi);
    const float r = randRange(160.0f, 520.0f);
    const glm::vec2 p = flat(player) + glm::vec2(std::cos(ang), std::sin(ang)) * r;
    const RoadSpot road = nearestRoad(world, p, 50.0f);
    if (!road.found)
        return;
    // One draw per 120 m stretch of road, ever (until it's tidied away and the cells forgotten).
    const glm::ivec2 cell(int(std::floor(road.point.x / 120.0f)), int(std::floor(road.point.y / 120.0f)));
    const uint64_t key = (uint64_t(uint32_t(cell.x)) << 32) | uint32_t(cell.y);
    if (!m_roadkillCells.insert(key).second)
        return;
    if (m_roadkillCells.size() > 20000)
        m_roadkillCells.clear();
    const bool town = road.town || world.density(road.point) > 0.06f;
    // Busier roads (highways, town streets) kill more; the quiet back roads less.
    const float traffic = road.highway ? 1.0f : town ? 0.7f : 0.45f;
    if (rand01() > 0.5f * traffic)
        return;
    float weights[kSpeciesCount], total = 0.0f;
    for (int i = 0; i < kSpeciesCount; ++i) {
        const SpeciesId id = SpeciesId(i);
        const float w = roadkillWeight(id, m_day, town);
        weights[i] = w > 0.0f ? w * (1.0f - dormant(id, std::max(m_day, 1.0f), m_air)) * (town ? 1.0f : habitat(world, id, p) + 0.2f)
                              : 0.0f;
        total += weights[i];
    }
    if (total <= 0.0f)
        return;
    float pick = randRange(0.0f, total);
    int chosen = 0;
    for (int i = 0; i < kSpeciesCount; ++i) {
        pick -= weights[i];
        if (pick <= 0.0f) {
            chosen = i;
            break;
        }
    }
    // Where it lies: small things mostly in the lane where they were hit; a deer usually
    // thrown or dragged onto the shoulder.
    const SpeciesId sp = SpeciesId(chosen);
    const bool big = species(sp).massKg > 30.0f;
    const glm::vec2 perp(road.along.y, -road.along.x);
    const float sideSign = rand01() < 0.5f ? -1.0f : 1.0f;
    const float off = (big ? rand01() < 0.75f : rand01() < 0.3f) ? road.halfWidth + randRange(-0.6f, 2.5f)
                                                                 : randRange(0.6f, road.halfWidth - 0.5f);
    const glm::vec2 at = road.point + road.along * randRange(-40.0f, 40.0f) + perp * sideSign * off;
    if (world.island().inlandWater(at) || world.groundHeight(at) < 0.4f)
        return;
    // How long ago: mostly the last day or two (they don't last), some long since.
    const float u = rand01();
    const float decay = u < 0.55f ? randRange(1.0f, 30.0f) : u < 0.85f ? randRange(30.0f, 200.0f) : randRange(200.0f, 900.0f);
    const float eaten = decay > 20.0f ? std::min(0.85f, randRange(0.0f, 0.3f) + decay / 1200.0f) : 0.0f;
    spawnCarcass(world, sp, at, randRange(-kPi, kPi), decay, eaten, true);
}

int WildlifeSystem::townAnimals() const
{
    int n = 0;
    for (const auto& a : m_animals)
        n += a->urban && a->state != AnimalState::Dead ? 1 : 0;
    return n;
}

void WildlifeSystem::autoSpawnTown(const World& world, const glm::vec3& player)
{
    // Shy Town's own wildlife: raccoons and possums along the alleys and parkways at night,
    // squirrels in every park and parkway tree by day, skunks, rabbits on the lawns at dusk,
    // and the coyotes that live in the city's parks and rail yards.
    if (townAnimals() >= maxTownAnimals)
        return;
    for (int attempt = 0; attempt < 4; ++attempt) {
        const float ang = randRange(0.0f, 2.0f * kPi);
        const float r = randRange(70.0f, 260.0f);
        const glm::vec2 p = flat(player) + glm::vec2(std::cos(ang), std::sin(ang)) * r;
        const float dens = world.density(p);
        if (dens <= 0.06f)
            continue;
        const BlockKind k = world.blockKind(world.blockX(p.x), world.blockZ(p.y));
        const bool park = k == BlockKind::Park || k == BlockKind::Shore || k == BlockKind::River;
        float weights[kSpeciesCount], total = 0.0f;
        for (int i = 0; i < kSpeciesCount; ++i) {
            const SpeciesId id = SpeciesId(i);
            const float tol = townTolerance(id);
            weights[i] = 0.0f;
            if (tol <= 0.0f || dens > townDensityLimit(id) || !walkable(world, p, townDensityLimit(id)))
                continue;
            float w = tol * presence(id) * (park ? 1.6f : 1.0f);
            // Squirrels by day, the rest mostly after dark.
            if (m_hour >= 0.0f)
                w *= 0.15f + activityAt(id, m_hour, std::max(m_day, 1.0f));
            if (id == SpeciesId::Whitetail || id == SpeciesId::Groundhog || id == SpeciesId::Beaver)
                w *= park ? 0.8f : 0.05f;
            weights[i] = w;
            total += w;
        }
        if (total <= 0.02f)
            continue;
        float pick = randRange(0.0f, total);
        int chosen = 0;
        for (int i = 0; i < kSpeciesCount; ++i) {
            pick -= weights[i];
            if (pick <= 0.0f) {
                chosen = i;
                break;
            }
        }
        const SpeciesId sp = SpeciesId(chosen);
        const size_t before = m_animals.size();
        const int count = sp == SpeciesId::Coyote ? (rand01() < 0.4f ? 2 : 1) : sp == SpeciesId::Whitetail ? 2 + int(rand01() * 3.0f) : 1;
        spawnGroup(world, sp, p, count);
        for (size_t i = before; i < m_animals.size(); ++i) {
            Animal& a = *m_animals[i];
            a.urban = true;
            a.homeRange = std::min(a.homeRange, 350.0f);
        }
        return;
    }
}

void WildlifeSystem::roadObstacles(std::vector<RoadAnimal>& out) const
{
    for (const auto& ap : m_animals) {
        const Animal& a = *ap;
        if (a.state == AnimalState::Dead || !a.paved)
            continue;
        // A driver sees it once it has stood there a moment (darting ones get hit).
        const bool still = a.speed < 2.0f || a.state == AnimalState::Freeze || a.hesitate > 0.0f;
        if (!still || a.onRoad < 0.8f)
            continue;
        const AnimalSkeleton& sk = build(a.build).skeleton;
        if (sk.mass() < 4.0f)
            continue; // nobody brakes for a squirrel
        RoadAnimal r;
        r.position = flat(a.position);
        r.forward = heading(a.yaw);
        r.velocity = r.forward * a.speed;
        r.halfLength = std::max(0.3f, sk.length() * 0.5f);
        r.halfWidth = std::max(0.2f, sk.radius(Chest));
        out.push_back(r);
    }
}

void WildlifeSystem::roadCarcasses(const World& world, const glm::vec3& near, float range, std::vector<RoadCarcass>& out) const
{
    for (const auto& ap : m_animals) {
        const Animal& a = *ap;
        if (a.state != AnimalState::Dead || a.ragdoll || a.eaten > 0.9f || a.skinned || a.inCar || a.hauledBy)
            continue;
        if (glm::distance(flat(a.position), flat(near)) > range)
            continue;
        if (!onRoad(world, flat(a.position), 3.0f))
            continue;
        RoadCarcass c;
        c.id = a.id;
        c.position = a.bones[Chest].position;
        c.kg = build(a.build).skeleton.mass() * (1.0f - a.eaten);
        c.species = a.species;
        out.push_back(c);
    }
}

bool WildlifeSystem::dragCarcass(const World& world, uint32_t id, const glm::vec3& to)
{
    Animal* a = find(id);
    if (!a || a->state != AnimalState::Dead)
        return false;
    a->ragdoll.reset();
    const glm::vec3 chest = a->bones[Chest].position;
    glm::vec3 d = to - chest;
    d.y = world.groundHeight(flat(to)) - world.groundHeight(flat(chest));
    for (auto& b : a->bones)
        b.position += d;
    a->position += d;
    return true;
}

bool WildlifeSystem::removeCarcass(uint32_t id)
{
    for (size_t i = 0; i < m_animals.size(); ++i)
        if (m_animals[i]->id == id && m_animals[i]->state == AnimalState::Dead) {
            m_animals.erase(m_animals.begin() + std::ptrdiff_t(i));
            return true;
        }
    return false;
}


// ---------------------------------------------------------------------------
// Wildlife W7: hauling carcasses

bool WildlifeSystem::layCarcass(const World& world, uint32_t id, const glm::vec3& chestAt, float headYaw, bool ground)
{
    Animal* a = find(id);
    if (!a || a->state != AnimalState::Dead)
        return false;
    a->ragdoll.reset();
    const glm::vec3 chest = a->bones[Chest].position;
    // Turn it about its middle so the head points the way it's pulled.
    const glm::vec3 spine = a->bones[Head].position - a->bones[Pelvis].position;
    const float now = std::atan2(spine.x, spine.z);
    const glm::quat turn = glm::angleAxis(wrapAngle(headYaw - now), glm::vec3(0.0f, 1.0f, 0.0f));
    const float oldGround = world.groundHeight(glm::vec2(chest.x, chest.z));
    for (auto& b : a->bones) {
        glm::vec3 p = turn * (b.position - chest) + chestAt;
        // On the ground it slides over it, each part at the height it lay above the ground.
        if (ground)
            p.y += world.groundHeight(glm::vec2(p.x, p.z)) - oldGround + (chest.y - chestAt.y);
        b.position = p;
        b.rotation = turn * b.rotation;
    }
    a->position = a->bones[Chest].position;
    a->yaw = headYaw;
    return true;
}

bool WildlifeSystem::attachCarcass(uint32_t id, uint32_t carId, const glm::vec3& carPosition, const glm::quat& carRotation)
{
    Animal* a = find(id);
    if (!a || a->state != AnimalState::Dead)
        return false;
    a->ragdoll.reset();
    const glm::quat inv = glm::inverse(carRotation);
    for (size_t i = 0; i < a->bones.size(); ++i) {
        a->carLocal[i].position = inv * (a->bones[i].position - carPosition);
        a->carLocal[i].rotation = inv * a->bones[i].rotation;
    }
    a->inCar = carId;
    a->hauledBy = 0;
    return true;
}

void WildlifeSystem::detachCarcass(uint32_t id)
{
    if (Animal* a = find(id))
        a->inCar = 0;
}

void WildlifeSystem::followCars(const CarSystem& cars)
{
    for (auto& ap : m_animals) {
        Animal& a = *ap;
        if (!a.inCar)
            continue;
        const Car* car = nullptr;
        for (const auto& c : cars.cars())
            if (c->id == a.inCar) {
                car = c.get();
                break;
            }
        if (!car) {
            a.inCar = 0; // the truck's gone (towed, tidied away): it lies where it was
            continue;
        }
        for (size_t i = 0; i < a.bones.size(); ++i) {
            a.bones[i].position = car->current.position + car->current.rotation * a.carLocal[i].position;
            a.bones[i].rotation = car->current.rotation * a.carLocal[i].rotation;
        }
        a.position = a.bones[Chest].position;
    }
}

void WildlifeSystem::hitByCars(Animal& a, const WildlifeInputs& in)
{
    if (!in.cars || a.state == AnimalState::Dead)
        return;
    const AnimalSkeleton& sk = build(a.build).skeleton;
    for (const auto& c : in.cars->cars()) {
        if (!c->vehicle)
            continue;
        const glm::vec3 v = c->vehicle->state().velocity;
        const float speed = glm::length(v);
        if (speed < 4.0f)
            continue;
        const glm::vec3 rel = a.position - c->current.position;
        if (std::abs(rel.y) > 3.0f)
            continue;
        // The car as a box: 2 m wide, 4.6 m long.
        const glm::quat inv = glm::inverse(c->current.rotation);
        const glm::vec3 local = inv * rel;
        const float r = sk.radius(Chest);
        if (std::abs(local.x) < 1.0f + r && std::abs(local.z) < 2.3f + sk.length() * 0.3f) {
            const float m = sk.mass();
            if (m > 600.0f) {
                // Hitting a bison, a rhino or an elephant is like hitting a wall: the car stops, the animal is hurt.
                if (m_time - a.lastCarHit > 2.0f) {
                    a.lastCarHit = m_time;
                    const glm::vec3 fwd = c->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
                    in.cars->animalStrike(*c, c->current.position + fwd * 2.1f + glm::vec3(0.0f, 0.6f, 0.0f), -fwd, speed);
                    c->damage = std::min(1.0f, c->damage + 0.15f * speed / 20.0f);
                    m_physics.bodies().AddImpulse(c->vehicle->body(), redline::physics::toJolt(-v * 1500.0f));
                    hurt(a, Chest, speed * 3.0f, v * m * 0.05f, a.position + glm::vec3(0, sk.height() * 0.6f, 0),
                         combat::WeaponClass::None, true);
                }
                return;
            }
            a.roadkill = true;
            a.killedByPlayer = c->id != 0 && !c->traffic;
            // The front end takes it (W6): a deer folds a bumper and a grille, a raccoon doesn't.
            if (m > 15.0f) {
                const glm::vec3 fwd = c->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
                const glm::vec3 hitAt = c->current.position + fwd * 2.1f + glm::vec3(0.0f, std::min(sk.height() * 0.6f, 0.9f) - 0.2f, 0.0f);
                in.cars->animalStrike(*c, hitAt, -fwd, speed * std::clamp(m / 200.0f, 0.2f, 1.0f));
                c->damage = std::min(1.0f, c->damage + std::clamp(m / 4000.0f, 0.0f, 0.06f) * speed / 20.0f);
            }
            kill(a, (v * 0.9f + glm::vec3(0.0f, 2.5f, 0.0f)) * m, Chest, a.position + glm::vec3(0, sk.height() * 0.6f, 0), in.player);
            // The car feels it: a deer is a thump, an elk stops you dead.
            m_physics.bodies().AddImpulse(c->vehicle->body(), redline::physics::toJolt(-v * std::min(m, 350.0f) * 0.6f));
            return;
        }
    }
}

bool WildlifeSystem::hurt(Animal& a, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point,
                          combat::WeaponClass weapon, bool melee)
{
    if (a.state == AnimalState::Dead) {
        if (a.ragdoll)
            a.ragdoll->addImpulse(bone, impulse, point);
        ++a.hits;
        return false;
    }
    const AnimalSkeleton& sk = build(a.build).skeleton;
    ++a.hits;
    // Where it landed matters: the head or the heart and lungs drop it clean.
    float mult = 1.0f;
    bool vital = false;
    if (bone == Head) {
        mult = 3.0f;
        vital = true;
    } else if (bone == Chest) {
        const float d = glm::distance(point, vitalsPoint(sk, a.bones));
        vital = d < sk.radius(Chest) * 0.75f;
        mult = vital ? 2.4f : 1.1f;
    } else if (bone == Neck) {
        mult = 1.8f;
    } else if (bone == Pelvis) {
        mult = 0.9f;
    } else if (bone == Tail) {
        mult = 0.25f;
    } else {
        mult = 0.45f;
        a.limp = std::min(1.0f, a.limp + 0.5f);
    }
    // Small guns barely bother big animals.
    const int cls = sk.info().gameClass;
    if (cls == 2 && (weapon == combat::WeaponClass::Handgun || weapon == combat::WeaponClass::Smg))
        mult *= 0.55f;
    const float dealt = damage * mult * (a.legendary >= 0 ? 0.8f : 1.0f);
    a.health -= dealt;
    a.bleed += dealt * (vital ? 0.12f : 0.05f);
    a.killedWith = weapon;
    a.killedByPlayer = true;
    if (a.health <= 0.0f) {
        a.cleanKill = a.hits == 1 && vital;
        kill(a, impulse, bone, point, a.threat);
        return true;
    }
    // Hurt: run (or turn on the shooter).
    a.threatIsPlayer = true;
    const Temperament t = sk.info().temperament;
    if (t == Temperament::Defensive || (t == Temperament::Predator && a.health > a.maxHealth * 0.5f)) {
        a.targetPlayer = true;
        setState(a, AnimalState::Chase);
    } else {
        setState(a, AnimalState::Flee);
        alarmGroup(a, a.threat, true);
    }
    // A stagger: knocked sideways a touch.
    a.yaw = wrapAngle(a.yaw + (melee ? 0.4f : 0.15f) * (impulse.x > 0.0f ? 1.0f : -1.0f));
    return false;
}

void WildlifeSystem::kill(Animal& a, const glm::vec3& impulse, int bone, const glm::vec3& point, const glm::vec3& player)
{
    if (a.state == AnimalState::Dead)
        return;
    a.health = 0.0f;
    a.state = AnimalState::Dead;
    a.stateTime = 0.0f;
    a.deadTime = 0.0f;
    a.bleed = 0.0f;
    const AnimalBuild& b = build(a.build);
    const glm::vec3 vel = glm::vec3(std::sin(a.yaw), 0.0f, std::cos(a.yaw)) * a.speed * 0.8f;
    if (glm::distance(flat(a.position), flat(player)) < ragdollRange) {
        a.ragdoll = std::make_unique<AnimalRagdoll>(m_physics, *b.ragdoll);
        a.ragdoll->activate(a.bones, vel);
        if (glm::length(impulse) > 0.0f)
            a.ragdoll->addImpulse(bone, impulse * 0.6f, point);
    } else {
        // Out of ragdoll range: lie down where it stood.
        AnimalPose pz;
        deathPose(b.skeleton, rand01() < 0.5f ? -1.0f : 1.0f, pz);
        poseToWorld(b.skeleton, pz, a.position, glm::angleAxis(a.yaw, glm::vec3(0, 1, 0)), a.bones);
    }
    AnimalDeath d;
    d.animal = a.id;
    d.species = a.species;
    d.legendary = a.legendary;
    d.byPlayer = a.killedByPlayer;
    d.roadkill = a.roadkill;
    d.where = a.position;
    m_deaths.push_back(d);
}

void WildlifeSystem::afterPhysics()
{
    for (auto& ap : m_animals) {
        Animal& a = *ap;
        if (a.state != AnimalState::Dead || !a.ragdoll)
            continue;
        a.ragdoll->read(a.bones);
        // Once it has settled, freeze the carcass and free the bodies.
        if ((a.deadTime > 2.0f && a.ragdoll->speed() < 0.05f) || a.deadTime > 12.0f) {
            a.ragdoll.reset();
            a.position = a.bones[Chest].position;
            a.previous = a.bones;
        }
    }
}

bool WildlifeSystem::raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, uint32_t& who, int& bone,
                             float& distance, glm::vec3& normal) const
{
    bool found = false;
    distance = maxDistance;
    for (const auto& ap : m_animals) {
        const Animal& a = *ap;
        if (a.ragdoll)
            continue; // a physics body: findBody
        const AnimalSkeleton& sk = build(a.build).skeleton;
        const glm::vec3 c = a.bones[Chest].position;
        const glm::vec3 oc = c - from;
        const float along = glm::dot(oc, dir);
        const float reach = sk.length() + sk.height();
        if (along < -reach || along > distance + reach || glm::length(oc - dir * along) > reach)
            continue;
        float d;
        glm::vec3 n;
        const int b = raycastAnimal(sk, a.bones, from, dir, distance, d, n);
        if (b >= 0 && d < distance) {
            distance = d;
            normal = n;
            bone = b;
            who = a.id;
            found = true;
        }
    }
    for (const Bird& b : m_birds) {
        if (b.dead && b.landed)
            continue;
        const float r = std::max(0.15f, birdInfo(b.kind).size * 0.5f);
        const glm::vec3 oc = from - b.position;
        const float bb = glm::dot(oc, dir), cc = glm::dot(oc, oc) - r * r;
        const float disc = bb * bb - cc;
        if (disc < 0.0f)
            continue;
        const float t = -bb - std::sqrt(disc);
        if (t > 0.0f && t < distance) {
            distance = t;
            normal = glm::normalize(from + dir * t - b.position);
            bone = 0;
            who = b.id | kBirdBit;
            found = true;
        }
    }
    for (const Snake& sn : m_snakes) {
        if (glm::distance(sn.points[size_t(kSnakePoints / 2)], from) > distance + 6.0f)
            continue;
        const float r = std::max(0.05f, snakeInfo(sn.kind).girth * sn.scale * 1.6f);
        for (int i = 0; i < kSnakePoints; i += 1) {
            const glm::vec3 oc = from - sn.points[size_t(i)];
            const float bb = glm::dot(oc, dir), cc = glm::dot(oc, oc) - r * r;
            const float disc = bb * bb - cc;
            if (disc < 0.0f)
                continue;
            const float t = -bb - std::sqrt(disc);
            if (t > 0.0f && t < distance) {
                distance = t;
                normal = glm::normalize(from + dir * t - sn.points[size_t(i)]);
                bone = i;
                who = sn.id | kSnakeBit;
                found = true;
            }
        }
    }
    return found;
}

bool WildlifeSystem::findBody(const JPH::BodyID& body, uint32_t& who, int& bone) const
{
    for (const auto& ap : m_animals)
        if (ap->ragdoll) {
            const int b = ap->ragdoll->boneOf(body);
            if (b >= 0) {
                who = ap->id;
                bone = b;
                return true;
            }
        }
    return false;
}

bool WildlifeSystem::hurtBird(uint32_t id, const glm::vec3& impulse)
{
    Bird* b = findBird(id & ~kBirdBit);
    if (!b || b->dead)
        return false;
    b->dead = true;
    b->deadTime = 0.0f;
    b->landed = false;
    b->velocity = b->velocity * 0.5f + impulse * 0.02f;
    AnimalDeath d;
    d.animal = id;
    d.byPlayer = true;
    d.where = b->position;
    m_deaths.push_back(d);
    // The rest of the flock scatters.
    for (Bird& o : m_birds)
        if (o.flock == b->flock && !o.dead) {
            o.landed = false;
            o.velocity += glm::vec3(randRange(-4.0f, 4.0f), 6.0f, randRange(-4.0f, 4.0f));
        }
    return true;
}

std::vector<AnimalAttack> WildlifeSystem::takeAttacks()
{
    std::vector<AnimalAttack> out;
    out.swap(m_attacks);
    return out;
}

std::vector<AnimalDeath> WildlifeSystem::takeDeaths()
{
    std::vector<AnimalDeath> out;
    out.swap(m_deaths);
    return out;
}

// ---------------------------------------------------------------------------
// Birds

bool WildlifeSystem::nearWater(const World& world, glm::vec2 p) const
{
    const Island& island = world.island();
    const RiverInfo r = island.river(p);
    if (r.distance < r.halfWidth + 60.0f || island.shoreDistance(p) < 60.0f)
        return true;
    for (int i = 0; i < 8; ++i) {
        const float ang = float(i) * kPi * 0.25f;
        if (island.inlandWater(p + glm::vec2(std::cos(ang), std::sin(ang)) * 30.0f))
            return true;
    }
    return false;
}

namespace {
// How high a landed bird's body rides above the ground (on its legs: the hip sits
// a little under the body's middle, see BirdFrame::hip).
float hipHeight(const BirdInfo& b) { return b.legLength * 0.97f + b.size * 0.2f * 0.55f; }

// How upright it stands (body nose-up, radians): owls and raptors bolt upright on a
// perch, parrots and songbirds sit up, ground birds and ducks stay level.
float perchPitch(const BirdInfo& b)
{
    switch (b.kind) {
    case BirdKind::Owl: return 0.95f;
    case BirdKind::Hawk:
    case BirdKind::BaldEagle:
    case BirdKind::Vulture:
    case BirdKind::Condor: return 0.6f;
    case BirdKind::Cardinal:
    case BirdKind::Parakeet:
    case BirdKind::Macaw: return 0.55f;
    case BirdKind::Heron:
    case BirdKind::Egret: return 0.4f;
    case BirdKind::Cormorant: return 0.75f;
    case BirdKind::Osprey: return 0.6f;
    case BirdKind::Robin: return 0.35f;
    case BirdKind::BlueJay:
    case BirdKind::Blackbird:
    case BirdKind::Kingfisher: return 0.45f;
    case BirdKind::Chickadee: return 0.5f;
    case BirdKind::Pelican: return 0.3f;
    case BirdKind::Crow: return 0.22f;
    case BirdKind::Ostrich:
    case BirdKind::Gull:
    case BirdKind::Crane: return 0.15f;
    default: return 0.06f;
    }
}
// Feeds off the ground (pecking, grazing, dabbling): its head goes down now and then.
bool forages(const BirdInfo& b) { return !b.soars && b.kind != BirdKind::Owl && b.kind != BirdKind::Kingfisher && b.kind != BirdKind::Cormorant && b.kind != BirdKind::Loon; }
// Grazes: the head stays down a few seconds at a time (geese crop grass, ducks dabble).
bool grazes(const BirdInfo& b) { return b.kind == BirdKind::Goose || b.kind == BirdKind::Mallard || b.kind == BirdKind::Ostrich || b.kind == BirdKind::Flamingo; }
bool swims(const BirdInfo& b) { return b.water && !b.wader; }
// Fishes by diving from the surface and swimming under (loons, cormorants).
bool divesUnder(const BirdInfo& b) { return b.kind == BirdKind::Loon || b.kind == BirdKind::Cormorant; }
// Fishes by plunging from the air (ospreys feet first, kingfishers head first).
bool plunges(const BirdInfo& b) { return b.kind == BirdKind::Osprey || b.kind == BirdKind::Kingfisher; }
// Fishes by standing in the shallows and stabbing.
bool stabs(const BirdInfo& b) { return b.kind == BirdKind::Heron || b.kind == BirdKind::Egret; }
// The fish it takes (m): a big heron swallows a 20 cm perch, an osprey carries off a 35 cm bass.
float preyLength(const BirdInfo& b)
{
    switch (b.kind) {
    case BirdKind::Osprey: return 0.34f;
    case BirdKind::Heron: return 0.2f;
    case BirdKind::Egret: return 0.13f;
    case BirdKind::Kingfisher: return 0.08f;
    case BirdKind::Loon: return 0.17f;
    case BirdKind::Cormorant: return 0.18f;
    default: return 0.12f;
    }
}
float fract(float x) { return x - std::floor(x); }
} // namespace

void WildlifeSystem::spawnFlock(const World& world, BirdKind kind, const glm::vec2& at, int count, bool landed)
{
    const BirdInfo& info = birdInfo(kind);
    Flock f;
    f.kind = kind;
    const float ground = std::max(world.groundHeight(at), 0.0f);
    f.target = {at.x, landed ? ground : ground + randRange(35.0f, 70.0f), at.y};
    f.landing = landed;
    f.retarget = landed ? randRange(20.0f, 60.0f) : 0.0f;
    const int flockIndex = int(m_flocks.size());
    m_flocks.push_back(f);
    const float spread = landed ? 2.0f + info.size * 4.0f : 12.0f;
    for (int i = 0; i < std::max(count, 1); ++i) {
        Bird b;
        b.id = m_nextId++;
        b.kind = kind;
        b.flock = flockIndex;
        b.position = f.target + glm::vec3(randRange(-spread, spread), landed ? 0.0f : randRange(-4.0f, 4.0f), randRange(-spread, spread));
        if (landed) {
            b.landed = true;
            b.fold = 1.0f;
            b.pitch = perchPitch(info);
            float surface = 0.0f;
            if (swims(info) && watersAt(world, flat(b.position), &surface) != 0 && surface > world.groundHeight(flat(b.position))) {
                b.swimming = true;
                b.position.y = surface;
            } else
                b.position.y = world.groundHeight(flat(b.position)) + hipHeight(info);
            b.yaw = randRange(-kPi, kPi);
            b.velocity = glm::vec3(0.0f);
        } else {
            b.velocity = glm::vec3(randRange(-1.0f, 1.0f), 0.0f, randRange(-1.0f, 1.0f)) * 8.0f;
        }
        b.previousPosition = b.position;
        b.previousYaw = b.yaw;
        b.flap = rand01();
        b.walk = rand01();
        m_birds.push_back(b);
    }
}

void WildlifeSystem::stepBirds(const World& world, const WildlifeInputs& in, float dt)
{
    std::swap(m_rng, m_birdRng);
    stepBirdsWith(world, in, dt);
    std::swap(m_rng, m_birdRng);
}

void WildlifeSystem::stepBirdsWith(const World& world, const WildlifeInputs& in, float dt)
{
    const glm::vec2 pp = flat(in.player);
    const bool wildHere = world.density(pp) < 0.1f;
    // Keep several flocks around when out in the country: what kind depends on the place.
    if (int(m_flocks.size()) < maxFlocks && wildHere && m_time > 1.0f) {
        const float ang = randRange(0.0f, 2.0f * kPi);
        const glm::vec2 c = pp + glm::vec2(std::cos(ang), std::sin(ang)) * randRange(90.0f, 300.0f);
        const float forest = wild::forestCover(world, c);
        const float m = world.island().mountainAmount(c);
        const bool wet = nearWater(world, c);
        const float remote = std::pow(remoteness(world, c), 1.5f);
        float weights[kBirdKindCount], total = 0.0f;
        for (int k = 0; k < kBirdKindCount; ++k) {
            const BirdInfo& b = birdInfo(BirdKind(k));
            float w = b.forest * forest + b.open * (1.0f - forest) + b.mountains * m;
            if (wet)
                w += b.wet * 1.5f;
            else if (b.wader || b.water)
                w *= 0.08f;
            if (b.exotic)
                w *= remote;
            weights[k] = std::max(0.0f, w) * b.weight;
            total += weights[k];
        }
        float pick = randRange(0.0f, total);
        int chosen = 0;
        for (int k = 0; k < kBirdKindCount; ++k) {
            pick -= weights[k];
            if (pick <= 0.0f) {
                chosen = k;
                break;
            }
        }
        const BirdInfo& info = birdInfo(BirdKind(chosen));
        const int n = info.flockMin + int(rand01() * float(info.flockMax - info.flockMin + 1) * 0.999f);
        const bool landed = ((info.ground || info.wader) && walkable(world, c)) || (swims(info) && watersAt(world, c) != 0 && rand01() < 0.7f);
        spawnFlock(world, BirdKind(chosen), c, n, landed);
    }
    const bool gunshot = in.noise && in.noise->heardShot(in.player, 0.5f) != nullptr;
    for (size_t fi = 0; fi < m_flocks.size(); ++fi) {
        Flock& f = m_flocks[fi];
        const BirdInfo& info = birdInfo(f.kind);
        f.retarget -= dt;
        // Carrion birds (W5): circle high over the carcass a while, then drop in to feed;
        // scattered, they go back up and circle until it's quiet again.
        if (f.carcass) {
            const Animal* cc = find(f.carcass);
            if (!cc || cc->state != AnimalState::Dead || cc->eaten > 0.95f) {
                f.carcass = 0;
            } else if (!f.landing) {
                const glm::vec2 cp = flat(cc->position);
                const float ground = std::max(world.groundHeight(cp), 0.0f);
                f.circled += dt;
                if (f.retarget <= 0.0f) {
                    f.retarget = 3.0f;
                    const float ang = m_time * 0.18f + float(fi) * 2.1f;
                    const float high = info.kind == BirdKind::Crow ? 18.0f : 35.0f + 10.0f * std::sin(m_time * 0.05f + float(fi));
                    f.target = {cp.x + std::cos(ang) * 28.0f, ground + high, cp.y + std::sin(ang) * 28.0f};
                }
                if (f.circled > 40.0f + float(fi % 3u) * 15.0f && glm::distance(cp, pp) > 45.0f && !in.playerInCar) {
                    f.landing = true;
                    f.landedFor = 0.0f;
                    f.target = {cp.x + randRange(-2.5f, 2.5f), ground, cp.y + randRange(-2.5f, 2.5f)};
                    f.circled = 20.0f; // after a scare they come back sooner
                }
                continue;
            }
        }
        const glm::vec2 c = flat(f.target);
        if (f.landing) {
            f.landedFor += dt;
            float closest = 1e9f;
            for (const Bird& b : m_birds)
                if (b.flock == int(fi) && !b.dead)
                    closest = std::min(closest, glm::distance(flat(b.position), pp));
            const float wary = info.ground ? 30.0f : info.size > 0.55f ? 40.0f : 25.0f;
            const bool spooked = gunshot || closest < wary || (in.playerInCar && closest < 60.0f);
            bool someUnder = false;
            for (const Bird& b : m_birds)
                someUnder = someUnder || (b.flock == int(fi) && !b.dead && b.underwater > 0.0f);
            // Rafts of water birds sit for a long while (and never leave one of their own under the water).
            const bool bored = !someUnder && f.landedFor > (f.carcass ? 600.0f : info.ground || info.wader ? 120.0f : swims(info) ? 300.0f : 40.0f);
            if (info.flightless) {
                // An ostrich doesn't fly: the flock runs flat out away from you.
                if (spooked)
                    f.landedFor = 0.0f;
                f.retarget = spooked ? 6.0f : f.retarget;
                for (Bird& b : m_birds)
                    if (b.flock == int(fi) && !b.dead) {
                        if (spooked) {
                            const glm::vec2 away = flat(b.position) - pp;
                            b.yaw = yawOf(glm::length(away) > 0.1f ? away : glm::vec2(0.0f, 1.0f)) + randRange(-0.3f, 0.3f);
                            b.walkSpeed = info.cruise * randRange(0.85f, 1.0f);
                        }
                    }
            } else if (spooked && divesUnder(info) && [&] {
                           for (const Bird& b : m_birds)
                               if (b.flock == int(fi) && !b.dead && !b.swimming)
                                   return false;
                           return true;
                       }()) {
                // A loon on the water doesn't fly from trouble: it slips under and comes up far off.
                f.landedFor = 0.0f;
                for (Bird& b : m_birds)
                    if (b.flock == int(fi) && !b.dead && b.underwater <= 0.0f) {
                        b.underwater = randRange(20.0f, 45.0f);
                        b.yaw = yawOf(flat(b.position) - pp) + randRange(-0.5f, 0.5f);
                        m_fishes.splash(b.position, 0.4f);
                    }
            } else if (spooked || bored) {
                f.landing = false;
                f.retarget = info.ground && !bored ? 0.0f : 0.0f;
                for (Bird& b : m_birds)
                    if (b.flock == int(fi) && !b.dead) {
                        b.landed = false;
                        b.walkSpeed = 0.0f;
                        b.swimming = false;
                        b.oneLeg = false;
                        b.burst = spooked ? 1.0f : 0.5f; // the hard first beats
                        // A dabbling duck springs straight up off the water; a diver would patter (none yet).
                        b.velocity += glm::vec3(randRange(-3.0f, 3.0f), randRange(5.0f, 8.0f), randRange(-3.0f, 3.0f));
                    }
                // Ground birds flush a short way and come down again.
                if (info.ground) {
                    const glm::vec2 away = glm::length(c - pp) > 1.0f ? glm::normalize(c - pp) : glm::vec2(1.0f, 0.0f);
                    const glm::vec2 n = c + away * randRange(70.0f, 140.0f);
                    if (walkable(world, n)) {
                        f.target = {n.x, std::max(world.groundHeight(n), 0.0f), n.y};
                        f.landing = true;
                        f.landedFor = 0.0f;
                        f.retarget = 30.0f;
                    }
                }
            }
        } else if (f.retarget <= 0.0f) {
            f.retarget = randRange(8.0f, 20.0f);
            // Somewhere new, staying within a few hundred metres of the player.
            float ang = randRange(0.0f, 2.0f * kPi);
            glm::vec2 n = pp + glm::vec2(std::cos(ang), std::sin(ang)) * randRange(60.0f, 280.0f);
            // Fishers keep over the water: ospreys and kingfishers quarter the shallows and the shore.
            for (int k = 0; k < 8 && plunges(info) && watersAt(world, n) == 0; ++k) {
                ang = randRange(0.0f, 2.0f * kPi);
                n = pp + glm::vec2(std::cos(ang), std::sin(ang)) * randRange(40.0f, 280.0f);
            }
            const float ground = std::max(world.groundHeight(n), 0.0f);
            bool land = !info.soars && rand01() < (info.ground || info.wader ? 0.8f : 0.3f) && walkable(world, n) &&
                        wild::forestCover(world, n) < (info.forest > 0.7f ? 0.8f : 0.3f);
            if ((info.water || info.wader) && !nearWater(world, n))
                land = land && rand01() < 0.15f;
            // Ducks, geese, gulls and pelicans come down on open water as often as not.
            float surface = 0.0f;
            const bool onWater = swims(info) && !land && rand01() < 0.6f && watersAt(world, n, &surface) != 0 && surface > world.groundHeight(n);
            f.landing = land || onWater;
            f.landedFor = 0.0f;
            const float high = plunges(info) ? randRange(12.0f, 30.0f) : randRange(30.0f, 80.0f) * (info.soars ? 1.6f : 1.0f);
            f.target = {n.x, onWater ? surface : land ? ground : ground + high, n.y};
        }
    }
    // Each bird: steer toward the flock's target, keep apart, keep with the flock.
    for (Bird& b : m_birds) {
        const BirdInfo& info = birdInfo(b.kind);
        b.previousPosition = b.position;
        b.previousYaw = b.yaw;
        if (b.dead) {
            b.deadTime += dt;
            b.fold = approach(b.fold, 0.55f, dt * 2.0f); // limp wings, half open
            b.peck = b.flare = b.burst = 0.0f;
            if (!b.landed) {
                b.velocity.y -= 9.81f * dt;
                b.position += b.velocity * dt;
                const float g = world.groundHeight(flat(b.position));
                if (b.position.y <= g + 0.08f) {
                    b.position.y = g + 0.08f;
                    b.landed = true;
                    b.velocity = glm::vec3(0.0f);
                }
            }
            continue;
        }
        const Flock& f = m_flocks[size_t(b.flock)];
        const BirdTraits traits = birdTraits(info);
        if (b.landed && b.swimming && b.underwater > 0.0f) {
            // Under the surface, chasing fish (loons, cormorants): moving fast, unseen.
            b.underwater -= dt;
            const glm::vec2 step = glm::vec2(std::sin(b.yaw), std::cos(b.yaw)) * 1.3f * dt;
            float surface = b.position.y;
            if (waterDepth(world, flat(b.position) + step * 15.0f) < 1.0f)
                b.yaw += kPi * 0.5f;
            else
                b.position += glm::vec3(step.x, 0.0f, step.y);
            if (rand01() < dt * 0.3f)
                b.yaw += randRange(-0.7f, 0.7f);
            if (watersAt(world, flat(b.position), &surface) != 0)
                b.position.y = surface - 1.2f;
            if (b.underwater <= 0.0f) {
                // Up again, shaking the water off: often with a fish, swallowed head first.
                b.position.y = surface;
                if (rand01() < 0.4f) {
                    b.prey = randRange(1.5f, 3.0f);
                    b.preyInFeet = false;
                    b.preySize = preyLength(info) * randRange(0.7f, 1.2f);
                }
                b.stretch = info.kind == BirdKind::Cormorant ? 0.0f : 0.8f;
            }
            continue;
        }
        if (b.landed && b.swimming) {
            // Swimming: paddling about on the surface, dabbling, preening, drifting with the flock.
            b.flapRate = 0.0f;
            b.flap = 0.25f;
            // Divers go under for fish now and then (in deep enough water).
            if (divesUnder(info) && b.prey <= 0.0f && rand01() < dt * 0.04f && waterDepth(world, flat(b.position)) > 1.5f) {
                b.underwater = info.kind == BirdKind::Loon ? randRange(25.0f, 60.0f) : randRange(15.0f, 30.0f);
                m_fishes.splash(b.position, 0.3f);
            }
            if (rand01() < dt * 0.3f)
                b.walkSpeed = rand01() < 0.3f ? 0.0f : randRange(0.15f, 0.6f);
            if (rand01() < dt * 0.4f)
                b.yaw += randRange(-0.8f, 0.8f);
            const glm::vec2 home = flat(f.target) - flat(b.position);
            if (glm::length(home) > 10.0f + info.size * 10.0f)
                b.yaw = yawOf(home);
            const glm::vec2 step = glm::vec2(std::sin(b.yaw), std::cos(b.yaw)) * b.walkSpeed * dt;
            float surface = b.position.y;
            if (watersAt(world, flat(b.position) + step * 12.0f, &surface) == 0) {
                b.yaw += kPi * 0.6f; // the shore ahead: turn back out
            } else {
                b.position += glm::vec3(step.x, 0.0f, step.y);
            }
            float here = b.position.y;
            if (watersAt(world, flat(b.position), &here) != 0)
                b.position.y = here + std::sin(m_time * 1.3f + float(b.id)) * 0.01f; // riding the ripples
            b.walk += b.walkSpeed * dt * 3.0f;
        } else if (b.landed) {
            // Walking about pecking (or running, for an ostrich), legs going.
            b.flapRate = 0.0f;
            b.flap = 0.25f;
            const float wantSpeed = info.flightless && b.walkSpeed > 2.0f ? b.walkSpeed : (rand01() < dt * 0.25f ? 0.0f : 0.35f);
            if (b.walkSpeed > 2.0f)
                b.walkSpeed = std::max(0.0f, b.walkSpeed - dt * 1.2f); // a run slows when nothing's chasing
            else if (rand01() < dt * 0.3f)
                b.walkSpeed = info.wader && rand01() < 0.7f ? 0.0f : wantSpeed * randRange(0.5f, 1.3f) * (0.6f + info.size);
            if (rand01() < dt * 0.4f && b.walkSpeed < 2.0f)
                b.yaw += randRange(-1.0f, 1.0f);
            // Keep near the flock's spot.
            const glm::vec2 home = flat(f.target) - flat(b.position);
            if (glm::length(home) > 12.0f + info.size * 10.0f && b.walkSpeed < 2.0f)
                b.yaw = yawOf(home);
            // Herons and egrets wade out into the shallows to fish (up to their knees).
            if (stabs(info) && rand01() < dt * 0.2f && waterDepth(world, flat(b.position)) < 0.03f && b.walkSpeed < 2.0f) {
                for (int k = 0; k < 8; ++k) {
                    const float a = float(k) * kPi * 0.25f;
                    const glm::vec2 q = flat(b.position) + glm::vec2(std::sin(a), std::cos(a)) * 6.0f;
                    const float d = waterDepth(world, q);
                    if (d > 0.05f && d < info.legLength * 0.5f) {
                        b.yaw = a;
                        b.walkSpeed = 0.3f;
                        break;
                    }
                }
            }
            glm::vec2 step = glm::vec2(std::sin(b.yaw), std::cos(b.yaw)) * b.walkSpeed * dt;
            const glm::vec2 ahead = flat(b.position) + step * 8.0f;
            const float aheadDepth = info.wader ? waterDepth(world, ahead) : 0.0f;
            const bool wadeable = info.wader && aheadDepth > 0.0f && aheadDepth < info.legLength * 0.55f;
            if (!walkable(world, ahead) && !wadeable) {
                b.yaw += kPi * 0.5f;
                step = glm::vec2(0.0f);
            }
            b.position += glm::vec3(step.x, 0.0f, step.y);
            b.position.y = world.groundHeight(flat(b.position)) + hipHeight(info);
            b.walk += b.walkSpeed * dt / std::max(0.12f, info.legLength * 1.2f + 0.08f);
            // Small birds hop (both feet together) instead of walking.
            if (traits.hops && b.walkSpeed > 0.05f)
                b.position.y += info.size * 0.22f * std::abs(std::sin(b.walk * kPi));
            // Turkeys and peacocks show off now and then.
            const bool show = info.fanTail && std::fmod(m_time * 0.05f + float(b.id) * 0.37f, 1.0f) < 0.25f && b.walkSpeed < 1.0f;
            b.display = approach(b.display, show ? 1.0f : 0.0f, dt * 1.5f);
            if (b.display > 0.6f) { // strutting: slow, stiff steps, turning to show the fan off all round
                b.walkSpeed = 0.12f;
                b.yaw += dt * 0.35f * std::sin(m_time * 0.2f + float(b.id));
            }
        }
        if (b.landed) {
            // Up close (W9): settled, wings folded, looking about, feeding.
            b.fold = approach(b.fold, 1.0f, dt * 3.0f);
            b.flare = approach(b.flare, 0.0f, dt * 3.0f);
            b.burst = 0.0f;
            b.bank = 0.0f;
            b.tailSpread = approach(b.tailSpread, 0.0f, dt * 2.0f);
            const float wantPitch = b.swimming ? 0.0f : b.walkSpeed > 2.0f ? perchPitch(info) * 0.3f : perchPitch(info);
            b.pitch = approach(b.pitch, wantPitch + 0.15f * b.peck * (info.neck > 0.15f ? -1.0f : 0.0f), dt * 2.0f);
            b.tailPitch = approach(b.tailPitch, b.swimming ? 0.3f : info.water && !info.wader ? 0.15f : 0.0f, dt * 2.0f);
            b.idle = b.walkSpeed < 0.05f ? b.idle + dt : 0.0f;
            // Watching the player when they come near; otherwise quick glances about (owls swivel right round).
            const glm::vec2 toPlayer = pp - flat(b.position);
            const bool owl = b.kind == BirdKind::Owl;
            const float turnMax = owl ? 2.6f : info.neck > 0.15f ? 1.4f : 1.7f;
            const bool alert = glm::length(toPlayer) < (info.size > 0.55f ? 60.0f : 40.0f) && !b.dead;
            b.lookTimer -= dt;
            if (alert) {
                b.headYawTarget = std::clamp(wrapAngle(yawOf(toPlayer) - b.yaw), -turnMax, turnMax);
            } else if (b.lookTimer <= 0.0f) {
                b.lookTimer = randRange(0.5f, 2.6f);
                b.headYawTarget = rand01() < 0.35f ? 0.0f : randRange(-1.0f, 1.0f) * turnMax * 0.65f;
            }
            b.headYaw = approach(b.headYaw, b.headYawTarget * (1.0f - b.peck), dt * (owl ? 4.0f : 9.0f)); // birds' heads snap round
            if (b.prey <= 0.0f)
                b.headPitch = approach(b.headPitch, alert ? -0.12f : 0.0f, dt * 3.0f);
            // Pecking, grazing, dabbling; a heron's patient wait and its stab.
            const bool heron = stabs(info);
            if (b.peckTime > 0.0f) {
                b.peckTime -= dt;
                if (b.peckTime <= 0.0f && heron) {
                    // The stab: into the water ahead of it. Fish close by scatter; often it comes up with one.
                    const glm::vec2 fwd2(std::sin(b.yaw), std::cos(b.yaw));
                    const glm::vec2 spot = flat(b.position) + fwd2 * (info.neck * 0.9f + info.beakLength);
                    if (waterDepth(world, spot) > 0.04f) {
                        m_fishes.splash(glm::vec3(spot.x, b.position.y - hipHeight(info), spot.y), 0.25f);
                        if (rand01() < 0.38f) {
                            b.prey = randRange(2.0f, 4.0f);
                            b.preyInFeet = false;
                            b.preySize = preyLength(info) * randRange(0.7f, 1.2f);
                        }
                    }
                }
                const float u = 1.0f - std::max(b.peckTime, 0.0f) / std::max(b.peckLength, 1e-3f);
                b.peck = grazes(info) ? std::min(1.0f, std::min(u, 1.0f - u) * 6.0f) : std::sin(u * kPi);
            } else {
                b.peck = approach(b.peck, 0.0f, dt * 6.0f);
                if (forages(info) && !alert && b.walkSpeed < 0.8f && !info.flightless) {
                    b.peckTimer -= dt;
                    if (b.peckTimer <= 0.0f) {
                        b.peckLength = heron ? 0.28f : grazes(info) ? randRange(1.5f, 4.5f) : randRange(0.25f, 0.45f);
                        b.peckTime = b.peckLength;
                        b.peckTimer = heron ? randRange(8.0f, 25.0f) : grazes(info) ? randRange(1.0f, 3.0f) : randRange(0.6f, 3.5f);
                    }
                } else if (info.flightless && !alert && b.walkSpeed < 0.8f && rand01() < dt * 0.3f) {
                    b.peckLength = randRange(0.4f, 0.8f);
                    b.peckTime = b.peckLength;
                }
            }
            // A fish in the bill: held crosswise, flipped, then swallowed head first (the head tips back).
            if (b.prey > 0.0f) {
                b.prey = std::max(0.0f, b.prey - dt);
                b.peckTimer = std::max(b.peckTimer, 2.0f);
                b.headPitch = approach(b.headPitch, b.prey < 0.9f ? -0.7f : -0.1f, dt * 4.0f);
            }
            // The walking head-bob: the head holds still in the air, then thrusts forward.
            if (traits.bobs && b.walkSpeed > 0.05f && b.walkSpeed < 2.0f) {
                const float u = fract(b.walk * 2.0f);
                b.bob = u < 0.8f ? 0.5f - u / 0.8f : -0.5f + (u - 0.8f) / 0.2f;
            } else {
                b.bob = approach(b.bob, 0.0f, dt * 3.0f);
            }
            // Now and then a wing-stretch: the wings opened and shaken out, then folded away.
            // REDLINE_BIRD_STRETCH=1 holds every landed bird in it (close-up screenshots).
            static const bool holdStretch = std::getenv("REDLINE_BIRD_STRETCH") != nullptr;
            if (holdStretch)
                b.stretch = 1.0f;
            else if (b.stretch <= 0.0f && !alert && b.peck < 0.05f && rand01() < dt * (b.swimming ? 0.02f : 0.008f))
                b.stretch = randRange(1.2f, 2.2f);
            if (b.stretch > 0.0f && !info.flightless) {
                b.stretch -= dt;
                b.fold = approach(b.fold, 0.0f, dt * 7.0f);
                b.flapRate = info.flapRate * 0.6f;
                b.flap += b.flapRate * dt;
                b.tailSpread = approach(b.tailSpread, 0.8f, dt * 4.0f);
            }
            // Waders resting on one leg once they've stood a while undisturbed.
            if (info.wader && !b.swimming)
                b.oneLeg = !alert && b.idle > 25.0f + float(b.id % 7u) * 3.0f && b.peck < 0.05f;
            continue;
        }
        b.display = approach(b.display, 0.0f, dt * 3.0f);
        b.underwater = 0.0f;
        b.swimming = false;
        if (b.prey > 0.0f) // carried off to eat somewhere quiet
            b.prey = std::max(0.0f, b.prey - dt);
        if (plunges(info) && !f.landing && b.prey <= 0.0f) {
            float surface = 0.0f;
            const glm::vec2 here = flat(b.position);
            if (b.dive == 0 && rand01() < dt * (info.kind == BirdKind::Osprey ? 0.05f : 0.08f) && watersAt(world, here, &surface) != 0 &&
                waterDepth(world, here) > 0.6f && b.position.y - surface < 45.0f && b.position.y - surface > 6.0f) {
                b.dive = 1; // a fish spotted: hover over it
                b.diveTime = 0.0f;
            }
            if (b.dive > 0) {
                b.diveTime += dt;
                watersAt(world, here, &surface);
                if (b.dive == 1) {
                    // Hovering: beating hard on the spot, tail fanned, head down.
                    b.velocity = glm::mix(b.velocity, glm::vec3(0.0f), std::min(1.0f, dt * 2.5f));
                    b.flapRate = info.flapRate * 1.6f;
                    b.flap += b.flapRate * dt;
                    b.fold = approach(b.fold, 0.0f, dt * 5.0f);
                    b.tailSpread = approach(b.tailSpread, 1.0f, dt * 3.0f);
                    b.pitch = approach(b.pitch, 0.7f, dt * 3.0f);
                    b.headPitch = approach(b.headPitch, 0.8f, dt * 3.0f);
                    if (b.diveTime > 1.8f) {
                        b.dive = 2;
                        b.diveTime = 0.0f;
                    }
                } else if (b.dive == 2) {
                    // The stoop: wings half closed, down at the water; an osprey throws its feet forward at the last.
                    b.velocity = glm::mix(b.velocity, glm::vec3(std::sin(b.yaw) * 2.0f, -15.0f, std::cos(b.yaw) * 2.0f), std::min(1.0f, dt * 3.0f));
                    b.flapRate = 0.0f;
                    b.flap = 0.3f;
                    b.fold = approach(b.fold, 0.6f, dt * 4.0f);
                    b.pitch = approach(b.pitch, -1.1f, dt * 4.0f);
                    const float above = b.position.y - surface;
                    b.flare = approach(b.flare, info.kind == BirdKind::Osprey && above < 4.0f ? 1.0f : 0.0f, dt * 6.0f);
                    if (above < 0.3f) {
                        b.dive = 3;
                        b.diveTime = 0.0f;
                        b.position.y = surface - info.size * 0.15f;
                        b.velocity = glm::vec3(0.0f);
                        m_fishes.splash(b.position, 1.0f);
                    }
                } else {
                    // In the water a moment, wings up, then labouring off it (with the fish, most times).
                    b.position.y = surface - info.size * 0.15f;
                    b.fold = approach(b.fold, 0.0f, dt * 6.0f);
                    b.pitch = approach(b.pitch, 0.3f, dt * 4.0f);
                    b.flapRate = info.flapRate * 0.6f;
                    b.flap += b.flapRate * dt;
                    if (b.diveTime > 1.1f) {
                        b.dive = 0;
                        b.flare = 0.0f;
                        if (rand01() < (info.kind == BirdKind::Osprey ? 0.6f : 0.5f)) {
                            b.prey = info.kind == BirdKind::Osprey ? 40.0f : 6.0f;
                            b.preyInFeet = info.kind == BirdKind::Osprey;
                            b.preySize = preyLength(info) * randRange(0.75f, 1.25f);
                        }
                        b.burst = 1.0f;
                        b.velocity = glm::vec3(std::sin(b.yaw) * 3.0f, 5.0f, std::cos(b.yaw) * 3.0f);
                        b.position.y = surface + 0.3f;
                    }
                }
                if (b.dive != 3)
                    b.position += b.velocity * dt;
                continue;
            }
        }
        const float cruise = info.cruise;
        glm::vec3 to = f.target - b.position;
        if (info.soars) // circling on a thermal
            to += glm::vec3(std::cos(m_time * 0.25f + float(b.id)) * 40.0f, 0.0f, std::sin(m_time * 0.25f + float(b.id)) * 40.0f);
        glm::vec3 desired = glm::length(to) > 0.1f ? glm::normalize(to) * cruise : glm::vec3(0.0f);
        if (f.landing && glm::length(flat(to)) < 25.0f)
            desired = to * 0.8f; // drop in
        glm::vec3 sep(0.0f), coh(0.0f);
        int n = 0;
        for (const Bird& o : m_birds) {
            if (&o == &b || o.flock != b.flock || o.dead)
                continue;
            const glm::vec3 d = b.position - o.position;
            const float l = glm::length(d);
            if (l < 3.0f && l > 0.01f)
                sep += d / (l * l) * 4.0f;
            coh += o.position;
            ++n;
        }
        if (n > 0)
            desired += (coh / float(n) - b.position) * 0.15f;
        desired += sep;
        b.velocity += (desired - b.velocity) * std::min(1.0f, 1.2f * dt);
        b.position += b.velocity * dt;
        float ground = world.groundHeight(flat(b.position));
        float surface = 0.0f;
        const bool overWater = swims(info) && watersAt(world, flat(b.position), &surface) != 0 && surface > ground;
        const float floorY = overWater ? surface : ground + hipHeight(info);
        if (overWater)
            ground = surface;
        if (f.landing && b.position.y < floorY + 0.4f && glm::length(flat(to)) < 30.0f) {
            b.landed = true;
            b.swimming = overWater;
            b.velocity = glm::vec3(0.0f);
            b.walkSpeed = 0.0f;
            b.position.y = floorY;
            b.idle = 0.0f;
        }
        if (!b.landed && b.position.y < ground + 2.0f && !f.landing)
            b.velocity.y += 6.0f * dt;
        const glm::vec2 hv = flat(b.velocity);
        if (glm::length(hv) > 0.5f) {
            const float ny = yawOf(hv);
            b.bank = std::clamp(wrapAngle(ny - b.yaw) / std::max(dt, 1e-3f) * 0.15f, -0.7f, 0.7f);
            b.yaw = ny;
        }
        // Flap climbing, glide when cruising level (soaring birds barely flap).
        const float climb = b.velocity.y;
        b.flapRate = info.soars ? (climb > 0.5f ? info.flapRate : 0.0f)
                                : (climb > -0.5f || std::fmod(m_time + float(b.id), 4.0f) < 2.8f ? info.flapRate : 0.0f);
        // Up close (W9): the wings open, the flare to land, the take-off burst, the tail
        // fanned in turns and to brake, the head held level into the turn.
        b.fold = approach(b.fold, 0.0f, dt * 5.0f);
        b.burst = approach(b.burst, 0.0f, dt * 0.9f);
        b.peck = approach(b.peck, 0.0f, dt * 6.0f);
        b.bob = 0.0f;
        b.oneLeg = false;
        const float toGo = glm::length(flat(to));
        const bool flaring = f.landing && !b.landed && toGo < 6.0f + info.size * 10.0f && b.position.y < floorY + 6.0f;
        b.flare = approach(b.flare, flaring ? 1.0f : 0.0f, dt * 2.5f);
        b.pitch = approach(b.pitch, b.flare * 0.85f + std::clamp(b.velocity.y * 0.04f, -0.3f, 0.35f), dt * 3.0f);
        const float gliding = info.soars && b.flapRate <= 0.0f ? 0.45f : 0.0f;
        b.tailSpread = approach(b.tailSpread, std::max({b.flare, std::abs(b.bank) * 0.9f, gliding}), dt * 3.0f);
        b.tailPitch = approach(b.tailPitch, -0.25f * b.flare, dt * 3.0f);
        b.headYaw = approach(b.headYaw, -b.bank * 0.4f, dt * 4.0f);
        b.headPitch = approach(b.headPitch, info.soars || b.kind == BirdKind::Owl ? 0.35f : 0.0f, dt * 2.0f); // hunters watch the ground
        if (b.flare > 0.3f || b.burst > 0.2f)
            b.flapRate = info.flapRate * (1.0f + 0.5f * std::max(b.flare, b.burst));
        if (b.flapRate > 0.0f)
            b.flap += b.flapRate * dt;
        else
            b.flap = 0.3f;
    }
    // Flocks that drifted far away go; the dead lie a while.
    for (size_t i = 0; i < m_birds.size();) {
        const Bird& b = m_birds[i];
        if (glm::distance(flat(b.position), pp) > 700.0f || (b.dead && b.deadTime > 300.0f) || !wildHere) {
            m_birds.erase(m_birds.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    // Drop flocks with no birds left (renumbering the rest).
    for (int fi = int(m_flocks.size()) - 1; fi >= 0; --fi) {
        bool any = false;
        for (const Bird& b : m_birds)
            any = any || (b.flock == fi && !b.dead);
        if (!any) {
            m_flocks.erase(m_flocks.begin() + fi);
            for (Bird& b : m_birds)
                if (b.flock > fi)
                    --b.flock;
                else if (b.flock == fi)
                    b.flock = 0; // a dead bird of a gone flock: any index will do
        }
    }
    if (m_flocks.empty())
        for (Bird& b : m_birds)
            b.flock = 0;
}

// ---------------------------------------------------------------------------
// Snakes

uint32_t WildlifeSystem::spawnSnake(const World& world, SnakeKind kind, const glm::vec2& at, float yaw)
{
    const SnakeInfo& info = snakeInfo(kind);
    Snake s;
    s.id = m_nextId++;
    s.kind = kind;
    s.scale = randRange(0.8f, 1.1f);
    s.yaw = yaw;
    s.health = 8.0f + info.length * 6.0f;
    s.goal = at;
    s.state = rand01() < 0.4f ? SnakeState::Bask : SnakeState::Slither;
    const float segLen = info.length * s.scale / float(kSnakePoints - 1);
    const glm::vec2 back = -heading(yaw);
    for (int i = 0; i < kSnakePoints; ++i) {
        const glm::vec2 p = at + back * (segLen * float(i)) + glm::vec2(back.y, -back.x) * (std::sin(float(i) * 0.7f) * segLen * 0.8f);
        s.points[size_t(i)] = {p.x, world.groundHeight(p) + info.girth * s.scale, p.y};
    }
    s.previous = s.points;
    m_snakes.push_back(s);
    return s.id;
}

Snake* WildlifeSystem::findSnake(uint32_t id)
{
    id &= ~kSnakeBit;
    for (Snake& s : m_snakes)
        if (s.id == id)
            return &s;
    return nullptr;
}

void WildlifeSystem::removeSnake(uint32_t id)
{
    id &= ~kSnakeBit;
    m_snakes.erase(std::remove_if(m_snakes.begin(), m_snakes.end(), [id](const Snake& s) { return s.id == id; }), m_snakes.end());
}

bool WildlifeSystem::hurtSnake(uint32_t id, float damage)
{
    Snake* s = findSnake(id);
    if (!s || s->state == SnakeState::Dead)
        return false;
    s->health -= damage;
    if (s->health > 0.0f) {
        s->state = SnakeState::Flee;
        s->stateTime = 0.0f;
        return false;
    }
    s->state = SnakeState::Dead;
    s->deadTime = 0.0f;
    AnimalDeath d;
    d.animal = s->id | kSnakeBit;
    d.byPlayer = true;
    d.where = s->points[0];
    m_deaths.push_back(d);
    return true;
}

void WildlifeSystem::stepSnakes(const World& world, const WildlifeInputs& in, float dt)
{
    const glm::vec2 pp = flat(in.player);
    const bool wildHere = world.density(pp) < 0.08f;
    // A few snakes in the grass close around the player: easy to miss, easy to step on.
    m_snakeTimer -= dt;
    int alive = 0;
    for (const Snake& s : m_snakes)
        alive += s.state != SnakeState::Dead ? 1 : 0;
    if (wildHere && m_snakeTimer <= 0.0f && alive < maxSnakes && autoSpawn) {
        m_snakeTimer = 2.0f;
        const float ang = randRange(0.0f, 2.0f * kPi);
        const glm::vec2 c = pp + glm::vec2(std::cos(ang), std::sin(ang)) * randRange(25.0f, 90.0f);
        if (walkable(world, c) && world.groundHeight(c) < 420.0f) {
            const float forest = wild::forestCover(world, c);
            const float m = world.island().mountainAmount(c);
            const bool wet = nearWater(world, c);
            const float remote = std::pow(remoteness(world, c), 1.5f);
            float weights[kSnakeKindCount], total = 0.0f;
            for (int k = 0; k < kSnakeKindCount; ++k) {
                const SnakeInfo& si = snakeInfo(SnakeKind(k));
                float w = si.forest * forest + si.open * (1.0f - forest) + si.mountains * m + (wet ? si.wet * 1.5f : 0.0f);
                if (!wet && si.wet >= 1.0f)
                    w *= 0.1f;
                if (si.exotic)
                    w *= remote;
                weights[k] = std::max(0.0f, w) * si.weight;
                total += weights[k];
            }
            float pick = randRange(0.0f, total);
            int chosen = 0;
            for (int k = 0; k < kSnakeKindCount; ++k) {
                pick -= weights[k];
                if (pick <= 0.0f) {
                    chosen = k;
                    break;
                }
            }
            if (total > 0.01f)
                spawnSnake(world, SnakeKind(chosen), c, randRange(-kPi, kPi));
        }
    }
    const bool gunshot = in.noise && in.noise->heardShot(in.player, 0.5f) != nullptr;
    for (Snake& s : m_snakes) {
        const SnakeInfo& info = snakeInfo(s.kind);
        s.previous = s.points;
        s.stateTime += dt;
        s.strikeCooldown -= dt;
        const float len = info.length * s.scale;
        const float segLen = len / float(kSnakePoints - 1);
        const float girth = info.girth * s.scale;
        if (s.state == SnakeState::Dead) {
            s.deadTime += dt;
            continue;
        }
        const glm::vec2 head = flat(s.points[0]);
        const glm::vec2 toPlayer = pp - head;
        const float dPlayer = glm::length(toPlayer);
        const bool onFoot = !in.playerInCar;
        // A snake feels you coming through the ground long before it sees you.
        const float warn = (info.rattle || info.hood ? 6.0f : 3.0f) + len * 0.6f;
        switch (s.state) {
        case SnakeState::Slither:
        case SnakeState::Bask:
            if (onFoot && dPlayer < warn && !in.playerDown) {
                s.state = info.venomous || info.constrictor || info.hood ? SnakeState::Coil : SnakeState::Flee;
                s.stateTime = 0.0f;
            } else if (gunshot && dPlayer < 40.0f) {
                s.state = SnakeState::Flee;
                s.stateTime = 0.0f;
            } else if (s.state == SnakeState::Bask && s.stateTime > randRange(20.0f, 60.0f)) {
                s.state = SnakeState::Slither;
                s.stateTime = 0.0f;
            } else if (s.state == SnakeState::Slither && (glm::distance(head, s.goal) < 1.0f || s.stateTime > 30.0f)) {
                if (rand01() < 0.4f) {
                    s.state = SnakeState::Bask;
                } else {
                    for (int t = 0; t < 5; ++t) {
                        const glm::vec2 g = head + glm::vec2(randRange(-15.0f, 15.0f), randRange(-15.0f, 15.0f));
                        if (walkable(world, g)) {
                            s.goal = g;
                            break;
                        }
                    }
                }
                s.stateTime = 0.0f;
            }
            break;
        case SnakeState::Coil:
            // Rattling or hooded, head up, facing you. Keep coming and it strikes.
            if (!onFoot || dPlayer > warn * 1.6f || s.stateTime > 25.0f) {
                s.state = SnakeState::Flee;
                s.stateTime = 0.0f;
            } else if (dPlayer < len * 0.55f + 0.5f && s.strikeCooldown <= 0.0f && !in.playerDown) {
                s.state = SnakeState::Strike;
                s.stateTime = 0.0f;
            }
            break;
        case SnakeState::Strike:
            if (s.stateTime > 0.12f && s.strikeCooldown <= 0.0f) {
                s.strikeCooldown = 1.6f;
                if (dPlayer < len * 0.6f + 0.8f && onFoot) {
                    AnimalAttack hit;
                    hit.animal = s.id | kSnakeBit;
                    hit.name = info.name;
                    hit.damage = info.bite;
                    hit.from = s.points[0];
                    hit.knockDown = info.constrictor; // a python's coils take you off your feet
                    hit.push = glm::vec3(toPlayer.x, 0.0f, toPlayer.y) / std::max(dPlayer, 0.1f) * 2.0f;
                    m_attacks.push_back(hit);
                    if (info.venom > 0.0f) {
                        m_venom += info.venom;
                        m_venomFrom = info.name;
                    }
                }
            }
            if (s.stateTime > 0.5f) {
                s.state = SnakeState::Coil;
                s.stateTime = 0.0f;
            }
            break;
        case SnakeState::Flee:
            if (s.stateTime > 8.0f || dPlayer > 30.0f) {
                s.state = SnakeState::Slither;
                s.stateTime = 0.0f;
                s.goal = head;
            }
            break;
        case SnakeState::Dead: break;
        }

        // The head steers; the body follows the path it took, wiggling side to side.
        float speed = 0.0f;
        glm::vec2 want = heading(s.yaw);
        if (s.state == SnakeState::Slither) {
            const glm::vec2 to = s.goal - head;
            if (glm::length(to) > 0.2f)
                want = glm::normalize(to);
            speed = info.speed * 0.6f;
        } else if (s.state == SnakeState::Flee) {
            if (dPlayer > 0.1f)
                want = -toPlayer / dPlayer;
            speed = info.speed * 1.3f;
        } else if (s.state == SnakeState::Coil || s.state == SnakeState::Strike) {
            if (dPlayer > 0.1f)
                want = toPlayer / dPlayer;
        }
        const float desired = yawOf(want);
        const float turn = std::clamp(wrapAngle(desired - s.yaw), -2.5f * dt, 2.5f * dt);
        s.yaw = wrapAngle(s.yaw + turn);
        s.rattle = approach(s.rattle, s.state == SnakeState::Coil || s.state == SnakeState::Strike ? 1.0f : 0.0f, dt * 3.0f);
        if (speed > 0.0f) {
            s.wiggle += speed * dt / std::max(0.15f, len * 0.35f);
            const glm::vec2 fwd = heading(s.yaw + std::sin(s.wiggle * 2.0f * kPi) * 0.6f);
            glm::vec2 next = head + fwd * speed * dt;
            if (!walkable(world, next) && !nearWater(world, next)) {
                s.yaw = wrapAngle(s.yaw + 1.2f);
                next = head;
            }
            s.points[0] = {next.x, world.groundHeight(next) + girth, next.y};
            for (int i = 1; i < kSnakePoints; ++i) { // follow the leader
                glm::vec3& p = s.points[size_t(i)];
                const glm::vec3& q = s.points[size_t(i - 1)];
                glm::vec3 d = p - q;
                d.y = 0.0f;
                const float l = glm::length(d);
                if (l > segLen && l > 1e-4f)
                    p = q + d / l * segLen;
                p.y = world.groundHeight(flat(p)) + girth;
            }
        } else if (s.state == SnakeState::Coil || s.state == SnakeState::Strike) {
            // Pull the body into a coil round the middle, the front third raised in an S, head toward you.
            const glm::vec3 centre = s.points[size_t(kSnakePoints / 2)];
            const glm::vec2 face = heading(s.yaw);
            const float coilR = std::max(0.08f, len * 0.07f);
            const int raised = kSnakePoints / 4;
            for (int i = 0; i < kSnakePoints; ++i) {
                glm::vec3 target;
                if (i <= raised) {
                    const float t = float(i) / float(raised); // 0 head .. 1 base of the neck
                    float lift = info.hood ? len * 0.32f * (1.0f - t) : len * 0.12f * (1.0f - t * t);
                    glm::vec2 xz = flat(centre) + face * (coilR + segLen * float(raised - i) * 0.5f);
                    if (s.state == SnakeState::Strike) { // the lunge
                        const float k = std::sin(std::min(s.stateTime / 0.25f, 1.0f) * kPi);
                        xz += face * (len * 0.45f * k * (1.0f - t));
                        lift *= 1.0f - 0.6f * k;
                    }
                    target = {xz.x, world.groundHeight(xz) + girth + lift, xz.y};
                } else {
                    const float t = float(i - raised) / float(kSnakePoints - 1 - raised);
                    const float a = s.yaw + kPi + t * 4.0f * kPi;
                    const float r = coilR * (1.0f + 1.4f * t);
                    const glm::vec2 xz = flat(centre) + glm::vec2(std::sin(a), std::cos(a)) * r;
                    target = {xz.x, world.groundHeight(xz) + girth * (1.0f + 0.6f * float(i % 2)), xz.y};
                }
                glm::vec3& p = s.points[size_t(i)];
                p = glm::mix(p, target, std::min(1.0f, dt * (s.state == SnakeState::Strike && i <= raised ? 25.0f : 5.0f)));
            }
        }
    }
    // Venom: a little damage every second until it has worked through.
    if (m_venom > 0.0f) {
        m_venomTick -= dt;
        if (m_venomTick <= 0.0f) {
            m_venomTick = 1.0f;
            const float d = std::min(m_venom, 2.0f);
            m_venom -= d;
            AnimalAttack hit;
            hit.damage = d;
            hit.name = m_venomFrom ? m_venomFrom : "Venom";
            hit.venom = true;
            hit.from = in.player;
            m_attacks.push_back(hit);
        }
    }
    // Tidy up.
    m_snakes.erase(std::remove_if(m_snakes.begin(), m_snakes.end(),
                                  [&](const Snake& s) {
                                      return glm::distance(flat(s.points[0]), pp) > 220.0f ||
                                             (s.state == SnakeState::Dead && s.deadTime > 300.0f);
                                  }),
                   m_snakes.end());
}

void WildlifeSystem::removeBird(uint32_t id)
{
    m_birds.erase(std::remove_if(m_birds.begin(), m_birds.end(), [id](const Bird& b) { return b.id == id; }), m_birds.end());
}

float WildlifeSystem::carcassKg(const Animal& a) const
{
    return build(a.build).skeleton.mass() * (1.0f - a.eaten) * (a.dressed ? kDressedShare : 1.0f);
}

} // namespace sandbox::wildlife
