#include "WorldAudio.h"

#include "acoustics/SceneAcoustics.h"

#include "Pedestrians.h"
#include "Player.h"
#include "Simulation.h"
#include "Weather.h"
#include "World.h"
#include "weather/CloudSky.h"
#include "weather/WeatherSystem.h"
#include "places/PlaceSystem.h"
#include "services/Services.h"
#include "wildlife/Wildlife.h"

#include <redline/Audio.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace sandbox {

using redline::audio::ClipPtr;
using redline::audio::LoopVoice;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

namespace {

constexpr float kPi = 3.14159265358979f;

uint32_t hashStep(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float unit(uint32_t& s) { return float(hashStep(s) >> 8) * (1.0f / 16777216.0f); }

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// 1 at night, 0 by day, easing over dawn (5-7) and dusk (19-21).
float nightAmount(float hour)
{
    const float h = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    if (h < 12.0f)
        return 1.0f - smooth(5.0f, 7.0f, h);
    return smooth(19.0f, 21.0f, h);
}

bool insidePlace(const World& world, const glm::vec3& p)
{
    for (const PlaceSite& s : world.placeSites())
        if (s.valid() && p.x > s.x0 && p.x < s.x1 && p.z > s.z0 && p.z < s.z1 && p.y < 12.0f)
            return true;
    return false;
}

// The wider roster: when each calls. Angry-only animals (big cats, grizzlies)
// keep quiet until you push them; the rest call every so often, some mostly at night.
struct CallRule {
    const char* name;
    float reach;          // metres
    float gapMin, gapMax; // seconds between calls
    float night;          // 0 any hour .. 1 only at night (-1: only by day)
    bool angryOnly;
};
const CallRule* rosterRule(wildlife::SpeciesId s)
{
    using wildlife::SpeciesId;
    static const CallRule grizzly{"animals/grizzly", 150.0f, 5.0f, 9.0f, 0.0f, true};
    static const CallRule bison{"animals/bison", 300.0f, 20.0f, 50.0f, 0.0f, false};
    static const CallRule bobcat{"animals/bobcat", 120.0f, 4.0f, 8.0f, 0.0f, true};
    static const CallRule lynx{"animals/lynx", 120.0f, 4.0f, 8.0f, 0.0f, true};
    static const CallRule raccoon{"animals/raccoon", 60.0f, 20.0f, 60.0f, 0.8f, false};
    static const CallRule squirrel{"animals/squirrel", 80.0f, 15.0f, 40.0f, -1.0f, false};
    static const CallRule horse{"animals/horse", 400.0f, 30.0f, 80.0f, 0.0f, false};
    static const CallRule burro{"animals/burro", 600.0f, 40.0f, 100.0f, 0.0f, false};
    static const CallRule gator{"animals/alligator", 400.0f, 50.0f, 120.0f, 0.0f, false};
    static const CallRule tiger{"animals/tiger", 1200.0f, 40.0f, 90.0f, 0.5f, false};
    static const CallRule lion{"animals/lion", 2000.0f, 40.0f, 90.0f, 0.7f, false};
    static const CallRule hippo{"animals/hippo", 400.0f, 30.0f, 70.0f, 0.0f, false};
    static const CallRule camel{"animals/camel", 200.0f, 40.0f, 90.0f, 0.0f, false};
    static const CallRule elephant{"animals/elephant", 1000.0f, 60.0f, 150.0f, 0.0f, false};
    static const CallRule guanaco{"animals/guanaco", 400.0f, 40.0f, 90.0f, 0.0f, false};
    static const CallRule buffalo{"animals/water_buffalo", 150.0f, 30.0f, 70.0f, 0.0f, false};
    static const CallRule zebra{"animals/zebra", 400.0f, 30.0f, 80.0f, 0.0f, false};
    // Audio A3: a groundhog's alarm whistle (by day), a porcupine puffing and rattling
    // its quills when pushed, white rhinos snorting and squealing when they square up.
    static const CallRule groundhog{"animals/groundhog", 150.0f, 25.0f, 70.0f, -1.0f, false};
    static const CallRule porcupine{"animals/porcupine", 35.0f, 3.0f, 7.0f, 0.0f, true};
    static const CallRule rhino{"animals/rhino", 300.0f, 6.0f, 14.0f, 0.0f, true};
    switch (s) {
    case SpeciesId::Grizzly: return &grizzly;
    case SpeciesId::Bison: return &bison;
    case SpeciesId::Bobcat: return &bobcat;
    case SpeciesId::Lynx: return &lynx;
    case SpeciesId::Raccoon: return &raccoon;
    case SpeciesId::Squirrel: return &squirrel;
    case SpeciesId::WildHorse: return &horse;
    case SpeciesId::Burro: return &burro;
    case SpeciesId::Alligator:
    case SpeciesId::Crocodile: return &gator;
    case SpeciesId::Tiger: return &tiger;
    case SpeciesId::Lion: return &lion;
    case SpeciesId::Hippo: return &hippo;
    case SpeciesId::Camel: return &camel;
    case SpeciesId::Elephant: return &elephant;
    case SpeciesId::Llama: return &guanaco;
    case SpeciesId::WaterBuffalo: return &buffalo;
    case SpeciesId::Zebra: return &zebra;
    case SpeciesId::Groundhog: return &groundhog;
    case SpeciesId::Porcupine: return &porcupine;
    case SpeciesId::Rhino: return &rhino;
    default: return nullptr;
    }
}

// Which species' calls, from assets/sounds/animals/.
const char* callName(wildlife::SpeciesId s)
{
    using wildlife::SpeciesId;
    if (const CallRule* r = rosterRule(s))
        return r->name;
    switch (s) {
    case SpeciesId::Elk: return "animals/elk_bugle";
    case SpeciesId::Wolf: return "animals/wolf_howl";
    case SpeciesId::Coyote: return "animals/coyote";
    case SpeciesId::BlackBear: return "animals/bear_growl";
    case SpeciesId::RedFox: return "animals/fox_scream";
    case SpeciesId::Boar: return "animals/boar_grunt";
    default: return nullptr; // deer, rabbits and the quiet ones (no clean real recording yet)
    }
}

// Birds' calls, from assets/sounds/birds/ (nullptr: a quiet bird, or no recording yet).
const char* birdCallName(wildlife::BirdKind k)
{
    using wildlife::BirdKind;
    switch (k) {
    case BirdKind::Crow: return "birds/crow";
    case BirdKind::Goose: return "birds/goose";
    case BirdKind::Hawk: return "birds/hawk";
    case BirdKind::BaldEagle: return "birds/eagle";
    case BirdKind::Mallard: return "birds/mallard";
    case BirdKind::Crane: return "birds/crane";
    case BirdKind::Turkey: return "birds/turkey";
    case BirdKind::Pheasant: return "birds/pheasant";
    case BirdKind::Owl: return "birds/owl";
    case BirdKind::Gull: return "birds/gull";
    case BirdKind::Parakeet: return "birds/parakeet";
    case BirdKind::Cardinal: return "birds/cardinal";
    case BirdKind::Macaw: return "birds/macaw";
    case BirdKind::Flamingo: return "birds/flamingo";
    case BirdKind::Peafowl: return "birds/peafowl";
    case BirdKind::Heron: return "birds/heron";     // a harsh croak, mostly at dusk and night
    case BirdKind::Ostrich: return "birds/ostrich"; // a snort, a low boom
    default: return nullptr; // vultures, pelicans and condors are near silent in life
    }
}

// How far each call carries (metres): a howl crosses a valley, a grunt doesn't.
float callReach(wildlife::SpeciesId s)
{
    using wildlife::SpeciesId;
    switch (s) {
    case SpeciesId::Wolf: return 1200.0f;
    case SpeciesId::Elk: return 900.0f;
    case SpeciesId::Coyote: return 700.0f;
    case SpeciesId::RedFox: return 350.0f;
    case SpeciesId::BlackBear: return 120.0f;
    case SpeciesId::Whitetail: return 140.0f;
    case SpeciesId::Boar: return 90.0f;
    default: return rosterRule(s) ? rosterRule(s)->reach : 0.0f;
    }
}

} // namespace

const char* animalCallRecording(int species) { return callName(wildlife::SpeciesId(species)); }
const char* birdCallRecording(int kind) { return birdCallName(wildlife::BirdKind(kind)); }

const char* stepSurfaceName(StepSurface s)
{
    switch (s) {
    case StepSurface::Concrete: return "concrete";
    case StepSurface::Wood: return "wood";
    case StepSurface::Gravel: return "gravel";
    case StepSurface::Grass: return "grass";
    case StepSurface::Sand: return "sand";
    case StepSurface::Snow: return "snow";
    case StepSurface::Mud: return "mud";
    case StepSurface::Leaves: return "leaves";
    default: return "concrete";
    }
}

namespace {
StepSurface groundSurfaceAt(const World& world, const glm::vec3& feet);
} // namespace

StepSurface stepSurfaceAt(const World& world, const glm::vec3& feet, bool indoors)
{
    if (indoors)
        return StepSurface::Wood;
    const StepSurface ground = groundSurfaceAt(world, feet);
    // Snow lying (winter S8): a centimetre and a half crunches underfoot on
    // open ground; pavements and roads get shovelled, plowed and trodden, so
    // they only crunch once it has built up or packed down on them.
    if (const weather::WeatherSystem* w = activeWeather()) {
        const weather::GroundWater& g = w->groundAt(feet);
        const bool paved = ground == StepSurface::Concrete;
        if ((!paved && g.snowDepth > 0.015f) || (paved && (g.roadSnow > 2.0f || g.snowDepth > 0.08f)))
            return StepSurface::Snow;
        // Mud season (spring S9): lawns, verges, fields and trails go soft and
        // sucking (not sand, not the mountains' scree; hard-frozen ruts don't squelch).
        if ((ground == StepSurface::Grass || (ground == StepSurface::Gravel && world.island().mountainAmount({feet.x, feet.z}) < 0.4f)) &&
            g.mud > 0.35f && w->at(feet).temperature > -1.5f)
            return StepSurface::Mud;
        // Autumn S11: a carpet of dry fallen leaves crunches and rustles (on
        // lawns and in the woods from a light cover, on pavements once thick);
        // wet, they just go soft and quiet.
        if (g.wet < 0.4f && w->at(feet).rainRate < 0.2f &&
            ((ground == StepSurface::Grass || ground == StepSurface::Gravel) ? g.leaves > 0.3f : (paved && g.leaves > 0.7f)))
            return StepSurface::Leaves;
    }
    return ground;
}

namespace {
StepSurface groundSurfaceAt(const World& world, const glm::vec3& feet)
{
    const glm::vec2 p(feet.x, feet.z);
    const int bx = world.blockX(p.x), bz = world.blockZ(p.y);
    const glm::vec2 lo = world.blockMin(bx, bz);
    const float size = world.settings().blockSize;
    const bool inRoad = p.x < lo.x || p.y < lo.y || p.x > lo.x + size || p.y > lo.y + size;
    if (inRoad) {
        // The strip we're on: along X (low-Z side) or along Z (low-X side).
        const bool alongX = p.y < lo.y;
        const bool alongZ = p.x < lo.x;
        const bool road = (alongX && world.roadAlongX(bx, bz)) || (alongZ && world.roadAlongZ(bx, bz)) ||
                          (alongX && alongZ && world.intersection(bx, bz));
        if (road)
            return StepSurface::Concrete;
    }
    const Island& island = world.island();
    if (island.shoreDistance(p) < 30.0f && island.heightAt(p) < 3.0f)
        return StepSurface::Sand;
    switch (world.blockKind(bx, bz)) {
    case BlockKind::Urban:
    case BlockKind::Landmark: return StepSurface::Concrete;
    case BlockKind::Park: return StepSurface::Grass;
    case BlockKind::Shore: return StepSurface::Grass;
    case BlockKind::River: return StepSurface::Gravel;
    case BlockKind::Water: return StepSurface::Sand;
    case BlockKind::Rural:
    default: return island.mountainAmount(p) > 0.4f ? StepSurface::Gravel : StepSurface::Grass;
    }
}
} // namespace

const char* ambienceName(AmbienceBed b)
{
    switch (b) {
    case AmbienceBed::CityDay: return "amb/city_day";
    case AmbienceBed::CityNight: return "amb/city_night";
    case AmbienceBed::Park: return "amb/park";
    case AmbienceBed::IceRun: return "amb/ice_run";
    case AmbienceBed::MeltDrip: return "amb/melt_drip";
    case AmbienceBed::Woods: return "amb/woods";
    case AmbienceBed::Night: return "amb/night";
    case AmbienceBed::Wind: return "amb/wind";
    case AmbienceBed::Lake: return "amb/lake";
    case AmbienceBed::Stream: return "amb/stream";
    case AmbienceBed::River: return "amb/river";
    case AmbienceBed::LakeIce: return "amb/lake_ice";
    case AmbienceBed::Cicadas: return "amb/cicadas";
    case AmbienceBed::AcUnits: return "amb/ac_units";
    case AmbienceBed::SummerNight: return "amb/summer_night";
    default: return "";
    }
}

const char* gunTailAt(const World& world, const glm::vec3& at)
{
    for (const PlaceSite& s : world.placeSites())
        if (s.valid() && at.x > s.x0 && at.x < s.x1 && at.z > s.z0 && at.z < s.z1 && at.y < 12.0f) {
            const float area = (s.x1 - s.x0) * (s.z1 - s.z0);
            return area > 900.0f ? "guns/tail_stairwell" : "guns/tail_room"; // big halls ring long
        }
    const glm::vec2 p(at.x, at.z);
    if (world.density(p) < 0.15f)
        return nullptr;
    const int bx = world.blockX(p.x), bz = world.blockZ(p.y);
    const BlockKind kind = world.blockKind(bx, bz);
    if (kind != BlockKind::Urban && kind != BlockKind::Landmark)
        return nullptr; // parks and the lakefront: open
    // Deep inside a block, between the buildings: an alley. On the street or
    // its pavement: the street's walls.
    const glm::vec2 lo = world.blockMin(bx, bz);
    const float size = world.settings().blockSize;
    const float inside = std::min(std::min(p.x - lo.x, lo.x + size - p.x), std::min(p.y - lo.y, lo.y + size - p.y));
    return inside > 7.0f ? "guns/tail_alley" : "guns/tail_street";
}

float streamDistance(const Island& island, const glm::vec2& p)
{
    float best = 1e9f;
    for (const Island::Stream& s : island.streams()) {
        if (p.x < s.min.x - 60.0f || p.x > s.max.x + 60.0f || p.y < s.min.y - 60.0f || p.y > s.max.y + 60.0f)
            continue;
        for (size_t i = 1; i < s.points.size(); ++i) {
            const glm::vec2 a = s.points[i - 1], ab = s.points[i] - a;
            const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-4f), 0.0f, 1.0f);
            best = std::min(best, glm::length(p - (a + ab * t)) - s.halfWidth);
        }
    }
    return std::max(best, 0.0f);
}

