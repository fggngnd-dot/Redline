#include "Roadside.h"

#include "Rhythms.h"

#include "World.h"
#include "roads/RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::wildlife {

namespace {

float gauss(float x, float mid, float width)
{
    const float t = (x - mid) / width;
    return std::exp(-t * t);
}

// The hour difference a..b on a 24 h clock (-12..12).
float hourDiff(float a, float b)
{
    float d = std::fmod(a - b + 36.0f, 24.0f) - 12.0f;
    return d;
}

bool isDeer(SpeciesId id)
{
    return id == SpeciesId::Whitetail || id == SpeciesId::MuleDeer || id == SpeciesId::Elk || id == SpeciesId::Moose;
}

} // namespace

RoadSpot nearestRoad(const World& world, glm::vec2 p, float maxDistance)
{
    RoadSpot best;
    const float pitch = world.pitch(), rw = world.roadWidth();
    const int n = world.blocksPerSide();
    const glm::vec2 o = world.origin();
    const int bx = world.blockX(p.x), bz = world.blockZ(p.y);
    const int reach = int(std::ceil(maxDistance / pitch)) + 1;
    auto consider = [&](RoadKind k, glm::vec2 point, glm::vec2 along, float half, bool highway) {
        if (k == RoadKind::None || k == RoadKind::Bridge)
            return;
        const float d = glm::distance(p, point);
        if (d > maxDistance || d >= best.distance)
            return;
        best.found = true;
        best.point = point;
        best.along = along;
        best.halfWidth = half;
        best.distance = d;
        best.highway = highway;
        best.town = k == RoadKind::Street;
    };
    if (bx >= 0 && bz >= 0 && bx < n && bz < n) {
        // Roads along X (grid lines of constant Z) in this column, and along Z in this row.
        for (int line = std::max(0, bz - reach); line <= std::min(n, bz + reach); ++line) {
            const float zc = o.y + float(line) * pitch + rw * 0.5f;
            consider(world.roadX(bx, line), {p.x, zc}, {1.0f, 0.0f}, rw * 0.5f, false);
        }
        for (int line = std::max(0, bx - reach); line <= std::min(n, bx + reach); ++line) {
            const float xc = o.x + float(line) * pitch + rw * 0.5f;
            consider(world.roadZ(line, bz), {xc, p.y}, {0.0f, 1.0f}, rw * 0.5f, false);
        }
    }
    // The highways.
    const roads::RoadNetwork& net = world.roads();
    const roads::RoadNetwork::Hit h = net.nearest(p, std::min(maxDistance, best.distance));
    if (h.route >= 0 && h.distance < best.distance) {
        const roads::Route& r = net.routes()[size_t(h.route)];
        const roads::RouteSample s = r.at(h.s);
        if (!s.raised && !s.sunk && std::abs(s.deck - s.ground) < 2.5f)
            consider(RoadKind::Country, h.point, s.dir, r.halfWidth, true);
    }
    return best;
}

bool onRoad(const World& world, glm::vec2 p, float margin)
{
    const RoadSpot r = nearestRoad(world, p, 60.0f);
    if (!r.found)
        return false;
    // Across the road only (the grid roads' "nearest point" is straight across).
    const glm::vec2 d = p - r.point;
    const float across = std::abs(d.x * r.along.y - d.y * r.along.x);
    return across < r.halfWidth + margin;
}

float crossingMonth(SpeciesId id, float dayOfYear)
{
    // Deer: share of the year's crashes by month (Midwest DOT counts) x 12.
    static const float deer[12] = {0.70f, 0.50f, 0.45f, 0.45f, 0.80f, 0.85f, 0.55f, 0.60f, 0.70f, 1.55f, 2.20f, 1.05f};
    // Everything else: busy when it's warm, the young dispersing in late summer and autumn.
    static const float small[12] = {0.35f, 0.40f, 0.75f, 1.05f, 1.30f, 1.30f, 1.25f, 1.25f, 1.25f, 1.30f, 0.95f, 0.55f};
    const float d = std::clamp(dayOfYear, 1.0f, 365.0f);
    // Months as a smooth curve: day 15 of each month is that month's value.
    const float m = (d - 15.0f) / (365.0f / 12.0f);
    const int i0 = int(std::floor(m));
    const float t = m - float(i0);
    const float* tab = isDeer(id) ? deer : small;
    const float a = tab[(i0 % 12 + 12) % 12], b = tab[((i0 + 1) % 12 + 12) % 12];
    float v = a + (b - a) * t;
    // Turtles cross in May and June to lay their eggs, hardly at all otherwise.
    if (id == SpeciesId::SnappingTurtle)
        v = 0.1f + 3.2f * gauss(d, 160.0f, 22.0f);
    return v;
}

float crossingHour(SpeciesId id, float hour, float dayOfYear)
{
    const float rise = sunrise(dayOfYear), set = sunset(dayOfYear);
    if (isDeer(id)) {
        // Most deer crashes in the two hours after sunset, a second peak around sunrise.
        const float evening = gauss(hourDiff(hour, set + 0.9f), 0.0f, 1.2f);
        const float morning = gauss(hourDiff(hour, rise + 0.2f), 0.0f, 0.9f);
        const float night = (hour > set + 2.0f || hour < rise - 1.0f) ? 0.45f : 0.0f;
        return 0.15f + 3.4f * evening + 1.9f * morning + night;
    }
    // Others go by their own hours.
    return 0.15f + 1.6f * activityAt(id, hour, dayOfYear);
}

