#include "props/StreetKit.h"

#include "ShyTown.h"
#include "Streets.h"
#include "services/Places.h"
#include "World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <glm/glm.hpp>
#include <map>
#include <mutex>
#include <redline/Log.h>
#include <redline/Model.h>
#include <sstream>
#include <string>

namespace sandbox::streetkit {

namespace {

// The states, in the order Models keeps them. Derelict isn't fetched yet (assets/props/street-pieces.txt).
constexpr int kStates = 2;
const char* const kStateSuffix[kStates] = {"", "_worn"};

struct PieceDef {
    const char* path;  // under assets/street-props/
    StreetPropKind kind;
    float lod0, lod1;  // metres: LOD0 nearer than lod0, LOD1 nearer than lod1, LOD2 beyond
    int maxVariants;   // how many of the .parts.txt paint variants to load (each is another set of meshes)
    bool switched = false; // its glow_ parts light up one at a time (a signal's lenses): kept out of the levels
    bool names = false;    // its face_street_ blades are printed with the street's name (Models::nameFace)
};

// A signal's lenses and walk lights, as Models::lens numbers them (SignalLens).
const char* const kSwitchedParts[kSignalLensCount] = {"glow_signal_red", "glow_signal_amber", "glow_signal_green",
                                                      "glow_walk", "glow_dontwalk"};
bool switchedPart(const std::string& name)
{
    return name.rfind("glow_signal_", 0) == 0 || name == "glow_walk" || name == "glow_dontwalk" || name == "glow_countdown";
}

// One entry per piece of assets/props/street-pieces.txt. Lamps keep their detail further out (they are tall
// and seen along the street).
const PieceDef kPieces[] = {
    {"lights/cobra_head_lamp_single", StreetPropKind::Lamp, 40.0f, 120.0f, 0},
    {"lights/cobra_head_lamp_long", StreetPropKind::Lamp, 40.0f, 120.0f, 0},
    {"lights/cobra_head_lamp_truss", StreetPropKind::Lamp, 40.0f, 120.0f, 0},
    {"lights/heritage_post_acorn", StreetPropKind::Lamp, 30.0f, 90.0f, 0},
    {"furniture/fire_hydrant", StreetPropKind::Hydrant, 18.0f, 50.0f, 0},
    {"furniture/bench_heritage", StreetPropKind::Bench, 22.0f, 60.0f, 0},
    {"furniture/bench_ring", StreetPropKind::Bench, 22.0f, 60.0f, 0},
    {"furniture/bench_plaza", StreetPropKind::Bench, 22.0f, 60.0f, 0},
    {"furniture/bike_rack_wave", StreetPropKind::BikeRack, 16.0f, 45.0f, 0},
    {"furniture/mailbox_collection", StreetPropKind::Mailbox, 20.0f, 55.0f, 0},
    {"furniture/newsrack_modular", StreetPropKind::Newsboxes, 20.0f, 55.0f, 2},
    {"furniture/payphone_pedestal", StreetPropKind::Payphone, 20.0f, 55.0f, 0},
    {"rubbish/litter_bin_ring", StreetPropKind::TrashCan, 18.0f, 50.0f, 0},
    {"rubbish/litter_basket_wire", StreetPropKind::TrashCan, 18.0f, 50.0f, 0},
    {"rubbish/dumpster_2_yard", StreetPropKind::Dumpster, 22.0f, 60.0f, 2},
    {"rubbish/dumpster_6_yard", StreetPropKind::Dumpster, 24.0f, 70.0f, 2},
    {"rubbish/trash_bag_pile", StreetPropKind::TrashBags, 18.0f, 50.0f, 0},
    {"utility/manhole_sewer", StreetPropKind::Manhole, 14.0f, 35.0f, 0},
    {"utility/manhole_electric", StreetPropKind::Manhole, 14.0f, 35.0f, 0},
    {"utility/manhole_telephone", StreetPropKind::Manhole, 14.0f, 35.0f, 0},
    {"utility/telephone_cross_box", StreetPropKind::UtilityBox, 20.0f, 55.0f, 0},
    {"utility/pad_transformer", StreetPropKind::UtilityBox, 20.0f, 55.0f, 0},
    {"traffic/parking_meter_single", StreetPropKind::ParkingMeter, 14.0f, 40.0f, 0},
    {"traffic/parking_meter_double", StreetPropKind::ParkingMeter, 14.0f, 40.0f, 0},
    // Round 2: the signals on TrafficLights.cpp's corner poles (not street props: kind Count), and the stop signs.
    {"traffic/signal_mast_arm_9m", StreetPropKind::Count, 45.0f, 140.0f, 2, true},
    {"traffic/signal_mast_arm_heritage", StreetPropKind::Count, 45.0f, 140.0f, 0, true},
    {"traffic/stop_sign_all_way", StreetPropKind::StopSign, 18.0f, 50.0f, 0},
    {"traffic/street_name_stop_post", StreetPropKind::StopSign, 18.0f, 50.0f, 0, false, true},
    {"traffic/street_name_mast_arm", StreetPropKind::Count, 35.0f, 90.0f, 0, false, true},
    // The wooden poles of PowerLines.cpp (not street props either).
    {"utility/power_pole_tangent", StreetPropKind::Count, 45.0f, 130.0f, 0},
    {"utility/power_pole_transformer", StreetPropKind::Count, 45.0f, 130.0f, 0},
};
constexpr int kPieceCount = int(sizeof(kPieces) / sizeof(kPieces[0]));

int pieceIndex(const char* name)
{
    for (int i = 0; i < kPieceCount; ++i) {
        const char* slash = std::strrchr(kPieces[i].path, '/');
        if (std::strcmp(slash ? slash + 1 : kPieces[i].path, name) == 0)
            return i;
    }
    return -1;
}

std::string baseName(int piece)
{
    const char* slash = std::strrchr(kPieces[piece].path, '/');
    return slash ? slash + 1 : kPieces[piece].path;
}

std::string pieceFile(int piece, const std::string& suffix)
{
    return redline::assetPath(std::string("street-props/") + kPieces[piece].path + "/" + baseName(piece) + suffix);
}

struct Variant {
    std::map<std::string, glm::vec3> tints; // material name -> linear base colour
};

struct Info {
    bool available = false;
    bool hasState[kStates] = {};
    PartsInfo parts;
    std::vector<Variant> variants;
    std::vector<std::pair<std::string, glm::vec3>> wires; // "# wire" hang points
};

float linearToSrgb(float v)
{
    v = std::clamp(v, 0.0f, 1.0f);
    return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}

void readParts(const std::string& path, Info& info)
{
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("# wire", 0) == 0) { // "# wire <name> x y z": where the game hangs its wires
            std::istringstream in(line.substr(6));
            std::string name;
            glm::vec3 p;
            if (in >> name >> p.x >> p.y >> p.z)
                info.wires.push_back({name, p});
            continue;
        }
        if (const size_t hash = line.find('#'); hash != std::string::npos)
            line.resize(hash);
        std::istringstream in(line);
        std::string word;
        if (!(in >> word))
            continue;
        if (word == "box") {
            Box b;
            if (in >> b.centre.x >> b.centre.y >> b.centre.z >> b.half.x >> b.half.y >> b.half.z)
                info.parts.boxes.push_back(b);
        } else if (word == "snap") {
            in >> info.parts.snap;
        } else if (word == "light") {
            Light l;
            if (in >> l.position.x >> l.position.y >> l.position.z >> l.color.r >> l.color.g >> l.color.b >> l.range >> l.cone >>
                l.direction.x >> l.direction.y >> l.direction.z) {
                if (glm::length(l.direction) > 1e-4f)
                    l.direction = glm::normalize(l.direction);
                else
                    l.direction = {0.0f, -1.0f, 0.0f};
                info.parts.lights.push_back(l);
            }
        } else if (word == "variant") {
            std::string name, pair;
            in >> name;
            Variant v;
            while (in >> pair) { // material=r,g,b (linear)
                const size_t eq = pair.find('=');
                if (eq == std::string::npos)
                    continue;
                glm::vec3 c(1.0f);
                if (std::sscanf(pair.c_str() + eq + 1, "%f,%f,%f", &c.r, &c.g, &c.b) == 3)
                    v.tints[pair.substr(0, eq)] = c;
            }
            if (!v.tints.empty())
                info.variants.push_back(std::move(v));
        }
    }
    info.parts.variants = int(info.variants.size());
}