SeasonSounds seasonSoundsFor(float day, float airC, float hour, float rainMmh)
{
    SeasonSounds s;
    const float night = nightAmount(hour);
    const float dry = 1.0f - smooth(0.2f, 2.0f, rainMmh);
    // Field crickets sing from late May until the first hard frost (late
    // October), and fall silent below ~12 C (they chirp slower as it cools).
    s.insects = smooth(140.0f, 165.0f, day) * (1.0f - smooth(285.0f, 310.0f, day)) * smooth(10.0f, 16.0f, airC) * dry;
    // True katydids: late July into September, warm nights.
    s.katydids = smooth(195.0f, 212.0f, day) * (1.0f - smooth(255.0f, 280.0f, day)) * smooth(15.0f, 20.0f, airC) * dry * night;
    // Dog-day cicadas: early July to mid September, loudest in the hottest,
    // sunniest part of the day (they need ~25 C to sing in earnest).
    s.cicadas = smooth(178.0f, 195.0f, day) * (1.0f - smooth(248.0f, 268.0f, day)) * smooth(22.0f, 29.0f, airC) * dry * (1.0f - night);
    // Window units: on from the mid-20s, flat out past ~32 C, day and night.
    s.ac = smooth(25.0f, 32.0f, airC);
    return s;
}

AmbienceMix ambienceAt(const World& world, const glm::vec3& listener, float hour, bool indoors, bool inCar, float lakeIce, ThawSounds thaw,
                       SeasonSounds season)
{
    AmbienceMix m;
    const glm::vec2 p(listener.x, listener.z);
    const float night = nightAmount(hour);
    const float day = 1.0f - night;
    const float urban = smooth(0.12f, 0.45f, world.density(p));
    const float rural = 1.0f - urban;
    const BlockKind kind = world.blockKind(world.blockX(p.x), world.blockZ(p.y));
    const float park = (kind == BlockKind::Park || kind == BlockKind::Shore) ? 1.0f : 0.0f;
    const Island& island = world.island();
    const float mountain = smooth(0.15f, 0.6f, island.mountainAmount(p));
    const float shore = island.inLake(p) ? 1.0f : smooth(160.0f, 15.0f, std::abs(island.shoreDistance(p)));
    // Height above the street: up on a roof or a mountain the street noise falls away.
    const float high = smooth(25.0f, 120.0f, listener.y - world.groundHeight(p));

    auto& g = m.gain;
    const float city = urban * (1.0f - 0.45f * park) * (1.0f - 0.6f * high);
    g[size_t(AmbienceBed::CityDay)] = city * day;
    g[size_t(AmbienceBed::CityNight)] = city * night;
    g[size_t(AmbienceBed::Park)] = day * std::max(park * 0.9f, rural * (1.0f - mountain) * 0.25f);
    g[size_t(AmbienceBed::Woods)] = day * rural * (1.0f - 0.5f * mountain) * (1.0f - 0.5f * shore);
    g[size_t(AmbienceBed::Night)] = night * std::clamp(rural + park * 0.6f + urban * 0.12f, 0.0f, 1.0f) * (1.0f - 0.6f * mountain) *
                                    std::clamp(season.insects, 0.0f, 1.0f);
    // Summer S10: where there are trees and yards, not in the towers' canyons.
    const float leafy = std::clamp(rural * (1.0f - 0.5f * mountain) + park + urban * (1.0f - smooth(0.55f, 0.85f, world.density(p))) * 0.8f, 0.0f, 1.0f);
    g[size_t(AmbienceBed::Cicadas)] = season.cicadas * leafy * (1.0f - 0.7f * high);
    g[size_t(AmbienceBed::SummerNight)] = season.katydids * std::clamp(rural + park * 0.7f + urban * 0.2f, 0.0f, 1.0f) * (1.0f - 0.6f * mountain);
    // Window and wall units hang off the two-flats and mid-rises; downtown's
    // big plant is on the roofs (heard as the city's own hum already).
    const float homes = urban * (1.0f - smooth(0.6f, 0.9f, world.density(p))) * (1.0f - park);
    g[size_t(AmbienceBed::AcUnits)] = season.ac * homes * 0.8f * (1.0f - 0.8f * high);
    g[size_t(AmbienceBed::Wind)] = std::clamp(mountain * rural + high * 0.7f + shore * 0.15f, 0.0f, 1.0f);
    const float ice = std::clamp(lakeIce, 0.0f, 1.0f);
    g[size_t(AmbienceBed::Lake)] = shore * (1.0f - 0.9f * ice);
    g[size_t(AmbienceBed::LakeIce)] = shore * smooth(0.1f, 0.6f, ice);
    // Running water: a mountain stream heard from 40 m; the river over its
    // natural banks from 70 m (between the city's concrete walls it runs quiet).
    g[size_t(AmbienceBed::Stream)] = smooth(40.0f, 4.0f, streamDistance(island, p));
    const RiverInfo river = island.river(p);
    if (river.distance < 1e8f && !river.walled)
        g[size_t(AmbienceBed::River)] = smooth(70.0f, 8.0f, river.distance - river.halfWidth) * (1.0f - 0.7f * high);
    // Spring S9: an ice run grinds and hisses past (it drowns the river's own
    // babble); the thaw drips off every eave, gutter and branch, most in the
    // city's roofs and downspouts and under trees, nothing up high.
    const float run = std::clamp(thaw.iceRun, 0.0f, 1.0f);
    g[size_t(AmbienceBed::IceRun)] = run;
    g[size_t(AmbienceBed::River)] *= 1.0f - 0.6f * run;
    g[size_t(AmbienceBed::MeltDrip)] = std::clamp(thaw.melt, 0.0f, 1.0f) * (0.45f + 0.55f * std::max(urban, rural * (1.0f - mountain))) *
                                       (1.0f - 0.8f * high);
    for (float& x : g)
        x = std::clamp(x, 0.0f, 1.0f);
    if (indoors)
        m.muffle = 0.35f;
    else if (inCar)
        m.muffle = 0.55f;
    return m;
}

WorldAudio::WorldAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    for (int i = 0; i < kAmbienceBeds; ++i) {
        if (ClipPtr clip = bank.get(ambienceName(AmbienceBed(i)))) {
            // Start each bed somewhere different so two places never line up.
            m_beds[size_t(i)] = std::make_shared<LoopVoice>(clip, redline::audio::Bus::Effects, clip->seconds() * 0.13f * float(i));
            m_device.add(m_beds[size_t(i)]);
        }
    }
    for (int s = 0; s < int(StepSurface::Count); ++s)
        for (int r = 0; r < 2; ++r) {
            if (StepSurface(s) == StepSurface::Sand && r == 1)
                continue; // nobody recorded running on sand: the walking steps stand in
            m_steps[size_t(s)][size_t(r)] =
                bank.takes(std::string("steps/") + stepSurfaceName(StepSurface(s)) + (r ? "_run" : "_walk"));
        }
    m_el = bank.takes("amb/el_train");
    m_bang = bank.takes("fire/explosion");
    m_clatter = bank.takes("cars/crash_light"); // real recordings of metal hitting metal and road
    m_bangFar = bank.takes("fire/explosion_far");
    m_collapseHouse = bank.takes("collapse/house");
    m_collapseMasonry = bank.takes("collapse/masonry");
    m_collapseFar = bank.takes("collapse/far");
    m_waterDump = bank.takes("collapse/water_dump");
    m_creak = bank.takes("collapse/creak");
    m_snap = bank.takes("collapse/snap");
    m_debrisBrick = bank.takes("collapse/debris_brick");
    m_debrisWood = bank.takes("collapse/debris_wood");
    m_rubbleSlide = bank.takes("collapse/rubble_slide");
    m_bodyFall = bank.takes("people/body_fall");
    m_scream = bank.takes("people/scream");
    m_crowdPanic = bank.takes("people/crowd_panic");
    m_doorOpen = bank.takes("doors/open");
    m_doorClose = bank.takes("doors/close");
    m_shopBell = bank.takes("doors/shop_bell");
    m_rollerStart = bank.takes("doors/roller_start");
    m_rollerStop = bank.takes("doors/roller_stop");
    m_vaultLock = bank.takes("doors/vault_lock");
    m_vaultSwing = bank.takes("doors/vault_swing");
    m_scan = bank.takes("shop/scan");
    m_tillOpen = bank.takes("shop/till_open");
    m_receipt = bank.takes("shop/receipt");
    for (size_t i = 0; i < m_rollerRun.size(); ++i) {
        m_rollerRun[i] = std::make_shared<LoopVoice>(bank.get("doors/roller_run"), redline::audio::Bus::Effects, 2.5f * float(i));
        m_rollerRun[i]->gain = 0.0f;
        m_device.add(m_rollerRun[i]);
    }
    m_drill = std::make_shared<LoopVoice>(bank.get("shop/vault_drill"));
    m_drill->gain = 0.0f;
    m_device.add(m_drill);
    m_alarmBell = std::make_shared<LoopVoice>(bank.get("shop/alarm_bell"));
    m_alarmBell->gain = 0.0f;
    m_device.add(m_alarmBell);
    m_spark = bank.takes("power/spark");
    m_floodSplash = bank.takes("weather/flood_car_splash");
    m_treeCrack = bank.takes("weather/tree_crack");
    m_treeFall = bank.takes("weather/tree_fall");
    if (ClipPtr hum = bank.get("power/hum")) {
        m_hum = std::make_shared<LoopVoice>(hum);
        m_hum->gain = 0.0f;
        m_device.add(m_hum);
    }
    for (size_t i = 0; i < m_neonBuzz.size(); ++i)
        if (ClipPtr hum = bank.get("power/hum")) {
            m_neonBuzz[i] = std::make_shared<LoopVoice>(hum, redline::audio::Bus::Effects, 1.7f * float(i));
            m_neonBuzz[i]->gain = 0.0f;
            m_device.add(m_neonBuzz[i]);
        }
    for (FireVoice& f : m_fires) {
        f.crackle = std::make_shared<LoopVoice>(bank.get("fire/car_fire"));
        f.roar = std::make_shared<LoopVoice>(bank.get("fire/large_fire"), redline::audio::Bus::Effects, 7.0f);
        m_device.add(f.crackle);
        m_device.add(f.roar);
    }
    for (FireVoice& f : m_buildingFires) {
        f.crackle = std::make_shared<LoopVoice>(bank.get("fire/car_fire"), redline::audio::Bus::Effects, 3.0f);
        f.roar = std::make_shared<LoopVoice>(bank.get("fire/large_fire"), redline::audio::Bus::Effects, 11.0f);
        f.crackle->gain = f.roar->gain = 0.0f;
        m_device.add(f.crackle);
        m_device.add(f.roar);
    }
    if (ClipPtr alarm = bank.get("fire/smoke_alarm")) {
        m_smokeAlarm = std::make_shared<LoopVoice>(alarm);
        m_smokeAlarm->gain = 0.0f;
        m_device.add(m_smokeAlarm);
    }
    m_windowOut = bank.takes("fire/window_out");
    m_glassBreak = bank.takes("city/glass_break");
    m_iceBoom = bank.takes("ice/boom");
    m_fwShell = bank.takes("fireworks/shell");
    m_fwBurst = bank.takes("fireworks/burst");
    m_fwRocket = bank.takes("fireworks/rocket");
    m_fwCrackle = bank.takes("fireworks/crackle");
    m_fwCracker = bank.takes("fireworks/firecracker");
    m_glassShards = bank.takes("city/glass_shards");
    m_propKnock = bank.takes("city/prop_knock");
    m_propClatter = bank.takes("city/prop_clatter");
    m_steelGroan = bank.takes("collapse/steel_groan");
    m_steelSnap = bank.takes("collapse/steel_snap");
    m_steelLand = bank.takes("collapse/steel_land");
    for (FireVoice& f : m_fuelFires) {
        f.crackle = std::make_shared<LoopVoice>(bank.get("fire/car_fire"), redline::audio::Bus::Effects, 5.0f);
        f.roar = std::make_shared<LoopVoice>(bank.get("fire/large_fire"), redline::audio::Bus::Effects, 14.0f);
        f.crackle->gain = f.roar->gain = 0.0f;
        m_device.add(f.crackle);
        m_device.add(f.roar);
    }
    if (const auto t = bank.takes("fire/relief_valve"); !t.empty()) {
        const ClipPtr& c = t[0];
        m_reliefValve = std::make_shared<LoopVoice>(c, redline::audio::Bus::Effects, 6.0f);
        m_reliefValve->gain = 0.0f;
        m_device.add(m_reliefValve);
    }
    if (const auto t = bank.takes("fire/jet_fire"); !t.empty()) {
        const ClipPtr& c = t[0];
        m_jetFire = std::make_shared<LoopVoice>(c, redline::audio::Bus::Effects, 9.0f);
        m_jetFire->gain = 0.0f;
        m_device.add(m_jetFire);
    }
    {
        const auto sirens = bank.takes("nuclear/warning_siren");
        if (!sirens.empty()) {
            m_siren = std::make_shared<LoopVoice>(sirens[0], redline::audio::Bus::Effects, 0.0f);
            m_sirenFar = std::make_shared<LoopVoice>(sirens.size() > 1 ? sirens[1] : sirens[0], redline::audio::Bus::Effects, 13.0f);
            m_siren->gain = m_sirenFar->gain = 0.0f;
            m_device.add(m_siren);
            m_device.add(m_sirenFar);
        }
        if (const ClipPtr storm = bank.get("nuclear/geiger_storm")) {
            m_geigerStorm = std::make_shared<LoopVoice>(storm, redline::audio::Bus::Effects, 0.0f);
            m_geigerStorm->gain = 0.0f;
            m_device.add(m_geigerStorm);
        }
        m_geigerClick = bank.takes("nuclear/geiger_click");
    }
    {
        auto loop = [&](const char* name, float offset) -> std::shared_ptr<LoopVoice> {
            const auto t = bank.takes(name);
            if (t.empty())
                return nullptr;
            auto v = std::make_shared<LoopVoice>(t[0], redline::audio::Bus::Effects, offset);
            v->gain = 0.0f;
            m_device.add(v);
            return v;
        };
        m_siteBed = loop("construction/site_bed", 0.0f);
        m_excavator = loop("construction/excavator", 7.0f);
        m_framing = loop("construction/framing", 3.0f);
        m_hydrantGush = loop("city/hydrant_gush", 0.0f);
        m_rainLight = loop("weather/rain_light", 0.0f);
        m_rainHeavy = loop("weather/rain_heavy", 2.0f);
        m_rainLeaves = loop("weather/rain_leaves", 5.0f);
        m_rainRoof = loop("weather/rain_roof", 1.0f);
        m_rainWindow = loop("weather/rain_window", 3.0f);
        m_hailCar = loop("weather/hail_car", 2.0f);
        m_hailGround = loop("weather/hail_ground", 7.0f);
        m_hailWindow = loop("weather/hail_window", 4.0f);
        m_floodStreet = loop("weather/flood_street", 3.0f);
        m_floodTorrent = loop("weather/flood_torrent", 1.0f);
        m_floodGutter = loop("weather/flood_gutter", 6.0f);
        m_manholeSurge = loop("weather/manhole_surge", 2.0f);
        m_fwFar = loop("amb/fireworks_far", 0.0f);
        m_stormWind = loop("weather/wind_storm", 9.0f);
        m_twSirenNear = loop("weather/siren_near", 0.0f);
        m_twSirenFar = loop("weather/siren_far", 11.0f);
        m_tornadoRush = loop("weather/tornado_rush", 0.0f);
        m_tornadoRoar = loop("weather/tornado_roar", 5.0f);
    }
    m_sirenWinddown = bank.takes("weather/siren_winddown");
    m_phoneAlert = bank.takes("weather/phone_alert");
    m_thunderNear = bank.takes("weather/thunder_near");
    m_thunderFar = bank.takes("weather/thunder_far");
    m_birdCalls.resize(size_t(wildlife::kBirdKindCount));
    for (int k = 0; k < wildlife::kBirdKindCount; ++k)
        if (const char* name = birdCallName(wildlife::BirdKind(k)))
            m_birdCalls[size_t(k)] = bank.takes(name);
    m_rattle = bank.takes("snakes/rattle");
    m_hiss = bank.takes("snakes/hiss");
    m_calls.resize(size_t(wildlife::kSpeciesCount));
    for (int s = 0; s < wildlife::kSpeciesCount; ++s)
        if (const char* name = callName(wildlife::SpeciesId(s)))
            m_calls[size_t(s)] = bank.takes(name);
}

