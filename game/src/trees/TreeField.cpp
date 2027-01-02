#include "trees/TreeField.h"
#include "weather/Felled.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "trees/Impostors.h"

#include "Foliage.h"
#include "Random.h"
#include "Weather.h"
#include "WorldMeshes.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>
#include <redline/Parallel.h>

namespace sandbox::trees {

LodPick pickLod(float d)
{
    LodPick p;
    if (d < kLod1From - kLodBand) {
        p.lod = 0;
    } else if (d < kLod1From) {
        p.lod = 0;
        p.fade = (d - (kLod1From - kLodBand)) / kLodBand;
    } else if (d < kLod2From - kLodBand) {
        p.lod = 1;
    } else if (d < kLod2From) {
        p.lod = 1;
        p.fade = (d - (kLod2From - kLodBand)) / kLodBand;
    } else {
        p.lod = 2;
    }
    // Nearly finished fades snap (a whisper of the other level isn't worth a draw).
    if (p.fade > 0.0f && p.fade < 0.03f)
        p.fade = 0.0f;
    if (p.fade >= 0.97f) {
        ++p.lod;
        p.fade = 0.0f;
    }
    return p;
}

redline::MeshData buildTree(Species species, int variant, int lod, Season season)
{
    redline::MeshBuilder mb;
    if (lod == 2 && impostorsReady()) { // far off: the tree's picture on three crossed cards
        impostorCards(mb, species, variant, impostorLayer(), season);
        return std::move(mb.data());
    }
    const SpeciesLook look = speciesLook(species, season);
    const uint64_t seed = hashOf(0x7EE5ULL, int(species), variant);
    speciesTree(mb, glm::vec3(0.0f), look, seed, isConifer(species) ? lod : std::min(lod, 1));
    mb.texture = -1;
    return std::move(mb.data());
}

void TreeLibrary::build(Season season)
{
    clear();
    m_season = season;
    for (int k = 0; k < kSpecies; ++k)
        for (int v = 0; v < kVariants; ++v) {
            const size_t i = size_t(k * kVariants + v);
            const auto species = Species(k);
            const bool broad = !isConifer(species) && !impostorsReady();
            for (int l = 0; l < kTreeLods; ++l) {
                if (broad && l == 2) {
                    m_meshes[i][2] = m_meshes[i][1]; // its light version is already the distant shape
                    continue;
                }
                const redline::MeshData data = buildTree(species, v, l, season);
                if (l == kTreeLods - 1 || (broad && l == 1))
                    m_far[i] = data;
                if (!data.indices.empty())
                    m_meshes[i][size_t(l)] = std::shared_ptr<redline::Mesh>(new redline::Mesh(data));
            }
        }
    m_built = true;
}

size_t TreeLibrary::triangles(int lod) const
{
    size_t n = 0;
    for (const auto& levels : m_meshes)
        if (levels[size_t(lod)])
            n += levels[size_t(lod)]->triangleCount();
    return n;
}

void TreeLibrary::clear()
{
    for (auto& levels : m_meshes)
        for (auto& m : levels)
            m.reset();
    for (auto& d : m_far)
        d = {};
    m_built = false;
}

glm::mat3 spotRotation(const TreeSpot& s)
{
    const float c = std::cos(s.yaw), sn = std::sin(s.yaw);
    return glm::mat3{glm::vec3(c, 0, -sn), glm::vec3(0, 1, 0), glm::vec3(sn, 0, c)} * s.scale;
}

redline::MeshData mergeFarShapes(const TreeLibrary& library, const std::vector<TreeSpot>& spots)
{
    redline::MeshData out;
    size_t verts = 0, idx = 0;
    for (const TreeSpot& s : spots) {
        const redline::MeshData& d = library.farShape(s.species, s.variant);
        verts += d.vertices.size();
        idx += d.indices.size();
    }
    out.vertices.reserve(verts);
    out.indices.reserve(idx);
    for (const TreeSpot& s : spots) {
        const redline::MeshData& d = library.farShape(s.species, s.variant);
        const glm::mat3 rot = spotRotation(s);
        const auto first = uint32_t(out.vertices.size());
        for (const redline::Vertex& v : d.vertices) {
            redline::Vertex w = v;
            w.position = rot * v.position + s.base;
            const glm::vec3 n = rot * v.normal;
            const float len = glm::length(n);
            w.normal = len > 1e-6f ? n / len : glm::vec3(0, 1, 0);
            out.vertices.push_back(w);
            out.bounds.include(w.position);
        }
        for (uint32_t i : d.indices)
            out.indices.push_back(first + i);
    }
    return out;
}

// The far woods: every other tree (picked by where it stands, so the same
// ones each time), 15% bigger so the canopy stays as closed.
bool keptFar(const TreeSpot& s)
{
    const uint32_t h = uint32_t(int32_t(std::floor(s.base.x * 7.0f))) * 73856093u ^ uint32_t(int32_t(std::floor(s.base.z * 7.0f))) * 19349663u;
    return (h >> 7) % 100u < 50u;
}

void appendThinned(const TreeLibrary& library, const std::vector<TreeSpot>& spots, redline::MeshData& out)
{
    for (const TreeSpot& s : spots) {
        if (!keptFar(s))
            continue;
        const redline::MeshData& d = library.farShape(s.species, s.variant);
        TreeSpot big = s;
        big.scale *= 1.15f;
        const glm::mat3 rot = spotRotation(big);
        const auto first = uint32_t(out.vertices.size());
        for (const redline::Vertex& v : d.vertices) {
            redline::Vertex w = v;
            w.position = rot * v.position + s.base;
            const glm::vec3 n = rot * v.normal;
            const float len = glm::length(n);
            w.normal = len > 1e-6f ? n / len : glm::vec3(0, 1, 0);
            out.vertices.push_back(w);
            out.bounds.include(w.position);
        }
        for (uint32_t i : d.indices)
            out.indices.push_back(first + i);
    }
}

glm::vec3 localWindAt(const glm::vec3& p, float time, const glm::vec3* forced)
{
    if (forced)
        return {forced->x, 0.0f, forced->z};
    if (const weather::WeatherSystem* w = activeWeather()) {
        const weather::WeatherHere here = w->at(p);
        return {here.wind.x, here.gustFront, here.wind.z};
    }
    const glm::vec3 wind = windAt(p, time);
    return {wind.x, 0.0f, wind.z};
}

float boughSnowCapacity(float temperature)
{
    // Hedstrom & Pomeroy (1998): fresh snow density from the air temperature
    // (kg/m3), and the most a crown holds, S (0.27 + 46 / density) LAI, with
    // S ~5.9 kg/m2 of branch (pine, spruce) and a leaf area index of ~2.2.
    const float t = std::min(temperature, 0.0f);
    const float density = 67.92f + 51.25f * std::exp(t / 2.59f);
    return 5.9f * (0.27f + 46.0f / density) * 2.2f;
}

float boughSnowStep(float held, const BoughWeather& w, float dt)
{
    held = std::max(held, 0.0f);
    if (dt <= 0.0f)
        return held;
    const float cap = boughSnowCapacity(w.temperature);
    // Catching: each mm that falls sticks less the fuller the crown is
    // (0.7 = the share of the sky the crown covers).
    const float fall = std::max(w.snowRate, 0.0f) * dt / 3600.0f;
    if (fall > 0.0f && w.temperature < 1.5f && held < cap)
        held += (cap - held) * (1.0f - std::exp(-0.7f * fall / cap));
    // Shedding: ~0.68 of it a day in still cold air (H&P's unloading rate),
    // clumps sliding off as the boughs whip in a wind, and it slumps off
    // fast once the air thaws (wet, heavy snow slides from bent boughs).
    const float still = 0.678f / 86400.0f;
    const float windy = 2e-5f * std::max(w.wind - 2.0f, 0.0f) * std::max(w.wind - 2.0f, 0.0f);
    const float thaw = 1.5e-4f * std::max(w.temperature, 0.0f);
    held *= std::exp(-(still + windy + thaw) * dt);
    return held < 0.01f ? 0.0f : held;
}

float boughSnowGuess(float groundDepth, float fresh, float temperature)
{
    if (temperature > 1.0f || groundDepth < 0.01f)
        return 0.0f;
    const float lying = std::clamp((groundDepth - 0.01f) / 0.09f, 0.0f, 1.0f);
    // Old snow has mostly come off the trees; fresh snow sits on them.
    return boughSnowCapacity(temperature) * lying * std::clamp(0.15f + 0.85f * fresh, 0.0f, 1.0f) *
           (temperature > -1.0f ? 0.6f : 1.0f);
}

glm::vec2 shakeWind(glm::vec2 dir, float strength, float seconds)
{
    if (seconds < 0.0f || seconds > 4.0f || strength <= 0.0f)
        return glm::vec2(0.0f);
    // A damped spring, about 1.1 swings a second (a young trunk), settling
    // in a few seconds; the first swing goes the way it was pushed.
    const float swing = std::sin(6.2831853f * 1.1f * seconds + 0.6f) * std::exp(-1.4f * seconds);
    return dir * std::min(strength * 2.2f, 34.0f) * swing;
}

void TreeField::bump(const World& world, const std::vector<Bumper>& movers, float time)
{
    for (auto& [k, b] : m_blocks) // finished shakes go
        b.shakes.erase(std::remove_if(b.shakes.begin(), b.shakes.end(), [&](const Shake& s) { return time - s.start > 4.0f || time < s.start; }),
                       b.shakes.end());
    for (const Bumper& m : movers) {
        const glm::vec2 v(m.velocity.x, m.velocity.z);
        const float speed = glm::length(v);
        if (speed < 1.0f)
            continue;
        const int bx = world.blockX(m.position.x), bz = world.blockZ(m.position.z);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const auto it = m_blocks.find(key(bx + dx, bz + dz));
                if (it == m_blocks.end())
                    continue;
                Block& b = it->second;
                for (size_t i = 0; i < b.spots.size(); ++i) {
                    const TreeSpot& s = b.spots[i];
                    const glm::vec2 d(s.base.x - m.position.x, s.base.z - m.position.z);
                    if (glm::length(d) > s.trunkRadius + m.radius + 0.35f || m.position.y > s.base.y + s.height * 0.6f ||
                        m.position.y < s.base.y - 2.0f)
                        continue;
                    // A big tree takes a hard knock to stir; a sapling whips about.
                    const float strength = speed * std::clamp(0.4f / std::max(s.trunkRadius, 0.05f), 0.4f, 2.5f);
                    auto found = std::find_if(b.shakes.begin(), b.shakes.end(), [&](const Shake& sh) { return sh.spot == uint32_t(i); });
                    if (found != b.shakes.end()) {
                        if (time - found->start < 0.6f && found->strength >= strength)
                            continue; // still swinging from the same knock
                        b.shakes.erase(found);
                    }
                    b.shakes.push_back({uint32_t(i), v / speed, strength, time});
                }
            }
    }
}