const std::array<Info, kPieceCount>& infos()
{
    static std::array<Info, kPieceCount> all;
    static std::once_flag once;
    std::call_once(once, [] {
        for (int i = 0; i < kPieceCount; ++i) {
            Info& info = all[size_t(i)];
            const std::string parts = pieceFile(i, ".parts.txt");
            for (int s = 0; s < kStates; ++s)
                info.hasState[s] = redline::fileExists(pieceFile(i, std::string(kStateSuffix[s]) + ".gltf"));
            // The pieces' shared sets need room in the texture arrays: with 256 (before the arrays grew to 512) the
            // game's own sets already fill them, and the props would come out flat grey. Then the older ones stay.
            info.available = redline::TextureLibrary::kMaxLayers >= 512 && info.hasState[0] && redline::fileExists(parts);
            if (info.available)
                readParts(parts, info);
        }
    });
    return all;
}

// Each junction's district kind (districtAt is too slow to ask every frame for every pole). Main thread.
std::map<std::pair<int, int>, int> g_junctionDistrict;

uint32_t mix(uint32_t h)
{
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

// A stable number 0..1 for this prop and purpose.
float dice(const StreetProp& p, uint32_t salt)
{
    const uint64_t id = streetPropId(p);
    return float(mix(uint32_t(id) ^ mix(uint32_t(id >> 32) + salt * 0x9E3779B9u)) & 0xFFFFFFu) / float(0xFFFFFF);
}

// The first of these that is available, else -1.
int firstAvailable(std::initializer_list<const char*> names)
{
    for (const char* n : names) {
        const int i = pieceIndex(n);
        if (i >= 0 && infos()[size_t(i)].available)
            return i;
    }
    return -1;
}

int choosePiece(const StreetProp& p, const BlockPlan& b, DistrictKind district, bool inDistrict)
{
    const float u = dice(p, 1);
    const bool downtown = inDistrict && district == DistrictKind::Downtown;
    const bool midrise = inDistrict && district == DistrictKind::Midrise;
    const bool industrial = inDistrict && district == DistrictKind::Industrial;
    const bool park = b.kind == BlockKind::Park;
    switch (p.kind) {
    case StreetPropKind::Lamp:
        if (park)
            return firstAvailable({"heritage_post_acorn", "cobra_head_lamp_single"});
        if (industrial)
            return u < 0.7f ? firstAvailable({"cobra_head_lamp_truss", "cobra_head_lamp_single"})
                            : firstAvailable({"cobra_head_lamp_single"});
        if (downtown || (midrise && b.density > 0.55f))
            return firstAvailable({"cobra_head_lamp_long", "cobra_head_lamp_single"});
        return u < 0.12f ? firstAvailable({"cobra_head_lamp_truss", "cobra_head_lamp_single"}) : firstAvailable({"cobra_head_lamp_single"});
    case StreetPropKind::Hydrant: return firstAvailable({"fire_hydrant"});
    case StreetPropKind::TrashCan:
        return downtown || midrise ? firstAvailable({"litter_bin_ring", "litter_basket_wire"})
                                   : firstAvailable({"litter_basket_wire", "litter_bin_ring"});
    case StreetPropKind::Bench:
        if (park)
            return firstAvailable({"bench_heritage"});
        if (downtown)
            return u < 0.6f ? firstAvailable({"bench_ring"}) : firstAvailable({"bench_plaza", "bench_ring"});
        return u < 0.5f ? firstAvailable({"bench_heritage"}) : firstAvailable({"bench_ring", "bench_heritage"});
    case StreetPropKind::BikeRack: return firstAvailable({"bike_rack_wave"});
    case StreetPropKind::Mailbox: return firstAvailable({"mailbox_collection"});
    case StreetPropKind::Newsboxes: return firstAvailable({"newsrack_modular"});
    case StreetPropKind::Payphone: return firstAvailable({"payphone_pedestal"});
    case StreetPropKind::Dumpster:
        return industrial && u < 0.6f ? firstAvailable({"dumpster_6_yard", "dumpster_2_yard"}) : firstAvailable({"dumpster_2_yard"});
    case StreetPropKind::TrashBags: return firstAvailable({"trash_bag_pile"});
    case StreetPropKind::Manhole:
        return u < 0.6f ? firstAvailable({"manhole_sewer"})
                        : u < 0.8f ? firstAvailable({"manhole_electric", "manhole_sewer"}) : firstAvailable({"manhole_telephone", "manhole_sewer"});
    case StreetPropKind::UtilityBox:
        return industrial || u < 0.25f ? firstAvailable({"pad_transformer", "telephone_cross_box"}) : firstAvailable({"telephone_cross_box"});
    case StreetPropKind::StopSign:
        return u < 0.7f ? firstAvailable({"street_name_stop_post", "stop_sign_all_way"}) : firstAvailable({"stop_sign_all_way"});
    case StreetPropKind::ParkingMeter:
        return u < 0.25f ? firstAvailable({"parking_meter_double", "parking_meter_single"}) : firstAvailable({"parking_meter_single"});
    default: return -1;
    }
}

// How likely the worn state is, by district (the well-kept Loop and Mile to the tired industrial side).
float wornChance(DistrictKind district, bool inDistrict)
{
    if (!inDistrict)
        return 0.45f;
    switch (district) {
    case DistrictKind::Downtown: return 0.15f;
    case DistrictKind::Midrise: return 0.35f;
    case DistrictKind::Neighbour: return 0.5f;
    case DistrictKind::Bungalow: return 0.3f;
    case DistrictKind::Industrial: return 0.8f;
    }
    return 0.4f;
}

glm::mat3 yawMatrix(float yaw)
{
    const float c = std::cos(yaw), s = std::sin(yaw);
    return glm::mat3{glm::vec3(c, 0, -s), glm::vec3(0, 1, 0), glm::vec3(s, 0, c)};
}

} // namespace