WorldAudio::~WorldAudio()
{
    for (auto& b : m_beds)
        if (b)
            m_device.remove(b.get());
    if (m_hum)
        m_device.remove(m_hum.get());
    for (auto& b : m_neonBuzz)
        if (b)
            m_device.remove(b.get());
    for (auto& r : m_rollerRun)
        m_device.remove(r.get());
    m_device.remove(m_drill.get());
    m_device.remove(m_alarmBell.get());
    for (FireVoice& f : m_fires) {
        m_device.remove(f.crackle.get());
        m_device.remove(f.roar.get());
    }
    for (FireVoice& f : m_buildingFires) {
        m_device.remove(f.crackle.get());
        m_device.remove(f.roar.get());
    }
    if (m_smokeAlarm)
        m_device.remove(m_smokeAlarm.get());
    for (FireVoice& f : m_fuelFires) {
        m_device.remove(f.crackle.get());
        m_device.remove(f.roar.get());
    }
    if (m_reliefValve)
        m_device.remove(m_reliefValve.get());
    if (m_jetFire)
        m_device.remove(m_jetFire.get());
    for (auto* v : {&m_siren, &m_sirenFar, &m_geigerStorm, &m_siteBed, &m_hydrantGush, &m_excavator, &m_framing, &m_rainLight, &m_rainHeavy,
                    &m_rainLeaves, &m_rainRoof, &m_rainWindow, &m_hailCar, &m_hailGround, &m_hailWindow, &m_floodStreet, &m_floodTorrent, &m_floodGutter, &m_manholeSurge, &m_stormWind, &m_twSirenNear,
                    &m_twSirenFar, &m_tornadoRush, &m_tornadoRoar, &m_fwFar})
        if (*v)
            m_device.remove(v->get());
}

void WorldAudio::nuclear(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, bool dosimeter,
                         float doseRate, bool paused, float dt)
{
    // Sirens: poles on a 1.6 km grid around the plant out to 16 km (10 miles).
    // A rotating siren carries ~1.5-2 km; the far loop is the others across
    // town, softer and duller, that sound together with the nearest one.
    const nuclear::Reactor* r = sim.hasReactor() ? &sim.reactor() : nullptr;
    const bool sounding = r && r->sirensFor() > 0.0f && !paused;
    if (m_siren) {
        if (!sounding) {
            m_siren->gain = m_sirenFar->gain = 0.0f;
        } else {
            const glm::vec3 plant = r->unit0Position();
            const glm::vec2 rel(listener.x - plant.x, listener.z - plant.z);
            const float spacing = 1600.0f, zone = 16093.0f;
            glm::vec2 pole = glm::round(rel / spacing) * spacing;
            if (glm::length(pole) > zone)
                pole = glm::normalize(rel) * (zone - 200.0f);
            const glm::vec3 at(plant.x + pole.x, listener.y + 15.0f, plant.z + pole.y);
            const float d = glm::length(at - listener);
            const float fromPlant = glm::length(rel);
            const float inZone = std::clamp(1.0f - (fromPlant - zone) / 4000.0f, 0.0f, 1.0f);
            // Ramp in and out over the 3-minute run instead of snapping.
            const float ramp = std::min(1.0f, std::min(r->sirensFor(), 180.0f - r->sirensFor() + 4.0f) / 4.0f);
            m_siren->gain = 1.3f * inZone * ramp / (1.0f + (d / 450.0f) * (d / 450.0f));
            m_siren->pan = d > 0.5f ? glm::dot((at - listener) / d, right) * 0.6f : 0.0f;
            m_siren->cutoffHz = 16000.0f / (1.0f + d / 400.0f);
            m_sirenFar->gain = 0.28f * inZone * ramp;
            m_sirenFar->pan = 0.0f;
            m_sirenFar->cutoffHz = 2500.0f;
        }
    }

    // Geiger counter: a pancake probe clicks ~2 times a second per uSv/h
    // (plus ~15 a minute of background). Single clicks up to ~25/s, above
    // that the real counter's own roar (the storm loop) takes over.
    const float uSvh = std::max(doseRate, 0.0f) * 1.0e6f;
    const float rate = dosimeter && !paused ? 0.25f + 2.0f * uSvh : 0.0f;
    const float single = std::min(rate, 25.0f);
    if (m_geigerStorm)
        m_geigerStorm->gain = rate > 15.0f ? std::min(0.9f, 0.25f * std::log2(rate / 15.0f) + 0.15f) : 0.0f;
    if (single <= 0.0f || m_geigerClick.empty()) {
        m_nextClick = 0.0f;
        return;
    }
    m_nextClick -= dt;
    int n = 0;
    while (m_nextClick <= 0.0f && n++ < 4) { // Poisson: exponential gaps
        const float quiet = rate > 15.0f ? std::max(0.2f, 1.0f - (rate - 15.0f) / 40.0f) : 1.0f;
        const ClipPtr& c = m_geigerClick[size_t(unit(m_seed) * float(m_geigerClick.size())) % m_geigerClick.size()];
        OneShotVoice::Params p;
        p.gain = 0.45f * quiet;
        p.pitch = 0.95f + 0.1f * unit(m_seed);
        p.cutoffHz = 18000.0f;
        m_device.add(std::make_shared<OneShotVoice>(c, p));
        m_nextClick += -std::log(std::max(1.0e-4f, unit(m_seed))) / single;
    }
}

void WorldAudio::construction(const construction::ConstructionSystem& sites, double clockHours, const glm::vec3& listener,
                              const glm::vec3& right, bool paused)
{
    using construction::Stage;
    const float hour = float(std::fmod(clockHours, 24.0));
    const bool working = !paused && hour >= construction::ConstructionSystem::kWorkStart && hour < construction::ConstructionSystem::kWorkEnd;
    const construction::Site* best = nullptr;
    float bestD = 150.0f;
    if (working)
        for (const construction::Site& s : sites.sites()) {
            if (s.stage == Stage::Done || (s.worked & s.needs) != s.needs)
                continue; // nobody there yet
            const glm::vec2 d = glm::max(glm::abs(glm::vec2(listener.x, listener.z) - s.centre) - s.halfSize, glm::vec2(0.0f));
            const float dist = glm::length(d);
            if (dist < bestD)
                bestD = dist, best = &s;
        }
    float bed = 0.0f, dig = 0.0f, frame = 0.0f, pan = 0.0f, cutoff = 16000.0f;
    if (best) {
        const glm::vec3 at(best->centre.x, best->baseY + 2.0f, best->centre.y);
        const float d = std::max(1.0f, glm::length(at - listener));
        const float fall = 1.0f / (1.0f + (d / 25.0f) * (d / 25.0f));
        const float edge = std::clamp((150.0f - bestD) / 30.0f, 0.0f, 1.0f); // fades in, never pops
        pan = glm::dot((at - listener) / d, right) * 0.6f;
        cutoff = 16000.0f / (1.0f + d / 60.0f);
        const Stage st = best->stage;
        bed = 0.8f * fall * edge;
        if (st == Stage::Debris || st == Stage::Cleared || st == Stage::Foundation)
            dig = 1.0f * fall * edge;
        if (st == Stage::Frame || st == Stage::Enclosed || st == Stage::Finishing)
            frame = 0.9f * fall * edge;
    }
    for (auto [v, g] : {std::pair{m_siteBed.get(), bed}, std::pair{m_excavator.get(), dig}, std::pair{m_framing.get(), frame}})
        if (v) {
            v->gain = g;
            v->pan = pan;
            v->cutoffHz = cutoff;
        }
}

void WorldAudio::fuel(const std::vector<fuel::FuelEvent>& events, const glm::vec3& listener, const glm::vec3& right)
{
    using K = fuel::FuelEvent::Kind;
    for (const fuel::FuelEvent& e : events) {
        switch (e.kind) {
        case K::Ignite: // a spill catching: a soft, deep whoomp, not a bang
            oneShot(m_bang, e.position, std::clamp(0.15f + 0.05f * e.size, 0.15f, 0.5f), 0.55f + 0.1f * unit(m_seed), listener, right, 300.0f);
            break;
        case K::CanopyDown:
            oneShot(m_collapseMasonry, e.position, 1.0f, 1.0f, listener, right, 600.0f);
            break;
        case K::PumpBroken:
            oneShot(m_debrisBrick, e.position, 0.7f, 1.2f, listener, right, 120.0f);
            break;
        default: break; // blasts: explosions(); fires and valves: the loops in update()
        }
    }
}

void WorldAudio::fireworks(const weather::Fireworks& fw, float busy, float muffle, const glm::vec3& listener, const glm::vec3& right,
                           bool paused)
{
    using K = weather::Fireworks::BangKind;
    if (fw.bangSerial() < m_fwHeard)
        m_fwHeard = 0; // (cleared and started again)
    for (const weather::Fireworks::Bang& b : fw.bangs()) {
        if (b.serial <= m_fwHeard)
            continue;
        if (paused)
            continue;
        const float g = b.loudness * (0.35f + 0.65f * muffle);
        const float var = 0.94f + 0.12f * unit(m_seed);
        switch (b.kind) {
        case K::Lift: // the mortar's thump: a deep, short cough
            oneShot(m_fwBurst, b.position, 0.5f * g, 0.55f * var, listener, right, 2500.0f);
            break;
        case K::Shell: // a display shell's boom, rolling off the towers and the water
            oneShot(m_fwShell.empty() ? m_fwBurst : m_fwShell, b.position, 2.2f * g, var, listener, right, 6000.0f);
            break;
        case K::Report:
            oneShot(m_fwBurst, b.position, 1.6f * g, var, listener, right, 4000.0f);
            break;
        case K::Crackle:
            oneShot(m_fwCrackle, b.position, 1.2f * g, var, listener, right, 2500.0f);
            break;
        case K::Rocket:
            oneShot(m_fwRocket, b.position, 1.0f * g, var, listener, right, 900.0f);
            break;
        case K::Firecracker:
            oneShot(m_fwCracker, b.position, 0.9f * g, var, listener, right, 700.0f);
            break;
        }
    }
    m_fwHeard = fw.bangSerial();
    if (m_fwFar)
        m_fwFar->gain = paused ? 0.0f : std::clamp(busy, 0.0f, 1.0f) * 0.55f * (0.3f + 0.7f * muffle);
}

void WorldAudio::explosions(const std::vector<Blast>& blasts, const glm::vec3& listener, const glm::vec3& right, float dt)
{
    for (const Blast& b : blasts) {
        const float size = std::clamp(b.radius * b.strength / 140.0f, 0.15f, 1.2f); // a car's tank ~1
        const float dist = glm::length(b.position - listener);
        const bool far = dist > 280.0f;
        const auto& takes = far && !m_bangFar.empty() ? m_bangFar : m_bang;
        oneShot(takes, b.position, (far ? 2.2f : 1.3f) * size, 1.05f - 0.15f * size, listener, right, 3000.0f);
        // The pieces come down around it over the next second or two (GTA 6 reference: debris
        // clatter about every half second under the fire's roar).
        if (!far && !m_clatter.empty() && m_clatters.size() < 12)
            for (int i = 0; i < 3; ++i) {
                const float a = 6.2831853f * unit(m_seed);
                const float r = 3.0f + 6.0f * unit(m_seed);
                m_clatters.push_back({b.position + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r), 0.7f + 0.55f * float(i) + 0.3f * unit(m_seed),
                                      0.5f * size + 0.15f});
            }
    }
    for (Clatter& c : m_clatters) {
        c.in -= dt;
        if (c.in <= 0.0f)
            oneShot(m_clatter, c.at, c.gain, 0.8f + 0.35f * unit(m_seed), listener, right, 160.0f);
    }
    m_clatters.erase(std::remove_if(m_clatters.begin(), m_clatters.end(), [](const Clatter& c) { return c.in <= 0.0f; }), m_clatters.end());
}