float crossingChance(SpeciesId id, float hour, float dayOfYear)
{
    float base = 0.0f;
    switch (id) {
    case SpeciesId::Whitetail: base = 0.22f; break;
    case SpeciesId::MuleDeer: base = 0.16f; break;
    case SpeciesId::Elk: base = 0.12f; break;
    case SpeciesId::Moose: base = 0.08f; break;
    case SpeciesId::Coyote: base = 0.18f; break;
    case SpeciesId::RedFox:
    case SpeciesId::GrayFox: base = 0.14f; break;
    case SpeciesId::Raccoon:
    case SpeciesId::Opossum:
    case SpeciesId::Skunk: base = 0.2f; break;
    case SpeciesId::Squirrel: base = 0.25f; break;
    case SpeciesId::Cottontail:
    case SpeciesId::Jackrabbit: base = 0.14f; break;
    case SpeciesId::Groundhog:
    case SpeciesId::Armadillo:
    case SpeciesId::Porcupine:
    case SpeciesId::Badger: base = 0.1f; break;
    case SpeciesId::Bobcat:
    case SpeciesId::BlackBear:
    case SpeciesId::Boar:
    case SpeciesId::WildHorse:
    case SpeciesId::Burro: base = 0.08f; break;
    case SpeciesId::Beaver:
    case SpeciesId::Otter:
    case SpeciesId::SnappingTurtle: base = 0.06f; break;
    default: return 0.0f;
    }
    if (hour < 0.0f || dayOfYear < 0.0f)
        return base;
    return std::clamp(base * crossingMonth(id, dayOfYear) * crossingHour(id, hour, dayOfYear), 0.0f, 0.85f);
}

bool freezesInLights(SpeciesId id)
{
    switch (id) {
    case SpeciesId::Whitetail:
    case SpeciesId::MuleDeer:
    case SpeciesId::Elk:
    case SpeciesId::Moose:
    case SpeciesId::Pronghorn:
    case SpeciesId::Cottontail:
    case SpeciesId::Jackrabbit:
    case SpeciesId::Opossum:
    case SpeciesId::Raccoon:
    case SpeciesId::Skunk:
    case SpeciesId::Porcupine:
    case SpeciesId::Armadillo:
    case SpeciesId::Groundhog:
    case SpeciesId::WildHorse:
    case SpeciesId::Burro: return true;
    default: return false;
    }
}

float townTolerance(SpeciesId id)
{
    switch (id) {
    case SpeciesId::Raccoon: return 0.9f;
    case SpeciesId::Squirrel: return 0.9f;
    case SpeciesId::Opossum: return 0.8f;
    case SpeciesId::Skunk: return 0.7f;
    case SpeciesId::Cottontail: return 0.7f;
    case SpeciesId::Coyote: return 0.55f;
    case SpeciesId::RedFox: return 0.45f;
    case SpeciesId::Whitetail: return 0.25f; // the suburbs and the big parks
    case SpeciesId::Groundhog: return 0.4f;
    case SpeciesId::Beaver: return 0.2f;     // the river through town
    default: return 0.0f;
    }
}

float townDensityLimit(SpeciesId id)
{
    switch (id) {
    case SpeciesId::Raccoon:
    case SpeciesId::Squirrel: return 1.0f;    // downtown too: the Loop has both
    case SpeciesId::Opossum:
    case SpeciesId::Skunk:
    case SpeciesId::Coyote: return 0.75f;     // coyotes have denned a block off downtown
    case SpeciesId::Cottontail:
    case SpeciesId::RedFox: return 0.6f;
    case SpeciesId::Groundhog:
    case SpeciesId::Beaver: return 0.5f;
    case SpeciesId::Whitetail: return 0.3f;
    default: return 0.06f;
    }
}

float roadkillWeight(SpeciesId id, float dayOfYear, bool town)
{
    float w = 0.0f;
    switch (id) {
    case SpeciesId::Squirrel: w = 3.0f; break;
    case SpeciesId::Opossum: w = 3.0f; break;
    case SpeciesId::Raccoon: w = 3.0f; break;
    case SpeciesId::Cottontail: w = 2.4f; break;
    case SpeciesId::Skunk: w = 2.0f; break;
    case SpeciesId::Whitetail: w = town ? 0.2f : 1.3f; break;
    case SpeciesId::Groundhog: w = 1.0f; break;
    case SpeciesId::Armadillo: w = 0.5f; break;
    case SpeciesId::Coyote: w = 0.35f; break;
    case SpeciesId::RedFox: w = 0.3f; break;
    case SpeciesId::GrayFox: w = 0.15f; break;
    case SpeciesId::Porcupine: w = town ? 0.0f : 0.3f; break;
    case SpeciesId::SnappingTurtle: w = 0.5f; break;
    case SpeciesId::Beaver: w = 0.1f; break;
    case SpeciesId::Badger: w = town ? 0.0f : 0.1f; break;
    case SpeciesId::Jackrabbit: w = town ? 0.0f : 0.3f; break;
    default: return 0.0f;
    }
    if (town)
        w *= townTolerance(id) > 0.0f ? 1.0f : 0.1f;
    if (dayOfYear > 0.0f)
        w *= crossingMonth(id, dayOfYear);
    return w;
}

} // namespace sandbox::wildlife