void TreeField::setSeason(Season season)
{
    if (season == m_season)
        return;
    m_season = season;
    for (auto& [k, b] : m_blocks) { // their colours change: merge them again
        b.merged.reset();
        b.mergedBuilt = false;
    }
    m_farChunks.clear();
}

float TreeField::range(const redline::WorldStreamer& streamer) const
{
    const auto& r = streamer.settings().lodRanges;
    const float mid = r.size() > size_t(LayerMid) ? r[size_t(LayerMid)] : 450.0f;
    // A chunk is picked by its nearest point, so its far blocks reach a chunk's width further.
    return mid + streamer.settings().chunkSize * 1.5f;
}

float TreeField::farRange(const redline::WorldStreamer& streamer) const
{
    const auto& r = streamer.settings().lodRanges;
    return (r.empty() ? 2000.0f : r.back()) + streamer.settings().unloadMargin + streamer.settings().chunkSize * 1.5f;
}

namespace {

float blockDistance(glm::vec2 lo, glm::vec2 hi, glm::vec2 p)
{
    const glm::vec2 q = glm::clamp(p, lo, hi);
    return glm::length(p - q);
}

} // namespace

JPH::BodyID spawnFallingTrunk(redline::physics::PhysicsWorld& phys, const TreeSpot& spot, glm::vec2 dir, float& lift)
{
    // The trunk as a capsule, heavy as green wood (about 750 kg a cubic
    // metre, a third more for the crown it carries).
    const float r = std::max(spot.trunkRadius * 1.3f, 0.18f);
    const float length = std::max(spot.height * 0.8f, 3.0f);
    const float half = std::max(length * 0.5f - r, 0.3f);
    lift = r + half + 0.15f;
    const float mass = 750.0f * 3.1416f * r * r * length * 0.6f * 1.35f + 60.0f;
    JPH::Ref<JPH::Shape> shape = new JPH::CapsuleShape(half, r);
    const glm::vec3 centre = spot.base + glm::vec3(0.0f, lift, 0.0f);
    const JPH::BodyID body = phys.addDynamic(shape.GetPtr(), centre, glm::quat(1, 0, 0, 0), mass, 0.9f, 0.05f);
    // Tipped the way it was pushed; gravity does the rest.
    const glm::vec2 d = glm::length(dir) > 1e-3f ? glm::normalize(dir) : glm::vec2(1.0f, 0.0f);
    const glm::vec3 axis = glm::cross(glm::vec3(0, 1, 0), glm::vec3(d.x, 0.0f, d.y));
    phys.bodies().SetAngularVelocity(body, redline::physics::toJolt(axis * 0.45f));
    phys.bodies().ActivateBody(body);
    return body;
}