void WorldAudio::stormDamage(const std::vector<weather::StormEvent>& events, const glm::vec3& listener, const glm::vec3& right)
{
    using K = weather::StormEvent::Kind;
    int cracks = 0, falls = 0, arcs = 0;
    for (const weather::StormEvent& e : events) {
        switch (e.kind) {
        case K::TreeCrack: // the trunk letting go: bigger trees lower and louder
            if (cracks++ < 2)
                oneShot(m_treeCrack, e.position, 0.6f + 0.4f * std::min(e.strength, 2.0f), 1.15f - 0.12f * std::min(e.strength, 2.0f) + 0.1f * unit(m_seed),
                        listener, right, 260.0f);
            break;
        case K::TreeLands:
            if (falls++ < 2) {
                oneShot(m_treeFall, e.position, 0.55f + 0.45f * std::min(e.strength, 2.0f), 1.1f - 0.1f * std::min(e.strength, 2.0f) + 0.08f * unit(m_seed),
                        listener, right, 320.0f);
                ++m_treeFalls;
            }
            break;
        case K::PoleSnaps:
            oneShot(m_snap, e.position, 0.9f, 0.75f + 0.1f * unit(m_seed), listener, right, 220.0f);
            break;
        case K::PoleLands:
            oneShot(m_debrisWood, e.position, 1.0f, 0.7f + 0.1f * unit(m_seed), listener, right, 200.0f);
            break;
        case K::TransformerBlows: // a muffled boom up the pole, then the crackle of the arc
            oneShot(m_bang, e.position, 0.45f, 1.45f + 0.1f * unit(m_seed), listener, right, 450.0f);
            oneShot(m_spark, e.position, 1.0f, 0.7f, listener, right, 200.0f);
            break;
        case K::Arc:
            if (arcs++ < 2)
                oneShot(m_spark, e.position, 0.6f + 0.35f * e.strength, 0.8f + 0.3f * unit(m_seed), listener, right, 140.0f);
            break;
        default: break;
        }
    }
}

void WorldAudio::tornadoSounds(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, float through, float cutoff)
{
    const weather::TornadoSystem& tor = sim.stormDamage().tornadoes();
    const SceneAcoustics* acoustics = SceneAcoustics::current();
    auto aim = [&](const std::shared_ptr<redline::audio::LoopVoice>& v, const glm::vec3& at, float gain, float pitch, float cut, float spread) {
        if (!v)
            return;
        gain = std::clamp(gain, 0.0f, 1.6f);
        if (acoustics && gain > 0.001f) {
            const redline::audio::Placement where = redline::audio::place(acoustics->listener(), at, glm::vec3(0.0f));
            v->spatial = true;
            v->azimuth = where.azimuth;
            v->elevation = where.elevation * 0.5f;
            v->spread = spread;
            v->gain = gain;
            v->pitch = pitch;
            v->cutoffHz = cut;
            return;
        }
        v->spatial = false;
        const glm::vec3 d = at - listener;
        v->pan = glm::length(d) > 1.0f ? glm::dot(glm::normalize(d), right) * 0.7f : 0.0f;
        v->gain = gain;
        v->pitch = pitch;
        v->cutoffHz = cut;
    };
    // The tornado: a rushing roar you hear for kilometres, the freight-train rumble up close.
    const weather::Tornado* nearest = nullptr;
    float nd = 1e9f;
    for (const weather::Tornado& t : tor.tornadoes()) {
        const float d = glm::length(glm::vec2(listener.x, listener.z) - t.pos);
        if (d < nd) {
            nd = d;
            nearest = &t;
        }
    }
    if (nearest) {
        const float s = nearest->strength();
        const float size = std::max(nearest->damageRadius, 20.0f);
        const glm::vec3 at(nearest->pos.x, listener.y + 20.0f, nearest->pos.y);
        const float far = s / (1.0f + std::pow(nd / (size * 6.0f), 1.3f));
        const float close = s * smooth(size * 10.0f, size * 1.2f, nd);
        // Air soaks up the highs over distance (and through walls, glass).
        const float cut = std::min(cutoff, 16000.0f / (1.0f + nd / 400.0f));
        aim(m_tornadoRush, at, far * 1.3f * through, 0.85f + 0.15f * s, cut, 0.6f);
        aim(m_tornadoRoar, at, close * 1.4f * through, 0.7f + 0.1f * s, std::min(cut, 2500.0f + 6000.0f * close), 0.8f);
    } else {
        aim(m_tornadoRush, listener, 0.0f, 1.0f, 20000.0f, -1.0f);
        aim(m_tornadoRoar, listener, 0.0f, 1.0f, 20000.0f, -1.0f);
    }
    // Sirens: the nearest one sounding, its horn sweeping round (loud as it faces you), and the
    // city's others blending into a far wail.
    float sd = 0.0f;
    const weather::Siren* siren = tor.loudestSiren(listener, &sd);
    int sounding = 0;
    for (const weather::Siren& x : tor.sirens())
        sounding += x.sounding > 0.0f ? 1 : 0;
    if (siren) {
        const glm::vec2 to = glm::vec2(listener.x, listener.z) - siren->pos;
        const float facing = 0.5f + 0.5f * std::cos(siren->yaw - std::atan2(to.y, to.x));
        const float sweep = 0.45f + 0.55f * facing;
        const glm::vec3 at(siren->pos.x, siren->ground + 15.0f, siren->pos.y);
        const float g = 1.2f / (1.0f + sd / 350.0f);
        const float fadeOut = std::min(siren->sounding / 4.0f, 1.0f);
        const float cut = std::min(cutoff, 14000.0f / (1.0f + sd / 900.0f));
        aim(m_twSirenNear, at, g * sweep * fadeOut * (0.5f + 0.5f * through), 1.0f, cut, 0.3f);
        const float farGain = std::min(0.15f * float(sounding), 0.7f) * smooth(200.0f, 1500.0f, sd + 300.0f) * fadeOut;
        aim(m_twSirenFar, at, farGain * (0.5f + 0.5f * through), 1.0f, cut, 0.9f);
        ++m_sirensHeard;
    } else {
        aim(m_twSirenNear, listener, 0.0f, 1.0f, 20000.0f, -1.0f);
        aim(m_twSirenFar, listener, 0.0f, 1.0f, 20000.0f, -1.0f);
    }
}

void WorldAudio::tornadoEvents(const std::vector<weather::TornadoEvent>& events, const glm::vec3& listener, const glm::vec3& right)
{
    int winddowns = 0;
    for (const weather::TornadoEvent& e : events) {
        if (e.kind != weather::TornadoEvent::Kind::SirensOff || winddowns > 0)
            continue;
        const float d = glm::length(glm::vec2(e.position.x - listener.x, e.position.z - listener.z));
        if (d > 2500.0f)
            continue;
        ++winddowns;
        oneShot(m_sirenWinddown, e.position + glm::vec3(0.0f, 15.0f, 0.0f), 1.1f, 1.0f, listener, right, 900.0f);
    }
}

void WorldAudio::phoneAlert()
{
    if (m_phoneAlert.empty())
        return;
    redline::audio::OneShotVoice::Params p;
    p.gain = 0.9f;
    p.pan = 0.15f;
    m_device.add(std::make_shared<redline::audio::OneShotVoice>(m_phoneAlert[0], p));
}

void WorldAudio::destruction(const std::vector<Crumble>& events, const glm::vec3& listener, const glm::vec3& right, float dt)
{
    // A collapse throws off hundreds of events a second: play the loudest
    // few of each kind, not all of them (one landing thud per frame, etc.).
    const Crumble* loudestLand = nullptr;
    int snaps = 0, smashes = 0, glassBreaks = 0, steelSnaps = 0, steelLands = 0;
    m_creakQuiet -= dt;
    m_steelGroanQuiet -= dt;
    for (const Crumble& e : events) {
        const float dist = glm::length(e.position - listener);
        switch (e.kind) {
        case 0: // creak: a groan from the timbers, now and then
            if (m_creakQuiet <= 0.0f) {
                oneShot(m_creak, e.position, 0.55f, 0.9f + 0.2f * unit(m_seed), listener, right, 90.0f);
                m_creakQuiet = 0.7f + unit(m_seed);
            }
            break;
        case 1:
            if (snaps++ < 2)
                oneShot(m_snap, e.position, 0.8f, 0.85f + 0.3f * unit(m_seed), listener, right, 160.0f);
            break;
        case 2:
            if (smashes++ < 3)
                oneShot(e.wood ? m_debrisWood : m_debrisBrick, e.position, 0.7f, 0.9f + 0.2f * unit(m_seed), listener, right, 200.0f);
            break;
        case 3:
            if (!loudestLand || e.size > loudestLand->size)
                loudestLand = &e;
            break;
        case 6: // a water tower's tank bursting: a wall of water hitting the yard
            oneShot(m_waterDump, e.position, 1.6f, 0.62f + 0.1f * unit(m_seed), listener, right, 900.0f);
            break;
        case 7: // windows blown out by a blast: a crash for the building, the glass raining down after
            if (glassBreaks++ < 4) {
                const float many = std::clamp(e.size / 6.0f, 0.4f, 1.6f);
                oneShot(m_glassBreak, e.position, 0.9f * many, 0.92f + 0.16f * unit(m_seed), listener, right, 260.0f);
                if (e.size >= 3.0f)
                    oneShot(m_glassShards, e.position, 0.6f * many, 0.95f + 0.1f * unit(m_seed), listener, right, 120.0f);
            }
            break;
        case 8: { // a meter, newspaper box or lamp post snapped off by a car: the clang, then it hitting the road
            const float hard = std::clamp(e.size / 10.0f, 0.5f, 1.4f);
            oneShot(m_propKnock, e.position, 0.9f * hard, 0.9f + 0.2f * unit(m_seed), listener, right, 140.0f);
            oneShot(m_propClatter, e.position, 0.7f * hard, 0.92f + 0.16f * unit(m_seed), listener, right, 110.0f);
            break;
        }
        case 9: // a span's steel straining: one long groan at a time, pitched down (it's a lot of steel)
            if (m_steelGroanQuiet <= 0.0f) {
                oneShot(m_steelGroan, e.position, 1.0f, 0.62f + 0.12f * unit(m_seed), listener, right, 420.0f);
                m_steelGroanQuiet = 1.8f + unit(m_seed);
            }
            break;
        case 10: // rivets and a girder letting go: a bang that carries
            if (steelSnaps++ < 2)
                oneShot(m_steelSnap, e.position, 1.3f * std::clamp(e.size / 2.0f, 0.6f, 1.4f), 0.78f + 0.2f * unit(m_seed), listener, right, 700.0f);
            break;
        case 11: { // steel hitting the street: heavier pieces lower and louder
            if (steelLands++ >= 3)
                break;
            const float heavy = std::clamp(std::cbrt(e.size / 4000.0f), 0.5f, 2.0f);
            oneShot(m_steelLand, e.position, 0.9f + 0.4f * heavy, 1.05f - 0.18f * heavy, listener, right, 600.0f);
            if (heavy > 1.2f && !m_collapseMasonry.empty())
                oneShot(m_collapseMasonry, e.position, 0.7f, 0.85f, listener, right, 900.0f); // the street and its rubble with it
            break;
        }
        case 5: // a window giving way in the heat
            oneShot(m_windowOut, e.position, 0.9f, 0.9f + 0.2f * unit(m_seed), listener, right, 160.0f);
            break;
        case 4: {
            const bool far = dist > 320.0f;
            const auto& takes = far && !m_collapseFar.empty() ? m_collapseFar : e.wood ? m_collapseHouse : m_collapseMasonry;
            const float size = std::clamp(e.size / 15.0f, 0.5f, 1.6f);
            oneShot(takes, e.position, (far ? 2.0f : 1.4f) * size, 1.08f - 0.12f * size, listener, right, 2600.0f);
            break;
        }
        default: break;
        }
    }
    if (loudestLand) {
        const Crumble& e = *loudestLand;
        const bool heavy = e.size > 2500.0f; // a slab or a whole wall: it slides and settles
        const auto& takes = heavy && !e.wood ? m_rubbleSlide : e.wood ? m_debrisWood : m_debrisBrick;
        const float gain = std::clamp(0.25f + e.size / 6000.0f, 0.25f, 1.3f);
        oneShot(takes, e.position, gain, std::clamp(1.15f - e.size / 20000.0f, 0.75f, 1.15f), listener, right, 300.0f);
    }
}

void WorldAudio::oneShot(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, float pitch,
                         const glm::vec3& listener, const glm::vec3& right, float reach)
{
    if (takes.empty())
        return;
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    const float ref = std::max(2.0f, reach * 0.12f);
    const float g = gain / (1.0f + (dist / ref) * (dist / ref) * 0.5f);
    if (g < 0.004f || dist > reach)
        return;
    // Direction, the air, walls in the way and the arrival delay (SceneAcoustics.h).
    OneShotVoice::Params p = placedOneShot(at, listener, right, g, pitch, 18000.0f / (1.0f + dist / 180.0f));
    if (p.gain < 0.002f)
        return;
    m_device.add(std::make_shared<OneShotVoice>(takes[hashStep(m_seed) % takes.size()], p));
}

void WorldAudio::footstep(const glm::vec3& at, StepSurface surface, bool running, float gain, const glm::vec3& listener,
                          const glm::vec3& right)
{
    const auto& takes = m_steps[size_t(surface)][running ? 1 : 0];
    const auto& fallback = m_steps[size_t(surface)][running ? 0 : 1];
    oneShot(takes.empty() ? fallback : takes, at, gain, 0.94f + 0.12f * unit(m_seed), listener, right, 45.0f);
    ++m_stepsPlayed;
}

float WorldAudio::rainGain() const
{
    float g = 0.0f;
    for (const auto* v : {&m_rainLight, &m_rainHeavy, &m_rainRoof, &m_rainWindow})
        if (*v)
            g = std::max(g, (*v)->gain.load());
    return g;
}

