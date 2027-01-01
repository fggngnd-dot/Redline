#include "CrowdMeshes.h"
#include "Animation.h"
#include "Random.h"
#include "Weather.h"
#include "HumanBody.h"
#include "OwnBody.h"
#include "HumanDetail.h"
#include "BodyLod.h"
#include "Cars.h"
#include "motion/Motion.h"
#include "motion/CasinoMoves.h"
#include <redline/MeshBuilder.h>

#include <cstdlib>
#include <redline/Log.h>
#include <redline/Image.h>
#include <redline/Textures.h>
#include <redline/anim/Skeleton.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "timetravel/PeriodClothes.h"

namespace sandbox {

using namespace redline::physics;

namespace {

// The middle copy's strand hair: every fourth strand (a strand is a strip of joined ribbon triangles), which the
// shaders draw four times as wide (MeshInstance flag 524288), so the hair covers as much at a quarter of the triangles.
// REDLINE_CROWD_ALL_STRANDS=1 keeps them all (for comparisons).
const bool kAllStrands = std::getenv("REDLINE_CROWD_ALL_STRANDS") != nullptr;
// Video memory the shared GPU-skinned copies take (40-byte vertices, ~16 bytes of skin weights each, 4-byte indices), for the log.
size_t gpuBytes(const redline::Mesh* m) { return m ? m->vertexCount() * (40 + 16) + m->triangleCount() * 12 : 0; }
size_t g_sharedGpuBytes = 0;
std::unique_ptr<redline::Mesh> sharedGpuMesh(const redline::SkinnedMeshData& data)
{
    auto mesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(data));
    g_sharedGpuBytes += gpuBytes(mesh.get());
    return mesh;
}
// A look's close copies nobody has drawn for this long are let go (made again when someone wears it near by), so walking
// past every one of the ~40 sculpted people doesn't leave all their full bodies in video memory (about 1.1 GB together).
// REDLINE_CROWD_COPY_SECONDS=S changes the wait (a negative wait keeps them).
const float kUnusedCopySeconds = std::getenv("REDLINE_CROWD_COPY_SECONDS") ? float(std::atof(std::getenv("REDLINE_CROWD_COPY_SECONDS"))) : 20.0f;
void letGo(std::unique_ptr<redline::Mesh>& mesh, float used, float now)
{
    if (mesh && kUnusedCopySeconds >= 0.0f && now - used > kUnusedCopySeconds) {
        g_sharedGpuBytes -= gpuBytes(mesh.get());
        mesh.reset();
    }
}

std::vector<uint32_t> everyFourthStrand(const std::vector<redline::Vertex>& v, const std::vector<uint32_t>& idx)
{
    if (kAllStrands)
        return idx;
    auto strand = [&](uint32_t i) {
        return int(v[i].material) == int(redline::Material::Strands) && v[i].layer < -1.5f;
    };
    std::vector<uint32_t> parent(v.size());
    for (uint32_t i = 0; i < parent.size(); ++i)
        parent[i] = i;
    auto root = [&](uint32_t i) {
        while (parent[i] != i)
            i = parent[i] = parent[parent[i]];
        return i;
    };
    for (size_t t = 0; t + 2 < idx.size(); t += 3)
        if (strand(idx[t]))
            for (int k = 1; k < 3; ++k)
                if (const uint32_t a = root(idx[t]), b = root(idx[t + k]); a != b)
                    parent[std::max(a, b)] = std::min(a, b);
    std::vector<uint32_t> out;
    out.reserve(idx.size());
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        if (strand(idx[t])) {
            // Which strand: its lowest vertex, mixed so the kept ones are spread over the head.
            uint32_t h = root(idx[t]) * 2654435761u;
            if (((h >> 16) & 3u) != 0u)
                continue;
        }
        out.insert(out.end(), idx.begin() + std::ptrdiff_t(t), idx.begin() + std::ptrdiff_t(t) + 3);
    }
    return out;
}

} // namespace

namespace {
// What a look is built from, as text: equal keys build the same bodies (a redress keeps those).
std::string lookKey(const PedLook& l)
{
    const CharacterLook& c = l.look;
    std::string k;
    char b[64];
    auto f = [&](float x) { std::snprintf(b, sizeof b, "%.5g,", double(x)); k += b; };
    auto v = [&](const glm::vec3& x) { f(x.x), f(x.y), f(x.z); };
    k += std::to_string(l.rig) + "|" + c.pack + "|" + c.wardrobe + "|";
    for (const glm::vec3& x : {c.skin, c.hair, c.iris, c.shirt, c.jacket, c.pants, c.shoes, c.soles, c.denimTint, c.coat, c.hatColor, c.scarfColor, c.gloveColor})
        v(x);
    for (const auto& [name, w] : c.body)
        k += name, f(w);
    for (const std::string& g : c.outfit)
        k += g + ",";
    for (const glm::vec3& t : c.outfitTint)
        v(t);
    for (float x : {c.hairLength, c.coatLength})
        f(x);
    for (int x : {int(c.wearsJacket), int(c.shortSleeves), int(c.shorts), int(c.denim), int(c.coatClosed), c.hat, int(c.scarf), int(c.gloves),
                  int(c.boots), int(c.female), int(c.stubble), int(c.groom), c.strands})
        k += std::to_string(x) + ",";
    return k;
}
} // namespace