int pieceCount() { return kPieceCount; }
const char* pieceName(int piece)
{
    if (piece < 0 || piece >= kPieceCount)
        return "";
    const char* slash = std::strrchr(kPieces[piece].path, '/');
    return slash ? slash + 1 : kPieces[piece].path;
}

StreetPropKind pieceKind(int piece) { return piece >= 0 && piece < kPieceCount ? kPieces[piece].kind : StreetPropKind::Count; }

bool available(int piece) { return piece >= 0 && piece < kPieceCount && infos()[size_t(piece)].available; }

bool anyAvailable()
{
    for (int i = 0; i < kPieceCount; ++i)
        if (available(i))
            return true;
    return false;
}

bool lampsFor(const WorldSettings& settings)
{
    return settings.year == 0 && settings.town == Town::ShyTown && firstAvailable({"cobra_head_lamp_single"}) >= 0;
}

bool stopSignsFor(const World& world)
{
    return !world.springfield() && world.settings().year == 0 && world.settings().town == Town::ShyTown &&
           firstAvailable({"stop_sign_all_way"}) >= 0;
}

const PartsInfo& parts(int piece)
{
    static const PartsInfo none;
    return available(piece) ? infos()[size_t(piece)].parts : none;
}

void dress(const World& world, const BlockPlan& block, std::vector<StreetProp>& out, size_t first)
{
    if (world.settings().year != 0 || world.settings().town != Town::ShyTown || world.springfield() || !anyAvailable())
        return;
    if (first >= out.size())
        return;
    // One district for the block (its middle): the props on its sidewalks and the roads on its low sides.
    const District* d = world.districtAt({(block.x0 + block.x1) * 0.5f, (block.z0 + block.z1) * 0.5f});
    for (size_t i = first; i < out.size(); ++i) {
        StreetProp& p = out[i];
        const DistrictKind kind = d ? d->kind : DistrictKind::Neighbour;
        const int piece = choosePiece(p, block, kind, d != nullptr);
        if (piece < 0)
            continue;
        const Info& info = infos()[size_t(piece)];
        p.piece = int16_t(piece);
        p.state = info.hasState[1] && dice(p, 2) < wornChance(kind, d != nullptr) ? 1 : 0;
        const int variants = std::min(kPieces[piece].maxVariants, info.parts.variants);
        p.variant = variants > 0 ? uint8_t(std::min(int(dice(p, 3) * float(variants + 1)), variants)) : 0;
        // A deeper dumpster than the older one stands out from the wall by the difference (front +Z faces the road).
        if (p.kind == StreetPropKind::Dumpster && !info.parts.boxes.empty()) {
            float back = 0.0f;
            for (const Box& b : info.parts.boxes)
                back = std::max(back, b.half.z - b.centre.z);
            if (back > 0.62f)
                p.position += yawMatrix(p.yaw) * glm::vec3(0.0f, 0.0f, back - 0.62f);
        }
    }
}