void WorldAudio::floodSounds(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, float through, float cutoff,
                             float rate)
{
    auto set = [&](const std::shared_ptr<redline::audio::LoopVoice>& v, float g) {
        if (v) {
            v->gain = std::clamp(g, 0.0f, 1.5f);
            v->cutoffHz = cutoff;
        }
    };
    const weather::FloodField& F = sim.floods();
    if (!F.active()) {
        for (const auto* v : {&m_floodStreet, &m_floodTorrent, &m_floodGutter, &m_manholeSurge})
            set(*v, 0.0f);
        return;
    }
    // What's round us: water lying within ~25 m (how much, how fast), and the strongest
    // current within ~60 m (a trench or underpass running like a river).
    float sum = 0.0f, speed = 0.0f, torrent = 0.0f, thin = 0.0f;
    int n = 0;
    for (float dz = -60.0f; dz <= 60.0f; dz += 4.0f)
        for (float dx = -60.0f; dx <= 60.0f; dx += 4.0f) {
            const glm::vec2 p(listener.x + dx, listener.z + dz);
            const float d = F.depthAt(p);
            const float r = std::sqrt(dx * dx + dz * dz);
            if (d <= 0.0f || r > 60.0f)
                continue;
            const float v = glm::length(F.flowAt(p));
            torrent = std::max(torrent, smooth(0.4f, 2.5f, d * v) / (1.0f + (r / 22.0f) * (r / 22.0f)));
            if (r < 25.0f) {
                sum += d;
                speed += v * d;
                thin += d < 0.05f ? 1.0f : 0.0f;
                ++n;
            }
        }
    const float area = 3.14159f * 25.0f * 25.0f / 16.0f; // samples in the near circle
    const float lying = sum / area;                      // mean depth round us
    const float moving = sum > 0.0f ? speed / sum : 0.0f;
    const float street = smooth(0.01f, 0.12f, lying) * (0.45f + 0.55f * smooth(0.15f, 1.2f, moving));
    set(m_floodStreet, street * 0.9f * through);
    set(m_floodTorrent, torrent * 1.1f * through);
    // Rain running off along the kerbs: a thin film, still raining.
    set(m_floodGutter, smooth(4.0f, 35.0f, rate) * smooth(2.0f, 20.0f, thin) * (1.0f - 0.7f * street) * 0.7f * through);
    // The nearest manhole pushing water up.
    float surge = 0.0f;
    for (const weather::FloodGeyser& g : F.geysers()) {
        const float r = glm::distance(g.at, glm::vec2(listener.x, listener.z));
        surge = std::max(surge, (0.3f + 0.7f * g.strength) / (1.0f + (r / 9.0f) * (r / 9.0f)));
    }
    set(m_manholeSurge, surge * 1.2f * through);
    // Cars ploughing through deep water: a whoosh of spray (each a few seconds apart).
    m_floodSplashIn -= 1.0f / 60.0f;
    if (m_floodSplashIn <= 0.0f && !m_floodSplash.empty()) {
        for (const auto& c : sim.cars().cars()) {
            const auto& vs = c->vehicle->state();
            const float v = glm::length(glm::vec2(vs.velocity.x, vs.velocity.z));
            if (v < 4.0f || glm::distance(vs.position, listener) > 90.0f)
                continue;
            const float d = F.depthAt({vs.position.x, vs.position.z});
            if (d < 0.1f)
                continue;
            oneShot(m_floodSplash, vs.position, std::min(1.2f, 0.4f + d * v * 0.08f), 0.9f + 0.2f * unit(m_seed), listener, right, 160.0f);
            m_floodSplashIn = 2.2f;
            break;
        }
    }
}

void WorldAudio::weatherSounds(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, const AmbienceMix& mix,
                               bool indoors, bool inCar)
{
    const weather::WeatherSystem& wx = sim.weather();
    const weather::WeatherHere here = wx.at(listener);
    const float rate = here.rainRate; // mm/h
    const float outside = (indoors || inCar) ? 0.0f : 1.0f;
    const float through = 0.35f + 0.65f * mix.muffle;
    const float cutoff = mix.muffle < 1.0f ? 600.0f + 4000.0f * mix.muffle : 20000.0f;
    // A light, steady rain under ~8 mm/h; a downpour takes over above it.
    const float light = smooth(0.2f, 3.0f, rate) * (1.0f - 0.8f * smooth(8.0f, 30.0f, rate));
    const float heavy = smooth(5.0f, 40.0f, rate);
    const float trees = std::clamp(mix.gain[size_t(AmbienceBed::Woods)] + mix.gain[size_t(AmbienceBed::Park)], 0.0f, 1.0f);
    const float wind = glm::length(here.wind);
    auto set = [&](const std::shared_ptr<redline::audio::LoopVoice>& v, float g, float cut) {
        if (v) {
            v->gain = std::clamp(g, 0.0f, 1.5f);
            v->cutoffHz = cut;
        }
    };
    // Outside you hear the rain itself; in a car, on the roof; indoors, at the window.
    set(m_rainLight, light * 0.8f * (outside + 0.5f * (1.0f - outside)) * through, cutoff);
    set(m_rainHeavy, heavy * 1.0f * (outside + 0.45f * (1.0f - outside)) * through, cutoff);
    set(m_rainLeaves, smooth(0.5f, 12.0f, rate) * trees * 0.8f * outside, 20000.0f);
    set(m_rainRoof, inCar ? smooth(0.3f, 25.0f, rate) * 1.1f : 0.0f, 20000.0f);
    set(m_rainWindow, indoors ? smooth(0.3f, 25.0f, rate) * 0.8f : 0.0f, 20000.0f);
    // Hail: a roar on the roof in a car (louder and sharper the bigger the stones), a clatter all
    // round outside, rattling the glass indoors.
    const float hail = smooth(4.0f, 30.0f, here.hail);
    set(m_hailCar, inCar ? hail * 1.25f : 0.0f, 20000.0f);
    set(m_hailGround, hail * 1.1f * (outside + 0.3f * (1.0f - outside)) * through, cutoff);
    set(m_hailWindow, indoors ? hail * 1.0f : 0.0f, 20000.0f);
    for (const auto* v : {&m_hailCar, &m_hailGround, &m_hailWindow})
        if (*v)
            (*v)->pitch = 0.9f + 0.2f * smooth(10.0f, 50.0f, here.hail);
    set(m_stormWind, std::max(smooth(8.0f, 24.0f, wind) * (0.9f + 0.4f * here.gustFront) * through, m_cloudRush * 0.8f),
        m_cloudRush > 0.05f ? std::min(cutoff, 2400.0f) : cutoff); // in cloud: a dull roar of air going by
    tornadoSounds(sim, listener, right, through, cutoff);
    floodSounds(sim, listener, right, (indoors ? 0.25f : 1.0f) * through, cutoff, rate);
    // Thunder: each flash's crack and roll reaches us at the speed of sound.
    const float now = wx.clock();
    if (m_thunderClock < 0.0f || now < m_thunderClock)
        m_thunderClock = now;
    if (now > m_thunderClock) {
        for (const weather::WeatherSystem::Thunder& t : wx.thunderBetween(listener, m_thunderClock, now)) {
            const bool near = t.distance < 2500.0f;
            const auto& takes = near ? m_thunderNear : m_thunderFar;
            if (takes.empty())
                continue;
            redline::audio::OneShotVoice::Params p;
            p.gain = std::clamp(t.strength * 1.3f / (1.0f + t.distance / 1500.0f), 0.0f, 1.4f) * (0.5f + 0.5f * through);
            if (p.gain < 0.02f)
                continue;
            p.pan = (unit(m_seed) - 0.5f) * 0.8f;
            p.pitch = 1.0f - std::min(t.distance / 60000.0f, 0.12f) + (unit(m_seed) - 0.5f) * 0.06f;
            p.cutoffHz = std::min(cutoff, 18000.0f / (1.0f + t.distance / 1500.0f));
            if (const SceneAcoustics* acoustics = SceneAcoustics::current()) {
                // Rolling in from where the bolt came down, broad as the sky (the roll comes off clouds and hills).
                const redline::audio::Placement where = redline::audio::place(acoustics->listener(), t.from, glm::vec3(0.0f));
                p.spatial = true;
                p.azimuth = where.azimuth;
                p.elevation = where.elevation * 0.5f;
                p.spread = 0.55f;
            } else {
                const glm::vec3 d = t.from - listener;
                if (glm::length(d) > 1.0f)
                    p.pan = glm::dot(glm::normalize(d), right) * 0.6f;
            }
            m_device.add(std::make_shared<redline::audio::OneShotVoice>(takes[hashStep(m_seed) % takes.size()], p));
            ++m_thunderPlayed;
        }
        m_thunderClock = now;
    }
}