void TreeField::clear()
{
    if (m_hooks.physics)
        for (const Fallen& f : m_fallen)
            if (!f.body.IsInvalid())
                m_hooks.physics->removeAndDestroy(f.body);
    m_fallen.clear();
    m_blocks.clear();
    m_farChunks.clear();
    clearFelled();
}

int TreeField::fell(glm::vec2 centre, float radius, glm::vec2 dir, int count, float time)
{
    if (count <= 0)
        return 0;
    struct Pick {
        float d;
        uint64_t block;
        size_t spot;
    };
    std::vector<Pick> picks;
    for (const auto& [k, b] : m_blocks) {
        if (blockDistance(b.lo - glm::vec2(20.0f), b.hi, centre) > radius)
            continue;
        for (size_t i = 0; i < b.spots.size(); ++i) {
            const float d = glm::length(glm::vec2(b.spots[i].base.x, b.spots[i].base.z) - centre);
            if (d <= radius)
                picks.push_back({d, k, i});
        }
    }
    std::sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& c) { return a.d < c.d; });
    if (picks.size() > size_t(count))
        picks.resize(size_t(count));
    // Strike them out block by block (indices from the back, so the rest stay put).
    std::sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& c) { return a.block != c.block ? a.block < c.block : a.spot > c.spot; });
    glm::vec2 lo(1e9f), hi(-1e9f);
    const glm::vec2 along = glm::length(dir) > 1e-3f ? glm::normalize(dir) : glm::vec2(1.0f, 0.0f);
    for (const Pick& p : picks) {
        Block& b = m_blocks[p.block];
        const TreeSpot s = b.spots[p.spot];
        const int bx = int(int32_t(uint32_t(p.block >> 32))), bz = int(int32_t(uint32_t(p.block & 0xffffffffu)));
        markFelled(bx, bz, s.index);
        b.spots.erase(b.spots.begin() + long(p.spot));
        b.shakes.clear();          // they point at spots by number
        b.mergedBuilt = false;     // its far shape is merged again (the old mesh stays until then:
                                   // this frame's draw list may still hold it)
        Fallen f;
        f.spot = s;
        // Each falls a little its own way round the push.
        const float turn = (float((s.index * 2654435761u) >> 24) / 255.0f - 0.5f) * 0.6f;
        f.dir = glm::vec2(along.x * std::cos(turn) - along.y * std::sin(turn), along.x * std::sin(turn) + along.y * std::cos(turn));
        f.since = time;
        f.rotation = spotRotation(s);
        f.position = s.base;
        m_fallen.push_back(f);
        lo = glm::min(lo, glm::vec2(s.base.x, s.base.z));
        hi = glm::max(hi, glm::vec2(s.base.x, s.base.z));
    }
    if (!picks.empty() && m_hooks.rebuildCollision)
        m_hooks.rebuildCollision(lo, hi);
    for (auto& [k, fc] : m_farChunks) // their pictures of the woods too (rebuilt in place, same reason)
        fc.built = false;
    return int(picks.size());
}