bool collider(const StreetProp& p, glm::vec3& min, glm::vec3& max)
{
    if (!available(p.piece))
        return false;
    const glm::mat3 r = yawMatrix(p.yaw);
    bool any = false;
    for (const Box& b : parts(p.piece).boxes) {
        if (b.centre.y - b.half.y > 1.2f)
            continue; // the arm and head of a lamp, a shelter's roof: above anything that hits them
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 corner = b.centre + glm::vec3(c & 1 ? b.half.x : -b.half.x, c & 2 ? b.half.y : -b.half.y, c & 4 ? b.half.z : -b.half.z);
            const glm::vec3 w = p.position + r * corner;
            min = any ? glm::min(min, w) : w;
            max = any ? glm::max(max, w) : w;
            any = true;
        }
    }
    return any;
}

bool lightAt(const StreetProp& p, glm::vec3& position, glm::vec3& direction)
{
    if (!available(p.piece) || parts(p.piece).lights.empty())
        return false;
    const Light& l = parts(p.piece).lights.front();
    const glm::mat3 r = yawMatrix(p.yaw);
    position = p.position + r * l.position;
    direction = r * l.direction;
    return true;
}

redline::photometry::Fixture lampFixture(const StreetProp& p, redline::photometry::Fixture f)
{
    using redline::photometry::Fixture;
    if (!available(p.piece) || parts(p.piece).lights.empty() || parts(p.piece).lights.front().position.y < 6.0f)
        return f; // (the acorn post: a lantern at 3.6 m, as before)
    switch (f) {
    case Fixture::HpsPostTop70W: return Fixture::HpsCobra150W;
    case Fixture::LedPostTop3000K:
    case Fixture::LedPostTop4000K:
    case Fixture::CeramicMetalHalide:
        // The old twin-pipe arm holds a sodium drop-glass head (its README), the others LED.
        return std::strcmp(pieceName(p.piece), "cobra_head_lamp_truss") == 0 ? Fixture::HpsCobra150W : Fixture::LedCobra4000K;
    default: return f; // mercury and low-pressure sodium stay what they are
    }
}

bool looseBox(const StreetProp& p, glm::vec3& half, float& height)
{
    if (!available(p.piece) || parts(p.piece).boxes.empty())
        return false;
    // The boxes that stand on the ground (a lamp's pole, a bin's body), as one box about the origin.
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const Box& b : parts(p.piece).boxes)
        if (b.centre.y - b.half.y < 1.2f) {
            lo = glm::min(lo, b.centre - b.half);
            hi = glm::max(hi, b.centre + b.half);
        }
    if (lo.x > hi.x)
        return false;
    half = {std::max({std::abs(lo.x), std::abs(hi.x), 0.05f}), 0.0f, std::max({std::abs(lo.z), std::abs(hi.z), 0.05f})};
    height = std::max(hi.y, 0.2f);
    return true;
}