void WorldAudio::update(const Simulation& sim, const World& world, const glm::vec3& listener,
                        const glm::vec3& listenerRight, float hour, bool paused, float dt)
{
    m_stepsPlayed = 0;
    m_callsPlayed = 0;
    if (paused)
        return;
    m_time += dt;
    const Player& player = sim.player();
    const bool inCar = sim.playerCar() != nullptr;
    const bool indoors = insidePlace(world, listener);

    // Ambience.
    // The ice on the water near you (winter S8): the most of it within ~80 m.
    const weather::LakeIce& lakeIce = sim.lakeIce();
    float iceNear = 0.0f;
    for (const glm::vec2 o : {glm::vec2(0.0f), glm::vec2(80.0f, 0.0f), glm::vec2(-80.0f, 0.0f), glm::vec2(0.0f, 80.0f), glm::vec2(0.0f, -80.0f)})
        iceNear = std::max(iceNear, lakeIce.coverAt(glm::vec2(listener.x, listener.z) + o));
    // Spring S9: floes running down a river nearby, and the thaw dripping.
    ThawSounds thaw;
    {
        lakeIce.riverIceNear(glm::vec2(listener.x, listener.z), 140.0f, m_runNear);
        for (const auto& r : m_runNear) {
            if (r.speed <= 0.0f)
                continue;
            const float d = glm::length(r.centre - glm::vec2(listener.x, listener.z));
            thaw.iceRun = std::max(thaw.iceRun, smooth(0.03f, 0.3f, r.floes) * smooth(140.0f, 15.0f, d) * smooth(0.3f, 1.2f, r.speed));
        }
        const weather::GroundWater& g = sim.weather().groundAt(listener);
        const float t = sim.weather().at(listener).temperature;
        const float sun = 1.0f - nightAmount(hour);
        const float lying = smooth(0.005f, 0.05f, g.snowDepth) + 0.5f * smooth(5.0f, 40.0f, g.berm);
        thaw.melt = std::clamp(lying, 0.0f, 1.0f) * std::clamp(smooth(0.0f, 4.0f, t) + 0.6f * sun * smooth(-4.0f, 0.5f, t), 0.0f, 1.0f);
    }
    const weather::WeatherHere wxHere = sim.weather().at(listener);
    const SeasonSounds season = seasonSoundsFor(sim.weather().dayOfYear(), wxHere.temperature, hour, wxHere.rainRate);
    AmbienceMix mix = ambienceAt(world, listener, hour, indoors, inCar, iceNear, thaw, season);
    {
        // Flying through cloud (clouds C4): the world below goes dull and distant, and the air
        // rushes past (the storm-wind recording, dulled), louder the faster you go.
        const float cloud = std::clamp(sim.clouds().densityAt(listener) / 0.25f, 0.0f, 1.0f);
        const float moved = glm::length(listener - m_lastListener); // a jump (time travel, a state crossing) isn't speed
        const float speed = m_hasLastListener && moved < 500.0f ? std::min(moved / std::max(dt, 1e-3f), 300.0f) : 0.0f;
        m_lastListener = listener;
        m_hasLastListener = true;
        const float target = cloud * (0.35f + 0.65f * std::clamp(speed / 70.0f, 0.0f, 1.0f));
        m_cloudRush += (target - m_cloudRush) * std::min(dt / 0.6f, 1.0f); // eases in and out over ~half a second
        mix.muffle = std::min(mix.muffle, 1.0f - 0.5f * std::clamp(m_cloudRush * 1.5f, 0.0f, 1.0f));
    }
    // A frozen lake talks: the sheet cracks as it contracts in the cold and
    // the crack runs off across it with a deep, ringing boom (sound travels
    // fast and far through the ice). Most as the air chills in the evening
    // and on cold nights; far apart in a mild afternoon.
    if (!m_iceBoom.empty() && iceNear > 0.4f) {
        m_iceBoomIn -= dt;
        if (m_iceBoomIn <= 0.0f) {
            const float t = sim.weather().at(listener).temperature;
            const float chill = smooth(0.0f, -15.0f, t) * (0.5f + 0.5f * nightAmount(hour));
            m_iceBoomIn = (6.0f + 30.0f * unit(m_seed)) / (0.25f + 1.5f * chill);
            // Somewhere out on the ice, 60-500 m off.
            const float a = unit(m_seed) * 6.2832f, r = 60.0f + 440.0f * unit(m_seed);
            const glm::vec2 q = glm::vec2(listener.x, listener.z) + glm::vec2(std::cos(a), std::sin(a)) * r;
            if (lakeIce.solidAt(q) && lakeIce.thicknessAt(q) > 0.05f) {
                oneShot(m_iceBoom, glm::vec3(q.x, 0.0f, q.y), (0.35f + 0.4f * unit(m_seed)) * (0.35f + 0.65f * mix.muffle),
                        0.85f + 0.3f * unit(m_seed), listener, listenerRight, 900.0f);
                ++m_iceBooms;
            }
        }
    }
    for (int i = 0; i < kAmbienceBeds; ++i) {
        if (!m_beds[size_t(i)])
            continue;
        // Heavy rain drowns the birds and the park (and sends them quiet).
        const AmbienceBed b = AmbienceBed(i);
        const float rainDuck = (b == AmbienceBed::Park || b == AmbienceBed::Woods || b == AmbienceBed::Night)
                                   ? 1.0f - 0.75f * smooth(1.0f, 20.0f, sim.weather().rainRateAt(listener)) : 1.0f;
        m_beds[size_t(i)]->gain = mix.gain[size_t(i)] * (0.35f + 0.65f * mix.muffle) * 0.9f * rainDuck;
        m_beds[size_t(i)]->cutoffHz = mix.muffle < 1.0f ? 600.0f + 4000.0f * mix.muffle : 20000.0f;
    }
    weatherSounds(sim, listener, listenerRight, mix, indoors, inCar);

    // Burning cars: the nearest two crackle, and roar once they're well alight.
    {
        std::vector<std::pair<float, const CarFire*>> burning;
        for (const CarFire& f : sim.services().fires())
            if (!f.out && f.smoulder <= 0.0f && f.burning > 0.0f) {
                const float d = glm::length(f.position - listener);
                if (d < 160.0f)
                    burning.emplace_back(d, &f);
            }
        std::sort(burning.begin(), burning.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < 2; ++i) {
            FireVoice& v = m_fires[i];
            if (i >= burning.size()) {
                v.crackle->gain = 0.0f;
                v.roar->gain = 0.0f;
                continue;
            }
            const auto& [d, f] = burning[i];
            const glm::vec3 off = f->position - listener;
            const float near01 = 1.0f / (1.0f + (d / 8.0f) * (d / 8.0f));
            const float pan = d > 0.5f ? glm::dot(off / d, listenerRight) * 0.7f : 0.0f;
            const float muffle = 0.4f + 0.6f * mix.muffle;
            v.crackle->gain = std::min(1.0f, 0.3f + f->intensity) * near01 * 1.2f * muffle;
            v.roar->gain = smooth(0.4f, 1.0f, f->intensity) * near01 * 1.4f * muffle;
            v.crackle->pan = pan;
            v.roar->pan = pan;
            v.crackle->cutoffHz = v.roar->cutoffHz = 16000.0f / (1.0f + d / 60.0f);
        }
    }

    // Burning buildings: a deep roar from the rooms that are fully involved,
    // crackle close up; before that, the smoke alarms beeping through the walls.
    {
        std::vector<std::pair<float, destruction::FireSite>> burning;
        const destruction::FireSite* alarm = nullptr;
        float alarmD = 1e9f;
        std::vector<destruction::FireSite> sites = sim.destruction().fireSites();
        for (const destruction::FireSite& f : sites) {
            if (!f.burning)
                continue;
            const float d = glm::length(f.hottest - listener);
            if (d < 400.0f)
                burning.emplace_back(d, f);
            // Detectors sound from ~20 s in until the heat kills them (or the power).
            if (f.since > 20.0f && f.roomsInvolved < 2 && d < alarmD) {
                alarmD = d;
                alarm = &f;
            }
        }
        std::sort(burning.begin(), burning.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        const float muffle = 0.4f + 0.6f * mix.muffle;
        for (size_t i = 0; i < 2; ++i) {
            FireVoice& v = m_buildingFires[i];
            if (i >= burning.size()) {
                v.crackle->gain = 0.0f;
                v.roar->gain = 0.0f;
                continue;
            }
            const auto& [d, f] = burning[i];
            const glm::vec3 off = f.hottest - listener;
            const float big = std::clamp(f.heat / 8.0f, 0.0f, 1.0f); // MW: a room fully involved is ~5-10
            const float near01 = 1.0f / (1.0f + (d / (10.0f + 25.0f * big)) * (d / (10.0f + 25.0f * big)));
            const float pan = d > 0.5f ? glm::dot(off / d, listenerRight) * 0.6f : 0.0f;
            v.crackle->gain = std::min(1.0f, 0.15f + big) * near01 * 1.1f * muffle;
            v.roar->gain = smooth(0.15f, 1.0f, big) * near01 * 1.8f * muffle;
            v.crackle->pan = v.roar->pan = pan;
            v.crackle->cutoffHz = v.roar->cutoffHz = 16000.0f / (1.0f + d / 80.0f);
        }
        if (m_smokeAlarm) {
            const float near01 = alarm ? 1.0f / (1.0f + (alarmD / 9.0f) * (alarmD / 9.0f)) : 0.0f;
            m_smokeAlarm->gain = near01 * 0.9f * muffle;
            if (alarm && alarmD > 0.5f)
                m_smokeAlarm->pan = glm::dot((alarm->hottest - listener) / alarmD, listenerRight) * 0.6f;
        }
    }

    // Gas stations: pool fires roaring, propane relief valves hissing, then roaring as jets.
    {
        const fuel::FuelSystem& fs = sim.fuel();
        std::vector<std::pair<float, std::pair<glm::vec3, float>>> fires; // distance, (where, how big 0..1)
        float valveD = 1e9f, jetD = 1e9f, jetSize = 0.0f;
        glm::vec3 valveAt(0.0f), jetAt(0.0f);
        for (const fuel::Station& st : fs.stations()) {
            const auto& site = world.fuelSites()[size_t(st.site)];
            auto toWorld = [&](const glm::vec3& l) { return fuel::forecourtToWorld(world, site, l); };
            float area = 0.0f;
            glm::vec3 c(0.0f);
            for (const fuel::Pool& p : st.pools)
                if (p.burning) {
                    area += p.area();
                    c += toWorld(p.centre) * p.area();
                }
            if (st.kioskBurning) {
                area += 40.0f;
                c += toWorld((st.layout.kioskMin + st.layout.kioskMax) * 0.5f) * 40.0f;
            }
            if (area > 0.0f) {
                c /= area;
                const float d = glm::length(c - listener);
                if (d < 500.0f)
                    fires.push_back({d, {c, std::clamp(area / 60.0f, 0.1f, 1.0f)}});
            }
            auto valve = [&](const glm::vec3& at, bool lit, float size) {
                const float d = glm::length(at - listener);
                if (lit && d / size < jetD / std::max(jetSize, 0.01f)) {
                    jetD = d;
                    jetAt = at;
                    jetSize = size;
                } else if (!lit && d < valveD) {
                    valveD = d;
                    valveAt = at;
                }
            };
            for (const fuel::Cylinder& cy : st.cylinders)
                if (!cy.gone && cy.venting)
                    valve(toWorld(cy.local), cy.lit, 0.4f);
            if (st.layout.bulkTank && !st.bulk.gone && st.bulk.venting)
                valve(toWorld(st.layout.bulkCentre), st.bulk.lit, 1.0f);
        }
        std::sort(fires.begin(), fires.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < 2; ++i) {
            FireVoice& v = m_fuelFires[i];
            if (i >= fires.size()) {
                v.crackle->gain = v.roar->gain = 0.0f;
                continue;
            }
            const float d = fires[i].first, big = fires[i].second.second;
            const glm::vec3 off = fires[i].second.first - listener;
            const float r = 12.0f + 30.0f * big;
            const float near01 = 1.0f / (1.0f + (d / r) * (d / r));
            v.crackle->gain = (0.3f + 0.5f * big) * near01;
            v.roar->gain = (0.6f + 1.4f * big) * near01;
            v.crackle->pan = v.roar->pan = d > 0.5f ? glm::dot(off / d, listenerRight) * 0.6f : 0.0f;
            v.crackle->cutoffHz = v.roar->cutoffHz = 16000.0f / (1.0f + d / 90.0f);
        }
        auto loop = [&](const std::shared_ptr<LoopVoice>& v, float d, const glm::vec3& at, float reach, float gain) {
            if (!v)
                return;
            if (d > 1e8f) {
                v->gain = 0.0f;
                return;
            }
            v->gain = gain / (1.0f + (d / reach) * (d / reach));
            v->pan = d > 0.5f ? glm::dot((at - listener) / d, listenerRight) * 0.6f : 0.0f;
            v->cutoffHz = 16000.0f / (1.0f + d / 100.0f);
        };
        loop(m_reliefValve, valveD, valveAt, 18.0f, 0.9f);
        loop(m_jetFire, jetD, jetAt, 15.0f + 40.0f * jetSize, 0.7f + 0.8f * jetSize);
        // A hydrant a car sheared off, pouring until the city caps it.
        float gushD = 1e9f;
        glm::vec3 gushAt(0.0f);
        for (const glm::vec3& g : sim.propKnocks().gushers())
            if (const float d = glm::length(g - listener); d < gushD) {
                gushD = d;
                gushAt = g;
            }
        // Summer S10: an opened hydrant (a spray cap's fan hisses; it's far
        // quieter than a wide-open outlet, so it counts as further off).
        for (const city::OpenHydrant& h : sim.openHydrants().open())
            if (const float d = glm::length(h.at - listener) * (h.sprayCap ? 2.2f : 1.0f); d < gushD) {
                gushD = d;
                gushAt = h.at;
            }
        loop(m_hydrantGush, gushD, gushAt, 16.0f, paused ? 0.0f : 1.0f);
    }

    // The El: a train every minute or two when you're near its tracks.
    m_elTimer -= dt;
    if (m_elTimer <= 0.0f) {
        m_elTimer = 70.0f + 90.0f * unit(m_seed);
        const int bx = world.blockX(listener.x), bz = world.blockZ(listener.z);
        const float size = world.settings().blockSize, road = world.roadWidth();
        float best = 1e30f;
        glm::vec3 at(0.0f);
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx) {
                const int x = bx + dx, z = bz + dz;
                const glm::vec2 lo = world.blockMin(x, z);
                if (world.elX(x, z)) { // runs along X on the block's low-Z side
                    const glm::vec3 p(std::clamp(listener.x, lo.x, lo.x + size), 7.0f, lo.y - road * 0.5f);
                    const float d = glm::length(p - listener);
                    if (d < best) { best = d; at = p; }
                }
                if (world.elZ(x, z)) {
                    const glm::vec3 p(lo.x - road * 0.5f, 7.0f, std::clamp(listener.z, lo.y, lo.y + size));
                    const float d = glm::length(p - listener);
                    if (d < best) { best = d; at = p; }
                }
            }
        if (best < 220.0f)
            oneShot(m_el, at, 1.1f * (0.35f + 0.65f * mix.muffle), 0.97f + 0.06f * unit(m_seed), listener, listenerRight, 400.0f);
    }

    // Footsteps: a step lands each half stride cycle.
    auto stepFor = [&](uint32_t id, const LocomotionState& loco, const glm::vec3& feet, float gain, bool inside) {
        Feet& f = m_feet[id];
        const int before = int(std::floor(f.phase / kPi));
        const int now = int(std::floor(loco.phase / kPi));
        const bool moved = f.known && before != now && loco.grounded && loco.speed > 0.35f;
        f.phase = loco.phase;
        f.known = true;
        if (!moved)
            return;
        const bool running = loco.speed > 2.8f;
        const float g = gain * (running ? 1.0f : 0.55f + 0.2f * std::min(1.0f, loco.speed / 1.5f));
        footstep(feet, stepSurfaceAt(world, feet, inside), running, g, listener, listenerRight);
    };
    if (player.state() == Player::State::OnFoot) {
        const float gain = player.crouched() ? 0.18f : 0.5f;
        stepFor(0, player.locomotion(), player.feet(), gain, indoors);
    }
    // The nearest people (a crowd of steps further off is part of the street ambience).
    std::vector<std::pair<float, const Pedestrian*>> near;
    for (const auto& p : sim.pedestrians().people()) {
        const float d = glm::length(p->position - listener);
        if (d < 30.0f)
            near.emplace_back(d, p.get());
    }
    std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (near.size() > 10)
        near.resize(10);
    for (const auto& [d, p] : near)
        stepFor(p->id + 1, p->loco, p->position, 0.32f, insidePlace(world, p->position));
    if (m_feet.size() > 400) { // forget people long gone
        std::unordered_map<uint32_t, Feet> keep;
        for (const auto& [d, p] : near)
            if (auto it = m_feet.find(p->id + 1); it != m_feet.end())
                keep.emplace(it->first, it->second);
        if (auto it = m_feet.find(0); it != m_feet.end())
            keep.emplace(0, it->second);
        m_feet.swap(keep);
    }

    // The animals.
    using wildlife::AnimalState;
    using wildlife::SpeciesId;
    const float night = nightAmount(hour);
    for (const auto& a : sim.wildlife().animals()) {
        const SpeciesId sp = a->species;
        const auto& takes = m_calls[size_t(sp)];
        if (takes.empty() || a->state == AnimalState::Dead)
            continue;
        const float reach = callReach(sp);
        const float dist = glm::length(a->position - listener);
        if (dist > reach)
            continue;
        const int last = m_lastState.count(a->id) ? m_lastState[a->id] : -1;
        m_lastState[a->id] = int(a->state);
        const bool startled = last != int(a->state) &&
                              (a->state == AnimalState::Alert || a->state == AnimalState::Flee);
        const bool angry = a->state == AnimalState::Attack || a->state == AnimalState::Chase;
        float& next = m_nextCall.try_emplace(a->id, 5.0f + 40.0f * unit(m_seed)).first->second;
        next -= dt;
        bool call = false;
        float gain = 1.0f;
        switch (sp) {
        case SpeciesId::Wolf: // the pack's leader howls, mostly at night
            call = (a->leader || a->group < 0) && next <= 0.0f && unit(m_seed) < 0.25f + 0.75f * night;
            if (next <= 0.0f) next = 45.0f + 60.0f * unit(m_seed);
            break;
        case SpeciesId::Coyote:
            call = next <= 0.0f && unit(m_seed) < 0.15f + 0.85f * night;
            if (next <= 0.0f) next = 50.0f + 90.0f * unit(m_seed);
            break;
        case SpeciesId::Elk: // bulls bugle
            call = a->male && next <= 0.0f;
            if (next <= 0.0f) next = 35.0f + 60.0f * unit(m_seed);
            break;
        case SpeciesId::RedFox:
            call = next <= 0.0f && unit(m_seed) < night;
            if (next <= 0.0f) next = 70.0f + 120.0f * unit(m_seed);
            break;
        case SpeciesId::Boar: // grunting as they root about, squealing when chased or charging
            call = next <= 0.0f;
            if (next <= 0.0f) next = (angry || startled ? 1.5f : 6.0f) + 8.0f * unit(m_seed);
            gain = angry ? 1.0f : 0.6f;
            break;
        case SpeciesId::BlackBear: // only when it's had enough of you
            call = (angry || (startled && a->threatIsPlayer)) && next <= 0.0f;
            if (call) next = 5.0f + 5.0f * unit(m_seed);
            break;
        default:
            if (const CallRule* rule = rosterRule(sp)) {
                if (rule->angryOnly) {
                    call = (angry || (startled && a->threatIsPlayer)) && next <= 0.0f;
                    if (call) next = rule->gapMin + (rule->gapMax - rule->gapMin) * unit(m_seed);
                } else {
                    const float when = rule->night >= 0.0f ? 1.0f - rule->night * (1.0f - night) : 1.0f - night;
                    call = next <= 0.0f && (unit(m_seed) < when || angry);
                    if (next <= 0.0f) next = rule->gapMin + (rule->gapMax - rule->gapMin) * unit(m_seed);
                }
                gain = angry ? 1.0f : 0.8f;
            }
            break;
        }
        if (!call)
            continue;
        const float pitch = (a->legendary >= 0 ? 0.9f : 1.0f) * (0.95f + 0.1f * unit(m_seed));
        oneShot(takes, a->position + glm::vec3(0, 1.0f, 0), gain * (0.4f + 0.6f * mix.muffle), pitch, listener,
                listenerRight, reach);
        ++m_callsPlayed;
    }
    // Birds: each flock near enough calls now and then (owls only at night,
    // crows and parrots chattier), mostly while flying.
    {
        std::unordered_map<int, std::pair<float, const wildlife::Bird*>> nearest; // flock -> nearest live bird
        for (const wildlife::Bird& b : sim.wildlife().birds()) {
            if (b.dead)
                continue;
            const float d = glm::length(b.position - listener);
            auto it = nearest.find(b.flock);
            if (it == nearest.end() || d < it->second.first)
                nearest[b.flock] = {d, &b};
        }
        for (const auto& [flock, nb] : nearest) {
            const auto& [d, b] = nb;
            const auto& takes = m_birdCalls[size_t(b->kind)];
            using wildlife::BirdKind;
            const bool loud = b->kind == BirdKind::Goose || b->kind == BirdKind::Crane || b->kind == BirdKind::Peafowl;
            const float reach = loud ? 700.0f : 300.0f;
            if (takes.empty() || d > reach)
                continue;
            float& next = m_nextBirdCall.try_emplace(flock, 2.0f + 10.0f * unit(m_seed)).first->second;
            next -= dt;
            if (next > 0.0f)
                continue;
            const bool chatty = b->kind == BirdKind::Crow || b->kind == BirdKind::Parakeet || b->kind == BirdKind::Macaw ||
                                b->kind == BirdKind::Goose || b->kind == BirdKind::Gull || b->kind == BirdKind::Mallard;
            next = (chatty ? 3.0f : 10.0f) + (chatty ? 8.0f : 25.0f) * unit(m_seed) + (b->landed ? 8.0f : 0.0f);
            const bool owl = b->kind == BirdKind::Owl;
            if ((owl && night < 0.5f) || (!owl && b->kind == BirdKind::Cardinal && night > 0.5f))
                continue;
            oneShot(takes, b->position, 0.7f * (0.4f + 0.6f * mix.muffle), 0.95f + 0.1f * unit(m_seed), listener, listenerRight,
                    reach);
            ++m_callsPlayed;
        }
        if (m_nextBirdCall.size() > 200)
            m_nextBirdCall.clear();
    }

    // Snakes: a rattlesnake rattles while it's coiled and warning you; the others hiss.
    for (const wildlife::Snake& sn : sim.wildlife().snakes()) {
        if (sn.state == wildlife::SnakeState::Dead)
            continue;
        const glm::vec3 head = sn.points[0];
        if (glm::length(head - listener) > 30.0f)
            continue;
        float& next = m_nextSnakeSound.try_emplace(sn.id, 0.0f).first->second;
        next -= dt;
        const bool warning = sn.state == wildlife::SnakeState::Coil || sn.state == wildlife::SnakeState::Strike || sn.rattle > 0.3f;
        if (!warning || next > 0.0f)
            continue;
        const bool rattler = sn.kind == wildlife::SnakeKind::TimberRattler;
        const auto& takes = rattler ? m_rattle : m_hiss;
        if (takes.empty())
            continue;
        oneShot(takes, head, rattler ? 0.8f : 0.6f, 0.95f + 0.1f * unit(m_seed), listener, listenerRight, 40.0f);
        next = rattler ? 1.2f : 2.5f + 2.0f * unit(m_seed);
    }
    if (m_nextSnakeSound.size() > 100)
        m_nextSnakeSound.clear();

    if (m_lastState.size() > 2000) {
        m_lastState.clear();
        m_nextCall.clear();
    }

    people(sim, listener, listenerRight, dt);
    powerGear(sim, listener, listenerRight);
}