void TreeField::storm(const glm::vec3& view, float time, float dt, const glm::vec3* forcedWind)
{
    m_stormClock += dt;
    if (m_stormClock < 1.0f)
        return;
    const float step = m_stormClock;
    m_stormClock = 0.0f;
    const glm::vec2 v(view.x, view.z);
    // Snow on the boughs, block by block (the weather sampled once per
    // ~300 m cell).
    {
        const weather::WeatherSystem* ws = activeWeather();
        std::unordered_map<uint64_t, BoughWeather> cells;
        float sum = 0.0f;
        int counted = 0;
        for (auto& [k, b] : m_blocks) {
            if (b.spots.empty())
                continue;
            if (!ws) {
                b.boughSnow = 0.0f;
                continue;
            }
            const glm::vec2 c = (b.lo + b.hi) * 0.5f;
            const uint64_t cell = key(int(std::floor(c.x / 300.0f)), int(std::floor(c.y / 300.0f)));
            auto it = cells.find(cell);
            if (it == cells.end()) {
                const weather::WeatherHere here = ws->at({c.x, b.spots.front().base.y + 10.0f, c.y});
                BoughWeather bw;
                bw.snowRate = here.snowRate;
                bw.temperature = here.temperature;
                bw.wind = forcedWind ? glm::length(glm::vec2(forcedWind->x, forcedWind->z)) : glm::length(glm::vec2(here.wind.x, here.wind.z));
                it = cells.emplace(cell, bw).first;
            }
            if (b.boughSnow < 0.0f) {
                const weather::SnowHere snow = ws->snowAt({c.x, b.spots.front().base.y, c.y});
                b.boughSnow = boughSnowGuess(snow.depth, snow.fresh, snow.temperature);
            }
            b.boughSnow = boughSnowStep(b.boughSnow, it->second, step);
            sum += b.boughSnow;
            ++counted;
        }
        m_farBoughSnow = counted ? sum / float(counted) : 0.0f;
    }
    for (auto& [k, b] : m_blocks) {
        if (b.spots.empty() || blockDistance(b.lo, b.hi, v) > 140.0f)
            continue;
        const glm::vec2 c = (b.lo + b.hi) * 0.5f;
        const glm::vec3 wind = localWindAt({c.x, b.spots.front().base.y + 15.0f, c.y}, time, forcedWind);
        const glm::vec2 w(wind.x, wind.z);
        const float speed = glm::length(w) * (1.0f + 0.35f * wind.y); // a gust front hits harder
        if (speed < 20.0f)
            continue;
        // Windthrow climbs steeply with the wind: at 30 m/s about one tree in
        // twenty in an exposed wood goes within a minute.
        const float pressure = (speed - 20.0f) * (speed - 20.0f);
        std::vector<int> down;
        for (size_t i = 0; i < b.spots.size(); ++i) {
            const TreeSpot& s = b.spots[i];
            if (anyFelled() && felled(FelledKind::Tree, treeKey(s.base)))
                continue; // the storm (weather/StormDamage) already has it down
            const float tall = std::clamp((s.height - 8.0f) / 18.0f, 0.1f, 1.0f);
            const float roots = isConifer(s.species) ? 1.4f : 1.0f; // spruce and pine: shallow roots
            const float chance = 1.0f - std::exp(-step * 9e-6f * pressure * tall * roots);
            Random r(hashOf(uint64_t(s.index), k, uint64_t(time * 10.0f)));
            if (r.chance(chance))
                down.push_back(int(i));
        }
        for (auto it = down.rbegin(); it != down.rend(); ++it) {
            const TreeSpot& s = b.spots[size_t(*it)];
            fell({s.base.x, s.base.z}, 0.01f, w, 1, time);
        }
    }
}