bool signalColliders(const World& world, std::vector<redline::Bounds>& out)
{
    // The same test as signalAt's, without its district cache (chunk collision is built on other threads). The
    // heritage arm's boxes are the 9 m arm's, with a wider foot.
    const WorldSettings& st = world.settings();
    if (st.year != 0 || st.town != Town::ShyTown || world.springfield())
        return false;
    const int arm = firstAvailable({"signal_mast_arm_9m"});
    if (arm < 0)
        return false;
    for (const Box& b : parts(arm).boxes) {
        redline::Bounds r;
        r.include(b.centre - b.half);
        r.include(b.centre + b.half);
        out.push_back(r);
    }
    return !parts(arm).boxes.empty();
}

PieceLook signalAt(const World& world, int lx, int lz, int corner)
{
    const WorldSettings& st = world.settings();
    if (st.year != 0 || st.town != Town::ShyTown || world.springfield())
        return {};
    const int arm = firstAvailable({"signal_mast_arm_9m"});
    if (arm < 0)
        return {};
    auto [it, fresh] = g_junctionDistrict.try_emplace({lx, lz}, -1);
    if (fresh) {
        const District* d = world.districtAt(streets::junctionCentre(world, lx, lz));
        it->second = d ? int(d->kind) : -1;
    }
    const bool inDistrict = it->second >= 0;
    const DistrictKind kind = inDistrict ? DistrictKind(it->second) : DistrictKind::Neighbour;
    // The junction's own dice (all four corners alike), then the corner's for wear.
    const uint32_t j = mix(uint32_t(lx) * 0x9E3779B1u ^ mix(uint32_t(lz) + 0x5bd1e995u) ^ uint32_t(st.seed));
    const float u = float(j & 0xFFFFu) / 65535.0f, w = float(mix(j + uint32_t(corner) * 0x632BE5ABu) & 0xFFFFu) / 65535.0f;
    PieceLook look;
    const int heritage = firstAvailable({"signal_mast_arm_heritage"});
    look.piece = int16_t(inDistrict && kind == DistrictKind::Downtown && heritage >= 0 && u < 0.4f ? heritage : arm);
    const Info& info = infos()[size_t(look.piece)];
    look.state = info.hasState[1] && w < wornChance(kind, inDistrict) * 0.8f ? 1 : 0;
    const int variants = std::min(kPieces[look.piece].maxVariants, info.parts.variants);
    if (variants > 0)
        look.variant = uint8_t(std::min(int(float(j >> 16 & 0xFFFFu) / 65536.0f * float(variants + 1)), variants));
    return look;
}

bool polesReady()
{
    static const bool ready = firstAvailable({"power_pole_tangent"}) >= 0;
    return ready;
}

void poleWirePoints(glm::vec3 out[4])
{
    // The tangent pole's (the transformer pole's are the same, its neutral 4 cm lower): phase A and C on the
    // crossarm, phase B on the pin, the neutral.
    static const std::array<glm::vec3, 4> points = [] {
        std::array<glm::vec3, 4> p = {glm::vec3(0.158f, 11.847f, 1.122f), glm::vec3(0.158f, 11.847f, -1.118f),
                                      glm::vec3(0.0f, 12.284f, 0.0f), glm::vec3(0.234f, 9.4f, 0.007f)};
        const int pole = firstAvailable({"power_pole_tangent"});
        if (pole >= 0)
            for (const auto& [name, at] : infos()[size_t(pole)].wires) {
                const int i = name == "phase_a" ? 0 : name == "phase_c" ? 1 : name == "phase_b" ? 2 : name == "neutral" ? 3 : -1;
                if (i >= 0)
                    p[size_t(i)] = at;
            }
        return p;
    }();
    for (int i = 0; i < 4; ++i)
        out[i] = points[size_t(i)];
}

PieceLook poleAt(uint64_t id, bool transformer)
{
    PieceLook look;
    const int tangent = firstAvailable({"power_pole_tangent"});
    if (tangent < 0)
        return look;
    look.piece = int16_t(transformer ? std::max(firstAvailable({"power_pole_transformer"}), tangent) : tangent);
    const Info& info = infos()[size_t(look.piece)];
    // Most are years old: creosote gone grey, tags and staples.
    const uint32_t h = mix(uint32_t(id) ^ mix(uint32_t(id >> 32) + 0x2545F491u));
    look.state = info.hasState[1] && float(h & 0xFFFFu) / 65535.0f < 0.6f ? 1 : 0;
    return look;
}

namespace {

// The junction whose corner a prop stands at (the nearest junction centre).
void nearestJunction(const World& w, glm::vec2 p, int& lx, int& lz)
{
    const glm::vec2 g = (p - w.origin() - glm::vec2(w.roadWidth() * 0.5f)) / w.pitch();
    lx = int(std::lround(g.x));
    lz = int(std::lround(g.y));
}

} // namespace

