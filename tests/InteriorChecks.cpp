// Headless checks of the generated interiors (interiors/):
//
//   * every Interior-tier building in Shy Town that gets a plan passes every
//     rule (stairs, doors, windows, reachability, flats complete...);
//   * every plannable use plans on a spread of synthetic shells, narrow to wide,
//     two floors to eight, and the plans pass;
//   * plans are deterministic (same lot, same plan);
//   * the plan's windows are where the facade draws them, the street door is on
//     the front wall at the sidewalk, and the plan sits inside its lot;
//   * the geometry builds (render and collision) with sane triangle counts;
//   * blockSummary counts homes, beds and job posts for NPC routines.
//
// Run RedlineInteriorChecks; non-zero exit if any check failed.
// INTERIOR_VERBOSE=1 prints every failing rule and a census by use.

#include <redline/physics/PhysicsWorld.h>
#include "Simulation.h"
#include "Pedestrians.h"
#include "interiors/IndoorStreaming.h"
#include "interiors/PortalFile.h"
#include "interiors/Occupants.h"
#include "interiors/Tenants.h"
#include "life/Life.h"
#include "World.h"
#include "WorldMeshes.h"
#include "buildings/Catalog.h"
#include "interiors/FloorPlan.h"
#include "interiors/Business.h"
#include "interiors/Clutter.h"
#include "interiors/FixtureKit.h"
#include "interiors/Furnish.h"
#include "interiors/HandBuilt.h"
#include "interiors/PieceUse.h"
#include "furniture/FurnitureStream.h"
#include "furniture/FurnitureCatalog.h"
#include "furniture/FurnitureStock.h"
#include <redline/Textures.h>
#include <fstream>
#include "interiors/Interiors.h"
#include "interiors/InteriorSystem.h"
#include "interiors/InteriorPieces.h"
#include "interiors/Portals.h"
#include "interiors/Wear.h"
#include "places/Furniture.h"
#include <redline/Textures.h>
#include <glm/gtc/matrix_transform.hpp>
#include "interiors/LandmarkInteriors.h"
#include "buildings/MarinaPity.h"
#include "buildings/WheeliesTower.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace sandbox;
using namespace sandbox::interiors;