void TreeField::stepFallen(float time)
{
    redline::physics::PhysicsWorld* phys = m_hooks.physics;
    for (Fallen& f : m_fallen) {
        if (f.stage == 0) {
            // Wait for the chunk's collision to lose this trunk (it would
            // shove the falling body out otherwise).
            const glm::vec2 p(f.position.x, f.position.z);
            if (m_hooks.collisionPending && m_hooks.collisionPending(p) && time - f.since < 20.0f)
                continue;
            if (!phys) {
                f.stage = 2; // no physics: it just lies down
                const glm::vec3 axis = glm::normalize(glm::cross(glm::vec3(0, 1, 0), glm::vec3(f.dir.x, 0.0f, f.dir.y)));
                f.rotation = glm::mat3(glm::rotate(glm::mat4(1.0f), 1.45f, axis)) * f.rotation;
                continue;
            }
            f.body = spawnFallingTrunk(*phys, f.spot, f.dir, f.lift);
            f.stage = 1;
            continue;
        }
        if (f.stage == 1 && phys && !f.body.IsInvalid()) {
            const bool moving = phys->bodies().IsActive(f.body);
            f.still = moving ? 0.0f : f.still + 0.016f;
            if (!moving && time - f.since > 4.0f)
                f.stage = 2; // at rest (it stays a sleeping body: solid, and wakes if hit)
        }
    }
}