void streetNames(const World& w, const StreetProp& p, int names[2])
{
    names[0] = names[1] = -1;
    if (!available(p.piece) || !kPieces[p.piece].names || w.springfield())
        return;
    int lx, lz;
    nearestJunction(w, {p.position.x, p.position.z}, lx, lz);
    // Blade a runs along the piece's X, blade b along its Z: each names the street it lies along.
    const glm::vec3 x = yawMatrix(p.yaw) * glm::vec3(1.0f, 0.0f, 0.0f);
    const bool aAlongX = std::abs(x.x) > 0.5f;
    names[0] = aAlongX ? services::streetNumberAlongX(lz) : services::streetNumberAlongZ(lx);
    names[1] = aAlongX ? services::streetNumberAlongZ(lx) : services::streetNumberAlongX(lz);
}

int crossStreetName(const World& w, int lx, int lz, int corner)
{
    // Traffic heading along X crosses the street along Z here, and the other way round.
    const Heading h = Heading(corner);
    return alongX(h) ? services::streetNumberAlongZ(lx) : services::streetNumberAlongX(lz);
}

PieceLook mastArmNameSign()
{
    PieceLook look;
    look.piece = int16_t(firstAvailable({"street_name_mast_arm"}));
    return look;
}

glm::vec3 mastArmNameSignAt(int armPiece)
{
    // Its origin is the arm's centre line. The arm leaves the pole at 5.95 m and rises 2 degrees; the first
    // head hangs at 4.87 m out, 0.31 m wide, and the sign is 1.83 m long: its middle 2.6 m out clears both.
    (void)armPiece;
    const float out = 2.6f;
    return {-out, 5.946f + out * 0.0349f, 0.0f};
}

float poleYaw(const glm::vec3& along) { return std::abs(along.x) > 0.5f ? 0.0f : -1.57079633f; }

glm::vec3 signalGlowPoint(int piece, SignalLens k)
{
    // The lights of .parts.txt sit in front of each lens, in the order red, amber, green per head: the glow
    // comes from the first head out over the road (-X), over the lanes waiting at it.
    const glm::vec3 want = k == LensRed ? glm::vec3(1.0f, 0.02f, 0.01f) : k == LensAmber ? glm::vec3(1.0f, 0.32f, 0.01f)
                                                                                   : glm::vec3(0.01f, 0.85f, 0.42f);
    glm::vec3 best(-4.87f, 5.97f, 0.43f);
    float bestX = 1e9f;
    for (const Light& l : parts(piece).lights)
        if (glm::length(l.color - want) < 0.05f && l.position.x > -6.0f && l.position.x < bestX && l.position.x < -1.0f) {
            bestX = l.position.x;
            best = l.position;
        }
    return best;
}

bool readLevels(int piece, int state, int v, redline::TextureLibrary& textures, std::array<redline::MeshData, 3>& lod,
                std::string* error)
{
    if (!available(piece) || state < 0 || state >= kStates || !infos()[size_t(piece)].hasState[state]) {
        if (error)
            *error = "not fetched";
        return false;
    }
    const Info& info = infos()[size_t(piece)];
    lod = {};
    redline::ModelLoadOptions opt;
    opt.vertexOcclusion = true;
    opt.shareTexturesByImage = true;
    if (v > 0 && size_t(v - 1) < info.variants.size())
        for (const auto& [material, c] : info.variants[size_t(v - 1)].tints)
            opt.tints[material] = {linearToSrgb(c.r), linearToSrgb(c.g), linearToSrgb(c.b)};
    std::vector<std::string> names;
    std::vector<redline::MeshData> nodeMeshes;
    if (!redline::loadGltfParts(pieceFile(piece, std::string(kStateSuffix[state]) + ".gltf"), textures, names, nodeMeshes, opt, error))
        return false;
    // Sort the file's parts into the three levels: <name>_LOD<n> (any state's name before it) to its own
    // level, everything else (stump, glow_, glass_, face_, lids, wheels) to all three.
    for (size_t n = 0; n < names.size(); ++n) {
        redline::MeshData& part = nodeMeshes[n];
        if (part.indices.empty())
            continue;
        const std::string& name = names[n];
        // The stump stays for when the piece snaps off (it isn't drawn under the standing piece); a signal's
        // lenses are drawn by themselves, lit or dark (readLens).
        if (name == "stump" || (kPieces[piece].switched && switchedPart(name)) ||
            (kPieces[piece].names && name.rfind("face_street_", 0) == 0))
            continue;
        const bool glow = name.rfind("glow_", 0) == 0, glass = name.rfind("glass_", 0) == 0;
        for (redline::Vertex& vx : part.vertices) {
            if (glow)
                vx.material = float(redline::Material::Emissive);
            else if (glass)
                vx.material = float(redline::Material::Glass);
        }
        int level = -1;
        if (name.size() > 5 && name.compare(name.size() - 5, 4, "_LOD") == 0)
            level = std::clamp(name.back() - '0', 0, 2);
        for (int l = 0; l < 3; ++l) {
            if (level >= 0 && level != l)
                continue;
            redline::MeshData& into = lod[size_t(l)];
            const uint32_t at = uint32_t(into.vertices.size());
            into.vertices.insert(into.vertices.end(), part.vertices.begin(), part.vertices.end());
            for (uint32_t idx : part.indices)
                into.indices.push_back(at + idx);
            into.glow = std::max(into.glow, part.glow);
        }
    }
    for (redline::MeshData& m : lod) {
        m.bounds = {};
        for (const redline::Vertex& vx : m.vertices)
            m.bounds.include(vx.position);
    }
    return !lod[0].indices.empty();
}

