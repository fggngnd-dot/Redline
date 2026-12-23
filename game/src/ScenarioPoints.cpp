#include "ScenarioPoints.h"

#include "Landmarks.h"
#include "Random.h"
#include "StreetProps.h"
#include "Streets.h"
#include "World.h"

#include <algorithm>
#include <cmath>

namespace sandbox {

using motion::Activity;

namespace {

const PointInfo kPoints[] = {
    {"bench", 6.0f, 23.0f, {Activity::Sit, Activity::Coffee, Activity::PhoneText}, 20.0f, 70.0f, 0.46f, 2, 0.22f},
    {"payphone", 0.0f, 24.0f, {Activity::PhoneCall, Activity::None, Activity::None}, 12.0f, 35.0f, -1.0f, 1, 0.10f},
    {"newspaper boxes", 5.0f, 12.0f, {Activity::Wait, Activity::None, Activity::None}, 4.0f, 9.0f, -1.0f, 1, 0.14f},
    {"parking meter", 8.0f, 19.0f, {Activity::Wait, Activity::None, Activity::None}, 3.0f, 6.0f, -1.0f, 1, 0.03f},
    {"mailbox", 7.0f, 19.0f, {Activity::Wait, Activity::None, Activity::None}, 3.0f, 5.0f, -1.0f, 1, 0.07f},
    {"bike rack", 6.0f, 21.0f, {Activity::Wait, Activity::Stretch, Activity::None}, 4.0f, 9.0f, -1.0f, 1, 0.04f},
    {"smoke break", 6.0f, 20.0f, {Activity::Smoke, Activity::Coffee, Activity::PhoneText}, 25.0f, 60.0f, -1.0f, 2, 0.12f},
    {"shop window", 9.0f, 21.0f, {Activity::Wait, Activity::Wait, Activity::PhoneText}, 6.0f, 14.0f, -1.0f, 1, 0.16f},
    {"outside at night", 19.0f, 3.0f, {Activity::Smoke, Activity::Beer, Activity::PhoneText}, 30.0f, 90.0f, -1.0f, 2, 0.18f},
    {"under the lamp", 21.0f, 4.0f, {Activity::Smoke, Activity::Beer, Activity::PhoneCall}, 25.0f, 80.0f, -1.0f, 1, 0.07f},
    {"in the park", 7.0f, 22.0f, {Activity::Wait, Activity::PhoneText, Activity::Coffee}, 15.0f, 50.0f, -1.0f, 2, 0.2f},
    {"on the lawn", 8.0f, 20.0f, {Activity::SitGround, Activity::None, Activity::None}, 60.0f, 180.0f, 0.0f, 3, 0.0f},
    {"at the cart", 10.0f, 20.0f, {Activity::Wait, Activity::Wait, Activity::PhoneText}, 600.0f, 1200.0f, -1.0f, 1, 0.0f},
};
static_assert(sizeof(kPoints) / sizeof(kPoints[0]) == size_t(PointKind::Count));

glm::vec2 front(float yaw) { return {std::sin(yaw), std::cos(yaw)}; } // a prop's +Z
glm::vec2 flat(const glm::vec3& v) { return {v.x, v.z}; }

} // namespace

const PointInfo& pointInfo(PointKind k)
{
    return kPoints[std::min(size_t(k), size_t(PointKind::Count) - 1)];
}

bool pointOpen(PointKind k, float hour, PopDistrict d)
{
    const PointInfo& info = pointInfo(k);
    hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    const bool inHours = info.close >= info.open ? (hour >= info.open && hour < info.close)
                                                 : (hour >= info.open || hour < info.close);
    if (!inHours)
        return false;
    switch (k) {
    case PointKind::SmokeBreak:
        return d == PopDistrict::Downtown || d == PopDistrict::Midrise || d == PopDistrict::Industrial ||
               d == PopDistrict::Neighbour;
    case PointKind::LampPost:
        return d == PopDistrict::Neighbour || d == PopDistrict::Bungalow || d == PopDistrict::Town;
    case PointKind::ShopWindow:
    case PointKind::NightDoor:
        return d != PopDistrict::Industrial;
    case PointKind::Lawn:
        return false; // (the lawn scenes pick these themselves)
    default:
        return true;
    }
}

void scenarioPointsForBlock(const World& w, int bx, int bz, std::vector<ScenarioPoint>& out)
{
    const size_t first = out.size();
    if (w.blockKind(bx, bz) == BlockKind::Landmark) {
        // A landmark's park: its benches and its fountain's rim, those inside this block.
        const glm::vec2 lo = w.blockMin(bx, bz), hi = lo + glm::vec2(w.settings().blockSize);
        for (const LandmarkPlacement& l : w.landmarks()) {
            if (bx < l.bx0 || bx > l.bx1 || bz < l.bz0 || bz > l.bz1)
                continue;
            std::vector<ParkSpot> spots;
            landmarkSpots(w, l, spots);
            for (const ParkSpot& sp : spots) {
                if (sp.at.x < lo.x || sp.at.x >= hi.x || sp.at.y < lo.y || sp.at.y >= hi.y)
                    continue;
                ScenarioPoint p;
                const bool seat = sp.use == ParkSpot::Use::Seat;
                p.kind = seat ? PointKind::Bench
                              : sp.use == ParkSpot::Use::Lawn ? PointKind::Lawn
                              : sp.use == ParkSpot::Use::Vendor ? PointKind::Vendor : PointKind::Fountain;
                p.at = seat ? sp.at - sp.face * 0.06f : sp.at;
                p.face = sp.face;
                p.spread = seat ? 1.0f : sp.use == ParkSpot::Use::Stand ? 1.2f : 0.0f;
                out.push_back(p);
            }
            break;
        }
        for (size_t i = first; i < out.size(); ++i)
            out[i].key = uint32_t(hashOf(uint64_t(uint32_t(legacyBlock(bx))), uint64_t(uint32_t(legacyBlock(bz))), uint64_t(i - first), 0x9017u)) | 1u;
        return;
    }
    if (!streets::hasSidewalk(w, bx, bz))
        return;
    std::vector<StreetProp> props;
    streetPropsForBlock(w, bx, bz, props);
    const BlockPlan b = w.planBlock(bx, bz);
    Random rng(hashOf(b.seed, 0x5CE9A));
    // Toward the buildings from a point on the sidewalk (along the nearer axis).
    const glm::vec2 mid((b.x0 + b.x1) * 0.5f, (b.z0 + b.z1) * 0.5f);
    auto inward = [&](glm::vec2 p) {
        const float dx = std::min(p.x - b.x0, b.x1 - p.x), dz = std::min(p.y - b.z0, b.z1 - p.y);
        return dx < dz ? glm::vec2(p.x < mid.x ? 1.0f : -1.0f, 0.0f) : glm::vec2(0.0f, p.y < mid.y ? 1.0f : -1.0f);
    };
    auto add = [&](PointKind k, glm::vec2 at, glm::vec2 face, float spread = 0.0f) {
        ScenarioPoint p;
        p.kind = k;
        p.at = at;
        p.face = face;
        p.spread = spread;
        out.push_back(p);
    };
    for (const StreetProp& sp : props) {
        const glm::vec2 at = flat(sp.position), f = front(sp.yaw);
        const glm::vec2 along(f.y, -f.x);
        switch (sp.kind) {
        case StreetPropKind::Bench:
            add(PointKind::Bench, at - f * 0.06f, f, 1.0f); // facing the road, on the seat
            break;
        case StreetPropKind::Payphone:
            add(PointKind::Payphone, at + f * 0.55f, -f);
            break;
        case StreetPropKind::Newsboxes:
            add(PointKind::Newsboxes, at + f * 0.75f, -f);
            break;
        case StreetPropKind::ParkingMeter:
            if (rng.chance(0.25f)) // not every meter
                add(PointKind::ParkingMeter, at + f * 0.5f, -f);
            break;
        case StreetPropKind::Mailbox:
            add(PointKind::Mailbox, at + f * 0.6f, -f);
            break;
        case StreetPropKind::BikeRack:
            add(PointKind::BikeRack, at + inward(at) * 0.8f, -inward(at));
            break;
        case StreetPropKind::Dumpster:
            // Leaning on the wall beside it, looking out at the street.
            add(PointKind::SmokeBreak, at + along * (rng.chance(0.5f) ? 1.6f : -1.6f) + f * 0.1f, f, 1.0f);
            break;
        case StreetPropKind::TrashBags:
            if (rng.chance(0.4f))
                add(PointKind::SmokeBreak, at + along * 1.3f + f * 0.2f, f, 1.0f);
            break;
        case StreetPropKind::Lamp:
            if (rng.chance(0.2f))
                add(PointKind::LampPost, at - f * 0.7f, (rng.chance(0.5f) ? along : -along));
            break;
        default:
            break;
        }
    }
    // The shop fronts.
    for (const Lot& lot : b.lots) {
        if (lot.shop == ShopKind::None || lot.utility)
            continue;
        glm::vec2 door, outDir;
        switch (lot.facing) {
        case 0: door = {(lot.x0 + lot.x1) * 0.5f, lot.z0}; outDir = {0.0f, -1.0f}; break;
        case 1: door = {(lot.x0 + lot.x1) * 0.5f, lot.z1}; outDir = {0.0f, 1.0f}; break;
        case 2: door = {lot.x0, (lot.z0 + lot.z1) * 0.5f}; outDir = {-1.0f, 0.0f}; break;
        default: door = {lot.x1, (lot.z0 + lot.z1) * 0.5f}; outDir = {1.0f, 0.0f}; break;
        }
        const glm::vec2 along(outDir.y, -outDir.x);
        if (lot.shop == ShopKind::Clothing || lot.shop == ShopKind::CornerStore) {
            add(PointKind::ShopWindow, door + along * 2.6f + outDir * 0.55f, -outDir);
            if (lot.shop == ShopKind::Clothing)
                add(PointKind::ShopWindow, door - along * 2.6f + outDir * 0.55f, -outDir);
        }
        if (lot.shop == ShopKind::Diner || lot.shop == ShopKind::CornerStore)
            add(PointKind::NightDoor, door + along * (lot.shop == ShopKind::Diner ? -1.5f : 1.4f) + outDir * 0.5f,
                glm::normalize(outDir * 0.8f + along * 0.3f), 1.1f);
    }
    for (size_t i = first; i < out.size(); ++i)
        out[i].key = uint32_t(hashOf(uint64_t(uint32_t(legacyBlock(bx))), uint64_t(uint32_t(legacyBlock(bz))), uint64_t(i - first), 0x9017u)) | 1u;
}

} // namespace sandbox