void TreeField::update(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& view, int budget)
{
    if (!m_library.built() || m_library.season() != m_season)
        m_library.build(m_season);
    const glm::vec2 v(view.x, view.z);
    // Height counts the way the streamer counts it (WorldStreamer::distanceToChunk):
    // from high up (a plane at 1-2 km) the woods' far chunks are all that is
    // drawn, so blocks further than that along the ground aren't worked out,
    // and the near blocks' merged meshes (never drawn up there) aren't built.
    const float lift = std::max(0.0f, std::abs(view.y - streamer.groundLevel) - 60.0f);
    const auto flat = [lift](float r) { return r > lift ? std::sqrt(r * r - lift * lift) : 0.0f; };
    const auto slant = [lift](float d) { return std::sqrt(d * d + lift * lift); };
    const float nearReach = range(streamer);
    const float reach = flat(farRange(streamer));
    const float pitch = world.pitch();
    // Fast (a plane, a car on the expressway): what lies ahead is worked out first.
    const glm::vec2 ahead(streamer.predictedPosition().x, streamer.predictedPosition().z);
    const float aheadMetres = glm::length(ahead - v);
    const int bx0 = world.blockX(v.x - reach), bx1 = world.blockX(v.x + reach);
    const int bz0 = world.blockZ(v.y - reach), bz1 = world.blockZ(v.y + reach);
    const int last = world.blocksPerSide() - 1;

    // Blocks still to work out, nearest first.
    std::vector<std::pair<float, std::pair<int, int>>> missing;
    for (int bz = std::max(bz0, 0); bz <= std::min(bz1, last); ++bz)
        for (int bx = std::max(bx0, 0); bx <= std::min(bx1, last); ++bx) {
            const glm::vec2 lo = world.blockMin(bx, bz);
            float d = blockDistance(lo, lo + glm::vec2(pitch), v);
            if (d > reach || m_blocks.count(key(bx, bz)))
                continue;
            if (aheadMetres > 1.0f)
                d = std::min(d, blockDistance(lo, lo + glm::vec2(pitch), ahead) + aheadMetres * 0.5f);
            missing.push_back({d, {bx, bz}});
        }
    std::sort(missing.begin(), missing.end());
    int work = 0;
    // The trees of the next few blocks, worked out side by side (planBlock and
    // the tree spots only read the world, like the chunk builders do).
    const size_t newBlocks = std::min(missing.size(), size_t(std::max(budget, 0)));
    std::vector<Block> built(newBlocks);
    redline::parallelFor(newBlocks, 1, [&](size_t begin, size_t end, size_t) {
        for (size_t i = begin; i < end; ++i) {
            const BlockPlan plan = world.planBlock(missing[i].second.first, missing[i].second.second);
            Block& b = built[i];
            b.lo = {plan.x0, plan.z0};
            b.hi = {plan.x1, plan.z1};
            wildTreeSpots(world, plan, b.spots);
        }
    });
    for (size_t i = 0; i < newBlocks; ++i) {
        const auto& m = missing[i];
        Block b = std::move(built[i]);
        if (!b.spots.empty()) {
            if (const weather::WeatherSystem* ws = activeWeather()) {
                const glm::vec2 c = (b.lo + b.hi) * 0.5f;
                const weather::SnowHere snow = ws->snowAt({c.x, b.spots.front().base.y, c.y});
                b.boughSnow = boughSnowGuess(snow.depth, snow.fresh, snow.temperature);
            } else {
                b.boughSnow = 0.0f;
            }
        }
        m_blocks.emplace(key(m.second.first, m.second.second), std::move(b));
        ++work;
    }
    // Merged meshes for blocks that are far enough off to need them.
    for (auto& [k, b] : m_blocks) {
        if (work >= budget)
            break;
        if (b.mergedBuilt || b.spots.empty())
            continue;
        const float d = blockDistance(b.lo, b.hi, v);
        if (d < kMergedFrom - 25.0f || slant(d) > nearReach)
            continue;
        const redline::MeshData data = mergeFarShapes(m_library, b.spots);
        if (!data.indices.empty())
            b.merged = std::make_unique<redline::Mesh>(data);
        b.mergedBuilt = true;
        ++work;
    }
    // The far chunks' woods, once their blocks are all worked out.
    const int per = world.settings().blocksPerChunk;
    const float farFrom = streamer.settings().lodRanges.size() > 1 ? streamer.settings().lodRanges[1] * 0.75f : 300.0f;
    const int cx0 = (std::max(bx0, 0)) / per, cx1 = std::min(bx1, last) / per;
    const int cz0 = (std::max(bz0, 0)) / per, cz1 = std::min(bz1, last) / per;
    for (int cz = cz0; cz <= cz1 && work < budget; ++cz)
        for (int cx = cx0; cx <= cx1 && work < budget; ++cx) {
            const uint64_t ck = key(cx, cz);
            auto found = m_farChunks.find(ck);
            if (found != m_farChunks.end() && found->second.built)
                continue;
            const glm::vec2 lo = world.blockMin(cx * per, cz * per);
            const glm::vec2 hi = world.blockMin(std::min(cx * per + per - 1, last), std::min(cz * per + per - 1, last)) + glm::vec2(pitch);
            const float d = slant(blockDistance(lo, hi, v));
            if (d < farFrom || d > farRange(streamer))
                continue;
            bool ready = true;
            for (int z = cz * per; z < cz * per + per && ready; ++z)
                for (int x = cx * per; x < cx * per + per && ready; ++x)
                    if (x <= last && z <= last && !m_blocks.count(key(x, z)))
                        ready = false;
            if (!ready)
                continue;
            redline::MeshData data;
            float groundY = 0.0f;
            size_t n = 0;
            for (int z = cz * per; z < cz * per + per; ++z)
                for (int x = cx * per; x < cx * per + per; ++x) {
                    const auto it = m_blocks.find(key(x, z));
                    if (it == m_blocks.end())
                        continue;
                    appendThinned(m_library, it->second.spots, data);
                    for (const TreeSpot& t : it->second.spots) {
                        groundY += t.base.y;
                        ++n;
                    }
                }
            FarChunk& fc = m_farChunks[ck];
            fc.lo = lo;
            fc.hi = hi;
            fc.groundY = n ? groundY / float(n) : 0.0f;
            if (!data.indices.empty())
                fc.mesh = std::make_unique<redline::Mesh>(data);
            fc.built = true;
            ++work;
        }
    // Forget what is well behind us.
    for (auto it = m_blocks.begin(); it != m_blocks.end();) {
        if (blockDistance(it->second.lo, it->second.hi, v) > reach + 250.0f)
            it = m_blocks.erase(it);
        else
            ++it;
    }
    for (auto it = m_farChunks.begin(); it != m_farChunks.end();) {
        if (blockDistance(it->second.lo, it->second.hi, v) > reach + 250.0f)
            it = m_farChunks.erase(it);
        else
            ++it;
    }
}