float WorldAudio::humGain() const
{
    return m_hum ? m_hum->gain.load() : 0.0f;
}

// People falling, screaming and running.
void WorldAudio::people(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, float dt)
{
    using State = Pedestrian::State;
    m_screamWait -= dt;
    m_panicWait -= dt;
    // Bodies on their way down land a moment after they go limp.
    for (auto it = m_falls.begin(); it != m_falls.end();) {
        it->in -= dt;
        if (it->in > 0.0f) {
            ++it;
            continue;
        }
        oneShot(m_bodyFall, it->at, it->gain, 0.92f + 0.16f * unit(m_seed), listener, right, 45.0f);
        ++m_bodyFalls;
        it = m_falls.erase(it);
    }
    auto fall = [&](const glm::vec3& at, float gain) {
        if (glm::length(at - listener) < 45.0f && m_falls.size() < 8)
            m_falls.push_back({at, 0.45f + 0.35f * unit(m_seed), gain});
    };
    // You.
    {
        const int state = int(sim.player().state());
        const auto it = m_pedState.find(0);
        if (it != m_pedState.end() && it->second != state && sim.player().state() == Player::State::Ragdoll)
            fall(sim.player().feet(), 0.9f);
        m_pedState[0] = state;
    }
    for (const auto& p : sim.pedestrians().people()) {
        const int state = int(p->state);
        const auto it = m_pedState.find(p->id + 1);
        const int last = it == m_pedState.end() ? -1 : it->second;
        m_pedState[p->id + 1] = state;
        if (last < 0 || last == state)
            continue;
        const float d = glm::length(p->position - listener);
        if (p->state == State::Ragdoll && State(last) != State::Carried)
            fall(p->position, 0.75f);
        if (p->state == State::Fleeing && State(last) != State::Fleeing && State(last) != State::Cowering) {
            m_flights.push_back({m_time, p->position});
            // Not everyone screams; one at a time, so it never turns into a chorus.
            if (d < 70.0f && m_screamWait <= 0.0f && unit(m_seed) < 0.45f) {
                oneShot(m_scream, p->position + glm::vec3(0, 1.6f, 0), 0.8f, 0.94f + 0.12f * unit(m_seed), listener, right, 90.0f);
                ++m_screams;
                m_screamWait = 1.2f + 1.5f * unit(m_seed);
            }
        }
    }
    // A crowd breaking and running together: five or more within a few seconds.
    m_flights.erase(std::remove_if(m_flights.begin(), m_flights.end(), [&](const auto& f) { return m_time - f.first > 3.0f; }),
                    m_flights.end());
    if (m_flights.size() >= 5 && m_panicWait <= 0.0f) {
        glm::vec3 centre(0.0f);
        for (const auto& f : m_flights)
            centre += f.second;
        centre /= float(m_flights.size());
        if (glm::length(centre - listener) < 90.0f) {
            oneShot(m_crowdPanic, centre, 0.7f, 1.0f, listener, right, 120.0f);
            ++m_crowdPanics;
            m_panicWait = 25.0f;
            m_flights.clear();
        }
    }
    if (m_pedState.size() > 1500) // forget people long gone
        m_pedState.clear();
}

// Sparks off broken power gear; the transformers' hum near a working substation.
void WorldAudio::powerGear(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right)
{
    float newest = m_lastSpark;
    for (const auto& [at, t] : sim.powerSparks()) {
        if (t <= m_lastSpark)
            continue;
        newest = std::max(newest, t);
        if (glm::length(at - listener) < 80.0f) {
            oneShot(m_spark, at, 0.8f, 0.9f + 0.2f * unit(m_seed), listener, right, 80.0f);
            ++m_sparks;
        }
    }
    m_lastSpark = newest;
    if (!m_hum)
        return;
    float hum = 0.0f;
    for (const power::Substation& st : sim.grid().substations()) {
        if (!st.site || st.state != power::Substation::State::Online || st.tripped)
            continue;
        const float d = glm::length(glm::vec2(listener.x, listener.z) - st.site->centre);
        hum = std::max(hum, smooth(55.0f, 8.0f, d));
    }
    m_hum->gain = hum * 0.55f;
}

void WorldAudio::neon(const std::vector<redline::neon::NoisyTube>& tubes, const glm::vec3& listener, const glm::vec3& right,
                      bool paused)
{
    using redline::neon::State;
    size_t voice = 0;
    for (size_t i = 0; i < tubes.size(); ++i) {
        const redline::neon::NoisyTube& t = tubes[i];
        const float d = glm::length(t.position - listener);
        // The buzz follows the tube: a failing one buzzes only while it's struggling on.
        if (voice < m_neonBuzz.size() && m_neonBuzz[voice] && t.level > 0.02f && d < 25.0f) {
            const float loud = t.state == State::Buzz ? 0.5f : 0.3f;
            const float g = paused ? 0.0f : loud * std::sqrt(std::max(t.length, 0.3f)) * t.level / (1.0f + (d / 2.5f) * (d / 2.5f));
            placeLoop(*m_neonBuzz[voice], 0x4e30400000ull + voice, t.position, listener, right, g, 1.9f, 20000.0f,
                      14000.0f / (1.0f + d / 40.0f));
            ++voice;
        }
        // A failing tube striking on: a short electric fizz.
        if (i < m_neonLast.size()) {
            if (!paused && t.state == State::Failing && t.level > 0.5f && m_neonLast[i] < 0.2f && d < 30.0f)
                oneShot(m_spark, t.position, 0.22f, 1.5f + 0.3f * unit(m_seed), listener, right, 30.0f);
            m_neonLast[i] = t.level;
        }
    }
    for (; voice < m_neonBuzz.size(); ++voice)
        if (m_neonBuzz[voice])
            m_neonBuzz[voice]->gain = 0.0f;
}

void WorldAudio::doors(const PlaceSystem& places, const glm::vec3& listener, const glm::vec3& right, float dt)
{
    const auto& all = places.places();
    // The loops this frame: the nearest roller doors running, the drill, the bell.
    struct Running {
        float d = 1e9f;
        glm::vec3 at{0.0f};
        uint32_t key = 0;
    };
    std::array<Running, 2> rollers{};
    Running drill, bell;
    for (size_t pi = 0; pi < all.size(); ++pi) {
        const PlaceState& place = all[pi];
        const auto& specs = place.design.doors;
        for (size_t di = 0; di < place.doors.size() && di < specs.size() && di < 64; ++di) {
            const DoorSpec& spec = specs[di];
            const uint32_t key = uint32_t(pi * 64 + di);
            const float openNow = place.doors[di].open;
            if (spec.style != DoorSpec::Style::Swing) {
                // Roller doors and the vault: heard while they move.
                const auto last = m_doorLast.find(key);
                const float was = last == m_doorLast.end() ? openNow : last->second;
                m_doorLast[key] = openNow;
                const bool moving = std::abs(openNow - was) > 1e-5f && dt > 0.0f;
                bool& wasMoving = m_doorMoving[key];
                const glm::vec3 at = spec.style == DoorSpec::Style::Overhead
                                         ? spec.hinge - glm::vec3(0, spec.height * 0.5f, 0) + spec.outward * 0.3f
                                         : spec.hinge + spec.along * (spec.width * 0.5f) + glm::vec3(0, 1.0f, 0);
                const float d = glm::length(at - listener);
                if (moving != wasMoving && d < 60.0f) {
                    const bool opening = openNow > was;
                    if (spec.style == DoorSpec::Style::Overhead) {
                        // The motor clunks in; at either end the slats bang home.
                        oneShot(moving ? m_rollerStart : m_rollerStop, at, 0.75f, 0.95f + 0.1f * unit(m_seed), listener, right, 60.0f);
                    } else if (moving) {
                        // Tonnes of steel on its hinges: opening, or swung shut again.
                        oneShot(m_vaultSwing, at, 0.9f, opening ? 0.92f : 0.8f, listener, right, 60.0f);
                    }
                    ++m_doorSounds;
                }
                wasMoving = moving;
                if (moving && spec.style == DoorSpec::Style::Overhead) {
                    if (d < rollers[0].d) {
                        rollers[1] = rollers[0];
                        rollers[0] = {d, at, key};
                    } else if (d < rollers[1].d) {
                        rollers[1] = {d, at, key};
                    }
                }
                continue;
            }
            const bool open = openNow > 0.08f;
            const auto it = m_doorOpenNow.find(key);
            m_doorOpenNow[key] = open;
            if (it == m_doorOpenNow.end() || it->second == open)
                continue;
            const glm::vec3 at = spec.hinge + spec.along * (spec.width * 0.5f) + glm::vec3(0, 1.0f, 0);
            if (glm::length(at - listener) > 35.0f)
                continue;
            oneShot(open ? m_doorOpen : m_doorClose, at, spec.glass ? 0.5f : 0.7f, 0.95f + 0.1f * unit(m_seed), listener, right, 35.0f);
            ++m_doorSounds;
            if (open && spec.glass && spec.autoOpen && !m_shopBell.empty())
                oneShot(m_shopBell, at + glm::vec3(0, 1.0f, 0), 0.45f, 1.0f, listener, right, 30.0f);
        }
        // The vault: where its door is (the drill sits on the time lock).
        glm::vec3 vaultAt(0.0f);
        bool hasVault = false;
        for (const Spot& spot : place.design.spots)
            if (spot.kind == SpotKind::VaultDoor) {
                vaultAt = spot.position + glm::vec3(0, 1.1f, 0);
                hasVault = true;
                break;
            }
        if (!hasVault)
            continue;
        const float d = glm::length(vaultAt - listener);
        bool& wasOpen = m_vaultWasOpen[uint32_t(pi)];
        if (place.vaultOpen && !wasOpen && d < 60.0f) {
            oneShot(m_vaultLock, vaultAt, 0.9f, 0.9f, listener, right, 60.0f); // the bolts draw back
            ++m_doorSounds;
        }
        wasOpen = place.vaultOpen;
        if (place.drill >= 0.0f && !place.vaultOpen && d < drill.d)
            drill = {d, vaultAt, uint32_t(pi)};
        // The bell rings from the moment the drill goes on, for up to ten minutes.
        float& rung = m_bellFor[uint32_t(pi)];
        if (place.bell && place.alarm) {
            rung += dt;
            if (rung < 600.0f && d < bell.d)
                bell = {d, vaultAt + glm::vec3(0, 1.4f, 0), uint32_t(pi)};
        } else {
            rung = 0.0f;
        }
    }
    for (size_t i = 0; i < m_rollerRun.size(); ++i) {
        const Running& r = rollers[i];
        if (r.d < 60.0f)
            placeLoop(*m_rollerRun[i], 0x2011e7000000ull + r.key, r.at, listener, right, 0.6f / (1.0f + (r.d / 9.0f) * (r.d / 9.0f)),
                      1.0f, 20000.0f, 16000.0f / (1.0f + r.d / 80.0f));
        else
            m_rollerRun[i]->gain = 0.0f;
    }
    if (drill.d < 70.0f)
        placeLoop(*m_drill, 0xd2111000000ull + drill.key, drill.at, listener, right, 0.7f / (1.0f + (drill.d / 8.0f) * (drill.d / 8.0f)),
                  1.0f, 20000.0f, 16000.0f / (1.0f + drill.d / 80.0f));
    else
        m_drill->gain = 0.0f;
    // A real alarm bell carries: heard down the block.
    if (bell.d < 250.0f)
        placeLoop(*m_alarmBell, 0xbe11000000ull + bell.key, bell.at, listener, right, 0.8f / (1.0f + (bell.d / 25.0f) * (bell.d / 25.0f)),
                  1.0f, 20000.0f, 16000.0f / (1.0f + bell.d / 120.0f));
    else
        m_alarmBell->gain = 0.0f;
}