namespace {

// A signal's lenses from its file, each lit (Emissive) and dark (the lens's own colour in daylight, dimmed).
bool readLenses(int piece, int state, int v, redline::TextureLibrary& textures,
                std::array<std::array<redline::MeshData, 2>, kSignalLensCount>& out)
{
    out = {};
    if (!kPieces[piece].switched || !available(piece) || !infos()[size_t(piece)].hasState[state])
        return false;
    const Info& info = infos()[size_t(piece)];
    redline::ModelLoadOptions opt;
    opt.vertexOcclusion = true;
    opt.shareTexturesByImage = true;
    if (v > 0 && size_t(v - 1) < info.variants.size())
        for (const auto& [material, c] : info.variants[size_t(v - 1)].tints)
            opt.tints[material] = {linearToSrgb(c.r), linearToSrgb(c.g), linearToSrgb(c.b)};
    std::vector<std::string> names;
    std::vector<redline::MeshData> nodeMeshes;
    if (!redline::loadGltfParts(pieceFile(piece, std::string(kStateSuffix[state]) + ".gltf"), textures, names, nodeMeshes, opt))
        return false;
    bool any = false;
    for (size_t n = 0; n < names.size(); ++n)
        for (int k = 0; k < kSignalLensCount; ++k) {
            if (names[n] != kSwitchedParts[k] || nodeMeshes[n].indices.empty())
                continue;
            for (int lit = 0; lit < 2; ++lit) {
                redline::MeshData m = nodeMeshes[n];
                // The lens image is pale glass: the colour is the lamp's behind it (sRGB), and an unlit lens is dark
                // glass with a hint of that colour.
                static const glm::vec3 kColour[kSignalLensCount] = {
                    {1.0f, 0.10f, 0.05f}, {1.0f, 0.55f, 0.04f}, {0.10f, 1.0f, 0.62f}, {0.95f, 0.95f, 0.88f}, {1.0f, 0.42f, 0.08f}};
                for (redline::Vertex& vx : m.vertices) {
                    vx.material = float(lit ? redline::Material::Emissive : redline::Material::Plain);
                    vx.color = lit ? kColour[k] : glm::mix(glm::vec3(0.05f), kColour[k] * 0.3f, 0.5f);
                }
                m.bounds = {};
                for (const redline::Vertex& vx : m.vertices)
                    m.bounds.include(vx.position);
                out[size_t(k)][size_t(lit)] = std::move(m);
            }
            any = true;
        }
    return any;
}

} // namespace