void TreeField::draw(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& view,
                     std::vector<redline::MeshInstance>& instances, float time, const glm::vec3* forcedWind) const
{
    m_stats = {};
    m_stats.blocks = m_blocks.size();
    if (!m_library.built())
        return;
    const glm::vec2 v(view.x, view.z);
    const int per = world.settings().blocksPerChunk;
    for (const auto& [k, b] : m_blocks) {
        m_stats.trees += b.spots.size();
        if (b.spots.empty())
            continue;
        const int bx = int(int32_t(uint32_t(k >> 32))), bz = int(int32_t(uint32_t(k & 0xffffffffu)));
        const redline::ChunkCoord chunk{bx / per, bz / per};
        const float share = streamer.shareAtOrFiner(chunk, view, LayerMid);
        if (share <= 0.0f)
            continue; // the far chunk's own distant trees stand here
        const float chunkFade = share < 1.0f ? -(1.0f - share) : 0.0f;
        const float nearest = blockDistance(b.lo, b.hi, v);
        // The wind where this block stands (one sample a block; the shaders
        // roll gust waves through it). Flags: 1024 own wind, 2048 a tree bending about its foot.
        const glm::vec2 c = (b.lo + b.hi) * 0.5f;
        const glm::vec3 wind = localWindAt({c.x, b.spots.front().base.y + 8.0f, c.y}, time, forcedWind);
        m_stats.shaking += b.shakes.size();
        // Trees a storm blew down are drawn lying where they fell (weather/StormDamageView):
        // a block with any down draws its trees one by one, leaving those out.
        bool anyDown = false;
        if (anyFelled())
            for (const TreeSpot& s : b.spots)
                if (felled(FelledKind::Tree, treeKey(s.base))) {
                    anyDown = true;
                    break;
                }
        const float blockLoad = boughSnowLoad(std::max(b.boughSnow, 0.0f));
        if (nearest >= kMergedFrom && b.merged && !anyDown) {
            redline::MeshInstance mi{b.merged.get(), glm::mat3(1.0f), glm::vec3(0.0f),
                                     glm::vec4(wind.x, wind.z, packGustSnow(wind.y, blockLoad * 0.8f), 1024.0f + 4096.0f)};
            mi.fade = chunkFade;
            instances.push_back(mi);
            ++m_stats.mergedBlocks;
            continue;
        }
        for (const TreeSpot& s : b.spots) {
            if (anyDown && felled(FelledKind::Tree, treeKey(s.base)))
                continue;
            const float d = glm::length(glm::vec2(s.base.x, s.base.z) - v);
            LodPick pick = pickLod(d * treeLodScale);
            if (leanTrees && pick.fade > 0.0f) {
                if (pick.fade >= 0.5f)
                    ++pick.lod;
                pick.fade = 0.0f;
            }
            if (chunkFade != 0.0f)
                pick.fade = 0.0f; // handing over to the far chunks: that fade wins
            const glm::mat3 rot = spotRotation(s);
            glm::vec2 w(wind.x, wind.z);
            for (const Shake& sh : b.shakes)
                if (&b.spots[sh.spot] == &s)
                    w += shakeWind(sh.dir, sh.strength, time - sh.start);
            // Bare broadleaves catch a little on their twigs; conifers fill up.
            const float load = blockLoad * (isConifer(s.species) ? 1.0f : 0.25f);
            const glm::vec4 params(w.x, w.y, packGustSnow(wind.y, load), 1024.0f + 2048.0f + 4096.0f);
            auto add = [&](int lod, float fade) {
                const redline::Mesh* m = m_library.mesh(s.species, s.variant, lod);
                if (!m)
                    return;
                redline::MeshInstance mi{m, rot, s.base, params};
                mi.fade = chunkFade != 0.0f ? chunkFade : fade;
                if (lod < 2) {
                    mi.shadowMesh = m_library.mesh(s.species, s.variant, 2); // far cascades: the distant shape
                    mi.shadowMeshEverywhere = leanTrees && mi.shadowMesh; // (a small card: in every cascade)
                }
                instances.push_back(mi);
                ++m_stats.copies[lod];
            };
            if (pick.fade > 0.0f && pick.lod + 1 < kTreeLods) {
                add(pick.lod, -pick.fade);
                add(pick.lod + 1, pick.fade);
            } else {
                add(pick.lod, 0.0f);
            }
        }
    }
    // Fallen trees, on their bodies.
    for (const Fallen& f : m_fallen) {
        glm::mat3 rot = f.rotation;
        glm::vec3 foot = f.position;
        if (f.stage >= 1 && m_hooks.physics && !f.body.IsInvalid()) {
            JPH::RVec3 p;
            JPH::Quat q;
            m_hooks.physics->bodies().GetPositionAndRotation(f.body, p, q);
            const glm::mat3 body = glm::mat3_cast(redline::physics::toGlm(q));
            rot = body * f.rotation;
            foot = redline::physics::toGlm(JPH::Vec3(p)) - body * glm::vec3(0.0f, f.lift, 0.0f);
        }
        const float d = glm::length(glm::vec2(foot.x, foot.z) - v);
        if (d > kLod2From + 200.0f)
            continue;
        const int lod = d < kLod1From ? 0 : 1;
        if (const redline::Mesh* m = m_library.mesh(f.spot.species, f.spot.variant, lod)) {
            // Still standing while it waits: bends in the wind like the rest.
            // (A tree that has come down shook most of its snow off.)
            const float load = (isConifer(f.spot.species) ? 1.0f : 0.25f) * boughSnowLoad(m_farBoughSnow) * (f.stage == 0 ? 1.0f : 0.3f);
            const glm::vec4 params = f.stage == 0 ? glm::vec4(0.0f, 0.0f, packGustSnow(0.0f, load), 1024.0f + 2048.0f + 4096.0f)
                                                  : glm::vec4(0.0f, 0.0f, packGustSnow(0.0f, load), 1024.0f + 4096.0f);
            redline::MeshInstance mi{m, rot, foot, params};
            instances.push_back(mi);
            ++m_stats.copies[lod];
        }
    }
    // The far chunks' woods: where a chunk is drawn at its far level, its
    // thinned woods; while it hands over from the middle level they fade in
    // as the blocks' own trees fade out.
    for (const auto& [k, fc] : m_farChunks) {
        if (!fc.mesh)
            continue;
        const redline::ChunkCoord chunk{int(int32_t(uint32_t(k >> 32))), int(int32_t(uint32_t(k & 0xffffffffu)))};
        const float share = streamer.shareAtOrFiner(chunk, view, LayerFar) - streamer.shareAtOrFiner(chunk, view, LayerMid);
        if (share <= 0.0f)
            continue;
        const glm::vec2 c = (fc.lo + fc.hi) * 0.5f;
        const glm::vec3 wind = localWindAt({c.x, fc.groundY + 8.0f, c.y}, time, forcedWind);
        redline::MeshInstance mi{fc.mesh.get(), glm::mat3(1.0f), glm::vec3(0.0f),
                                 glm::vec4(wind.x, wind.z, packGustSnow(wind.y, boughSnowLoad(m_farBoughSnow) * 0.8f), 1024.0f + 4096.0f)};
        mi.fade = share < 0.999f ? share : 0.0f;
        instances.push_back(mi);
        ++m_stats.farChunks;
        m_stats.farTriangles += fc.mesh->triangleCount();
    }
}

} // namespace sandbox::trees