void WorldAudio::placeSounds(const std::vector<PlaceSound>& sounds, const glm::vec3& listener, const glm::vec3& right)
{
    for (const PlaceSound& s : sounds) {
        switch (s.kind) {
        case PlaceSoundKind::TillOpen:
            oneShot(m_tillOpen, s.at, 0.7f, 0.95f + 0.1f * unit(m_seed), listener, right, 30.0f);
            break;
        case PlaceSoundKind::Sale: {
            // Beep, the drawer springs, the receipt chatters out of the printer.
            float after = 0.0f;
            if (s.scan && !m_scan.empty()) {
                oneShot(m_scan, s.at, 0.5f, 1.0f, listener, right, 25.0f);
                after = 0.45f;
            }
            const glm::vec3 d = s.at - listener;
            if (glm::length(d) < 30.0f) {
                for (int k = 0; k < 2; ++k) {
                    const auto& takes = k == 0 ? m_tillOpen : m_receipt;
                    if (takes.empty())
                        continue;
                    OneShotVoice::Params p = placedOneShot(s.at, listener, right, k == 0 ? 0.6f : 0.35f,
                                                           0.97f + 0.06f * unit(m_seed), 14000.0f);
                    p.delay += after + (k == 0 ? 0.0f : 0.5f);
                    if (p.gain > 0.002f)
                        m_device.add(std::make_shared<OneShotVoice>(takes[hashStep(m_seed) % takes.size()], p));
                }
            }
            break;
        }
        case PlaceSoundKind::SafeOpen:
            oneShot(m_vaultLock, s.at, 0.6f, 1.15f, listener, right, 30.0f); // a smaller lock than the vault's
            break;
        }
        ++m_tillSounds;
    }
}

float WorldAudio::rollerGain() const
{
    float g = 0.0f;
    for (const auto& r : m_rollerRun)
        g = std::max(g, r->gain.load());
    return g;
}
float WorldAudio::drillGain() const { return m_drill->gain.load(); }
float WorldAudio::alarmBellGain() const { return m_alarmBell->gain.load(); }

bool renderWorldAudioDemo(const std::string& path)
{
    redline::audio::AudioDevice mixer(false);
    const int sr = int(mixer.sampleRate());
    SoundBank& bank = SoundBank::shared();
    std::vector<float> all, block(size_t(512 * 2));
    auto run = [&](float seconds) {
        for (int b = 0; b < int(seconds * float(sr) / 512.0f); ++b) {
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            all.insert(all.end(), block.begin(), block.end());
        }
    };
    uint32_t seed = 77;
    // Each ambience bed for a few seconds, crossfading into the next.
    std::vector<std::shared_ptr<LoopVoice>> beds;
    for (int i = 0; i < kAmbienceBeds; ++i)
        if (ClipPtr c = bank.get(ambienceName(AmbienceBed(i)))) {
            beds.push_back(std::make_shared<LoopVoice>(c));
            mixer.add(beds.back());
        }
    for (size_t i = 0; i < beds.size(); ++i) {
        for (size_t j = 0; j < beds.size(); ++j)
            beds[j]->gain = j == i ? 0.9f : 0.0f;
        run(7.0f);
    }
    for (auto& b : beds)
        b->gain = 0.0f;
    // Footsteps on each surface: walking, then running, over a quiet city bed.
    if (!beds.empty())
        beds[0]->gain = 0.25f;
    for (int s = 0; s < int(StepSurface::Count); ++s)
        for (int r = 0; r < 2; ++r) {
            if (StepSurface(s) == StepSurface::Sand && r == 1)
                continue;
            const auto takes = bank.takes(std::string("steps/") + stepSurfaceName(StepSurface(s)) + (r ? "_run" : "_walk"));
            for (int k = 0; k < 8 && !takes.empty(); ++k) {
                OneShotVoice::Params p;
                p.gain = r ? 0.6f : 0.45f;
                p.pitch = 0.94f + 0.12f * unit(seed);
                p.pan = (k % 2 ? 0.08f : -0.08f);
                mixer.add(std::make_shared<OneShotVoice>(takes[hashStep(seed) % takes.size()], p));
                run(r ? 0.34f : 0.52f);
            }
            run(0.4f);
        }
    if (!beds.empty())
        beds[0]->gain = 0.0f;
    // The El overhead, then every animal (over the night bed).
    for (const ClipPtr& c : bank.takes("amb/el_train")) {
        OneShotVoice::Params p;
        p.gain = 0.9f;
        mixer.add(std::make_shared<OneShotVoice>(c, p));
        run(c->seconds() + 0.5f);
    }
    if (beds.size() > size_t(AmbienceBed::Night))
        beds[size_t(AmbienceBed::Night)]->gain = 0.5f;
    for (int s = 0; s < wildlife::kSpeciesCount; ++s) {
        const char* name = callName(wildlife::SpeciesId(s));
        if (!name)
            continue;
        for (const ClipPtr& c : bank.takes(name)) {
            OneShotVoice::Params p;
            p.gain = 0.8f;
            mixer.add(std::make_shared<OneShotVoice>(c, p));
            run(std::min(c->seconds(), 9.0f) + 0.4f);
        }
    }
    for (int k = 0; k < wildlife::kBirdKindCount; ++k)
        if (const char* name = birdCallName(wildlife::BirdKind(k)))
            for (const ClipPtr& c : bank.takes(name)) {
                OneShotVoice::Params p;
                p.gain = 0.7f;
                mixer.add(std::make_shared<OneShotVoice>(c, p));
                run(std::min(c->seconds(), 4.0f) + 0.3f);
                break; // one call each
            }
    for (const char* name : {"snakes/rattle", "snakes/hiss"})
        for (const ClipPtr& c : bank.takes(name)) {
            OneShotVoice::Params p;
            p.gain = 0.7f;
            mixer.add(std::make_shared<OneShotVoice>(c, p));
            run(std::min(c->seconds(), 4.0f) + 0.3f);
        }
    if (beds.size() > size_t(AmbienceBed::Night))
        beds[size_t(AmbienceBed::Night)]->gain = 0.0f;
    // A pistol shot in the open, then in a street, an alley, a room and a stairwell.
    const auto pistol = bank.takes("guns/pistol");
    for (const char* space : {"", "guns/tail_street", "guns/tail_alley", "guns/tail_room", "guns/tail_stairwell"}) {
        if (pistol.empty())
            break;
        OneShotVoice::Params p;
        p.gain = 0.7f;
        mixer.add(std::make_shared<OneShotVoice>(pistol[0], p));
        for (const ClipPtr& c : *space ? bank.takes(space) : bank.takes("guns/distant")) {
            OneShotVoice::Params t;
            t.gain = *space ? 0.45f : 0.2f;
            t.delay = *space ? 0.004f : 0.045f;
            mixer.add(std::make_shared<OneShotVoice>(c, t));
            break;
        }
        run(2.5f);
    }
    // A car fire taking hold, then going up; a blast far off.
    {
        auto crackle = std::make_shared<LoopVoice>(bank.get("fire/car_fire"));
        auto roar = std::make_shared<LoopVoice>(bank.get("fire/large_fire"));
        mixer.add(crackle);
        mixer.add(roar);
        crackle->gain = 0.6f;
        run(4.0f);
        roar->gain = 0.8f;
        run(4.0f);
        for (const ClipPtr& c : bank.takes("fire/explosion")) {
            OneShotVoice::Params p;
            p.gain = 0.9f;
            mixer.add(std::make_shared<OneShotVoice>(c, p));
            run(std::min(c->seconds(), 6.0f));
        }
        crackle->gain = 0.0f;
        roar->gain = 0.0f;
        for (const ClipPtr& c : bank.takes("fire/explosion_far")) {
            OneShotVoice::Params p;
            p.gain = 0.9f;
            mixer.add(std::make_shared<OneShotVoice>(c, p));
            run(c->seconds());
        }
    }
    // People and things: doors (and a shop bell), a body falling, screams, a
    // crowd breaking and running; a substation humming and sparking.
    {
        auto play = [&](const char* name, float gain, float after) {
            for (const ClipPtr& c : bank.takes(name)) {
                OneShotVoice::Params p;
                p.gain = gain;
                mixer.add(std::make_shared<OneShotVoice>(c, p));
                run(after > 0.0f ? after : c->seconds() + 0.3f);
            }
        };
        if (!beds.empty())
            beds[0]->gain = 0.25f;
        play("doors/open", 0.8f, 0.0f);
        play("doors/close", 0.8f, 0.0f);
        play("doors/shop_bell", 0.6f, 2.5f);
        play("people/body_fall", 0.9f, 0.0f);
        play("people/scream", 0.8f, 0.0f);
        play("people/crowd_panic", 0.8f, 6.0f);
        if (!beds.empty())
            beds[0]->gain = 0.0f;
        auto hum = std::make_shared<LoopVoice>(bank.get("power/hum"));
        mixer.add(hum);
        hum->gain = 0.6f;
        run(3.0f);
        play("power/spark", 0.8f, 0.0f);
        hum->gain = 0.0f;
    }
    run(1.0f);
    return redline::audio::writeWav(path, all, sr);
}

// Audio A3's sound gaps, one after another (for hearing them without the game):
// a car on a dry road, then the road wet (rain on), cars throwing spray going
// by, a flat tyre flapping; a roller shutter going up; the bank job (the drill
// on the time lock, the alarm bell, the bolts drawing back, the vault door);
// a sale rung up; and the animals that had no voice.
bool renderSoundGapsDemo(const std::string& path)
{
    redline::audio::AudioDevice mixer(false);
    const int sr = int(mixer.sampleRate());
    SoundBank& bank = SoundBank::shared();
    std::vector<float> all, block(size_t(512 * 2));
    auto run = [&](float seconds) {
        for (int b = 0; b < int(seconds * float(sr) / 512.0f); ++b) {
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            all.insert(all.end(), block.begin(), block.end());
        }
    };
    auto loop = [&](const char* name) {
        auto v = std::make_shared<LoopVoice>(bank.get(name));
        v->gain = 0.0f;
        mixer.add(v);
        return v;
    };
    auto play = [&](const char* name, float gain, float pan, float pitch, float after, int only = -1) {
        const auto takes = bank.takes(name);
        for (size_t k = 0; k < takes.size(); ++k) {
            if (only >= 0 && int(k) != only)
                continue;
            OneShotVoice::Params p;
            p.gain = gain;
            p.pan = pan;
            p.pitch = pitch;
            mixer.add(std::make_shared<OneShotVoice>(takes[k], p));
            run(after > 0.0f ? after : takes[k]->seconds() + 0.3f);
        }
    };
    // Driving: dry, then the rain comes and the road hisses.
    auto road = loop("cars/road"), wet = loop("cars/road_wet"), rain = loop("weather/rain_heavy");
    road->gain = 0.6f;
    run(4.0f);
    for (int i = 0; i <= 40; ++i) {
        const float w = float(i) / 40.0f;
        road->gain = 0.6f * (1.0f - 0.55f * w);
        wet->gain = 0.6f * w * 1.2f;
        rain->gain = 0.35f * w;
        run(0.1f);
    }
    run(4.0f);
    road->gain = wet->gain = 0.0f;
    // Standing at the kerb in the rain: cars going by on the wet road.
    play("cars/wet_pass", 0.9f, 0.0f, 1.0f, 0.0f, 0);
    play("cars/wet_pass", 0.9f, 0.0f, 1.0f, 0.0f, 4);
    rain->gain = 0.0f;
    // A flat: flapping faster as the car speeds up.
    auto flap = loop("cars/tyre_flap");
    for (int i = 0; i <= 50; ++i) {
        flap->gain = 0.6f;
        flap->pitch = 0.4f + 1.4f * float(i) / 50.0f;
        run(0.1f);
    }
    flap->gain = 0.0f;
    run(0.5f);
    // A roller shutter going up (2.2 s, as in the game), and down again.
    auto roller = loop("doors/roller_run");
    for (int pass = 0; pass < 2; ++pass) {
        play("doors/roller_start", 0.8f, 0.2f, 1.0f, 0.4f);
        roller->gain = 0.6f;
        run(2.2f);
        roller->gain = 0.0f;
        play("doors/roller_stop", 0.8f, 0.2f, 1.0f, 1.5f);
    }
    // The bank job.
    auto drill = loop("shop/vault_drill"), bell = loop("shop/alarm_bell");
    drill->gain = 0.6f;
    run(1.5f);
    bell->gain = 0.35f;
    run(5.0f);
    drill->gain = 0.0f;
    play("doors/vault_lock", 0.9f, -0.1f, 0.9f, 1.6f, 0);
    play("doors/vault_swing", 0.9f, -0.1f, 0.92f, 0.0f);
    run(2.0f);
    bell->gain = 0.0f;
    run(0.5f);
    // A sale at the convenience store.
    play("shop/scan", 0.5f, 0.0f, 1.0f, 0.45f);
    play("shop/till_open", 0.6f, 0.0f, 1.0f, 0.5f);
    play("shop/receipt", 0.4f, 0.1f, 1.0f, 0.0f);
    // New voices in the wild.
    for (const char* a : {"animals/groundhog", "animals/porcupine", "animals/rhino", "birds/heron", "birds/ostrich"})
        play(a, 0.8f, 0.0f, 1.0f, 0.0f);
    run(1.0f);
    return redline::audio::writeWav(path, all, sr);
}

} // namespace sandbox