namespace {

int g_failures = 0;
bool g_verbose = false;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// How long a fixed piece of work (allocation, sorting, float maths: the mix furnishing does)
// takes on this machine right now, in ms; the best of a few tries. The timing budgets
// are for an idle cloud CPU (kCalibrationReferenceMs there): on a busier or slower
// runner they stretch by the same factor, so they keep checking the code's cost, not
// the runner's load.
constexpr double kCalibrationReferenceMs = 18.0;
double calibrationMs()
{
    double best = 1e9;
    for (int k = 0; k < 3; ++k) {
        const auto t0 = std::chrono::steady_clock::now();
        uint64_t h = 0x9E3779B97F4A7C15ull + uint64_t(k);
        double acc = 0.0;
        for (int round = 0; round < 6; ++round) {
            std::vector<float> v(40000);
            for (float& x : v) {
                h ^= h << 13, h ^= h >> 7, h ^= h << 17;
                x = float(h % 100000) * 0.001f;
            }
            std::sort(v.begin(), v.end());
            for (size_t i = 1; i < v.size(); i += 3)
                acc += std::sqrt(double(v[i]) + 1.0) * std::sin(double(v[i - 1]));
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (acc == 12345.678) // keep the work
            std::printf("~");
        best = std::min(best, ms);
    }
    return best;
}

bool samePlan(const FloorPlan& a, const FloorPlan& b)
{
    if (a.floors != b.floors || a.rooms.size() != b.rooms.size() || a.doors.size() != b.doors.size() ||
        a.units.size() != b.units.size())
        return false;
    for (size_t i = 0; i < a.rooms.size(); ++i)
        if (a.rooms[i].kind != b.rooms[i].kind || a.rooms[i].r.u0 != b.rooms[i].r.u0 || a.rooms[i].r.v1 != b.rooms[i].r.v1)
            return false;
    return true;
}

// A rule's words without its numbers and room names ("room 12 (bedroom, floor 3)..." -> "room # (...)...").
std::string ruleOf(const std::string& e)
{
    std::string out;
    bool paren = false;
    for (char c : e) {
        if (c == '(') { paren = true; out += "(...)"; continue; }
        if (c == ')') { paren = false; continue; }
        if (paren)
            continue;
        if ((c >= '0' && c <= '9') || c == '.' || c == '-') {
            if (out.empty() || out.back() != '#')
                out += '#';
            continue;
        }
        out += c;
    }
    return out;
}

Shell synthetic(float W, float D, int floors, int sideBays, bool storefront)
{
    Shell s;
    s.W = W;
    s.D = D;
    s.floors = floors;
    s.bays[0] = s.bays[1] = std::max(1, int(std::lround(W / 3.0f)));
    s.bays[2] = s.bays[3] = std::max(1, sideBays);
    for (int side = 0; side < 4; ++side)
        s.windows[side] = side <= 1 ? 0xffu : 0u;
    s.storefront[0] = storefront;
    return s;
}

} // namespace

int main()
{
    g_verbose = std::getenv("INTERIOR_VERBOSE") != nullptr;
    std::printf("Interior checks\n");

    // ---- Synthetic shells --------------------------------------------------
    std::printf("Synthetic shells\n");
    const buildings::Use uses[] = {buildings::Use::TwoFlat, buildings::Use::Greystone, buildings::Use::Walkup,
                                   buildings::Use::MixedUse, buildings::Use::Apartments, buildings::Use::Office,
                                   buildings::Use::Hotel, buildings::Use::Loft, buildings::Use::Warehouse};
    int synthPlans = 0, synthPass = 0, synthTried = 0;
    for (buildings::Use use : uses) {
        int planned = 0, passed = 0;
        for (float W : {7.5f, 9.0f, 12.0f, 16.0f, 22.0f, 30.0f})
            for (float D : {12.0f, 18.0f, 24.0f, 32.0f})
                for (int floors : {2, 3, 5, 8}) {
                    const bool shop = use == buildings::Use::MixedUse;
                    const Shell s = synthetic(W, D, floors, int(std::lround(D / 3.2f)), shop);
                    const uint64_t seed = uint64_t(W * 131.0f) ^ (uint64_t(D * 977.0f) << 8) ^ uint64_t(floors);
                    const FloorPlan p = planBuilding(use, s, seed);
                    ++synthTried;
                    if (!p.valid())
                        continue;
                    ++planned;
                    const std::vector<std::string> errs = checkPlan(p);
                    if (errs.empty())
                        ++passed;
                    else if (g_verbose)
                        for (const std::string& e : errs)
                            std::printf("    %s %.1fx%.1f x%d: %s\n", buildings::useName(use), W, D, floors, e.c_str());
                }
        synthPlans += planned;
        synthPass += passed;
        check(planned > 20, std::string(buildings::useName(use)) + " plans on most shells", planned);
        check(passed == planned, std::string(buildings::useName(use)) + " plans all pass the rules", passed);
    }
    std::printf("  %d of %d shells planned, %d pass\n", synthPlans, synthTried, synthPass);

    // ---- The city ----------------------------------------------------------
    std::printf("Shy Town\n");
    const auto t0 = std::chrono::steady_clock::now();
    World world{WorldSettings{}};
    const float kerb = world.settings().kerbHeight;
    const int n = world.blocksPerSide();
    int interiorLots = 0, planned = 0, failed = 0, notDeterministic = 0, outsideLot = 0, doorOff = 0, windowOff = 0;
    int emptyMesh = 0, heavyMesh = 0, rooms = 0, units = 0, homes = 0, beds = 0, jobs = 0, summaryBlocks = 0;
    size_t maxTris = 0, totalTris = 0;
    double planMs = 0.0, meshMs = 0.0;
    std::map<std::string, int> byUse;
    std::map<std::string, int> ruleCounts, whyNot;
    int bedroomsMax = 0, oversized = 0;
    // Furnishing (I2): rule breaks, pieces, and the anchors rooms should have.
    int furnishFails = 0;
    int kitFails = 0, unlitRooms = 0, kitPartCount = 0;
    int clutterFails = 0, clutterNotSame = 0;
    size_t propCount = 0, lootCount = 0;
    double dressMs = 0.0;
    std::map<std::string, int> clutterRules;
    std::map<std::string, std::pair<int, int>> dressed; // room kind -> (rooms, rooms with enough props)
    std::vector<int> propUse(size_t(interiors::kPropCount), 0);
    size_t pieceCount = 0, modelCount = 0;
    double furnishMs = 0.0;
    const double calibBefore = calibrationMs();
    std::map<std::string, std::pair<int, int>> anchors; // room kind -> (rooms, with their main piece)
    std::map<std::string, int> furnishRules;
    std::map<std::string, float> biggest;
    for (int bz = 0; bz < n; ++bz)
        for (int bx = 0; bx < n; ++bx) {
            if (world.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan block = world.planBlock(bx, bz);
            bool any = false;
            for (const Lot& lot : block.lots) {
                const buildings::BuildingInfo info = buildings::catalogEntry(block, lot);
                if (info.access != buildings::Access::Interior || !plannable(info.use))
                    continue;
                ++interiorLots;
                const auto a = std::chrono::steady_clock::now();
                PlacedPlan pp;
                const bool ok = planForLot(block, lot, kerb, pp);
                planMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
                if (!ok) {
                    // Why not: no shell (the facade can't take one), no plan fits, or a rule.
                    Shell shell;
                    int facing = 0;
                    if (!interiorShell(block, lot, kerb, info, shell, facing))
                        ++whyNot["no shell"];
                    else {
                        const FloorPlan p = planBuilding(info.use, shell, info.plan, kMaxRealFloors);
                        if (!p.valid())
                            ++whyNot[std::string("no plan fits: ") + buildings::useName(info.use)];
                        else
                            for (const std::string& e : checkPlan(p)) {
                                ++whyNot[std::string(buildings::useName(info.use)) + ": " + ruleOf(e)];
                                if (g_verbose)
                                    std::printf("    rejected %s %.1fx%.1f x%d: %s\n", buildings::useName(info.use), shell.W,
                                                shell.D, shell.floors, e.c_str());
                            }
                    }
                    continue;
                }
                if (pp.plan.units.size() > 0)
                    for (const Unit& u : pp.plan.units)
                        bedroomsMax = std::max(bedroomsMax, u.bedrooms);
                ++planned;
                any = true;
                ++byUse[buildings::useName(info.use)];
                rooms += int(pp.plan.rooms.size());
                for (const Room& r : pp.plan.rooms) {
                    const bool home = r.unit >= 0 && pp.plan.units[size_t(r.unit)].kind == interiors::UnitKind::Flat;
                    if (!home)
                        continue;
                    float& big = biggest[roomName(r.kind)];
                    big = std::max(big, r.r.area());
                    const float limit = r.kind == RoomKind::Bedroom ? 32.0f : r.kind == RoomKind::Living ? 75.0f
                                      : r.kind == RoomKind::Bath ? 18.0f : r.kind == RoomKind::Closet ? 26.0f : 50.0f;
                    if (r.r.area() > limit) {
                        ++oversized;
                        if (g_verbose)
                            std::printf("    oversized %s %.1f x %.1f in a %s %.1f x %.1f\n", roomName(r.kind), r.r.width(), r.r.depth(),
                                        buildings::useName(info.use), pp.plan.shell.W, pp.plan.shell.D);
                    }
                }
                units += int(pp.plan.units.size());

                const std::vector<std::string> errs = checkPlan(pp.plan);
                if (!errs.empty()) {
                    ++failed;
                    for (const std::string& e : errs) {
                        ++ruleCounts[ruleOf(e)];
                        if (g_verbose)
                            std::printf("    block %d,%d %s: %s\n", bx, bz, buildings::useName(info.use), e.c_str());
                    }
                }
                {
                    const auto f0 = std::chrono::steady_clock::now();
                    const std::vector<Piece> pieces = furnishPlan(pp.plan, lot.seed);
                    furnishMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - f0).count();
                    pieceCount += pieces.size();
                    std::vector<char> hasAnchor(pp.plan.rooms.size(), 0);
                    for (const Piece& pc : pieces) {
                        modelCount += pc.fixture == Fixture::None ? 1 : 0;
                        const RoomKind k = pp.plan.rooms[size_t(pc.room)].kind;
                        const bool anchor = (k == RoomKind::Bedroom && pc.model == FurnitureId::Bed && pc.fixture == Fixture::None) ||
                                            (k == RoomKind::HotelRoom && pc.model == FurnitureId::Bed && pc.fixture == Fixture::None) ||
                                            (k == RoomKind::Kitchen && pc.fixture == Fixture::KitchenRun) ||
                                            (k == RoomKind::Bath && pc.fixture == Fixture::Toilet) ||
                                            (k == RoomKind::Living && pc.fixture == Fixture::None &&
                                             (pc.model == FurnitureId::Sofa || pc.model == FurnitureId::SofaChesterfield ||
                                              pc.model == FurnitureId::SofaSectional || pc.model == FurnitureId::ArmChair)) ||
                                            (k == RoomKind::Dining && pc.fixture == Fixture::None &&
                                             (pc.model == FurnitureId::DiningTable || pc.model == FurnitureId::RoundTable)) ||
                                            (k == RoomKind::ShopFloor && (pc.fixture == Fixture::Counter || pc.fixture == Fixture::Washer ||
                                                                            (pc.fixture == Fixture::None && pc.model == FurnitureId::ModernArmChair))) ||
                                            (k == RoomKind::OpenOffice && pc.model == FurnitureId::OfficeDesk && pc.fixture == Fixture::None);
                        if (anchor)
                            hasAnchor[size_t(pc.room)] = 1;
                    }
                    for (size_t ri = 0; ri < pp.plan.rooms.size(); ++ri) {
                        const RoomKind k = pp.plan.rooms[ri].kind;
                        const Condition rc = unitCondition(pp.plan, pp.plan.rooms[ri].unit);
                        if (rc.vacant || rc.burnt)
                            continue; // empty or burnt out: nothing's meant to be there (I11b)
                        if (k == RoomKind::Bedroom || k == RoomKind::HotelRoom || k == RoomKind::Kitchen || k == RoomKind::Bath ||
                            k == RoomKind::Living || k == RoomKind::Dining || k == RoomKind::ShopFloor || k == RoomKind::OpenOffice) {
                            auto& a = anchors[roomName(k)];
                            ++a.first;
                            a.second += hasAnchor[ri];
                            if (!hasAnchor[ri] && g_verbose) {
                                const Rect in = innerRect(pp.plan, pp.plan.rooms[ri].r);
                                std::printf("    unfurnished %s %.1f x %.1f in a %s\n", roomName(k), in.width(), in.depth(),
                                            buildings::useName(info.use));
                            }
                        }
                    }
                    // The fixture kit: every fixture it draws gets its models, a kitchen's
                    // modules fill its run without spilling past either end, every room a light.
                    for (const Piece& pc : pieces) {
                        if (!kitDraws(pc.fixture))
                            continue;
                        std::vector<KitPart> parts;
                        interiors::kitParts(pp.plan, pc, parts);
                        kitPartCount += int(parts.size());
                        bool ok = !parts.empty();
                        if (pc.fixture == Fixture::KitchenRun) {
                            const glm::vec2 rt{pc.front().y, -pc.front().x};
                            for (const KitPart& kp : parts) {
                                if (kp.y > 0.5f)
                                    continue; // wall cabinets, the hood
                                const float x = glm::dot(kp.at - pc.at, rt), half = kitSize(kp.kit).x * kp.scaleX * 0.5f;
                                if (x - half < -pc.size.x * 0.5f - 0.03f || x + half > pc.size.x * 0.5f + 0.03f)
                                    ok = false;
                            }
                        }
                        if (!ok) {
                            ++kitFails;
                            if (g_verbose)
                                std::printf("    kit: %s %.2f m wide doesn't fit its parts\n", fixtureName(pc.fixture), pc.size.x);
                        }
                    }
                    {
                        std::vector<char> lit(pp.plan.rooms.size(), 0);
                        for (size_t ri = 0; ri < pp.plan.rooms.size(); ++ri) {
                            std::vector<KitPart> lights;
                            roomLights(pp.plan, int(ri), lights);
                            const Rect in = innerRect(pp.plan, pp.plan.rooms[ri].r);
                            for (const KitPart& l : lights)
                                if (l.at.x > in.u0 && l.at.x < in.u1 && l.at.y > in.v0 && l.at.y < in.v1 && l.y > 1.9f)
                                    lit[ri] = 1;
                            if (!lit[ri] && habitable(pp.plan.rooms[ri].kind))
                                ++unlitRooms;
                        }
                    }
                    // Clutter (I4): every room dressed by its household, nothing floating,
                    // overlapping or in the way, and the same every time.
                    {
                        const std::vector<KitPart> kit = buildingKit(pp.plan, pieces);
                        const auto d0 = std::chrono::steady_clock::now();
                        const std::vector<interiors::PropPart> props = interiors::dressPlan(pp.plan, pieces, kit);
                        dressMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - d0).count();
                        propCount += props.size();
                        std::vector<int> perRoom(pp.plan.rooms.size(), 0);
                        for (const interiors::PropPart& pr : props) {
                            ++propUse[size_t(pr.prop)];
                            lootCount += interiors::propLoot(pr.prop) != interiors::Loot::None ? 1 : 0;
                            if (pr.room >= 0)
                                ++perRoom[size_t(pr.room)];
                        }
                        for (size_t ri = 0; ri < pp.plan.rooms.size(); ++ri) {
                            const RoomKind k = pp.plan.rooms[ri].kind;
                            int need = 0;
                            switch (k) {
                            case RoomKind::Living: need = 5; break;
                            case RoomKind::Kitchen: need = 5; break;
                            case RoomKind::Bedroom: need = 4; break;
                            case RoomKind::Dining: need = 2; break;
                            case RoomKind::Bath: need = 2; break;
                            case RoomKind::OpenOffice: need = 4; break;
                            default: break;
                            }
                            if (!need)
                                continue;
                            auto& dd = dressed[roomName(k)];
                            ++dd.first;
                            dd.second += perRoom[ri] >= need ? 1 : 0;
                        }
                        const std::vector<std::string> cerr = interiors::checkClutter(pp.plan, pieces, props);
                        if (!cerr.empty()) {
                            ++clutterFails;
                            for (const std::string& e : cerr) {
                                ++clutterRules[ruleOf(e)];
                                if (g_verbose)
                                    std::printf("    clutter %s: %s\n", buildings::useName(info.use), e.c_str());
                            }
                        }
                        const std::vector<interiors::PropPart> again2 = interiors::dressPlan(pp.plan, pieces, kit);
                        bool same = again2.size() == props.size();
                        for (size_t i = 0; same && i < props.size(); ++i)
                            same = again2[i].prop == props[i].prop && again2[i].at == props[i].at && again2[i].y == props[i].y;
                        clutterNotSame += same ? 0 : 1;
                    }
                    const std::vector<std::string> ferr = checkFurnishing(pp.plan, pieces);
                    if (!ferr.empty()) {
                        ++furnishFails;
                        for (const std::string& e : ferr) {
                            ++furnishRules[ruleOf(e)];
                            if (g_verbose)
                                std::printf("    furnishing %s: %s\n", buildings::useName(info.use), e.c_str());
                        }
                    }
                }
                PlacedPlan again;
                if (!planForLot(block, lot, kerb, again) || !samePlan(pp.plan, again.plan))
                    ++notDeterministic;

                // The plan sits inside its lot.
                const Shell& s = pp.plan.shell;
                bool inside = true;
                for (glm::vec2 c : {glm::vec2(0, 0), glm::vec2(s.W, 0), glm::vec2(0, s.D), glm::vec2(s.W, s.D)}) {
                    const glm::vec3 w = pp.frame.P(c.x, c.y, 0.0f);
                    inside &= w.x > lot.x0 - 0.05f && w.x < lot.x1 + 0.05f && w.z > lot.z0 - 0.05f && w.z < lot.z1 + 0.05f;
                }
                outsideLot += inside ? 0 : 1;

                // The street door is in the front wall (v = 0), between windows.
                if (pp.plan.streetDoor < 0 || pp.plan.streetDoor >= int(pp.plan.doors.size()))
                    ++doorOff;
                else {
                    const Door& d = pp.plan.doors[size_t(pp.plan.streetDoor)];
                    if (!d.alongU || std::abs(d.line) > 0.01f || d.floor != 0 || d.b != -1 || d.t0 < 0.0f || d.t1 > s.W)
                        ++doorOff;
                }

                // Windows on real floors line up with the facade's bays on every side.
                for (int f = 1; f < pp.plan.floors; ++f)
                    for (int side = 0; side < 4; ++side) {
                        const std::vector<float> c = windowCentres(s, side, f);
                        const bool has = (s.windows[side] >> f) & 1u;
                        if (has != !c.empty())
                            ++windowOff;
                        for (size_t i = 0; i < c.size(); ++i) {
                            const float expect = (float(i) + 0.5f) * s.bay(side);
                            if (std::abs(c[i] - expect) > 0.02f)
                                ++windowOff;
                        }
                    }

                // Geometry: every few plans (it is the slow part).
                if (planned % 7 == 1) {
                    const auto m0 = std::chrono::steady_clock::now();
                    redline::MeshBuilder mb, col;
                    buildInterior(mb, pp, false);
                    buildInterior(col, pp, true);
                    meshMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m0).count();
                    const size_t tris = mb.data().indices.size() / 3;
                    totalTris += tris;
                    maxTris = std::max(maxTris, tris);
                    if (tris < 200 || col.data().indices.size() / 3 < 50)
                        ++emptyMesh;
                    if (tris > 400000)
                        ++heavyMesh;
                }
            }
            if (any) {
                const BlockSummary sum = blockSummary(block, kerb);
                ++summaryBlocks;
                homes += sum.homes;
                beds += sum.beds;
                jobs += sum.jobPosts;
            }
        }
    const double cityMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  %d interior-tier lots of plannable uses, %d planned (%d rooms, %d units) in %.0f ms (plans %.0f ms, meshes %.0f ms)\n",
                interiorLots, planned, rooms, units, cityMs, planMs, meshMs);
    for (const auto& [use, count] : byUse)
        std::printf("    %-12s %d\n", use.c_str(), count);
    for (const auto& [why, count] : whyNot)
        std::printf("    not planned %4d x  %s\n", count, why.c_str());
    for (const auto& [rule, count] : ruleCounts)
        std::printf("    rule broken %4d x  %s\n", count, rule.c_str());
    check(planned > 100, "hundreds of Shy Town buildings get real interiors", planned);
    check(interiorLots > 0 && planned * 10 >= interiorLots * 7, "at least 70% of interior-tier lots plan",
          interiorLots > 0 ? 100.0 * planned / interiorLots : 0.0);
    check(failed == 0, "every city plan passes every rule", failed);
    check(notDeterministic == 0, "plans come out the same every time", notDeterministic);
    check(outsideLot == 0, "every plan sits inside its lot", outsideLot);
    check(doorOff == 0, "every street door is in the front wall at the sidewalk", doorOff);
    check(windowOff == 0, "real windows line up with the facade's bays", windowOff);
    check(emptyMesh == 0, "every interior builds geometry and collision", emptyMesh);
    check(heavyMesh == 0, "no interior is over 400k triangles", double(maxTris));
    check(planned == 0 || planMs / planned < 5.0, "a plan takes under 5 ms", planned ? planMs / planned : 0.0);
    std::printf("  geometry: %zu triangles on average, %zu at most\n",
                planned ? totalTris / std::max<size_t>(1, size_t((planned + 6) / 7)) : 0, maxTris);
    std::printf("  census: %d blocks, %d homes, %d beds, %d job posts\n", summaryBlocks, homes, beds, jobs);
    for (const auto& [kind, area] : biggest)
        std::printf("    biggest %-12s %.0f m2\n", kind.c_str(), area);
    check(oversized * 500 < rooms, "flats' rooms are sensible sizes: under 0.2% past bedroom 32 m2, parlour 75 m2, bath 18 m2", oversized);
    std::printf("  furnishing: %zu pieces (%zu models) in %.0f ms\n", pieceCount, modelCount, furnishMs);
    for (const auto& [rule, count] : furnishRules)
        std::printf("    furnishing rule broken %4d x  %s\n", count, rule.c_str());
    check(furnishFails == 0, "every building's furniture keeps doors, windows and paths clear", furnishFails);
    for (const auto& [kind, a] : anchors)
        check(a.first == 0 || a.second * 100 >= a.first * 90, "90% of " + kind + "s get their main piece",
              a.first ? 100.0 * a.second / a.first : 100.0);
    std::printf("  fixture kit: %d parts\n", kitPartCount);
    check(kitFails == 0, "every kitchen, bath and laundry gets its fixture models, inside its run", kitFails);
    check(unlitRooms == 0, "every habitable room has a ceiling light over 1.9 m up, inside it", unlitRooms);
    std::printf("  clutter: %zu props (%zu you can pocket), %.1f ms a building\n", propCount, lootCount, planned ? dressMs / planned : 0.0);
    if (g_verbose)
        for (int k = 0; k < interiors::kPropCount; ++k)
            std::printf("    %-20s %d\n", interiors::propNodeName(interiors::Prop(k)), propUse[size_t(k)]);
    for (const auto& r : clutterRules)
        std::printf("    clutter rule broken %dx: %s\n", r.second, r.first.c_str());
    check(clutterFails == 0, "every room's clutter rests on something, clear of doors, windows and paths", clutterFails);
    check(clutterNotSame == 0, "clutter comes out the same every time", clutterNotSame);
    for (const auto& d : dressed)
        check(d.second.first == 0 || d.second.second * 100 >= d.second.first * 85, "85% of " + d.first + "s look lived in",
              d.second.first ? 100.0 * d.second.second / d.second.first : 0.0);
    {
        int unused = 0;
        for (int k = 0; k < interiors::kPropCount; ++k)
            if (!propUse[size_t(k)]) {
                ++unused;
                std::printf("    never placed: %s\n", interiors::propNodeName(interiors::Prop(k)));
            }
        check(unused == 0, "every clutter prop turns up somewhere", unused);
    }
    // Shops (I6): which --interior N is which business (verbose), and every trade turns up.
    {
        std::map<std::string, int> trades;
        std::map<int, int> unitHist;
        int agree = 0, shopsSeen = 0;
        for (int i = 0; i < 400; ++i) {
            PlacedPlan pp;
            if (!interiors::InteriorSystem::find(world, i, pp))
                break;
            for (const auto& r : pp.plan.rooms)
                if (r.kind == RoomKind::ShopFloor && r.floor == 0) {
                    const char* kind = interiors::businessKind(interiors::businessFor(pp.plan, r.unit));
                    agree += interiors::businessAt(pp.info.plan, r.unit) == interiors::businessFor(pp.plan, r.unit) &&
                                     interiors::businessNameAt(pp.info.plan, r.unit) == interiors::businessName(pp.plan, r.unit)
                                 ? 1 : 0;
                    ++shopsSeen;
                    unitHist[r.unit]++;
                    if (g_verbose && trades[kind] < 2)
                        std::printf("    --interior %d: %s, a %s\n", i, interiors::businessName(pp.plan, r.unit).c_str(), kind);
                    ++trades[kind];
                }
        }
        check(int(trades.size()) == interiors::kBusinessCount, "every kind of business is somewhere in the 400 nearest interiors",
              double(trades.size()));
        check(shopsSeen > 0 && agree == shopsSeen, "a lot's plan seed alone names the same business as its plan (signs match)", agree);
        for (const auto& [u, n] : unitHist)
            std::printf("    street shops in unit %d: %d\n", u, n);
    }
    // The property hook (I7): the buildings with interiors say they're ready; a plain one doesn't.
    {
        int ready = 0, tried = 0, plainReady = 0;
        for (int bz = 40; bz < n && tried < 30; ++bz)
            for (int bx = 40; bx < n && tried < 30; ++bx) {
                if (world.blockKind(bx, bz) != BlockKind::Urban)
                    continue;
                const BlockPlan block = world.planBlock(bx, bz);
                for (const Lot& lot : block.lots) {
                    PlacedPlan pp;
                    const bool planned = planForLot(block, lot, kerb, pp);
                    const bool r = interiors::interiorReady(block, lot, kerb);
                    if (planned) {
                        ++tried;
                        ready += r ? 1 : 0;
                    } else if (r) {
                        ++plainReady;
                    }
                }
            }
        check(tried > 0 && ready == tried, "every building with an interior reports itself ready for the property market", ready);
        check(plainReady == 0, "a building with no interior never does", plainReady);
    }
    // Pocketing (I4c): stand by something worth taking, take it, and it stays gone after a reload.
    {
        PlacedPlan first;
        int gotLoot = 0, gone = 0, staysGone = 0, worth = 0;
        if (interiors::InteriorSystem::find(world, 0, first)) {
            interiors::InteriorSystem sys(world);
            float yaw = 0.0f;
            const glm::vec3 door = interiors::InteriorSystem::entry(first, 0, yaw);
            sys.update(door, 0.016f, nullptr);
            const interiors::InteriorSystem::PropInstance* target = nullptr;
            for (const auto& p : sys.props())
                if (interiors::propLoot(p.prop) != interiors::Loot::None && p.value > 0) {
                    target = &p;
                    break;
                }
            if (target) {
                const glm::vec3 at = target->position;
                const glm::vec3 feet{at.x - 0.6f, std::floor(at.y / 0.5f) * 0.5f, at.z};
                const glm::vec3 feetOnFloor{feet.x, at.y - 0.8f, feet.z};
                const auto* seen = sys.lootAt(feetOnFloor, glm::vec3(1.0f, 0.0f, 0.0f));
                gotLoot = seen ? 1 : 0;
                if (seen) {
                    const uint64_t key = seen->key;
                    const size_t before = sys.props().size();
                    const auto took = sys.take(*seen);
                    worth = took.value;
                    gone = sys.props().size() == before - 1 ? 1 : 0;
                    std::ostringstream saved;
                    sys.save(saved);
                    interiors::InteriorSystem again(world);
                    std::istringstream in(saved.str());
                    std::string line;
                    while (std::getline(in, line))
                        again.loadLine(line);
                    again.update(door, 0.016f, nullptr);
                    staysGone = 1;
                    for (const auto& p : again.props())
                        if (p.key == key)
                            staysGone = 0;
                    std::printf("  took %s worth $%d\n", interiors::propName(took.prop), worth);
                }
            }
        }
        // Doors that work: locks by the hour, a kick-in that stays broken, solid shut leaves.
        {
            PlacedPlan at;
            int nightLocked = 0, noonLocked = 0, shopsOpenAtNoon = 0, shopsShutAtNight = 0, shops = 0;
            int found = 0, broke = 0, kicksTaken = 0, opensAfter = 0, staysBroken = 0, solid = 0, blocks = 0;
            if (interiors::InteriorSystem::find(world, 0, at)) {
                float yw = 0.0f;
                const glm::vec3 p0 = interiors::InteriorSystem::entry(at, 0, yw);
                redline::physics::PhysicsWorld physics; // outlives the doors' bodies
                interiors::InteriorSystem sys(world);
                sys.setPhysics(&physics);
                sys.setHour(12.5f);
                sys.update(p0, 0.016f, nullptr);
                for (const auto& d : sys.doors()) {
                    noonLocked += d.locked ? 1 : 0;
                    if (d.kind == interiors::DoorKind::Street && d.sign.find("closed, opens") != std::string::npos) {
                        ++shops;
                        shopsOpenAtNoon += d.locked ? 0 : 1;
                    }
                }
                sys.setHour(4.0f);
                sys.update(p0, 0.016f, nullptr);
                const interiors::DoorLeaf* street = nullptr;
                for (const auto& d : sys.doors()) {
                    nightLocked += d.locked ? 1 : 0;
                    if (d.kind == interiors::DoorKind::Street && d.sign.find("closed, opens") != std::string::npos)
                        shopsShutAtNight += d.locked ? 1 : 0;
                    if (!street && d.locked && d.kind == interiors::DoorKind::Street)
                        street = &d;
                }
                solid = sys.solidDoorCount();
                if (street) {
                    // Stand a metre out in the street, facing the door.
                    const glm::vec3 mid = street->hinge + street->along * (street->width * 0.5f);
                    const glm::vec3 feet = mid - street->into * 1.0f;
                    const uint64_t look = street->look;
                    // Shut and solid: a ray through the doorway at chest height hits the leaf.
                    for (int i = 0; i < 120; ++i) // let it swing shut if it was ajar
                        sys.update(feet, 0.016f, nullptr);
                    physics.step(1.0f / 60.0f);
                    const auto hit = physics.castRay(feet + glm::vec3(0, 1.2f, 0), mid + street->into * 0.6f + glm::vec3(0, 1.2f, 0), false);
                    blocks = hit.hit ? 1 : 0;
                    const interiors::DoorLeaf* seen = sys.lockedDoorAt(feet, street->into);
                    found = seen && seen->look == look ? 1 : 0;
                    for (int k = 0; k < 8 && seen; ++k) {
                        ++kicksTaken;
                        const auto r = sys.kick(*seen);
                        if (r.broke) {
                            broke = 1;
                            break;
                        }
                    }
                    for (int i = 0; i < 60; ++i)
                        sys.update(feet, 0.016f, nullptr);
                    for (const auto& d : sys.doors())
                        if (d.look == look)
                            opensAfter = d.open > 0.9f && !d.locked ? 1 : 0;
                    std::ostringstream saved;
                    sys.save(saved);
                    interiors::InteriorSystem again(world);
                    std::istringstream in(saved.str());
                    std::string line;
                    while (std::getline(in, line))
                        again.loadLine(line);
                    again.setHour(4.0f);
                    again.update(p0, 0.016f, nullptr);
                    for (const auto& d : again.doors())
                        if (d.look == look)
                            staysBroken = d.broken && !d.locked ? 1 : 0;
                }
                std::printf("  doors: %zu near, %d locked at 4 AM, %d at noon; %d of %d shops open at noon; %d solid; kicked in after %d\n",
                            sys.doors().size(), nightLocked, noonLocked, shopsOpenAtNoon, shops, solid, kicksTaken);
            }
            check(nightLocked > noonLocked, "more doors are locked at 4 AM than at noon", nightLocked - noonLocked);
            check(shops == 0 || shopsShutAtNight == shops, "every shop is shut at 4 AM", shopsShutAtNight);
            check(shops == 0 || shopsOpenAtNoon * 10 >= shops * 8, "most shops are open at noon", shopsOpenAtNoon);
            check(solid > 0, "the shut doors round the player are solid", solid);
            check(blocks == 1, "a shut street door stops you walking through it", blocks);
            check(found == 1, "standing at a locked door, facing it, offers a kick", found);
            check(broke == 1 && kicksTaken >= 2 && kicksTaken <= 4, "a locked door gives after a few kicks", kicksTaken);
            check(opensAfter == 1, "a kicked-in door opens for you and stays unlocked", opensAfter);
            check(staysBroken == 1, "a kicked-in door is still broken after a reload", staysBroken);
        }
        // The landmarks (I8): Wheelie's Tower's floors and the Husk dressed with the kits.
        {
            int wheelies = 0, husk = 0, lights = 0, loot = 0;
            if (const LandmarkPlacement* lp = buildings::wheeliesPlacement(world)) {
                const auto d = interiors::landmarkDressing(world, lp->bx0, lp->bz0);
                wheelies = int(d.props.size());
                lights = 0;
                for (const auto& k : d.kit)
                    lights += interiors::kitIsLight(k.kit) ? 1 : 0;
                for (const auto& p : d.props)
                    loot += p.value > 0 ? 1 : 0;
                const auto F = buildings::wheeliesFrame(world);
                std::printf("  Wheelie's Tower frame centre %.1f %.1f, street %.2f\n", double(F.centre.x), double(F.centre.y), double(F.base));
            }
            if (const LandmarkPlacement* mp = buildings::marinaPlacement(world))
                husk = int(interiors::landmarkDressing(world, mp->bx0, mp->bz0).props.size());
            std::printf("  landmarks: Wheelie's %d props (%d worth taking), %d light fittings; the Husk %d props\n", wheelies, loot,
                        lights, husk);
            check(wheelies > 300, "Wheelie's Tower's floors are dressed", wheelies);
            check(lights > 150, "and lit by the kit's fittings", lights);
            check(husk > 30, "the Husk is lived in", husk);
        }
        // The destruction hooks (I10a): every piece keyed, walls by build, a room graph, break and move.
        {
            int keyed = 0, unique = 1, solidBodies = 0, brokeGone = 0, noBody = 0, staysBroken = 0, moved = 0, stays = 0;
            int walls = 0, masonry = 0, drywall = 0, wallsOk = 1, graphOk = 0, reachAll = 0;
            size_t pieceCount = 0;
            PlacedPlan at;
            if (interiors::InteriorSystem::find(world, 0, at)) {
                float yw = 0.0f;
                const glm::vec3 p0 = interiors::InteriorSystem::entry(at, 0, yw);
                redline::physics::PhysicsWorld physics;
                interiors::InteriorSystem sys(world);
                sys.setPhysics(&physics);
                sys.setHour(12.0f);
                sys.update(p0, 0.016f, nullptr);
                const auto ps = sys.pieces();
                pieceCount = ps.size();
                std::map<uint64_t, int> seen;
                for (const auto& p : ps) {
                    keyed += p.key != 0 ? 1 : 0;
                    if (++seen[p.key] > 1)
                        unique = 0;
                }
                solidBodies = int(sys.pieceBodyCount());
                // Break the nearest solid piece: it stops drawing and its body goes.
                const interiors::InteriorPiece* target = nullptr;
                float best = 1e9f;
                for (const auto& p : ps)
                    if (p.solid && p.source == interiors::InteriorPiece::Source::Furniture) {
                        const float d = glm::length(p.centre - p0);
                        if (d < best) { best = d; target = &p; }
                    }
                if (target) {
                    const uint64_t key = target->key;
                    const size_t before = sys.furniture().size();
                    const size_t bodies = sys.pieceBodyCount();
                    sys.markBroken(key);
                    sys.update(p0, 0.016f, nullptr);
                    brokeGone = sys.furniture().size() == before - 1 && sys.isBroken(key) ? 1 : 0;
                    noBody = sys.pieceBodyCount() < bodies || best > 20.0f ? 1 : 0;
                    // Knock another over: it lies where it was put.
                    uint64_t other = 0;
                    glm::vec3 where{0.0f};
                    for (const auto& p : sys.pieces())
                        if (p.source == interiors::InteriorPiece::Source::Furniture) {
                            other = p.key;
                            where = p.centre + glm::vec3(0.5f, 0.0f, 0.0f);
                            break;
                        }
                    const glm::mat3 fallen(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0));
                    sys.setPieceTransform(other, fallen, where);
                    for (size_t i = 0; i < sys.furniture().size(); ++i)
                        if (glm::length(sys.furniture()[i].position - where) < 1e-3f && std::abs(sys.furnitureBasis()[i][1].z - 1.0f) < 1e-3f)
                            moved = 1;
                    std::ostringstream saved;
                    sys.save(saved);
                    interiors::InteriorSystem again(world);
                    std::istringstream in(saved.str());
                    std::string line;
                    while (std::getline(in, line))
                        again.loadLine(line);
                    again.update(p0, 0.016f, nullptr);
                    staysBroken = again.isBroken(key) ? 1 : 0;
                    for (const auto& p : again.pieces())
                        if (p.key == key)
                            staysBroken = 0;
                    for (size_t i = 0; i < again.furniture().size(); ++i)
                        if (glm::length(again.furniture()[i].position - where) < 1e-2f)
                            stays = 1;
                }
                // Walls by build, and every room reachable through the graph.
                for (const PlacedPlan* b : sys.buildings()) {
                    for (const auto& w : interiors::planWalls(*b)) {
                        ++walls;
                        (w.construction == interiors::Construction::Masonry ? masonry : drywall)++;
                        if (!(w.half.x > 0.0f && w.half.y > 0.1f && w.half.z > 0.0f && w.half.z < 0.4f)) {
                            if (wallsOk)
                                std::printf("  odd wall: half %.2f %.2f %.2f floor %d rooms %d/%d\n", double(w.half.x), double(w.half.y),
                                            double(w.half.z), w.floor, w.roomA, w.roomB);
                            wallsOk = 0;
                        }
                    }
                    const auto g = interiors::roomGraph(b->plan);
                    graphOk = g.size() == b->plan.rooms.size() ? 1 : 0;
                    // From the outside (any room linked to -1) walk the links.
                    std::vector<int> seenRoom(g.size(), 0), stack;
                    for (size_t r = 0; r < g.size(); ++r)
                        for (const auto& l : g[r])
                            if (l.to < 0 && !seenRoom[r]) { seenRoom[r] = 1; stack.push_back(int(r)); }
                    while (!stack.empty()) {
                        const int r = stack.back();
                        stack.pop_back();
                        for (const auto& l : g[size_t(r)])
                            if (l.to >= 0 && !seenRoom[size_t(l.to)]) { seenRoom[size_t(l.to)] = 1; stack.push_back(l.to); }
                    }
                    int got = 0, rooms = 0;
                    for (size_t r = 0; r < g.size(); ++r) {
                        const auto k = b->plan.rooms[r].kind;
                        if (k == RoomKind::LightCourt || k == RoomKind::LiftShaft)
                            continue;
                        ++rooms;
                        got += seenRoom[r];
                    }
                    reachAll = got == rooms ? 1 : 0;
                    if (!reachAll || !graphOk)
                        break;
                }
                std::printf("  pieces: %zu near (%d bodies), walls %d (%d masonry, %d drywall)\n", pieceCount, solidBodies, walls, masonry, drywall);
            }
            check(pieceCount > 50 && keyed == int(pieceCount), "every piece near you has a key", double(pieceCount));
            check(unique == 1, "no two pieces share a key", unique);
            check(solidBodies > 0, "the furniture round you stands solid", solidBodies);
            check(brokeGone == 1 && noBody == 1, "a broken piece stops drawing and its body goes", brokeGone);
            check(moved == 1, "a knocked-over piece lies where it fell", moved);
            check(staysBroken == 1 && stays == 1, "broken and moved pieces stay that way after a reload", staysBroken + stays);
            check(walls > 20 && masonry > 0 && drywall > 0 && wallsOk == 1, "walls split into masonry and drywall pieces", walls);
            check(graphOk == 1 && reachAll == 1, "every room is reachable from the street through the room graph", reachAll);
        }
        // Lifts that work: call one, ride it up standing on its floor, the shaft shut behind you.
        {
            PlacedPlan tall;
            int n = 0;
            bool got = false;
            for (; n < 600 && !got; ++n)
                got = interiors::InteriorSystem::find(world, n, tall) && !tall.plan.lifts.empty();
            int lifts = 0, arrived = 0, opened = 0, bodies = 0, ridesWith = 0, shutElsewhere = 0, solidShut = 0;
            float rideSecs = 0.0f, offFloor = 99.0f;
            if (got) {
                Simulation::deterministic = true;
                auto simWorld = std::make_shared<const World>(WorldSettings{});
                Simulation sim(simWorld);
                interiors::InteriorSystem sys(*simWorld);
                sys.setPhysics(&sim.physics());
                sim.beforePhysicsStep = [&](float st) { sys.lifts().step(st, sim.player().feet()); };
                float yw = 0.0f;
                const glm::vec3 lobby = interiors::InteriorSystem::entry(tall, 0, yw);
                sys.update(lobby, 0.016f, nullptr);
                interiors::LiftSet& L = sys.lifts();
                lifts = L.count();
                // The lift nearest the lobby door.
                int li = -1;
                float bd = 1e9f;
                for (int i = 0; i < L.count(); ++i) {
                    const float d = glm::length(L.landingSpot(i, 0) - lobby);
                    if (d < bd)
                        bd = d, li = i;
                }
                if (li >= 0) {
                    // It waits at the ground floor, doors shut.
                    const glm::vec3 call = L.landingSpot(li, 0);
                    sim.spawnPlayer(call + glm::vec3(0.0f, 0.05f, 0.0f), 0.0f);
                    auto tick = [&](const interiors::LiftInput& in, float secs) {
                        const int steps = std::max(1, int(secs / Simulation::kStep + 0.5f));
                        for (int i = 0; i < steps; ++i) {
                            sim.update(SimInput{}, Simulation::kStep);
                            sys.update(sim.player().feet(), Simulation::kStep, nullptr);
                            L.update(sim.player().feet(), in);
                        }
                    };
                    tick({}, 0.5f);
                    bodies = L.bodyCount();
                    // Shut landing doors are solid: a ray into the shaft from the landing stops at them.
                    const glm::vec3 mid = L.carMiddle(li);
                    const auto block = sim.physics().castRay(call + glm::vec3(0, 1.2f, 0),
                                                             glm::vec3(mid.x, call.y + 1.2f, mid.z), false);
                    solidShut = L.landingDoor(li, 0) < 0.05f && block.hit ? 1 : 0;
                    interiors::LiftInput e;
                    e.interact = true;
                    tick(e, Simulation::kStep);
                    tick({}, 2.5f); // doors take 1.4 s, then stay open 6 s
                    opened = L.landingDoor(li, 0) > 0.9f ? 1 : 0;
                    // Step in (put him in the car) and choose the next floor up.
                    sim.spawnPlayer(L.carMiddle(li) + glm::vec3(0.0f, 0.05f, 0.0f), 0.0f);
                    tick({}, 0.5f);
                    const float startY = L.carY(li);
                    tick(e, Simulation::kStep);
                    float t = 0.0f, midRide = 99.0f;
                    while (t < 40.0f && L.carStop(li) != 1) {
                        tick({}, 0.25f);
                        t += 0.25f;
                        if (L.carY(li) > startY + 1.0f && midRide > 90.0f)
                            midRide = std::abs(sim.player().feet().y - L.carY(li));
                    }
                    tick({}, 2.0f);
                    rideSecs = t;
                    arrived = L.carStop(li) == 1 ? 1 : 0;
                    ridesWith = midRide < 0.3f ? 1 : 0;
                    offFloor = std::abs(sim.player().feet().y - L.carY(li));
                    shutElsewhere = L.landingDoor(li, 0) < 0.05f ? 1 : 0;
                }
                Simulation::deterministic = false;
                std::printf("  lifts: interior %d has %d near; %d bodies; up one floor in %.1f s, %.2f m off its floor\n", n - 1,
                            lifts, bodies, rideSecs, offFloor);
            }
            check(got, "some building with an interior has a lift", got ? 1 : 0);
            check(lifts > 0, "its lifts run", lifts);
            check(bodies > 0, "the car's floor and its landing doors are solid near you", bodies);
            check(solidShut == 1, "a shut landing door stops you stepping into the shaft", solidShut);
            check(opened == 1, "called, the lift opens its doors", opened);
            check(ridesWith == 1, "Teo rides up standing on the car's floor", ridesWith);
            check(arrived == 1 && rideSecs < 15.0f, "the car reaches the next floor in a few seconds (s)", rideSecs);
            check(offFloor < 0.3f, "and he's still on its floor there (m off)", offFloor);
            check(shutElsewhere == 1, "the ground floor's landing doors are shut once it leaves", shutElsewhere);
        }
        // Streaming (I5): built on a worker as you walk, the same as built on the spot, never a long stall.
        {
            PlacedPlan at;
            int same = 0;
            double worstMs = 0.0;
            if (interiors::InteriorSystem::find(world, 0, at)) {
                float yw = 0.0f;
                const glm::vec3 p0 = interiors::InteriorSystem::entry(at, 0, yw);
                interiors::InteriorSystem sync(world), bg(world);
                bg.streamInBackground(true);
                sync.update(p0, 0.016f, nullptr);
                bg.update(p0, 0.016f, nullptr);
                // Walk two blocks east, frame by frame.
                for (int i = 0; i < 2000; ++i) {
                    const glm::vec3 p = p0 + glm::vec3(std::min(float(i) * 0.1f, 160.0f), 0.0f, 0.0f);
                    const auto t = std::chrono::steady_clock::now();
                    bg.update(p, 0.016f, nullptr);
                    worstMs = std::max(worstMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
                    sync.update(p, 0.016f, nullptr);
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                for (int i = 0; i < 4000 && bg.busy(); ++i) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    bg.update(p0 + glm::vec3(160.0f, 0.0f, 0.0f), 0.016f, nullptr);
                }
                same = bg.props().size() == sync.props().size() && bg.doors().size() == sync.doors().size() &&
                       bg.furniture().size() == sync.furniture().size() ? 1 : 0;
                std::printf("  streaming: %zu props near, worst update %.1f ms while walking\n", bg.props().size(), worstMs);
            }
            check(same == 1, "interiors streamed in the background match ones built on the spot", same);
            check(worstMs < 40.0, "walking into new blocks never stalls a frame past 40 ms (the block you're in builds at once)", worstMs);
        }
        check(gotLoot == 1, "you can reach for something worth taking on a nightstand or dresser", gotLoot);
        check(gone == 1 && worth > 0, "taking it gives you its worth and it leaves the room", worth);
        check(staysGone == 1, "what you took stays gone after a reload", staysGone);
    }
    const double calibAfter = calibrationMs();
    const double slower = std::max(1.0, 0.5 * (calibBefore + calibAfter) / kCalibrationReferenceMs);
    std::printf("  this machine: %.1f ms for the calibration work (%.1f ms idle cloud): budgets x%.2f\n",
                0.5 * (calibBefore + calibAfter), kCalibrationReferenceMs, slower);
    check(planned == 0 || dressMs / planned < 10.0 * slower, "dressing a building takes under 10 ms (on an idle cloud CPU)",
          planned ? dressMs / planned : 0.0);
    check(planned == 0 || furnishMs / planned < 25.0 * slower, "furnishing a building takes under 25 ms (on an idle cloud CPU)",
          planned ? furnishMs / planned : 0.0);
    check(bedroomsMax <= 6, "no flat has more than 6 bedrooms", bedroomsMax);
    check(homes > 200 && beds > homes, "blockSummary counts homes and beds", homes);
    check(jobs > 50, "blockSummary counts job posts", jobs);

    // ---- I10b: who lives and works in them ---------------------------------
    std::printf("Tenants and occupants\n");
    {
        life::LifeSystem life(world);
        const life::Census& census = life.census();
        // Spots and tenancy over the blocks round a sample of interiors.
        int flats = 0, flatsWithBed = 0, spotsTotal = 0, spotsInRoom = 0, posts = 0, counters = 0, desks = 0;
        int households = 0, housed = 0, upstairs = 0, homesTotal = 0, doubled = 0, tooMany = 0, wrongBlock = 0;
        int workers = 0, posted = 0, staffWrong = 0, sameTwice = 1, blocks = 0;
        std::set<std::pair<int, int>> seen;
        for (int n = 0; n < 400 && blocks < 40; n += 7) {
            PlacedPlan pp;
            if (!interiors::InteriorSystem::find(world, n, pp))
                continue;
            float yw = 0.0f;
            const glm::vec3 e = interiors::InteriorSystem::entry(pp, 0, yw);
            const int bx = world.blockX(e.x), bz = world.blockZ(e.z);
            if (!seen.insert({bx, bz}).second)
                continue;
            ++blocks;
            const auto P = interiors::InteriorSystem::placesFor(world, bx, bz);
            for (const auto& h : P.homes) {
                ++flats;
                if (h.beds > 0)
                    ++flatsWithBed;
            }
            for (const auto& s : P.spots) {
                ++spotsTotal;
                posts += s.spot.workPost() ? 1 : 0;
                counters += s.spot.kind == interiors::Spot::Kind::Counter ? 1 : 0;
                desks += s.spot.kind == interiors::Spot::Kind::Desk ? 1 : 0;
                // Standing in the building, on its floor (not in a wall, not in the air).
                const glm::vec2 lo = world.blockMin(bx, bz);
                spotsInRoom += (s.feet.x > lo.x - 2.0f && s.feet.z > lo.y - 2.0f && s.feet.x < lo.x + 66.0f &&
                                s.feet.z < lo.y + 66.0f)
                                   ? 1
                                   : 0;
            }
            std::vector<interiors::Spot::Kind> kinds;
            for (int i : P.posts)
                kinds.push_back(P.spots[size_t(i)].spot.kind);
            const interiors::Tenancy t = interiors::lease(census, bx, bz, P.homes, kinds);
            const interiors::Tenancy t2 = interiors::lease(census, bx, bz, P.homes, kinds);
            if (t.household != t2.household || t.staff != t2.staff)
                sameTwice = 0;
            households += t.households;
            housed += t.housed;
            upstairs += t.upstairs;
            homesTotal += int(P.homes.size());
            std::set<life::ResidentId> ids;
            for (size_t h = 0; h < t.household.size(); ++h) {
                for (life::ResidentId id : t.household[h]) {
                    if (!ids.insert(id).second)
                        ++doubled;
                    const life::Resident r = census.resident(id);
                    if (r.homeBx != bx || r.homeBz != bz)
                        ++wrongBlock;
                }
                if (int(t.household[h].size()) > std::max(2, P.homes[h].beds) + 3)
                    ++tooMany;
            }
            workers += t.workers;
            posted += t.posted;
            std::set<life::ResidentId> staffIds;
            for (const auto& s : t.staff)
                for (life::ResidentId id : s) {
                    const life::Resident r = census.resident(id);
                    if (!staffIds.insert(id).second || r.workBx != bx || r.workBz != bz)
                        ++staffWrong;
                }
        }
        std::printf("  %d blocks: %d homes (%d with beds), %d spots (%d posts: %d counters, %d desks)\n", blocks, flats,
                    flatsWithBed, spotsTotal, posts, counters, desks);
        std::printf("  %d households: %d in real flats, %d upstairs; %d of %d workers at a post\n", households, housed,
                    upstairs, posted, workers);
        check(blocks >= 20 && flats > 50, "the sample has blocks with homes", flats);
        check(flatsWithBed * 100 >= flats * 95, "nearly every home has a bed to sleep in", flats ? 100.0 * flatsWithBed / flats : 0.0);
        check(spotsInRoom == spotsTotal, "every spot is in its block", spotsTotal - spotsInRoom);
        check(counters > 0 && desks > 0, "shops have someone behind the counter, offices someone at a desk", counters + desks);
        check(housed + upstairs == households, "every household on a block lives in a flat or upstairs", households - housed - upstairs);
        check(housed == std::min(households, homesTotal) || housed <= homesTotal, "no more households than homes get flats", housed);
        check(housed * 10 >= std::min(households, homesTotal) * 9, "nearly every home is let while there are households to let it to", housed);
        check(doubled == 0 && wrongBlock == 0, "nobody lives in two flats, everyone lives on their own block", doubled + wrongBlock);
        check(tooMany == 0, "no household is crammed far past its flat's beds", tooMany);
        check(staffWrong == 0, "staff work on their own work block, one post each", staffWrong);
        check(posted > 0 && posted <= workers, "workers on a block are at its posts", posted);
        check(sameTwice == 1, "the tenancy is the same every time", sameTwice);

        // In the world: people asleep at night, home in the evening, at work by day.
        {
            Simulation::deterministic = true;
            auto simWorld = std::make_shared<const World>(WorldSettings{});
            Simulation sim(simWorld);
            interiors::InteriorSystem sys(*simWorld);
            life::LifeSystem L(*simWorld);
            interiors::Occupants occ;
            // A block with homes (a resident home now and then) and a block with a shop.
            glm::vec3 homeAt{0.0f}, shopAt{0.0f};
            bool gotHome = false, gotShop = false;
            for (int n = 0; n < 600 && !(gotHome && gotShop); ++n) {
                PlacedPlan pp;
                if (!interiors::InteriorSystem::find(*simWorld, n, pp))
                    continue;
                bool flat = false, shop = false;
                for (const auto& u : pp.plan.units) {
                    flat = flat || (u.kind == interiors::UnitKind::Flat && u.floor >= 1);
                    shop = shop || u.kind == interiors::UnitKind::Shop;
                }
                float yw = 0.0f;
                if (flat && !gotHome) {
                    homeAt = interiors::InteriorSystem::entry(pp, 1, yw);
                    gotHome = true;
                } else if (shop && !gotShop) {
                    shopAt = interiors::InteriorSystem::entry(pp, 0, yw);
                    gotShop = true;
                }
            }
            auto at = [&](const glm::vec3& p, double clock) {
                L.setTime(clock, 120.0f, 0.0f);
                sys.update(p, 0.016f, nullptr);
                occ.refresh(sys, L, p);
                return occ.stats();
            };
            const auto night = at(homeAt, 24.0 + 3.0);   // Tuesday, 3 AM
            const auto evening = at(homeAt, 24.0 + 20.5); // Tuesday, 8:30 PM
            const auto day = at(shopAt, 48.0 + 11.0);     // Wednesday, 11 AM
            if (g_verbose)
                for (const auto& P : sys.peoplePlaces()) {
                    const auto& t = occ.tenancy(L.census(), *P);
                    std::printf("    places %d,%d: %zu spots %zu posts, %d workers %d posted\n", P->bx, P->bz, P->spots.size(), P->posts.size(), t.workers, t.posted);
                    for (size_t k = 0; k < t.staff.size(); ++k)
                        for (auto id : t.staff[k]) {
                            const auto r = L.census().resident(id);
                            const auto w = L.whereNow(r);
                            std::printf("    block %d,%d post %zu %s: %s %s doing %s at %d,%d trav %d dist %.1f\n", P->bx, P->bz, k,
                                        interiors::spotKindName(P->spots[size_t(P->posts[k])].spot.kind), r.name().c_str(),
                                        life::occupationName(r.job), life::doingName(w.doing), w.bx, w.bz, int(w.travelling),
                                        glm::length(P->spots[size_t(P->posts[k])].feet - shopAt));
                        }
                }
            std::printf("  3 AM: %d asleep, %d up; 8:30 PM: %d home, %d asleep; 11 AM at a shop: %d at work (refresh %.2f ms)\n",
                        night.asleep, night.home, evening.home, evening.asleep, day.working, day.refreshMs);
            check(night.asleep > 0 && night.asleep > night.home, "at 3 AM people are asleep in their beds", night.asleep);
            check(evening.home > 0, "in the evening people are home and up", evening.home);
            check(day.working > 0, "at 11 AM someone is on shift at the shop", day.working);
            check(day.refreshMs < 15.0, "working out who's in takes under 15 ms", day.refreshMs);
            // A tavern: full of an evening, shut and empty at 4 in the morning.
            {
                glm::vec3 barAt{0.0f};
                bool gotBar = false;
                for (int n = 0; n < 900 && !gotBar; ++n) {
                    PlacedPlan pp;
                    if (!interiors::InteriorSystem::find(*simWorld, n, pp))
                        continue;
                    for (size_t u = 0; u < pp.plan.units.size() && !gotBar; ++u)
                        if (pp.plan.units[u].kind == interiors::UnitKind::Shop &&
                            interiors::businessFor(pp.plan, int(u)) == interiors::Business::Tavern) {
                            float yw = 0.0f;
                            barAt = interiors::InteriorSystem::entry(pp, 0, yw);
                            gotBar = true;
                        }
                }
                const auto busy = at(barAt, 48.0 + 21.0);  // Wednesday, 9 PM
                const auto shut = at(barAt, 48.0 + 4.5);   // Wednesday, 4:30 AM
                std::printf("  a tavern: %d customers at 9 PM, %d at 4:30 AM\n", busy.customers, shut.customers);
                check(gotBar && busy.customers > 0, "a tavern has customers of an evening", busy.customers);
                check(shut.customers == 0, "and none once it's shut", shut.customers);
            }

            // Put the 3 AM sleepers in the world.
            at(homeAt, 24.0 + 3.0);
            PedestrianSystem& peds = sim.pedestrians();
            const size_t before = peds.people().size();
            occ.sync(peds);
            int lying = 0, residents = 0;
            for (const auto& q : occ.present()) {
                const uint32_t id = occ.pedestrianOf(q.id);
                for (const auto& p : peds.people())
                    if (p->id == id) {
                        residents += p->resident == q.id ? 1 : 0;
                        // Lying: the head about level with the pelvis, both on the mattress.
                        const auto& b = p->bones;
                        if (q.asleep && std::abs(b[redline::physics::Head].position.y - b[redline::physics::Pelvis].position.y) < 0.35f &&
                            std::abs(b[redline::physics::Pelvis].position.y - (q.feet.y + 0.11f)) < 0.3f)
                            ++lying;
                    }
            }
            const int spawned = int(peds.people().size() - before);
            check(spawned == int(occ.present().size()) && spawned > 0, "everyone in is in the world", spawned);
            check(residents == spawned, "they're the census's residents (the street crowd won't double them)", residents);
            check(lying == night.asleep || lying == int(occ.present().size()), "sleepers lie in their beds", lying);
            // A fright: the first one is let go and never put back at a spot.
            const life::ResidentId first = occ.present().front().id;
            for (auto& p : peds.people())
                if (p->id == occ.pedestrianOf(first))
                    p->state = Pedestrian::State::Cowering;
            occ.sync(peds);
            at(homeAt, 24.0 + 3.0);
            occ.sync(peds);
            check(occ.pedestrianOf(first) == 0, "someone who had a fright isn't put back in bed", occ.pedestrianOf(first));
            // Morning: they've gone to work; the flat empties.
            at(homeAt, 24.0 + 13.0);
            occ.sync(peds);
            std::printf("  1 PM: %d home, %d in the world\n", occ.stats().home + occ.stats().asleep, occ.inWorld());
            check(occ.inWorld() <= int(occ.present().size()), "people who went out are out of the room", occ.inWorld());
            occ.clear(peds);
            check(occ.inWorld() == 0, "clear takes everyone out", occ.inWorld());
            // Sitting at home of an evening and on a tavern's stools: legs a real person could
            // have (the seated legs are placed by code, PedestrianSystem::seatedLegs): knees bent
            // between straight and fully folded, the foot at a real angle to the shin, ankles off
            // the floor, and a stool-sitter's feet up on its footring rather than dangling to the floor.
            {
                using namespace redline::physics;
                int seated = 0, bad = 0, stools = 0;
                float worstKnee = 180.0f, worstAnkle = 90.0f, lowest = 1.0f;
                auto deg = [](glm::vec3 a, glm::vec3 b) {
                    return glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f)));
                };
                glm::vec3 barAt{0.0f};
                for (int n = 0; n < 900 && barAt == glm::vec3(0.0f); ++n) {
                    PlacedPlan pp;
                    if (!interiors::InteriorSystem::find(*simWorld, n, pp))
                        continue;
                    for (size_t u = 0; u < pp.plan.units.size(); ++u)
                        if (pp.plan.units[u].kind == interiors::UnitKind::Shop &&
                            interiors::businessFor(pp.plan, int(u)) == interiors::Business::Tavern) {
                            float yw = 0.0f;
                            barAt = interiors::InteriorSystem::entry(pp, 0, yw);
                            break;
                        }
                }
                const std::pair<glm::vec3, double> visits[] = {{homeAt, 24.0 + 20.5}, {barAt, 48.0 + 21.0}};
                for (const auto& [where, clock] : visits) {
                    at(where, clock);
                    occ.sync(peds);
                    sim.spawnPlayer(where + glm::vec3(0.0f, 0.05f, 0.0f), 0.0f);
                    for (int i = 0; i < 40; ++i) {
                        sim.update(SimInput{}, Simulation::kStep);
                        occ.refresh(sys, L, where);
                        occ.sync(peds);
                    }
                    for (const auto& q : occ.present()) {
                        const uint32_t id = occ.pedestrianOf(q.id);
                        for (const auto& p : peds.people()) {
                            if (p->id != id || p->seatHeight < 0.3f || p->state != Pedestrian::State::Idle)
                                continue;
                            ++seated;
                            const bool stool = p->seatHeight > PedestrianSystem::kStoolSeat;
                            stools += stool;
                            bool wrong = false;
                            for (int sd = 0; sd < 2; ++sd) {
                                const int th = sd ? ThighR : ThighL, sh = sd ? ShinR : ShinL, ft = sd ? FootR : FootL;
                                const glm::vec3 hip = p->bones[size_t(th)].position, knee = p->bones[size_t(sh)].position,
                                                ankle = p->bones[size_t(ft)].position;
                                const glm::vec3 toe = p->bones[size_t(ft)].rotation * humanoidBone(ft).boneDirection;
                                const float k = deg(hip - knee, ankle - knee), an = deg(knee - ankle, toe);
                                const float up = ankle.y - p->position.y;
                                worstKnee = std::min(worstKnee, k);
                                worstAnkle = std::abs(an - 90.0f) > std::abs(worstAnkle - 90.0f) ? an : worstAnkle;
                                lowest = std::min(lowest, up);
                                wrong |= k < 45.0f || k > 178.0f || an < 55.0f || an > 125.0f || up < 0.03f;
                                wrong |= stool && up < (p->footrest >= 0.0f ? p->footrest : PedestrianSystem::footrestHeight(p->seatHeight)); // on a stool the feet go on the ring
                                wrong |= knee.y < p->position.y + 0.15f;
                            }
                            bad += wrong;
                            if (wrong && std::getenv("HANDBUILT_DEBUG"))
                                std::printf("    wrong legs: seat %.2f m at %.1f %.1f %.1f\n", p->seatHeight, p->position.x, p->position.y, p->position.z);
                        }
                    }
                    occ.clear(peds);
                }
                std::printf("  %d sitting (%d on stools); tightest knee %.0f deg, worst ankle %.0f deg, lowest ankle %.2f m up\n", seated,
                            stools, worstKnee, worstAnkle, lowest);
                check(seated >= 3 && bad == 0,
                      "everyone sitting at home or at the bar has real legs: knees and ankles bend as far as real ones, feet on the floor or the stool's ring (wrong)",
                      bad);
            }
            // Every seat in the game against the people who sit on it (vvslov's 12-24 playtest: "the chairs
            // ... results in people sitting on chairs with scrunched up knees"). For each seat height there
            // is (the catalogue's, the hand-built pieces' own seat points, benches and the chess stools),
            // short, middling and tall people sat on it: the knee bends like a seated person's (75-150
            // degrees: a chair about a right angle, a sofa more open, never folded up under them), the
            // knee no more than a hand above the hip (a tall person's on a low sofa), the feet flat on the floor at a chair and on the
            // ring at a stool (a short person's may hang off a tall one, as they do), and at a chair the
            // knees clear a dining table's underside (0.70 m up, under a 0.76 m top).
            {
                using namespace redline::physics;
                struct Kind { float seat; std::string what; float footrest = -1.0f; };
                std::vector<Kind> kinds;
                for (int k = 0; k < kFurnitureCount; ++k)
                    if (furnitureSeat(FurnitureId(k)) > 0.0f)
                        kinds.push_back({furnitureSeat(FurnitureId(k)), furnitureInfo(FurnitureId(k)).name, furnitureFootrest(FurnitureId(k))});
                for (int k = kFurnitureCount; k < furnitureCount(); ++k)
                    for (const interiors::HandBuiltSeat& hs : interiors::handBuiltSeats(FurnitureId(k)))
                        kinds.push_back({hs.height, furnitureInfo(FurnitureId(k)).file});
                // The hand-built pieces' seats (their stock lines' sit=, so the check holds without the packs too):
                // the lowest and highest of each kind.
                for (const auto& [h, what] : std::vector<std::pair<float, const char*>>{
                         {0.264f, "Adirondack chair"}, {0.266f, "bean bag"}, {0.341f, "camp chair"}, {0.373f, "motel clamshell chair"},
                         {0.376f, "low platform sofa"}, {0.501f, "banquet chair"}, {0.549f, "pine futon"}, {0.567f, "barber chair"},
                         {0.655f, "saddle counter stool"}, {0.745f, "diner stool"}, {0.776f, "pub high-top chair"}, {0.801f, "channel-back bar stool"}})
                    kinds.push_back({h, what});
                kinds.push_back({0.46f, "street bench"});
                kinds.push_back({0.47f, "chess table stool"});
                kinds.push_back({0.5f, "slatted bench"});
                std::sort(kinds.begin(), kinds.end(), [](const Kind& a, const Kind& b) { return a.seat < b.seat; });
                // One of each height to the nearest centimetre.
                kinds.erase(std::unique(kinds.begin(), kinds.end(),
                                        [](const Kind& a, const Kind& b) { return std::lround(a.seat * 100.0f) == std::lround(b.seat * 100.0f); }),
                            kinds.end());
                // Short, middling and tall: the everyday looks by leg length.
                std::vector<std::pair<float, int>> legs;
                for (int look = 0; look < kCivilianLooks && look < int(pedLooks().size()); ++look) {
                    const HumanoidRig& rig = peds.rig(pedLooks()[size_t(look)].rig);
                    legs.push_back({rig.boneLength(ThighL) + rig.boneLength(ShinL), look});
                }
                std::sort(legs.begin(), legs.end());
                const int people[3] = {legs.front().second, legs[legs.size() / 2].second, legs.back().second};
                auto deg = [](glm::vec3 a, glm::vec3 b) {
                    return glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f)));
                };
                const glm::vec3 where = homeAt;
                at(where, 24.0 + 20.5);
                sim.spawnPlayer(where + glm::vec3(0.0f, 0.05f, 0.0f), 0.0f);
                int sat = 0, wrongKnee = 0, wrongFeet = 0, wrongTable = 0, hanging = 0;
                float tight = 180.0f, open = 0.0f;
                for (const Kind& kd : kinds) {
                    const bool stool = kd.seat > PedestrianSystem::kStoolSeat;
                    const float rest = stool && kd.footrest >= 0.0f ? kd.footrest : PedestrianSystem::footrestHeight(kd.seat);
                    float kMin = 180.0f, kMax = 0.0f;
                    for (const int look : people) {
                        const uint32_t id = peds.spawnStaff(where, 0.0f, look, kd.seat);
                        Pedestrian* p = peds.find(id);
                        p->footrest = kd.footrest;
                        HumanoidPose probe;
                        for (uint64_t k = 1; k < 8 && !motion::activityPose(motion::Activity::Sit, 0.0f, uint32_t(p->seed), probe); ++k)
                            p->seed = hashOf(uint64_t(id), 0x57AFFull, k);
                        for (int i = 0; i < 6; ++i)
                            sim.update(SimInput{}, Simulation::kStep);
                        p = peds.find(id);
                        if (!p)
                            continue;
                        ++sat;
                        const HumanoidRig& rig = peds.rigOf(*p);
                        const float ankleUp = rig.restJoint(FootL).y;
                        for (int sd = 0; sd < 2; ++sd) {
                            const int th = sd ? ThighR : ThighL, sh = sd ? ShinR : ShinL, ft = sd ? FootR : FootL;
                            const glm::vec3 hip = p->bones[size_t(th)].position, knee = p->bones[size_t(sh)].position,
                                            ankle = p->bones[size_t(ft)].position;
                            const float k = deg(hip - knee, ankle - knee), up = ankle.y - p->position.y;
                            kMin = std::min(kMin, k);
                            kMax = std::max(kMax, k);
                            tight = std::min(tight, k);
                            open = std::max(open, k);
                            const bool badKnee = k < 75.0f || k > 150.0f || knee.y > hip.y + 0.13f;
                            // A foot that reaches its rest sits on it; one that doesn't hangs (only off a tall stool).
                            const float want = rest + (stool ? ankleUp * 0.75f : ankleUp);
                            const bool hangs = up > want + 0.03f;
                            const bool badFoot = up < want - 0.03f || (hangs && (!stool || kd.seat < 0.8f));
                            hanging += hangs && !badFoot;
                            const bool badTable = !stool && kd.seat > 0.4f && kd.seat < 0.53f && knee.y - p->position.y + 0.07f > 0.70f;
                            wrongKnee += badKnee;
                            wrongFeet += badFoot;
                            wrongTable += badTable;
                            if (badKnee || badFoot || badTable || (std::getenv("SEAT_DEBUG") && sd == 0))
                                std::printf("    %s %.2f m, look %d: knee %.0f deg, knee %.2f m up (hip %.2f), ankle %.2f m up (rest %.2f)%s%s%s\n",
                                            kd.what.c_str(), double(kd.seat), look, double(k), double(knee.y - p->position.y),
                                            double(hip.y - p->position.y), double(up), double(want), badKnee ? " KNEE" : "",
                                            badFoot ? " FEET" : "", badTable ? " TABLE" : "");
                        }
                        peds.remove(id);
                    }
                    if (std::getenv("SEAT_DEBUG"))
                        std::printf("    %-34s %.2f m: knees %.0f-%.0f deg\n", kd.what.c_str(), double(kd.seat), double(kMin), double(kMax));
                }
                std::printf("  seats fit the people on them: %zu seat heights x 3 people (%d sat), knees %.0f-%.0f deg, %d feet hanging off tall stools\n",
                            kinds.size(), sat, double(tight), double(open), hanging);
                check(sat >= int(kinds.size()) * 3 && wrongKnee == 0,
                      "every seat in the game, short and tall people: knees bend 75-150 degrees, never scrunched up or above the hips (wrong legs)", wrongKnee);
                check(wrongFeet == 0, "every seat: feet flat on the floor at a chair, on the ring at a stool (wrong feet)", wrongFeet);
                check(wrongTable == 0, "every chair: knees clear a dining table's underside (knees too high)", wrongTable);
            }
            Simulation::deterministic = false;
        }
    }


    std::printf("Rooms and portals\n");
    {
        int streetViews = 0, streetSeen = 0, streetRooms = 0, streetDoorRoomMissed = 0, streetBackSeen = 0;
        int hopsWrong = 0, noWayOut = 0, deepRooms = 0, roomsReached = 0;
        int buildingsTried = 0, unreachable = 0, roomsTried = 0, selfUnseen = 0, noOutside = 0, hidesOutside = 0;
        int doorMissed = 0, tooManyBoxes = 0, eyeInBox = 0, views = 0, seenTotal = 0, roomsTotal = 0, noRoom = 0;
        double ms = 0.0;
        for (int n = 0; n < 400 && buildingsTried < 80; n += 5) {
            PlacedPlan pp;
            if (!interiors::InteriorSystem::find(world, n, pp))
                continue;
            ++buildingsTried;
            const interiors::PortalGraph g = interiors::portalGraph(pp);
            const interiors::FloorPlan& p = pp.plan;
            // Every room can be reached from outside through the portals (lift shafts aside).
            std::vector<int> reach(p.rooms.size(), 0), queue;
            for (const auto& portal : g.portals)
                if (portal.b < 0 && portal.door >= 0 && !reach[size_t(portal.a)]) {
                    reach[size_t(portal.a)] = 1;
                    queue.push_back(portal.a);
                }
            while (!queue.empty()) {
                const int r = queue.back();
                queue.pop_back();
                for (int pi : g.byRoom[size_t(r)]) {
                    const auto& portal = g.portals[size_t(pi)];
                    const int to = portal.a == r ? portal.b : portal.a;
                    if (to >= 0 && !reach[size_t(to)]) {
                        reach[size_t(to)] = 1;
                        queue.push_back(to);
                    }
                }
            }
            for (size_t i = 0; i < p.rooms.size(); ++i)
                if (!reach[i] && p.rooms[i].kind != interiors::RoomKind::LiftShaft && p.rooms[i].kind != interiors::RoomKind::LightCourt)
                    ++unreachable;
            // Stand in a few habitable rooms and look round.
            int tried = 0;
            for (size_t i = 0; i < p.rooms.size() && tried < 4; ++i) {
                const interiors::Room& room = p.rooms[i];
                if (!interiors::habitable(room.kind))
                    continue;
                ++tried;
                ++roomsTried;
                const interiors::Rect in = interiors::innerRect(p, room.r);
                const glm::vec3 eye = pp.frame.P(in.centre().x, in.centre().y, p.floorY(room.floor) + 1.6f);
                if (interiors::roomContaining(pp, eye) != int(i)) {
                    ++noRoom;
                    continue;
                }
                bool outsideAny = false;
                for (int k = 0; k < 8; ++k) {
                    const float yaw = float(k) * 0.785398f;
                    const glm::vec3 fwd(std::sin(yaw), -0.05f, -std::cos(yaw));
                    const glm::mat4 vp = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 2000.0f) *
                                         glm::lookAt(eye, eye + fwd, glm::vec3(0, 1, 0));
                    const auto t0 = std::chrono::steady_clock::now();
                    const interiors::PortalView v = interiors::seeFrom(pp, g, int(i), eye, vp, [](int) { return true; });
                    std::vector<redline::OccluderBox> boxes;
                    interiors::wallOccluders(pp, g, v, eye, 64, boxes);
                    ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                    ++views;
                    seenTotal += v.roomsSeen;
                    roomsTotal += int(p.rooms.size());
                    if (!v.seen[i])
                        ++selfUnseen;
                    outsideAny = outsideAny || v.outside;
                    // A way out that shows on screen is never counted as out of reach (portals P2).
                    if (v.hopsOut < 1 || v.exitMetres > 1000.0f)
                        ++hopsWrong;
                    if (!v.outside)
                        ++hidesOutside;
                    if (boxes.size() > 64)
                        ++tooManyBoxes;
                    for (const auto& b : boxes)
                        if (glm::all(glm::greaterThanEqual(eye, b.min)) && glm::all(glm::lessThanEqual(eye, b.max)))
                            ++eyeInBox;
                    // Conservative: a doorway of this room that's in plain view always shows the room beyond.
                    for (int pi : g.byRoom[i]) {
                        const auto& portal = g.portals[size_t(pi)];
                        if (portal.door < 0 || portal.b < 0)
                            continue;
                        const glm::vec3 c = (portal.corner[0] + portal.corner[2]) * 0.5f;
                        const glm::vec4 h = vp * glm::vec4(c, 1.0f);
                        if (h.w < 0.2f || std::abs(h.x / h.w) > 0.95f || std::abs(h.y / h.w) > 0.95f)
                            continue;
                        const int to = portal.a == int(i) ? portal.b : portal.a;
                        if (!v.seen[size_t(to)])
                            ++doorMissed;
                    }
                }
                if (!outsideAny)
                    ++noOutside;
            }
            // Portals P3: from the street, 12 m out from the street door, looking at it.
            {
                float yawDeg = 0.0f;
                const glm::vec3 in = interiors::InteriorSystem::entry(pp, 0, yawDeg);
                const float yaw = glm::radians(yawDeg);
                const glm::vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw));
                const glm::vec3 eye = in - fwd * 12.0f + glm::vec3(0.0f, 1.6f, 0.0f);
                const glm::mat4 vp = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 2000.0f) *
                                     glm::lookAt(eye, eye + fwd, glm::vec3(0, 1, 0));
                const interiors::PortalView v = interiors::seeInFrom(pp, g, eye, vp, [](int) { return true; });
                ++streetViews;
                streetSeen += v.roomsSeen;
                streetRooms += int(p.rooms.size());
                const int doorRoom = interiors::roomContaining(pp, in + glm::vec3(0.0f, 1.0f, 0.0f));
                if (doorRoom >= 0 && !v.seen[size_t(doorRoom)])
                    ++streetDoorRoomMissed;
                // Behind the eye: nothing.
                const glm::mat4 back = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 2000.0f) *
                                       glm::lookAt(eye, eye - fwd, glm::vec3(0, 1, 0));
                if (interiors::seeInFrom(pp, g, eye, back, [](int) { return true; }).roomsSeen > 0)
                    ++streetBackSeen;
            }
            // Portals P2: the rooms deep inside (no way out in them or the next room), where the
            // outside streams down.
            for (size_t i = 0; i < p.rooms.size(); ++i) {
                const interiors::Room& room = p.rooms[i];
                if (room.kind == interiors::RoomKind::LiftShaft || room.kind == interiors::RoomKind::LightCourt)
                    continue;
                const interiors::Rect in = interiors::innerRect(p, room.r);
                const glm::vec3 eye = pp.frame.P(in.centre().x, in.centre().y, p.floorY(room.floor) + 1.6f);
                if (interiors::roomContaining(pp, eye) != int(i))
                    continue;
                interiors::PortalView v;
                interiors::reachOutside(pp, g, int(i), eye, [](int) { return true; }, v);
                ++roomsReached;
                if (v.hopsOut < 0)
                    ++noWayOut;
                else if (v.hopsOut >= 2)
                    ++deepRooms;
            }
        }
        std::printf("  portals P2: %d of %d rooms are deep inside (no way out in them or the next)\n", deepRooms, roomsReached);
        std::printf("  portals P3: from the street %.1f of %.1f rooms seen on average (%d views)\n",
                    streetViews ? double(streetSeen) / streetViews : 0.0, streetViews ? double(streetRooms) / streetViews : 0.0, streetViews);
        check(streetDoorRoomMissed == 0, "from the street, the room behind the glazed street door is seen", streetDoorRoomMissed);
        check(streetBackSeen == 0, "with the building behind the camera, none of its rooms is seen", streetBackSeen);
        check(streetViews > 0 && streetSeen * 5 < streetRooms * 3, "from the street, the rooms on the far sides aren't drawn (under 60% seen)",
              streetViews ? double(streetSeen) / double(streetRooms) : 0.0);
        check(noWayOut == 0, "every room has a way out through open doors (hopsOut >= 1)", noWayOut);
        {
            // Portals P4: a hand-built interior's .portals file.
            const std::string text = "# redline portals 1\n"
                                     "cell lobby   -6 0 -4   6 4.2 4\n"
                                     "cell lobby    6 0 -1   9 4.2 1\n"
                                     "cell stair   -8 0 -4  -6 12 -1\n"
                                     "portal lobby outside  -1 0 -4  1 0 -4  1 2.4 -4  -1 2.4 -4  door front\n"
                                     "portal lobby outside   3 1 4   5 1 4   5 2.6 4   3 2.6 4   window # street side\n"
                                     "portal lobby stair    -6 0 -3 -6 0 -2 -6 2.1 -2 -6 2.1 -3\n";
            interiors::PortalSet set;
            std::string err;
            const bool parsed = interiors::parsePortalFile(text, set.file, err);
            // Placed turned a quarter round and moved.
            set.place(glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 2.0f, 50.0f)) *
                      glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0, 1, 0)));
            auto world = [&](glm::vec3 m) { return glm::vec3(set.toWorld * glm::vec4(m, 1.0f)); };
            const glm::vec3 eye = world({0.0f, 1.6f, 0.0f}), front = world({0.0f, 1.2f, -4.0f});
            const glm::mat4 proj = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 2000.0f);
            const glm::mat4 toFront = proj * glm::lookAt(eye, front, glm::vec3(0, 1, 0));
            const interiors::PlacedPlan none{};
            auto openAll = [](int) { return true; };
            auto shut = [](int) { return false; };
            const interiors::PortalView v = interiors::seeFrom(none, set.graph, set.cellContaining(eye), eye, toFront, openAll);
            const interiors::PortalView vShut = interiors::seeFrom(none, set.graph, set.cellContaining(eye), eye, toFront, shut);
            const glm::mat4 toBack = proj * glm::lookAt(eye, world({4.0f, 1.8f, 4.0f}), glm::vec3(0, 1, 0));
            const interiors::PortalView vBack = interiors::seeFrom(none, set.graph, set.cellContaining(eye), eye, toBack, shut);
            interiors::PortalView st;
            const glm::vec3 inStair = world({-7.0f, 1.6f, -2.5f});
            interiors::reachOutside(none, set.graph, set.cellContaining(inStair), inStair, openAll, st);
            const glm::vec3 street = world({0.0f, 1.6f, -14.0f});
            const interiors::PortalView in = interiors::seeInFrom(none, set.graph, street,
                                                                  proj * glm::lookAt(street, front, glm::vec3(0, 1, 0)), openAll);
            interiors::PortalFile bad;
            std::string badErr;
            const bool badFails = !interiors::parsePortalFile("cell a 0 0 0 1 1 1\nportal a b 0 0 0 1 0 0 1 1 0 0 1 0\n", bad, badErr) &&
                                  badErr.find("line 2") != std::string::npos;
            check(parsed && set.file.cells.size() == 2 && set.file.portals.size() == 3 && set.file.doors.size() == 1,
                  "a .portals file reads: 2 cells (one of two boxes), 3 portals, 1 door" + (err.empty() ? "" : ": " + err), 0);
            check(set.cellContaining(eye) == 0 && set.cellContaining(world({7.5f, 1.0f, 0.0f})) == 0 &&
                      set.cellContaining(world({-7.0f, 5.0f, -2.0f})) == 1 && set.cellContaining(world({0.0f, 1.0f, -6.0f})) == -1,
                  "turned and moved into the world, points fall in the right cells", 0);
            check(v.outside && !vShut.outside, "looking at the front door: the street shows, and not with the door shut", 0);
            check(vBack.outside, "looking at the window the other way: the street shows (a window has no door)", 0);
            check(st.hopsOut == 2, "from the stair the way out is two rooms away", st.hopsOut);
            check(in.roomsSeen >= 1 && in.seen[0] && !in.seen[1], "from the street the lobby shows through the door, the stair doesn't", in.roomsSeen);
            check(badFails, "a portal to a cell that isn't there is refused, naming the line: " + badErr, 0);
        }
        {
            // The streaming-down rule itself.
            interiors::IndoorStreaming st;
            for (int k = 0; k < 20; ++k)
                st.step(0.1f, true, 2, 20.0f, false);
            const bool waits = st.detailCap() == 0.0f; // 2 s: not yet
            for (int k = 0; k < 15; ++k)
                st.step(0.1f, true, 2, 20.0f, false);
            const bool goesDown = st.detailCap() == interiors::IndoorStreaming::kDeepReach;
            st.step(0.1f, true, 1, 20.0f, false); // a window in the next room: back up at once
            const bool upAtOnce = st.detailCap() == 0.0f;
            for (int k = 0; k < 40; ++k)
                st.step(0.1f, true, 3, 4.0f, false); // a door 4 m away: never down
            const bool nearExit = !st.down;
            for (int k = 0; k < 40; ++k)
                st.step(0.1f, true, -1, 30.0f, true); // the outside on screen: never down
            const bool seenStaysUp = !st.down;
            for (int k = 0; k < 40; ++k)
                st.step(0.1f, false, 3, 30.0f, false);
            check(waits && goesDown && upAtOnce && nearExit && seenStaysUp && !st.down,
                  "the outside streams down after 3 s deep inside and back up at once near a way out", 0);
        }
        check(hopsWrong == 0, "from a habitable room a way out is always in reach (hopsOut >= 1, exit distance known)", hopsWrong);
        std::printf("  %d buildings, %d rooms stood in, %d views: %.1f of %.1f rooms seen on average, outside hidden in %d; %.3f ms a view\n",
                    buildingsTried, roomsTried, views, views ? double(seenTotal) / views : 0.0, views ? double(roomsTotal) / views : 0.0,
                    hidesOutside, views ? ms / views : 0.0);
        check(buildingsTried > 40, "portal graphs for the interiors near the middle", buildingsTried);
        check(unreachable == 0, "every room is reachable from the street through doors and stair wells", unreachable);
        check(noRoom == 0, "the middle of every room is found to be in it", noRoom);
        check(selfUnseen == 0, "the room you stand in is always seen", selfUnseen);
        check(noOutside == 0, "from every habitable room some window shows the outside", noOutside);
        check(hidesOutside > views / 8, "facing a blank wall hides the outside (so the street isn't drawn)", hidesOutside);
        check(doorMissed == 0, "an open doorway in view always shows the room beyond it", doorMissed);
        check(tooManyBoxes == 0 && eyeInBox == 0, "at most 64 wall occluders, none round the eye", eyeInBox + tooManyBoxes);
        check(views > 0 && seenTotal * 3 < roomsTotal, "on average under a third of a building's rooms are drawn from inside one",
              views ? double(seenTotal) / double(roomsTotal) : 0.0);
        check(views > 0 && ms / views < 0.25, "working out a view takes under 0.25 ms", views ? ms / views : 0.0);
    }

    std::printf("Upkeep, wear and fire\n");
    if (const char* dump = std::getenv("REDLINE_WEAR_DUMP")) {
        // The atlas as three pictures (colour, relief, coverage), for looking at.
        const redline::TextureLayerDesc d = interiors::wearAtlas();
        const std::shared_ptr<const std::vector<uint8_t>> maps[3] = {d.albedoPixels, d.normalPixels, d.armPixels};
        for (int m = 0; m < 3; ++m) {
            const std::string name = std::string(dump) + (m == 0 ? "_colour.ppm" : m == 1 ? "_relief.ppm" : "_cover.ppm");
            if (std::FILE* f = std::fopen(name.c_str(), "wb")) {
                std::fprintf(f, "P6 %d %d 255\n", d.pixelsWidth, d.pixelsHeight);
                for (size_t i = 0; i < size_t(d.pixelsWidth) * size_t(d.pixelsHeight); ++i)
                    std::fwrite(&(*maps[m])[i * 4], 1, 3, f);
                std::fclose(f);
            }
        }
    }
    {
        int counts[int(interiors::Upkeep::Count)] = {}, burnt = 0, tried = 0;
        int burntFurniture = 0, burntClutter = 0, burntPeople = 0, burntNoSoot = 0, noOrigin = 0, vacantHomes = 0;
        int strayCards = 0, notSame = 0;
        double cards[int(interiors::Upkeep::Count)] = {}, cardBuildings[int(interiors::Upkeep::Count)] = {};
        int firstOf[int(interiors::Upkeep::Count)], firstBurnt = -1;
        std::fill(std::begin(firstOf), std::end(firstOf), -1);
        for (int n = 0; n < 600 && tried < 300; n += 2) {
            PlacedPlan pp;
            if (!interiors::InteriorSystem::find(world, n, pp))
                continue;
            ++tried;
            const interiors::Condition& c = pp.plan.condition;
            ++counts[int(c.upkeep)];
            if (firstOf[int(c.upkeep)] < 0)
                firstOf[int(c.upkeep)] = n;
            redline::MeshData wear;
            interiors::addWear(wear, pp, 0);
            redline::MeshData again;
            interiors::addWear(again, pp, 0);
            notSame += wear.vertices.size() != again.vertices.size() ? 1 : 0;
            cards[int(c.upkeep)] += double(wear.indices.size() / 6);
            cardBuildings[int(c.upkeep)] += 1.0;
            const interiors::PortalGraph g = interiors::portalGraph(pp);
            for (const auto& v : wear.vertices)
                if (v.position.x < g.box.min.x - 0.05f || v.position.x > g.box.max.x + 0.05f || v.position.z < g.box.min.z - 0.05f ||
                    v.position.z > g.box.max.z + 0.05f) {
                    ++strayCards;
                    break;
                }
            const std::vector<interiors::Piece> pieces = interiors::furnishPlan(pp.plan, pp.lotSeed);
            if (c.burnt) {
                if (firstBurnt < 0)
                    firstBurnt = n;
                ++burnt;
                for (const auto& pc : pieces)
                    burntFurniture += interiors::builtIn(pc.fixture) ? 0 : 1;
                burntClutter += int(interiors::dressPlan(pp.plan, pieces, interiors::buildingKit(pp.plan, pieces)).size());
                if (interiors::fireOrigin(pp.plan) < 0)
                    ++noOrigin;
                if (wear.indices.size() / 6 < pp.plan.rooms.size())
                    ++burntNoSoot;
                float yaw = 0.0f;
                const glm::vec3 e = interiors::InteriorSystem::entry(pp, 0, yaw);
                const auto P = interiors::InteriorSystem::placesFor(world, world.blockX(e.x), world.blockZ(e.z));
                for (const auto& s2 : P.spots)
                    if (P.buildings[size_t(s2.building)] == pp.lotSeed)
                        ++burntPeople;
            }
            for (size_t u = 0; u < pp.plan.units.size(); ++u)
                if (interiors::unitCondition(pp.plan, int(u)).vacant && interiors::householdFor(pp.plan, int(u)).people > 0)
                    ++vacantHomes;
        }
        std::printf("  %d buildings:", tried);
        for (int u = 0; u < int(interiors::Upkeep::Count); ++u)
            std::printf(" %s %d (%.0f marks, first --interior %d)", interiors::upkeepName(interiors::Upkeep(u)), counts[u],
                        cardBuildings[u] > 0 ? cards[u] / cardBuildings[u] : 0.0, firstOf[u]);
        std::printf("; %d burnt (first --interior %d)\n", burnt, firstBurnt);
        check(counts[int(interiors::Upkeep::Kept)] > 0 && counts[int(interiors::Upkeep::Worn)] > 0 && counts[int(interiors::Upkeep::Smart)] > 0 &&
                  counts[int(interiors::Upkeep::Rundown)] > 0,
              "buildings come in every state of upkeep", tried);
        check(burnt > 0, "some derelict buildings are burnt out", burnt);
        const auto avg = [&](interiors::Upkeep u) { return cardBuildings[int(u)] > 0 ? cards[int(u)] / cardBuildings[int(u)] : 0.0; };
        check(avg(interiors::Upkeep::Rundown) > avg(interiors::Upkeep::Kept) && avg(interiors::Upkeep::Worn) > avg(interiors::Upkeep::Smart),
              "the worse kept a building, the more marks of wear", avg(interiors::Upkeep::Rundown));
        check(notSame == 0, "the marks come out the same every time", notSame);
        check(strayCards == 0, "every mark is inside its building", strayCards);
        check(burntFurniture == 0, "a burnt-out building keeps only what's built in", burntFurniture);
        check(burntClutter == 0, "and nothing lies about in it", burntClutter);
        check(burntPeople == 0, "nobody lives, works or shops in a burnt-out building", burntPeople);
        check(noOrigin == 0, "every fire has a room it started in", noOrigin);
        check(burntNoSoot == 0, "every room of a burnt building is sooted", burntNoSoot);
        check(vacantHomes == 0, "empty flats have nobody in them", vacantHomes);
    }
    // --- Hand-built pieces (vvslov's seating and bedroom sets) in the generated rooms ---
    {
        std::printf("Hand-built pieces:\n");
        // The real catalogue if this computer has the private packs; else stand-ins with the same names and sizes
        // (stock-rooms.txt), so the rules are tried everywhere, CI included.
        std::vector<furniture::Piece> catalogue = furniture::scanCatalogue(redline::assetPath("furniture"));
        const bool real = !catalogue.empty();
        std::string lines;
        {
            std::ifstream f(redline::assetPath("furniture-stock") + "/stock-rooms.txt");
            std::stringstream ss;
            ss << f.rdbuf();
            lines = ss.str();
        }
        if (!real) {
            std::istringstream in(lines);
            std::string line;
            while (std::getline(in, line)) {
                std::istringstream w(line);
                std::string word, id;
                if (w >> word >> id && word == "stock") {
                    furniture::Piece pc;
                    pc.id = id;
                    pc.group = "standin";
                    pc.name = id;
                    // Its box, a seat where it says it sits, and a drawer if it's a chest, a wardrobe or a
                    // nightstand, so the people's spots and the drawers (PieceUse) are tried without the packs.
                    glm::vec3 size{0.5f};
                    glm::vec2 middle{0.0f};
                    float sit = 0.0f;
                    for (std::string kv; w >> kv;) {
                        if (kv.rfind("size=", 0) == 0)
                            std::sscanf(kv.c_str() + 5, "%f,%f,%f", &size.x, &size.y, &size.z);
                        else if (kv.rfind("middle=", 0) == 0)
                            std::sscanf(kv.c_str() + 7, "%f,%f", &middle.x, &middle.y);
                        else if (kv.rfind("sit=", 0) == 0)
                            sit = std::strtof(kv.c_str() + 4, nullptr);
                    }
                    furniture::SolidBox box;
                    box.centre = {middle.x, size.y * 0.5f, middle.y};
                    box.half = size * 0.5f;
                    pc.boxes.push_back(box);
                    if (sit > 0.1f) {
                        furniture::Seat seat;
                        seat.position = {middle.x, sit, middle.y + 0.05f};
                        pc.seats.push_back(seat);
                    }
                    const bool storage = (id.find("chest") != std::string::npos && id.find("chesterfield") == std::string::npos) ||
                                         id.find("dresser") != std::string::npos || id.find("wardrobe") != std::string::npos ||
                                         id.find("armoire") != std::string::npos || id.find("nightstand") != std::string::npos;
                    if (storage && sit <= 0.1f) {
                        furniture::MovingPart drawer;
                        drawer.node = "drawer_1";
                        drawer.kind = furniture::MovingPart::Kind::Slide;
                        drawer.axis = {0.0f, 0.0f, 1.0f};
                        drawer.open = std::min(0.35f, size.z * 0.7f);
                        drawer.lo = {middle.x - size.x * 0.4f, size.y * 0.45f, middle.y + size.z * 0.1f};
                        drawer.hi = {middle.x + size.x * 0.4f, size.y * 0.6f, middle.y + size.z * 0.5f};
                        pc.moving.push_back(drawer);
                    }
                    pc.rest = pc.resting();
                    catalogue.push_back(pc);
                }
            }
        }
        furniture::clearStock();
        std::vector<std::string> problems;
        int added = real ? furniture::addStock(catalogue, redline::assetPath("furniture"), problems) : 0;
        added += furniture::addStockText(catalogue, lines, problems, true);
        std::printf("  %s: %d pieces stocked, %zu colours, %d problems; %d of %d rules have no piece\n",
                    real ? "the packs" : "stand-ins", added, furniture::stock().size(), int(problems.size()),
                    interiors::handBuiltRulesMissing(), interiors::handBuiltRuleCount());
        for (size_t i = 0; i < problems.size() && i < 5; ++i)
            std::printf("    %s\n", problems[i].c_str());
        check(added >= 90 && problems.empty(), "the generated rooms' stock list reads", added);
        check(interiors::handBuiltRulesMissing() <= (real ? 0 : 19), "every placement rule names a stocked piece",
              interiors::handBuiltRulesMissing());

        auto nameOf = [](FurnitureId id) {
            const std::string& f = furnitureInfo(id).file;
            return f.substr(f.find_last_of('/') + 1);
        };
        int tried = 0, fails = 0, shown = 0, models = 0, wrongPlace = 0, sameCount = 0, notSame = 0;
        std::map<std::string, int> used;
        std::map<std::string, std::pair<int, int>> kinds;
        for (int bz = 30; bz < n && tried < 260; ++bz)
            for (int bx = 30; bx < n && tried < 260; ++bx) {
                if (world.blockKind(bx, bz) != BlockKind::Urban)
                    continue;
                const BlockPlan block = world.planBlock(bx, bz);
                for (const Lot& lot : block.lots) {
                    const buildings::BuildingInfo info = buildings::catalogEntry(block, lot);
                    if (info.access != buildings::Access::Interior || !plannable(info.use))
                        continue;
                    PlacedPlan pp;
                    if (!planForLot(block, lot, kerb, pp))
                        continue;
                    ++tried;
                    const std::vector<Piece> pieces = furnishPlan(pp.plan, lot.seed);
                    const std::vector<std::string> errs = checkFurnishing(pp.plan, pieces);
                    if (!errs.empty()) {
                        ++fails;
                        if (g_verbose)
                            for (const auto& e : errs)
                                std::printf("    block %d,%d: %s\n", bx, bz, e.c_str());
                    }
                    {
                        const std::vector<Piece> again = furnishPlan(pp.plan, lot.seed);
                        bool same = again.size() == pieces.size();
                        for (size_t i = 0; same && i < pieces.size(); ++i)
                            same = again[i].model == pieces[i].model && again[i].look == pieces[i].look && again[i].at == pieces[i].at;
                        if (!same) {
                            ++notSame;
                            if (std::getenv("HANDBUILT_DEBUG"))
                                for (size_t i = 0; i < std::min(again.size(), pieces.size()); ++i)
                                    if (again[i].model != pieces[i].model || again[i].look != pieces[i].look || again[i].at != pieces[i].at) {
                                        std::printf("    differs at %zu of %zu/%zu: %s/%d vs %s/%d room %d\n", i, pieces.size(), again.size(),
                                                    furnitureInfo(pieces[i].model).name, int(pieces[i].look), furnitureInfo(again[i].model).name,
                                                    int(again[i].look), pieces[i].room);
                                        break;
                                    }
                        }
                    }
                    if (std::getenv("HANDBUILT_DEBUG"))
                        for (const Piece& pc : pieces)
                            if (pc.fixture == Fixture::None) {
                                auto& k = kinds[std::string(furnitureInfo(pc.model).name) + " in " + roomName(pp.plan.rooms[size_t(pc.room)].kind)];
                                ++k.first;
                                k.second += pc.look != FurnitureId::Count;
                            }
                    for (const Piece& pc : pieces) {
                        if (pc.fixture != Fixture::None)
                            continue;
                        ++models;
                        if (pc.look == FurnitureId::Count)
                            continue;
                        ++shown;
                        const std::string name = nameOf(pc.look);
                        ++used[name];
                        const Room& room = pp.plan.rooms[size_t(pc.room)];
                        const Condition c = unitCondition(pp.plan, room.unit);
                        // Where the rules say it may go.
                        const bool kidsBed = name == "bed_bunk_pine" || name == "bed_race_car" || name == "bed_kid_rail" || name == "toychest_shapes";
                        bool bad = (kidsBed && (room.kind != RoomKind::Bedroom || !householdFor(pp.plan, room.unit).kids)) ||
                                   (name == "bed_floor_mattress" && c.upkeep > Upkeep::Worn) ||
                                   ((name == "bed_motel_spread" || name == "bed_hotel_white") && room.kind != RoomKind::HotelRoom) ||
                                   (name == "bed_mahogany_fourposter" && c.upkeep < Upkeep::Kept) ||
                                   (name == "diner_counter_stool" && room.kind != RoomKind::ShopFloor);
                        if (bad) {
                            ++wrongPlace;
                            if (g_verbose || std::getenv("HANDBUILT_DEBUG"))
                                std::printf("    %s in a %s (%s)\n", name.c_str(), roomName(room.kind), interiors::upkeepName(c.upkeep));
                        }
                    }
                }
            }
        // Doors and drawers (PieceUse): Teo opens the one he looks at with E; someone at home stood at
        // their chest of drawers opens it now and then of a morning and shuts it again.
        {
            interiors::InteriorSystem sys(world);
            interiors::PieceUse use;
            int tried = 0, opened = 0, shutAgain = 0, prompts = 0, byPeople = 0, peopleShut = 0, kept = 0;
            for (int n = 0; n < 400 && tried < 6; n += 7) {
                PlacedPlan pp;
                if (!interiors::InteriorSystem::find(world, n, pp))
                    continue;
                float yw = 0.0f;
                sys.update(interiors::InteriorSystem::entry(pp, 1, yw), 0.016f, nullptr);
                const auto& fur = sys.furniture();
                for (size_t i = 0; i < fur.size() && tried < 6; ++i) {
                    furniture::Placed at;
                    if (!furniture::placeStock(catalogue, fur[i].model, fur[i].position, sys.furnitureBasis()[i], at))
                        continue;
                    const furniture::Piece& piece = catalogue[size_t(at.piece)];
                    // The front-most drawer (a step chest's upper drawers sit back behind the lower ones' tops).
                    int k = -1;
                    for (size_t m = 0; m < piece.moving.size(); ++m)
                        if (piece.moving[m].node.find("drawer") != std::string::npos && piece.moving[m].action(false) && piece.moving[m].behind < 0 &&
                            piece.moving[m].parent < 0 && (k < 0 || piece.moving[m].hi.z > piece.moving[size_t(k)].hi.z + 0.01f))
                            k = int(m);
                    if (k < 0)
                        continue;
                    ++tried;
                    const furniture::MovingPart& part = piece.moving[size_t(k)];
                    const glm::mat3& B = sys.furnitureBasis()[i];
                    glm::vec3 lo, hi;
                    piece.extent(lo, hi);
                    // Stood half a metre in front of it, looking at the drawer.
                    const glm::vec3 front = at.position + B * glm::vec3((part.lo.x + part.hi.x) * 0.5f, 0.0f, hi.z + 0.5f);
                    // (At the middle of its front face: a ray to the middle of its box can pass through the drawer over it.)
                    const glm::vec3 target = at.position + B * glm::vec3((part.lo.x + part.hi.x) * 0.5f, (part.lo.y + part.hi.y) * 0.5f, part.hi.z - 0.005f);
                    interiors::PieceUseInput in;
                    in.feet = front;
                    in.viewPos = front + glm::vec3(0.0f, 1.6f, 0.0f);
                    in.viewDir = glm::normalize(target - in.viewPos);
                    in.hour = 7.5;
                    auto run = [&](int frames, bool press, const std::vector<interiors::PieceUser>& people) {
                        for (int f = 0; f < frames; ++f) {
                            in.interact = press && f == 0;
                            use.update(sys, catalogue, in, people);
                        }
                    };
                    run(1, false, {});
                    const std::string said = use.prompt();
                    prompts += said == "E: open the drawer";
                    run(120, true, {});
                    const float out = (*sys.pieceOpen(i, piece.rest))[size_t(k)];
                    opened += out > 0.95f;
                    if (std::getenv("HANDBUILT_DEBUG") && out < 0.95f)
                        for (size_t j = 0; j < fur.size(); ++j) {
                            furniture::Placed at2;
                            if (!furniture::placeStock(catalogue, fur[j].model, fur[j].position, sys.furnitureBasis()[j], at2))
                                continue;
                            const furniture::Piece& p2 = catalogue[size_t(at2.piece)];
                            const auto* o = sys.pieceOpen(j, p2.rest);
                            for (size_t m = 0; o && m < o->size(); ++m)
                                if ((*o)[m] > 0.5f)
                                    std::printf("      open instead: %s %s (%.2f m away)\n", p2.id.c_str(), p2.moving[m].node.c_str(),
                                                glm::length(at2.position - at.position));
                        }
                    {
                        // Looking at it where it is now, slid out.
                        glm::mat3 r;
                        glm::vec3 o;
                        piece.partPose(size_t(k), *sys.pieceOpen(i, piece.rest), r, o);
                        in.viewDir = glm::normalize(at.position + B * (r * ((part.lo + part.hi) * 0.5f) + o) - in.viewPos);
                    }
                    run(1, false, {});
                    const std::string then = use.prompt();
                    run(120, true, {});
                    const float back = (*sys.pieceOpen(i, piece.rest))[size_t(k)];
                    shutAgain += back < 0.05f;
                    if (std::getenv("HANDBUILT_DEBUG"))
                        std::printf("    %s %s: \"%s\" -> %.2f, \"%s\" -> %.2f\n", piece.id.c_str(), part.node.c_str(), said.c_str(), out,
                                    then.c_str(), back);
                    // Someone in front of it, facing it, through a morning (three game minutes a frame).
                    in.feet = in.viewPos = glm::vec3(1e5f); // (Teo's gone)
                    const glm::vec3 face = glm::normalize(target - front);
                    const interiors::PieceUser who{7u, front, std::atan2(face.x, face.z)};
                    const int before = use.openedByPeople();
                    bool wasOpen = false, closedAfter = false;
                    for (int slot = 0; slot < 50 && !closedAfter; ++slot) {
                        in.hour = 6.6 + slot * 0.05;
                        for (int f = 0; f < 6 && !closedAfter; ++f) {
                            run(5, false, {who});
                            bool now = false;
                            for (float o : *sys.pieceOpen(i, piece.rest))
                                now = now || o > 0.5f;
                            closedAfter = wasOpen && !now;
                            wasOpen = wasOpen || now;
                        }
                    }
                    byPeople += use.openedByPeople() > before;
                    peopleShut += closedAfter;
                    in.hour = 7.5;
                }
            }
            // Left open, it stays open while the block is rebuilt (kept by the piece's key).
            std::printf("  drawers: %d tried, %d prompts, %d opened, %d shut again; %d opened by the people (%d shut after)\n", tried,
                        prompts, opened, shutAgain, byPeople, peopleShut);
            check(tried >= 3, "the generated rooms have hand-built drawers to try", tried);
            check(prompts == tried, "at a chest of drawers, looking at a drawer: \"E: open the drawer\"", prompts);
            check(opened == tried && shutAgain == tried, "E slides it out, and E again shuts it", opened + shutAgain);
            (void)prompts;
            check(byPeople >= tried - 1 && peopleShut >= byPeople - 1, "people at home open their drawers of a morning, and shut them again", byPeople);
            (void)kept;
        }
        // And without them: the same rooms, the old pieces.
        furniture::clearStock();
        {
            int left = 0, looked = 0;
            for (int bz = 30; bz < n && looked < 40; ++bz)
                for (int bx = 30; bx < n && looked < 40; ++bx) {
                    if (world.blockKind(bx, bz) != BlockKind::Urban)
                        continue;
                    const BlockPlan block = world.planBlock(bx, bz);
                    for (const Lot& lot : block.lots) {
                        PlacedPlan pp;
                        const buildings::BuildingInfo info = buildings::catalogEntry(block, lot);
                        if (info.access != buildings::Access::Interior || !plannable(info.use) || !planForLot(block, lot, kerb, pp))
                            continue;
                        ++looked;
                        for (const Piece& pc : furnishPlan(pp.plan, lot.seed))
                            left += pc.look != FurnitureId::Count ? 1 : 0;
                    }
                }
            sameCount = left;
        }
        std::printf("  %d buildings: %d of %d pieces hand-built, %zu different pieces used\n", tried, shown, models, used.size());
        if (std::getenv("HANDBUILT_DEBUG"))
            for (const auto& k : kinds)
                std::printf("    %-40s %5d %5d\n", k.first.c_str(), k.second.first, k.second.second);
        if (g_verbose)
            for (const auto& u : used)
                std::printf("    %s %d\n", u.first.c_str(), u.second);
        check(tried > 200, "a few hundred buildings furnished with them", tried);
        check(fails == 0, "with them in, every room still keeps doors, windows and paths clear", fails);
        check(notSame == 0, "and comes out the same every time", notSame);
        check(shown * 100 >= models * 35, "over a third of the furniture is hand-built", models ? 100.0 * shown / models : 0.0);
        check(used.size() >= 60, "most of the pieces turn up somewhere", double(used.size()));
        check(wrongPlace == 0, "kids' beds in children's rooms, mattresses in poor homes and squats, hotel beds in hotels, four-posters in kept homes",
              wrongPlace);
        check(sameCount == 0, "without the packs the rooms keep the built-in pieces", sameCount);
    }
    std::printf("%s (%d failed)\n", g_failures ? "FAILED" : "all passed", g_failures);
    return g_failures ? 1 : 0;
}