namespace {
// Burnt people (PedestrianSystem::stepBurning: Pedestrian::charred): blackened where the heat reached them, the soot
// and char taken from a photo (assets/textures/fire/char_soot.png: Poly Haven "Burned Ground 01", CC0, its pine
// needles cleaned out by tools/characters/char_soot.py), laid over the body by a box projection of its rest shape,
// worst on the side that faced the fire. Nothing here is a painted-in-code colour: the char is the photo's.
struct CharMap {
    redline::image::Rgba img;
    bool tried = false;
    glm::vec3 at(float u, float v) const
    {
        const float fu = (u - std::floor(u)) * float(img.width), fv = (v - std::floor(v)) * float(img.height);
        const uint32_t x = std::min(uint32_t(fu), img.width - 1), y = std::min(uint32_t(fv), img.height - 1);
        const uint8_t* px = &img.pixels[(size_t(y) * img.width + x) * 4];
        auto lin = [](uint8_t c) { const float f = float(c) / 255.0f; return f * f; }; // (about linear)
        return {lin(px[0]), lin(px[1]), lin(px[2])};
    }
};
const CharMap& charMap()
{
    static CharMap m;
    if (!m.tried) {
        m.tried = true;
        m.img = redline::image::read(redline::assetPath("textures/fire/char_soot.png"));
        if (m.img.empty())
            redline::log::warn("People: no char map (textures/fire/char_soot.png): burnt people drawn unburnt");
    }
    return m;
}

void paintChar(const Pedestrian& p, const redline::SkinnedMeshData& skin, std::vector<redline::Vertex>& vertices)
{
    const CharMap& map = charMap();
    if (map.img.empty() || p.charred <= 0.01f)
        return;
    const size_t n = std::min(vertices.size(), skin.bindPose.vertices.size());
    const glm::vec3 from = p.charFrom;
    const bool sided = glm::length(from) > 0.3f;
    constexpr float kTile = 0.55f; // metres of body per repeat of the photo
    for (size_t i = 0; i < n; ++i) {
        const redline::Vertex& rest = skin.bindPose.vertices[i];
        const glm::vec3 q = rest.position / kTile, nrm = glm::abs(rest.normal);
        const glm::vec3 wgt = nrm * nrm * nrm * nrm / std::max(1e-4f, nrm.x * nrm.x * nrm.x * nrm.x + nrm.y * nrm.y * nrm.y * nrm.y + nrm.z * nrm.z * nrm.z * nrm.z);
        const glm::vec3 c = map.at(q.z, q.y) * wgt.x + map.at(q.x, q.y + 0.37f) * wgt.z + map.at(q.x + 0.61f, q.z) * wgt.y;
        // Where it shows first: the photo's own darkest ash, then spreading over the rest as they burn.
        const float dark = std::clamp(1.0f - (c.r + c.g + c.b) / 3.0f / 0.16f, 0.0f, 1.0f);
        const float facing = sided ? 0.35f + 0.65f * std::max(0.0f, glm::dot(rest.normal, from)) : 0.75f;
        // (Patchy, never one even coat: the photo's lighter ash and scorch keep some of the clothes showing.)
        const float reach = p.charred * 1.15f * facing;
        const float a = std::clamp((reach - (1.0f - dark) * 0.9f) / 0.3f, 0.0f, 1.0f) * 0.92f;
        if (a <= 0.0f)
            continue;
        redline::Vertex& v = vertices[i];
        v.color = glm::mix(v.color, v.color * c * 2.2f, a); // (the photo's char and soot, dimming what is there)
    }
}
} // namespace

// One look's bodies (no GPU work: safe on a worker thread, CrowdMeshes::load).
bool CrowdMeshes::buildLook(const HumanoidRig& rig, const PedLook& l, Look& look, bool& clothed, std::string& error)
{
    redline::SkinnedMeshData lightHair;
    if (!loadHumanBody(rig, l.look, look.full, &error, &lightHair, &look.hair, &look.cloth))
        return false;
    clothed = bakeClothBones(look.cloth, look.full, look.clothBones);
    // The sculpted street people keep more of their shape further out (their cloth has folds worth keeping).
    const bool sculpted = isStreetPack(l.look.pack);
    if (sculpted) { // (reorders the full body and its cloth rig: its middle copy is its first vertices)
        BodyLod mid = makeBodyLod(look.full, &look.cloth, nullptr, rig.height(), 0.25f, 0.003f, ("Street person " + l.look.pack).c_str());
        if (mid.valid()) {
            look.midIndices = everyFourthStrand(look.full.bindPose.vertices, mid.skin.bindPose.indices);
            look.midVertices = mid.vertices;
        }
    }
    look.light = simplifyBody(look.full, rig.height(), sculpted ? 0.032f : 0.045f);
    if (sculpted)
        redline::log::info("Street person " + l.look.pack + ": " + std::to_string(look.full.bindPose.indices.size() / 3) + " triangles up close, " +
                           std::to_string((look.light.bindPose.indices.size() + lightHair.bindPose.indices.size()) / 3) + " further away");
    if (sculpted) { // far off, a coarser copy still (about the older crowd's)
        look.far = simplifyBody(look.full, rig.height(), 0.08f);
        const size_t body = look.far.bindPose.indices.size() / 3;
        appendSkinned(look.far, lightHair);
        const size_t before = look.far.bindPose.indices.size() / 3;
        look.far.bindPose.indices = everyFourthStrand(look.far.bindPose.vertices, look.far.bindPose.indices);
        redline::log::info("Street person " + l.look.pack + " far off: body " + std::to_string(body) + " triangles, hair " +
                           std::to_string(before - body) + " -> " + std::to_string(look.far.bindPose.indices.size() / 3 - body));
    }
    appendSkinned(look.light, lightHair);
    if (sculpted) // (their hair: every fourth strand, drawn four times as wide)
        look.light.bindPose.indices = everyFourthStrand(look.light.bindPose.vertices, look.light.bindPose.indices);
    return true;
}

CrowdMeshes::~CrowdMeshes()
{
    if (m_building.valid())
        m_building.wait(); // (its look is let go with it)
}