int Models::load(redline::TextureLibrary& textures)
{
    m_looks.assign(size_t(kPieceCount), {});
    int loaded = 0;
    for (int i = 0; i < kPieceCount; ++i) {
        const Info& info = infos()[size_t(i)];
        if (!info.available)
            continue;
        const int variants = std::min(kPieces[i].maxVariants, info.parts.variants);
        std::vector<Look>& looks = m_looks[size_t(i)];
        looks.assign(size_t(kStates * (1 + variants)), {});
        const std::string base = baseName(i);
        bool any = false;
        for (int s = 0; s < kStates; ++s) {
            if (!info.hasState[s])
                continue;
            for (int v = 0; v <= variants; ++v) {
                std::array<redline::MeshData, 3> lod;
                std::string error;
                if (!readLevels(i, s, v, textures, lod, &error)) {
                    redline::log::warn("Street prop " + base + ": " + error);
                    continue;
                }
                Look& look = looks[size_t(s * (1 + variants) + v)];
                for (int l = 0; l < 3; ++l) {
                    redline::MeshData& m = lod[size_t(l)];
                    if (m.indices.empty())
                        continue;
                    m_triangles[l] += m.indices.size() / 3;
                    look.lod[l] = int(m_meshes.size());
                    m_meshes.push_back(std::make_unique<redline::Mesh>(m));
                }
                // A level that's missing draws the next one that isn't.
                for (int l = 1; l < 3; ++l)
                    if (look.lod[l] < 0)
                        look.lod[l] = look.lod[l - 1];
                for (int l = 1; l >= 0; --l)
                    if (look.lod[l] < 0)
                        look.lod[l] = look.lod[l + 1];
                std::array<std::array<redline::MeshData, 2>, kSignalLensCount> lenses;
                if (readLenses(i, s, v, textures, lenses))
                    for (int k = 0; k < kSignalLensCount; ++k)
                        for (int lit = 0; lit < 2; ++lit)
                            if (!lenses[size_t(k)][size_t(lit)].indices.empty()) {
                                look.lens[k][lit] = int(m_meshes.size());
                                m_meshes.push_back(std::make_unique<redline::Mesh>(lenses[size_t(k)][size_t(lit)]));
                            }
                any = any || look.lod[0] >= 0;
            }
        }
        // A state that didn't load borrows the new one.
        for (int s = 1; s < kStates; ++s)
            for (int v = 0; v <= variants; ++v)
                if (looks[size_t(s * (1 + variants) + v)].lod[0] < 0)
                    looks[size_t(s * (1 + variants) + v)] = looks[size_t(v)];
        loaded += any;
    }
    // The street name blades: each printed with every name of the sheet (76 small meshes a blade).
    m_faces.assign(size_t(kPieceCount), {});
    const std::string sheet = redline::assetPath("props/street-names.png");
    if (redline::fileExists(sheet))
        for (int i = 0; i < kPieceCount; ++i) {
            if (!kPieces[i].names || !infos()[size_t(i)].available)
                continue;
            redline::TextureLayerDesc desc;
            desc.name = "street-props/street-names";
            desc.albedo = sheet;
            desc.flatColor = {0.0f, 0.41f, 0.28f};
            const int layer = textures.add(desc);
            redline::ModelLoadOptions opt;
            opt.vertexOcclusion = true;
            opt.shareTexturesByImage = true;
            std::vector<std::string> names;
            std::vector<redline::MeshData> parts;
            if (!redline::loadGltfParts(pieceFile(i, ".gltf"), textures, names, parts, opt))
                continue;
            for (size_t n = 0; n < names.size(); ++n) {
                const int blade = names[n] == "face_street_a" ? 0 : names[n] == "face_street_b" ? 1 : -1;
                if (blade < 0 || parts[n].indices.empty())
                    continue;
                std::vector<int>& cells = m_faces[size_t(i)][size_t(blade)];
                cells.assign(size_t(services::kStreetNames), -1);
                for (int name = 0; name < services::kStreetNames; ++name) {
                    // The blade's image fills 0..1: its cell of the sheet, 4 across and 19 down.
                    redline::MeshData m = parts[n];
                    const glm::vec2 cell(float(name % 4), float(name / 4));
                    for (redline::Vertex& v : m.vertices) {
                        v.uv = (cell + glm::clamp(v.uv, 0.0f, 1.0f)) / glm::vec2(4.0f, 19.0f);
                        v.layer = float(layer);
                        v.material = float(redline::Material::Plain);
                    }
                    cells[size_t(name)] = int(m_meshes.size());
                    m_meshes.push_back(std::make_unique<redline::Mesh>(m));
                }
            }
        }
    if (loaded > 0) {
        char msg[200];
        std::snprintf(msg, sizeof msg, "Street props (Redline-Environment-Props): %d of %d pieces, %zu meshes, %zu / %zu / %zu triangles by level",
                      loaded, kPieceCount, m_meshes.size(), m_triangles[0], m_triangles[1], m_triangles[2]);
        redline::log::info(msg);
    }
    return loaded;
}

const Models::Look* Models::find(PieceLook p) const
{
    if (p.piece < 0 || size_t(p.piece) >= m_looks.size())
        return nullptr;
    const std::vector<Look>& looks = m_looks[size_t(p.piece)];
    const int variants = int(looks.size()) / kStates - 1;
    if (variants < 0)
        return nullptr;
    const int k = std::min(int(p.state), kStates - 1) * (1 + variants) + std::min(int(p.variant), variants);
    const Look& look = looks[size_t(k)];
    return look.lod[0] < 0 ? nullptr : &look;
}

const redline::Mesh* Models::mesh(PieceLook p, float distance, const redline::Mesh** shadow) const
{
    const Look* look = find(p);
    if (!look)
        return nullptr;
    const PieceDef& def = kPieces[p.piece];
    const int level = distance < def.lod0 ? 0 : distance < def.lod1 ? 1 : 2;
    if (shadow)
        *shadow = m_meshes[size_t(look->lod[2])].get();
    return m_meshes[size_t(look->lod[level])].get();
}

const redline::Mesh* Models::mesh(const StreetProp& p, float distance, const redline::Mesh** shadow) const
{
    return mesh(PieceLook{p.piece, p.state, p.variant}, distance, shadow);
}

const redline::Mesh* Models::lens(PieceLook p, SignalLens k, bool lit) const
{
    const Look* look = find(p);
    if (!look || k < 0 || k >= kSignalLensCount)
        return nullptr;
    const int m = look->lens[k][lit ? 1 : 0];
    return m < 0 ? nullptr : m_meshes[size_t(m)].get();
}

const redline::Mesh* Models::nameFace(int piece, int blade, int name) const
{
    if (piece < 0 || size_t(piece) >= m_faces.size() || blade < 0 || blade > 1)
        return nullptr;
    const std::vector<int>& cells = m_faces[size_t(piece)][size_t(blade)];
    if (name < 0 || size_t(name) >= cells.size() || cells[size_t(name)] < 0)
        return nullptr;
    return m_meshes[size_t(cells[size_t(name)])].get();
}

size_t Models::triangles(int lod) const { return lod >= 0 && lod < 3 ? m_triangles[lod] : 0; }

} // namespace sandbox::streetkit