bool CrowdMeshes::load(const PedestrianSystem& people, DressTier tier)
{
    // Dressed already: only the looks whose clothes change are built again, one at a time on a worker thread, each
    // swapped in when ready (stepRedress, from draw). Rebuilding all 89 on the frame froze the game 6 s each time the
    // weather turned (New Year playtest). REDLINE_OLD_REDRESS=1: all again, at once.
    static const bool oldRedress = std::getenv("REDLINE_OLD_REDRESS") != nullptr;
    if (!m_looks.empty() && !oldRedress) {
        m_tier = tier;
        m_year = dressYear();
        m_pending = dressedLooks(tier);
        m_pendingAt = 0;
        m_redressChanged = 0;
        m_redressStart = std::chrono::steady_clock::now();
        m_people = &people;
        int changing = 0;
        for (size_t i = 0; i < m_pending.size() && i < m_keys.size(); ++i)
            changing += lookKey(m_pending[i]) != m_keys[i] ? 1 : 0;
        redline::log::info("People: " + std::to_string(changing) + " of " + std::to_string(m_looks.size()) + " looks change clothes (built in the background)");
        return true;
    }
    if (m_building.valid())
        m_building.wait();
    m_building = {};
    m_pending.clear();
    const auto t0 = std::chrono::steady_clock::now();
    m_looks.clear();
    m_keys.clear();
    m_slots.clear();
    m_tier = tier;
    m_year = dressYear();
    size_t full = 0, light = 0;
    int clothed = 0;
    for (const PedLook& l : dressedLooks(tier)) {
        Look look;
        std::string error;
        bool moving = false;
        if (!buildLook(people.rig(l.rig), l, look, moving, error)) {
            redline::log::warn("People not loaded: " + error);
            m_looks.clear();
            m_keys.clear();
            return false;
        }
        if (const redline::MeshData* lens = l.look.pack.empty() ? nullptr : ownLenses(l.look.pack))
            look.lensGpu = std::make_unique<redline::Mesh>(*lens);
        clothed += moving ? 1 : 0;
        full += look.full.bindPose.indices.size() / 3;
        light += look.light.bindPose.indices.size() / 3;
        m_looks.push_back(std::move(look));
        m_keys.push_back(lookKey(l));
    }
    char msg[200];
    std::snprintf(msg, sizeof msg, "People: %zu looks (%d with moving clothes), %zuk triangles up close, %zuk further away, ready in %.1f s",
                  m_looks.size(), clothed, full / m_looks.size() / 1000, light / m_looks.size() / 1000,
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    redline::log::info(msg);
    return true;
}

void CrowdMeshes::stepRedress()
{
    if (m_pending.empty() || !m_people)
        return;
    const auto started = std::chrono::steady_clock::now();
    if (m_building.valid()) {
        if (m_building.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        Built b = m_building.get();
        if (b.ok && b.index < m_looks.size()) {
            Look& old = m_looks[b.index];
            for (auto& [id, slot] : m_slots) // (their own copies were made from the old clothes)
                if (slot.skin == &old.full || slot.skin == &old.light || slot.skin == &old.far)
                    slot = Slot{};
            const PedLook& l = m_pending[b.index];
            if (const redline::MeshData* lens = l.look.pack.empty() ? nullptr : ownLenses(l.look.pack))
                b.look.lensGpu = std::make_unique<redline::Mesh>(*lens);
            old = std::move(b.look); // (the shared GPU copies go with the old look: the new one's are made on first use)
            m_keys[b.index] = lookKey(l);
            ++m_redressChanged;
        } else if (!b.ok) {
            redline::log::warn("People: a look not redressed: " + b.error);
        }
        m_redressWorstMs = std::max(m_redressWorstMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    }
    // The next look whose clothes change.
    while (m_pendingAt < m_pending.size() && m_pendingAt < m_keys.size() && lookKey(m_pending[m_pendingAt]) == m_keys[m_pendingAt])
        ++m_pendingAt;
    if (m_pendingAt >= m_pending.size() || m_pendingAt >= m_keys.size()) {
        char msg[200];
        std::snprintf(msg, sizeof msg, "People redressed for the weather: %d of %zu looks changed, over %.1f s, at most %.1f ms of a frame",
                      m_redressChanged, m_looks.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - m_redressStart).count(), m_redressWorstMs);
        redline::log::info(msg);
        m_pending.clear();
        m_redressWorstMs = 0.0;
        return;
    }
    const size_t i = m_pendingAt++;
    const PedLook l = m_pending[i];
    const HumanoidRig* rig = &m_people->rig(l.rig);
    m_building = std::async(std::launch::async, [rig, l, i] {
        Built b;
        b.index = i;
        bool moving = false;
        b.ok = buildLook(*rig, l, b.look, moving, b.error);
        return b;
    });
}

size_t CrowdMeshes::triangles(bool detailed) const
{
    if (m_looks.empty())
        return 0;
    return (detailed ? m_looks[0].full : m_looks[0].light).bindPose.indices.size() / 3;
}

// A lineup's casino table for one move (in the person's own space, facing +z): a blackjack-height table for players
// and dealers, a craps rail for the dice, the dealer's rack, shoe and wheel off to their sides.
motion::CasinoSpot casinoTableSpot(motion::CasinoMove m)
{
    using M = motion::CasinoMove;
    motion::CasinoSpot s;
    switch (m) {
    case M::RailLean: case M::HoldChips: case M::StackChips: case M::PlaceBet: case M::ThrowDice: case M::Watch: case M::Cheer: case M::Groan:
        s.feltY = 0.74f;
        s.railY = 0.90f;
        s.edgeZ = 0.30f;
        s.chips = {-0.08f, 0.0f, 0.38f}; // (the chip rail along the inside of the rail, by the right hand)
        s.bet = {0.05f, 0.0f, 0.78f};
        s.target = {0.0f, 0.74f, 1.45f}; // the far wall, brought near for the lineup
        if (m == M::StackChips)
            s.chips = {-0.10f, 0.0f, 0.52f}, s.railY = 0.0f, s.feltY = 0.76f, s.edgeZ = 0.32f;
        break;
    case M::SeatedChips: case M::HoldCards: case M::SignalHit: case M::SignalStand:
        s.feltY = 0.76f;
        s.edgeZ = 0.26f;
        s.chips = {-0.12f, 0.0f, 0.42f};
        s.cards = {0.0f, 0.0f, 0.52f};
        s.target = {0.0f, 0.95f, 1.4f}; // the dealer
        break;
    default: // the dealer
        s.feltY = 0.76f;
        s.edgeZ = 0.24f;
        s.chips = {0.0f, 0.0f, 0.36f};          // the rack, in front
        s.cards = {0.34f, 0.0f, 0.40f};         // the shoe, on the left
        s.target = {-0.40f, 0.76f, 0.80f};      // a player's spot, out to the right
        if (m == M::SpinWheel)
            s.target = {-0.05f, 0.80f, 0.78f}, s.wheelRadius = 0.36f; // the wheel's centre, in front
        break;
    }
    return s;
}

std::unique_ptr<redline::Mesh> casinoTableProps(motion::CasinoMove m, const motion::CasinoSpot& s, const motion::CasinoFrame& f,
                                                 const HumanoidPose& pose, const HumanoidRig& rig, const glm::vec3& feet,
                                                 const glm::quat& face)
{
    using M = motion::CasinoMove;
    using redline::Material;
    redline::MeshBuilder mb;
    const glm::vec3 felt(0.06f, 0.27f, 0.13f), wood(0.26f, 0.13f, 0.06f), pad(0.12f, 0.05f, 0.04f);
    const bool craps = s.railY > 0.0f;
    const float far = craps ? s.target.z + 0.08f : s.edgeZ + 0.75f;
    const float half = m >= M::DealerIdle ? 0.75f : 0.34f; // (a dealer's side of the table runs past the players' spots)
    // The table: a slab of felt on a wooden edge, a padded rail round a sunken bed for the dice.
    mb.box({-half, s.feltY - 0.05f, s.edgeZ + 0.04f}, {half, s.feltY, far}, felt, Material::Plain);
    mb.box({-half, s.feltY - 0.05f, s.edgeZ}, {half, (craps ? s.railY - 0.04f : s.feltY + 0.012f), s.edgeZ + 0.04f}, wood, Material::Plain, false);
    if (craps) {
        mb.box({-0.34f, s.railY - 0.04f, s.edgeZ - 0.02f}, {0.34f, s.railY, s.edgeZ + 0.07f}, pad, Material::Plain);
        mb.box({-0.34f, s.feltY, far}, {0.34f, s.railY, far + 0.04f}, wood, Material::Plain); // the far wall
    }
    mb.box({-0.06f, 0.0f, far - 0.16f}, {0.06f, s.feltY - 0.05f, far - 0.04f}, wood * 0.6f, Material::Plain); // a leg, at the far end (out of the knees' way)
    if (motion::casinoMoveSeated(m)) { // their stool, under the hips
        std::array<redline::physics::BoneTransform, redline::physics::BoneCount> w;
        rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), w);
        const float seat = std::max(0.3f, w[Pelvis].position.y - 0.11f);
        mb.cylinder({0.0f, 0.0f, w[Pelvis].position.z - 0.02f}, 0.04f, seat - 0.05f, wood * 0.5f, Material::Plain);
        mb.cylinder({0.0f, seat - 0.05f, w[Pelvis].position.z - 0.02f}, 0.19f, 0.05f, pad, Material::Plain);
    }
    const glm::vec3 chipCols[] = {{0.75f, 0.08f, 0.06f}, {0.08f, 0.35f, 0.12f}, {0.05f, 0.05f, 0.06f}, {0.85f, 0.85f, 0.82f}, {0.10f, 0.18f, 0.55f}};
    auto stack = [&](glm::vec3 at, int n, int colour) {
        for (int k = 0; k < n; ++k)
            mb.cylinder(at + glm::vec3(0.0f, 0.0033f * float(k), 0.0f), 0.0195f, 0.0031f, chipCols[(colour + (k % 3 == 2)) % 5], Material::Plain, 16);
    };
    // Their own chips on the felt (or the dealer's rack).
    if (m == M::StackChips) {
        stack({s.chips.x + 0.05f, s.feltY, s.chips.z}, 8 - (f.props.chipsHeld[1] ? 1 : 0), 0);
        stack({s.chips.x - 0.05f, s.feltY, s.chips.z}, 4, 0);
    } else if (!motion::casinoMoveSeated(m) && (m >= M::DealerIdle)) {
        for (int c = 0; c < 5; ++c)
            stack({s.chips.x + 0.09f * float(c - 2), s.feltY, s.chips.z}, 14, c);
    } else if (m != M::SeatedChips)
        stack({s.chips.x, craps ? s.railY - 0.03f : s.feltY, s.chips.z}, 6, 1);
    for (int h = 0; h < 2; ++h)
        if (f.props.chipsHeld[h])
            stack(f.props.chipsAt[h], f.props.chipsHeld[h], 0);
    if (f.props.chipsSet)
        stack(f.props.chipsSetAt, f.props.chipsSet, 4);
    if (m == M::PayOut || m == M::Sweep) // the bet that won or lost
        stack({s.target.x, s.feltY, s.target.z}, 4, 3);
    // Cards: a card is 6.3 x 8.8 cm.
    auto card = [&](glm::vec3 at, glm::quat rot, bool up) {
        const glm::vec3 a = at + rot * glm::vec3(-0.0315f, 0.0f, -0.044f), b = at + rot * glm::vec3(0.0315f, 0.0f, -0.044f);
        const glm::vec3 c = at + rot * glm::vec3(0.0315f, 0.0f, 0.044f), d = at + rot * glm::vec3(-0.0315f, 0.0f, 0.044f);
        const glm::vec3 lift = rot * glm::vec3(0.0f, 0.0012f, 0.0f);
        mb.quad(a + lift, d + lift, c + lift, b + lift, up ? glm::vec3(0.92f, 0.92f, 0.9f) : glm::vec3(0.55f, 0.08f, 0.08f), Material::Plain);
    };
    if (f.props.card) {
        if (m == M::HoldCards) {
            card(f.props.cardAt + glm::vec3(-0.02f, 0.0f, 0.0f), glm::angleAxis(0.12f, glm::vec3(0, 1, 0)), false);
            card(f.props.cardAt + glm::vec3(0.02f, 0.004f, 0.0f), f.props.cardRot * glm::angleAxis(-0.1f, glm::vec3(0, 1, 0)), false);
        } else
            card(f.props.cardAt, f.props.cardRot, f.props.cardFaceUp);
    }
    if (m == M::SignalHit || m == M::SignalStand) {
        card({s.cards.x - 0.02f, s.feltY + 0.001f, s.cards.z}, glm::angleAxis(0.1f, glm::vec3(0, 1, 0)), true);
        card({s.cards.x + 0.025f, s.feltY + 0.002f, s.cards.z + 0.01f}, glm::angleAxis(-0.15f, glm::vec3(0, 1, 0)), true);
    }
    if (m == M::Deal) // the shoe
        mb.box({s.cards.x - 0.07f, s.feltY, s.cards.z - 0.09f}, {s.cards.x + 0.07f, s.feltY + 0.09f, s.cards.z + 0.09f}, {0.1f, 0.1f, 0.12f}, Material::Plain);
    // Dice: 16 mm cubes.
    for (int d = 0; d < f.props.dice; ++d) {
        const glm::quat q = f.props.diceRot[d];
        const glm::vec3 at = f.props.diceAt[d];
        const float h = 0.008f;
        const glm::vec3 c[8] = {at + q * glm::vec3(-h, -h, -h), at + q * glm::vec3(h, -h, -h), at + q * glm::vec3(h, h, -h), at + q * glm::vec3(-h, h, -h),
                                at + q * glm::vec3(-h, -h, h),  at + q * glm::vec3(h, -h, h),  at + q * glm::vec3(h, h, h),  at + q * glm::vec3(-h, h, h)};
        const glm::vec3 red(0.75f, 0.06f, 0.05f);
        mb.quad(c[0], c[3], c[2], c[1], red, Material::Plain);
        mb.quad(c[4], c[5], c[6], c[7], red, Material::Plain);
        mb.quad(c[0], c[1], c[5], c[4], red, Material::Plain);
        mb.quad(c[3], c[7], c[6], c[2], red, Material::Plain);
        mb.quad(c[0], c[4], c[7], c[3], red, Material::Plain);
        mb.quad(c[1], c[2], c[6], c[5], red, Material::Plain);
    }
    if (m == M::SpinWheel) { // the wheel: a wooden bowl, its turning centre and spindle
        mb.cylinder({s.target.x, s.feltY, s.target.z}, s.wheelRadius + 0.04f, s.target.y - s.feltY + 0.02f, wood, Material::Plain, 40);
        mb.cylinder({s.target.x, s.target.y + 0.02f, s.target.z}, s.wheelRadius * 0.75f, 0.015f, {0.5f, 0.06f, 0.05f}, Material::Plain, 40);
        mb.cylinder({s.target.x, s.target.y + 0.035f, s.target.z}, 0.012f, 0.12f, {0.75f, 0.62f, 0.3f}, Material::Plain, 12);
    }
    if (f.props.ball)
        mb.ellipsoid(f.props.ballAt, glm::vec3(0.009f), {0.95f, 0.95f, 0.93f}, Material::Plain, 10, 8);
    redline::MeshData data = mb.data();
    data.bounds = {};
    for (redline::Vertex& v : data.vertices) {
        v.position = feet + face * v.position;
        v.normal = face * v.normal;
        data.bounds.include(v.position);
    }
    return std::make_unique<redline::Mesh>(data);
}

void CrowdMeshes::drawLineup(const PedestrianSystem& people, const std::vector<int>& looks, const glm::vec3& start,
                             float yaw, float spacing, std::vector<redline::MeshInstance>& out)
{
    if (m_looks.empty())
        return;
    // Standing in their rest pose, but with their hair in the wind (skinned every frame).
    const glm::quat turn = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    if (m_lineup.empty())
        m_lineupHair.assign(looks.size(), HairState{});
    const float dt = m_lineupClock < 0.0f ? 0.0f : hairClock - m_lineupClock;
    m_lineupClock = hairClock;
    for (size_t i = 0; i < looks.size(); ++i) {
        const int li = std::clamp(looks[i], 0, int(m_looks.size()) - 1);
        const HumanoidRig& rig = people.rig(pedLooks()[size_t(li)].rig);
        const Look& look = m_looks[size_t(li)];
        // REDLINE_LINEUP_TIER=mid|light|far: the copy the street draws them as at that range (comparisons).
        static const std::string tier = std::getenv("REDLINE_LINEUP_TIER") ? std::getenv("REDLINE_LINEUP_TIER") : "";
        static std::vector<std::unique_ptr<redline::SkinnedMeshData>> mids;
        const redline::SkinnedMeshData* pick = &look.full;
        if (tier == "light" || (tier == "far" && look.far.bindPose.indices.empty()))
            pick = &look.light;
        else if (tier == "far")
            pick = &look.far;
        else if (tier == "mid" && look.midVertices > 0) {
            mids.resize(m_looks.size());
            if (!mids[size_t(li)]) {
                auto m = std::make_unique<redline::SkinnedMeshData>(look.full);
                m->bindPose.vertices.resize(look.midVertices);
                if (m->bindPose.skin.size() > look.midVertices)
                    m->bindPose.skin.resize(look.midVertices);
                if (m->weights.size() > look.midVertices)
                    m->weights.resize(look.midVertices);
                m->bindPose.indices = look.midIndices;
                m->bindPose.clusters = {};
                mids[size_t(li)] = std::move(m);
            }
            pick = mids[size_t(li)].get();
        }
        const redline::SkinnedMeshData& skin = *pick;
        const glm::vec3 feet = start + turn * glm::vec3(float(i) * spacing, 0.0f, 0.0f);
        const glm::vec3 anchor = feet + turn * rig.restJoint(Pelvis);
        std::vector<glm::mat4> bones(BoneCount);
        redline::anim::DetailPose hands;
        if (lineupGrips >= 0) {
            // Forearms up in front of the chest, palms in, showing a grip each.
            namespace A = redline::anim;
            const auto grip = A::Grip((lineupGrips + int(i)) % int(A::Grip::Count));
            HumanoidPose pose;
            pose.local[UpperArmL] = glm::angleAxis(-0.35f, glm::vec3(1, 0, 0)) * glm::angleAxis(0.12f, glm::vec3(0, 0, 1));
            pose.local[UpperArmR] = glm::angleAxis(-0.35f, glm::vec3(1, 0, 0)) * glm::angleAxis(-0.12f, glm::vec3(0, 0, 1));
            pose.local[ForeArmL] = glm::angleAxis(-1.45f, glm::vec3(1, 0, 0));
            pose.local[ForeArmR] = glm::angleAxis(-1.45f, glm::vec3(1, 0, 0));
            std::array<BoneTransform, BoneCount> world;
            rig.poseToWorld(pose, feet, turn, world);
            for (int b = 0; b < BoneCount; ++b)
                bones[size_t(b)] = glm::translate(glm::mat4(1.0f), world[size_t(b)].position - anchor) * glm::mat4_cast(world[size_t(b)].rotation);
            const A::DetailRig& dr = skin.detailRig ? *skin.detailRig : A::defaultDetailRig();
            hands.left = A::gripPose(grip, A::Side::Left, dr);
            hands.right = A::gripPose(grip, A::Side::Right, dr);
            if (i == 0)
                redline::log::info(std::string("Lineup grips from ") + A::gripName(grip));
        } else if (std::getenv("REDLINE_LINEUP_REST")) { // the pose the bodies are modelled in
            for (int b = 0; b < BoneCount; ++b)
                bones[size_t(b)] = glm::translate(glm::mat4(1.0f), feet + turn * rig.restJoint(b) - anchor) * glm::mat4_cast(turn);
        } else {
            // Standing about as they do on the street while they wait: each their own captured idle, a few seconds apart.
            // REDLINE_LINEUP_MOTION=walk|run|sit|fall|cower poses them mid-move instead (close-up checks for clipping).
            static const std::string motion = std::getenv("REDLINE_LINEUP_MOTION") ? std::getenv("REDLINE_LINEUP_MOTION") : "";
            LocomotionState idle;
            idle.time = hairClock + 3.7f * float(i);
            idle.seed = uint32_t(hashOf(0x1d1e, i));
            idle.armsOut = armsOutFor(rig.height(), rig.mass());
            if (motion == "walk" || motion == "run") {
                idle.speed = motion == "walk" ? 1.4f : 4.6f;
                idle.phase = std::fmod(strideAdvance(idle.speed * hairClock, idle.speed, idle) + 1.3f * float(i), 6.2831853f);
                if (const char* st = std::getenv("REDLINE_LINEUP_STRIDE")) { // ("N [from]": each 1/N of a stride on from the last)
                    float n = 6.0f, from = 0.0f;
                    std::sscanf(st, "%f %f", &n, &from);
                    idle.phase = 6.2831853f * (float(i) + from) / std::max(n, 1.0f);
                }
            }
            HumanoidPose pose = motion == "fall" ? bracePose(hairClock) : motion == "cower" ? cowerPose(hairClock) : locomotionPose(idle);
            if (motion == "sit" || motion == "drive") {
                // A bench's sitting clips (motion/Activities.cpp), one each; "drive": the seat in a car (Cars.h).
                static const char* const kSits[] = {"sit_idle", "sit_cross", "sit_chin", "sit_talk"};
                const redline::anim::MotionClip* c = motion == "sit" ? motion::clip(kSits[i % 4]) : nullptr;
                pose = HumanoidPose{};
                if (c)
                    c->sample(hairClock, pose);
                else
                    pose = seatedPose();
            }
            // "casino:<move>[@seconds],<move>...": each in turn does one of motion/CasinoMoves' table moves, at a plain
            // table with its chips, cards and dice (for the casino sheets).
            redline::anim::Grip casinoGrip[2] = {redline::anim::Grip::Count, redline::anim::Grip::Count};
            if (motion.rfind("casino:", 0) == 0) {
                std::vector<std::string> moves;
                for (size_t a = 7; a <= motion.size();) {
                    const size_t b = std::min(motion.find(',', a), motion.size());
                    moves.push_back(motion.substr(a, b - a));
                    a = b + 1;
                }
                std::string name = moves.empty() ? "" : moves[i % moves.size()];
                float at = -1.0f;
                if (const size_t q = name.find('@'); q != std::string::npos) {
                    at = float(std::atof(name.c_str() + q + 1));
                    name = name.substr(0, q);
                }
                const motion::CasinoMove move = motion::casinoMoveNamed(name.c_str());
                if (move != motion::CasinoMove::Count) {
                    if (motion::casinoMoveSeated(move)) {
                        pose = HumanoidPose{};
                        if (const redline::anim::MotionClip* c = motion::clip("sit_idle"))
                            c->sample(0.0f, pose);
                    }
                    // Facing +z on their own spot first: the move is worked out that way.
                    pose.pelvisOffset.x = pose.pelvisOffset.z = 0.0f;
                    const glm::vec3 f0 = pose.local[Pelvis] * glm::vec3(0.0f, 0.0f, 1.0f);
                    pose.local[Pelvis] = glm::angleAxis(-std::atan2(f0.x, f0.z), glm::vec3(0.0f, 1.0f, 0.0f)) * pose.local[Pelvis];
                    const motion::CasinoSpot spot = casinoTableSpot(move);
                    const motion::CasinoBody body = motion::casinoBody(pose, rig);
                    const float t = at >= 0.0f ? at : hairClock;
                    const motion::CasinoFrame fr = motion::casinoMove(move, spot, body, t, uint32_t(i));
                    motion::applyCasinoFrame(pose, fr, rig);
                    casinoGrip[0] = fr.grip[0];
                    casinoGrip[1] = fr.grip[1];
                    static const float turnDeg = std::getenv("REDLINE_LINEUP_TURN") ? float(std::atof(std::getenv("REDLINE_LINEUP_TURN"))) : 0.0f;
                    const glm::quat face = turn * glm::angleAxis(glm::radians(turnDeg), glm::vec3(0.0f, 1.0f, 0.0f));
                    if (m_lineupProps.size() <= i)
                        m_lineupProps.resize(i + 1);
                    m_lineupProps[i] = casinoTableProps(move, spot, fr, pose, rig, feet, face);
                }
            }
            // On their own spot, facing the camera (an idle drifts and turns a little: in a row they'd walk into each other).
            pose.pelvisOffset.x = pose.pelvisOffset.z = 0.0f;
            const glm::vec3 fwd = pose.local[Pelvis] * glm::vec3(0.0f, 0.0f, 1.0f);
            static const float turnBy = std::getenv("REDLINE_LINEUP_TURN") ? glm::radians(float(std::atof(std::getenv("REDLINE_LINEUP_TURN")))) : 0.0f;
            pose.local[Pelvis] = glm::angleAxis(turnBy - std::atan2(fwd.x, fwd.z), glm::vec3(0.0f, 1.0f, 0.0f)) * pose.local[Pelvis];   // (REDLINE_LINEUP_TURN=deg: each turned that far, to see them from the side)
            std::array<BoneTransform, BoneCount> world;
            rig.poseToWorld(pose, feet, turn, world);
            for (int b = 0; b < BoneCount; ++b)
                bones[size_t(b)] = glm::translate(glm::mat4(1.0f), world[size_t(b)].position - anchor) * glm::mat4_cast(world[size_t(b)].rotation);
            if (casinoGrip[0] != redline::anim::Grip::Count) {
                namespace A = redline::anim;
                const A::DetailRig& dr = skin.detailRig ? *skin.detailRig : A::defaultDetailRig();
                hands.left = A::gripPose(casinoGrip[0], A::Side::Left, dr);
                hands.right = A::gripPose(casinoGrip[1], A::Side::Right, dr);
            } else if (motion == "run" || motion == "walk") { // (the hands the street gives them on the move: motion/Hands.cpp)
                namespace A = redline::anim;
                const A::DetailRig& dr = skin.detailRig ? *skin.detailRig : A::defaultDetailRig();
                const A::Grip g = motion == "run" ? A::Grip::Run : A::Grip::Relaxed;
                hands.left = A::gripPose(g, A::Side::Left, dr);
                hands.right = A::gripPose(g, A::Side::Right, dr);
            }
        }
        const glm::vec3 head = feet + turn * rig.restJoint(Head);
        updateHair(m_lineupHair[i], look.hair, skin, bones, anchor, dt, {hairWind ? *hairWind : windAt(head, hairClock), hairWetness},
                   hashOf(0x11e, i), &hands);
        if (m_lineupCloth.size() != looks.size())
            m_lineupCloth.assign(looks.size(), ClothState{});
        poseClothBones(m_lineupCloth[i], look.cloth, look.clothBones, skin, bones, anchor, dt,
                       {hairWind ? *hairWind : windAt(head, hairClock), hairWetness}, clothSim);
        redline::Bounds bounds;
        std::vector<redline::Vertex> verts;
        redline::skinVertices(skin, bones, verts, bounds);
        if (m_lineup.size() <= i) {
            m_lineup.push_back(std::make_unique<redline::Mesh>(skin.bindPose, redline::MeshUsage::Dynamic));
            m_lineupAt.push_back(anchor);
        }
        m_lineup[i]->updateVertices(verts, bounds);
    }
    for (const auto& props : m_lineupProps)
        if (props)
            out.push_back({props.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
    for (size_t i = 0; i < m_lineup.size(); ++i) {
        out.push_back({m_lineup[i].get(), glm::mat3(1.0f), m_lineupAt[i]});
        const int li = std::clamp(looks[i], 0, int(m_looks.size()) - 1);
        if (!kAllStrands && !m_looks[size_t(li)].midIndices.empty() && std::getenv("REDLINE_LINEUP_TIER"))
            out.back().params.w = 524288.0f; // (as CrowdMeshes::draw)
    }
}

void CrowdMeshes::draw(const PedestrianSystem& people, float blend, const glm::vec3& viewPos, const redline::Frustum& view,
                       std::vector<redline::MeshInstance>& out)
{
    stepRedress();
    if (m_looks.empty())
        return;
    for (auto& kv : m_slots)
        kv.second.seen = false;

    // Nearest first, so the detailed bodies go to the people closest to the camera.
    struct Item {
        const Pedestrian* p;
        float dist;
    };
    std::vector<Item> items;
    items.reserve(people.people().size());
    for (const auto& p : people.people()) {
        if (p->hidden && !p->seatedIn)
            continue; // inside a vehicle (unless sitting where the windows show them)
        const float d = glm::length(p->bones[Pelvis].position - viewPos);
        if (d > drawDistance)
            continue;
        redline::Bounds b;
        b.include(p->bones[Pelvis].position - glm::vec3(1.1f));
        b.include(p->bones[Pelvis].position + glm::vec3(1.1f));
        if (!view.intersects(b))
            continue;
        items.push_back({p.get(), d});
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.dist < b.dist; });

    // Hair: simulated for the people near enough to see it move, resting on the head further out.
    // Either way m_bones ends up holding the guide bones too, for CPU and GPU skinning alike.
    auto simulateHair = [&](Slot& slot, const Look& look, const redline::SkinnedMeshData& skin, const glm::vec3& anchor,
                            float dist, uint32_t id, const glm::vec3& head, const redline::anim::HandGrips* grips) {
        const float hairDt = slot.hairClock < 0.0f ? 0.0f : hairClock - slot.hairClock;
        slot.hairClock = hairClock;
        // Fingers: only near enough to see them (further out the hands stay as they are at rest).
        redline::anim::DetailPose hands;
        const redline::anim::DetailPose* handsPtr = nullptr;
        if (grips && dist < handDistance && skin.detailRig) {
            hands = grips->pose(*skin.detailRig);
            handsPtr = &hands;
        }
        if (dist < hairDistance && look.hair.valid())
            updateHair(slot.hair, look.hair, skin, m_bones, anchor, hairDt,
                       {hairWind ? *hairWind : windAt(head, hairClock), hairWetness}, hashOf(0x4a1e, id), handsPtr);
        else
            restHair(skin, m_bones, handsPtr);
    };
    // Clothes: the guides step for the people near enough to see them swing.
    auto simulateCloth = [&](Slot& slot, const Look& look, const redline::SkinnedMeshData& skin, const glm::vec3& anchor,
                             float dist, const glm::vec3& chest, float dt) {
        if (!look.clothBones.valid())
            return;
        const bool near = clothSim && dist < clothDistance;
        poseClothBones(slot.cloth, look.cloth, look.clothBones, skin, m_bones, anchor, dt,
                       {hairWind ? *hairWind : windAt(chest, hairClock), hairWetness}, near);
    };
    m_bones.resize(BoneCount);
    static Tally* tally = std::getenv("REDLINE_CROWD_LOG") ? new Tally{} : nullptr; // what each tier draws, now and then
    int detailedUsed = 0;
    for (const Item& it : items) {
        const Pedestrian& p = *it.p;
        const Look& look = m_looks[size_t(p.look) % m_looks.size()];
        const bool detailed = it.dist < (look.midIndices.empty() ? nearDistance : sculptedNearDistance) && detailedUsed < nearBodies;
        detailedUsed += detailed ? 1 : 0;
        // Short of really close, the middle copy (the sculpted people): their cloth and folds, at a quarter of the triangles.
        const bool close = !detailed || look.midIndices.empty() ||
                           pixelsPerMetreAt1m / std::max(glm::length(p.drawBones()[size_t(Head)].position - viewPos), 0.05f) >= kLightPixelsPerMetre * 0.85f;
        const bool farOff = !detailed && !look.far.bindPose.indices.empty() && it.dist > sculptedFarDistance;
        const redline::SkinnedMeshData& baseSkin = detailed ? look.full : farOff ? look.far : look.light;
        const bool wounded = gore && p.wounds.hurt();
        const redline::SkinnedMeshData& skin = wounded ? gore->skinFor(p, baseSkin, detailed, look.clothBones.valid() ? &look.clothBones : nullptr) : baseSkin;
        Slot& slot = m_slots[p.id];
        slot.seen = true;
        const bool lyingStill = p.state == Pedestrian::State::Down && !p.crawling;
        const uint64_t goreStamp = wounded ? gore->stamp(p) : 0;
        auto at = [&](int b) {
            const BoneTransform& a = p.drawPreviousBones()[size_t(b)];
            const BoneTransform& c = p.drawBones()[size_t(b)];
            return BoneTransform{glm::mix(a.position, c.position, blend), glm::slerp(a.rotation, c.rotation, blend)};
        };
        if (const Look& worn = m_looks[size_t(p.look) % m_looks.size()]; worn.lensGpu && it.dist < lensDistance) {
            const glm::vec3 anchor = at(Pelvis).position;
            const BoneTransform head = at(Head);
            out.push_back(lensInstance(*worn.lensGpu, glm::translate(glm::mat4(1.0f), head.position - anchor) * glm::mat4_cast(head.rotation), anchor));
        }
        const int charStamp = p.charred > 0.01f ? 1 + int(p.charred * 40.0f) : 0;
        if (!wounded && !charStamp && bonePalette && gpuSkinning) {
            // GPU skinning: the look's shared mesh, bent by this person's bones.
            Look& shared = m_looks[size_t(p.look) % m_looks.size()];
            std::unique_ptr<redline::Mesh>& gpuMesh = farOff ? shared.farGpu : !detailed ? shared.lightGpu : close ? shared.fullGpu : shared.midGpu;
            if (!gpuMesh && &gpuMesh == &shared.midGpu) {
                redline::SkinnedMeshData mid = skin; // the full body's first vertices, the middle copy's triangles
                const size_t n = shared.midVertices;
                mid.bindPose.vertices.resize(n);
                if (mid.bindPose.skin.size() > n)
                    mid.bindPose.skin.resize(n);
                if (mid.weights.size() > n)
                    mid.weights.resize(n);
                mid.bindPose.indices = shared.midIndices;
                mid.bindPose.clusters = {};
                gpuMesh = sharedGpuMesh(mid);
            }
            if (!gpuMesh)
                gpuMesh = sharedGpuMesh(skin);
            const glm::vec3 anchor = at(Pelvis).position;
            for (int b = 0; b < BoneCount; ++b) {
                const BoneTransform t = at(b);
                m_bones[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            const float clothDt = slot.hairClock < 0.0f ? 0.0f : hairClock - slot.hairClock; // (before the hair moves the clock on)
            simulateHair(slot, look, skin, anchor, it.dist, p.id, at(Head).position, &p.hands);
            simulateCloth(slot, look, skin, anchor, it.dist, at(Chest).position, clothDt);
            if (&gpuMesh != &shared.farGpu)
                (&gpuMesh == &shared.fullGpu ? shared.fullUsed : &gpuMesh == &shared.midGpu ? shared.midUsed : shared.lightUsed) = hairClock;
            redline::MeshInstance inst{gpuMesh.get(), glm::mat3(1.0f), anchor};
            if (!kAllStrands && !look.midIndices.empty() && &gpuMesh != &shared.fullGpu)
                inst.params.w = 524288.0f; // a sculpted person short of really close: their strands each stand for four
            inst.bones = redline::appendBonePalette(skin, m_bones, *bonePalette);
            inst.bounds = redline::poseBounds(m_bones, anchor, 0.45f);
            if (detailed && look.light.inverseBind.size() == skin.inverseBind.size()) {
                // Far shadow cascades: the light model, bent by the same bones.
                if (!shared.lightGpu)
                    shared.lightGpu = sharedGpuMesh(look.light);
                inst.shadowMesh = shared.lightGpu.get();
                shared.lightUsed = hairClock;
            }
            if (tally) {
                const int tier = farOff ? 4 : !detailed ? 3 : close ? 1 : 2;
                (look.midIndices.empty() ? tally->older : tally->sculpted)[tier].add(gpuMesh->triangleCount());
            }
            out.push_back(inst);
            slot.mesh.reset(); // a CPU copy isn't needed while they're unhurt
            continue;
        }
        // A second limb coming off re-cuts the same skin in place (same address,
        // fewer triangles): the mesh is made again for its new triangle list,
        // or the old one keeps the triangles across the new cut and they
        // stretch into long tubes out to the flying limb (12-23 tower playtest).
        const uint32_t cutKey = wounded ? gore::BodyGore::cutKey(p) : 0;
        if (!slot.mesh || slot.detailed != detailed || slot.skin != &skin || slot.cutKey != cutKey) {
            slot.mesh = std::make_unique<redline::Mesh>(skin.bindPose, redline::MeshUsage::Dynamic);
            slot.detailed = detailed;
            slot.skin = &skin;
            slot.cutKey = cutKey;
            slot.still = false;
        }
        if (slot.goreStamp != goreStamp)
            slot.still = false; // the blood has spread: paint it again
        if (slot.charStamp != charStamp)
            slot.still = false; // burnt some more
        // Skin the body around the pelvis (small numbers keep it precise far from the origin).
        const glm::vec3 anchor = at(Pelvis).position;
        if (!(lyingStill && slot.still)) {
            for (int b = 0; b < BoneCount; ++b) {
                const BoneTransform t = at(b);
                m_bones[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            const float clothDt = slot.hairClock < 0.0f ? 0.0f : hairClock - slot.hairClock; // (before the hair moves the clock on)
            simulateHair(slot, look, skin, anchor, it.dist, p.id, at(Head).position, &p.hands);
            simulateCloth(slot, look, skin, anchor, it.dist, at(Chest).position, clothDt);
            redline::Bounds bounds;
            redline::skinVertices(skin, m_bones, m_vertices, bounds);
            if (wounded) {
                const float ground = std::min({p.bones[Pelvis].position.y, p.bones[Chest].position.y, p.bones[Head].position.y}) - 0.13f;
                gore->paint(p, people.rigOf(p), skin, detailed, anchor, ground, m_vertices);
            }
            if (charStamp)
                paintChar(p, skin, m_vertices);
            slot.mesh->updateVertices(m_vertices, bounds);
            slot.still = lyingStill;
            slot.goreStamp = goreStamp;
            slot.charStamp = charStamp;
        }
        out.push_back({slot.mesh.get(), glm::mat3(1.0f), anchor});
    }
    if (tally && tally->frames++ % 120 == 0) {
        std::string line = "Crowd drawn (people, k triangles) full/mid/light/far:";
        for (const auto* t : {&tally->sculpted, &tally->older}) {
            line += t == &tally->sculpted ? " sculpted" : " | older";
            for (int k = 1; k <= 4; ++k)
                line += " " + std::to_string((*t)[size_t(k)].people) + "/" + std::to_string((*t)[size_t(k)].triangles / 1000);
        }
        line += "; shared GPU copies " + std::to_string(g_sharedGpuBytes >> 20) + " MB";
        redline::log::info(line);
    }
    if (tally)
        *tally = Tally{tally->frames};
    if (gore)
        gore->endFrame();
    for (Look& look : m_looks) {
        letGo(look.fullGpu, look.fullUsed, hairClock);
        letGo(look.midGpu, look.midUsed, hairClock);
        letGo(look.lightGpu, look.lightUsed, hairClock);
    }
    // Forget the people who are gone (or off screen for now).
    for (auto it = m_slots.begin(); it != m_slots.end();)
        it = it->second.seen ? std::next(it) : m_slots.erase(it);
}

} // namespace sandbox
