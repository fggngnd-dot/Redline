#include "body/BodyShops.h"

#include "Simulation.h"
#include "World.h"
#include "body/Body.h"
#include "body/Ink.h"
#include "places/PlaceSystem.h"
#include "services/Stations.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <redline/Log.h>

namespace sandbox::body {

namespace {

constexpr float kCounterRadius = 1.6f;

struct Frontage {
    glm::vec2 mid{0.0f}; // middle of the lot's street side, at the lot's edge
    glm::vec2 out{0.0f}; // toward the street
    float width = 0.0f;
};

// Plain buildings (not shops, houses or hand-built places) along a street.
void frontages(const World& w, int bx, int bz, std::vector<Frontage>& out)
{
    if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide())
        return;
    const BlockPlan b = w.planBlock(bx, bz);
    if (b.kind != BlockKind::Urban)
        return;
    const glm::vec2 lo = w.blockMin(bx, bz);
    const glm::vec2 hi = lo + glm::vec2(w.settings().blockSize);
    const float near = w.settings().sidewalkWidth + 1.5f;
    for (const Lot& lot : b.lots) {
        if (lot.shop != ShopKind::None || lot.house || lot.place != PlaceId::None || lot.utility)
            continue;
        const float cx = (lot.x0 + lot.x1) * 0.5f, cz = (lot.z0 + lot.z1) * 0.5f;
        const float wx = lot.x1 - lot.x0, wz = lot.z1 - lot.z0;
        Frontage f;
        if (lot.z0 - lo.y < near && w.roadAlongX(bx, bz))
            f = {{cx, lot.z0}, {0.0f, -1.0f}, wx};
        else if (hi.y - lot.z1 < near && w.roadAlongX(bx, bz + 1))
            f = {{cx, lot.z1}, {0.0f, 1.0f}, wx};
        else if (lot.x0 - lo.x < near && w.roadAlongZ(bx, bz))
            f = {{lot.x0, cz}, {-1.0f, 0.0f}, wz};
        else if (hi.x - lot.x1 < near && w.roadAlongZ(bx + 1, bz))
            f = {{lot.x1, cz}, {1.0f, 0.0f}, wz};
        else
            continue;
        if (f.width >= 9.0f)
            out.push_back(f);
    }
}

glm::vec3 flat(glm::vec2 p, float y = 0.0f) { return {p.x, y, p.y}; }
float yawFacing(glm::vec3 dir) { return std::atan2(dir.x, dir.z); }

struct VendorDef {
    VendorId id;
    VendorLook look;
    const char* name;
    const char* sign;
    int staffLook;
};
const VendorDef kDefs[] = {
    {VendorId::Portlys, VendorLook::Counter, "Portly's Italian Beef", "", 0},
    {VendorId::SevenElevated, VendorLook::Counter, "7-Elevated", "", 0},
    {VendorId::ShadyDog, VendorLook::Cart, "Shady Dog cart", "SHADY DOG", 5},
    {VendorId::DryHeave, VendorLook::Storefront, "The Dry Heave Tavern", "The Dry Heave Tavern", 11},
    {VendorId::IronLung, VendorLook::Storefront, "Iron Lung Gym", "IRON LUNG GYM", 2},
    {VendorId::InkClippers, VendorLook::Storefront, "Ink & Clippers (barber and tattoo)", "INK & CLIPPERS", 17},
    {VendorId::SecondWind, VendorLook::Storefront, "Second Wind Community Clinic", "SECOND WIND COMMUNITY CLINIC", 8},
    {VendorId::CatCafe, VendorLook::Storefront, "Purr-gatory Cat Cafe", "Purr-gatory Cat Cafe", 14},
    {VendorId::AlleyDoc, VendorLook::Doorway, "The back-alley doc", "NO QUESTIONS ASKED", 20},
    {VendorId::Dealer, VendorLook::Person, "A guy on the corner", "", 22},
    {VendorId::SkinDeep, VendorLook::Storefront, "Skin Deep Tattoo Co.", "SKIN DEEP TATTOO CO.", 17},
    {VendorId::LuckyNeedle, VendorLook::Storefront, "Lucky Needle Tattoo", "Lucky Needle Tattoo", 11},
    {VendorId::JewelersThrow, VendorLook::Storefront, "Jewelers Throw (gold bought & sold)", "JEWELERS THROW", 8},
    {VendorId::HairForceOne, VendorLook::Storefront, "Hair Force One (barbershop)", "HAIR FORCE ONE", 2},
    {VendorId::FadeRunner, VendorLook::Storefront, "Fade Runner Barbers", "FADE RUNNER", 17},
};

} // namespace

BodyShops::BodyShops(const World& w)
{
    // The hand-built places' counters.
    for (const VendorDef& d : kDefs) {
        if (d.look != VendorLook::Counter)
            continue;
        Vendor v;
        v.id = d.id;
        v.look = d.look;
        v.name = d.name;
        v.place = int(d.id == VendorId::Portlys ? PlaceId::PortlysBeef : PlaceId::SevenElevated);
        m_vendors.push_back(v);
    }

    // The rest: on the streets around where the game starts.
    glm::vec3 spawn, door;
    w.findSpawn(spawn, door);
    const glm::vec2 s2(spawn.x, spawn.z), d2(door.x, door.z);
    std::vector<glm::vec2> taken{s2};
    for (const PlaceSite& ps : w.placeSites())
        if (ps.valid())
            taken.push_back({(ps.x0 + ps.x1) * 0.5f, (ps.z0 + ps.z1) * 0.5f});

    // The cart: on the pavement by the start, off to the other side of the shop door.
    {
        // (findSpawn stands 3.6 m out from the door and 4.5 m to the side: the smaller offset is "out".)
        const glm::vec2 d = s2 - d2;
        const glm::vec2 out = std::abs(d.x) > std::abs(d.y) ? glm::vec2(0.0f, d.y > 0.0f ? 1.0f : -1.0f)
                                                            : glm::vec2(d.x > 0.0f ? 1.0f : -1.0f, 0.0f);
        const glm::vec2 side(-out.y, out.x);
        const float along = glm::dot(d, side) > 0.0f ? -1.0f : 1.0f;
        Vendor v;
        v.id = VendorId::ShadyDog;
        v.look = VendorLook::Cart;
        v.name = "Shady Dog cart";
        v.sign = "SHADY DOG";
        v.front = flat(d2 + out * 2.5f + side * along * 7.0f);
        v.out = flat(out);
        v.width = 2.2f;
        v.staffLook = 5;
        m_vendors.push_back(v);
    }

    // Storefronts, the doc's door and the dealer's corner: plain buildings near the start.
    std::vector<Frontage> fronts;
    const int cbx = w.blockX(s2.x), cbz = w.blockZ(s2.y);
    for (int r = 0; r <= 4; ++r)
        for (int bz = cbz - r; bz <= cbz + r; ++bz)
            for (int bx = cbx - r; bx <= cbx + r; ++bx)
                if (std::max(std::abs(bx - cbx), std::abs(bz - cbz)) == r)
                    frontages(w, bx, bz, fronts);
    std::stable_sort(fronts.begin(), fronts.end(), [&](const Frontage& a, const Frontage& b) {
        return glm::length(a.mid - s2) < glm::length(b.mid - s2);
    });
    size_t next = 0;
    for (const VendorDef& d : kDefs) {
        if (d.look == VendorLook::Counter || d.look == VendorLook::Cart)
            continue;
        for (; next < fronts.size(); ++next) {
            const Frontage& f = fronts[next];
            bool clear = true;
            for (const glm::vec2& t : taken)
                clear &= glm::length(f.mid - t) > 30.0f;
            if (!clear)
                continue;
            Vendor v;
            v.id = d.id;
            v.look = d.look;
            v.name = d.name;
            v.sign = d.sign;
            v.staffLook = d.staffLook;
            v.out = flat(f.out);
            const glm::vec2 side(-f.out.y, f.out.x);
            if (d.look == VendorLook::Storefront) {
                v.front = flat(f.mid);
                v.width = std::min(f.width - 2.0f, 7.0f);
            } else if (d.look == VendorLook::Doorway) {
                v.front = flat(f.mid + side * (f.width * 0.5f - 2.0f)); // by the corner, out of the way
                v.width = 2.2f;
            } else { // Person: leaning on the wall near the other corner
                v.front = flat(f.mid - side * (f.width * 0.5f - 1.5f));
                v.width = 1.0f;
            }
            taken.push_back(f.mid);
            m_vendors.push_back(v);
            ++next;
            break;
        }
    }

    // Every hospital's emergency room.
    const auto& stations = services::stations(w);
    for (size_t i = 0; i < stations.size(); ++i) {
        const Station& s = stations[i];
        if (s.kind != StationKind::Hospital)
            continue;
        Vendor v;
        v.id = VendorId::Hospital;
        v.look = VendorLook::Hospital;
        v.name = s.name + " - Emergency Room";
        v.out = {std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
        v.front = flat(s.door);
        v.station = int(i);
        m_vendors.push_back(v);
    }

    std::string list;
    for (const Vendor& v : m_vendors)
        if (v.look != VendorLook::Hospital && v.look != VendorLook::Counter) {
            char buf[160];
            std::snprintf(buf, sizeof buf, "%s%s at %.0f %.0f", list.empty() ? "" : ", ", v.name.c_str(),
                          double(v.front.x), double(v.front.z));
            list += buf;
        }
    redline::log::info("Body vendors: " + list);
}

int BodyShops::find(VendorId id) const
{
    for (size_t i = 0; i < m_vendors.size(); ++i)
        if (m_vendors[i].id == id)
            return int(i);
    return -1;
}

void BodyShops::shutdown(Simulation& sim)
{
    for (Vendor& v : m_vendors)
        if (v.staffHere) {
            sim.pedestrians().removeStaff(v.staffId);
            v.staffHere = false;
        }
}

// Finds the ground (and, for shopfronts, the wall) once collision has loaded there.
void BodyShops::place(Simulation& sim, Vendor& v)
{
    auto& physics = sim.physics();
    if (v.place >= 0) {
        // Inside a hand-built place: the counter spot.
        // (PlaceSystem's designs are known as soon as it exists: see update().)
        return;
    }
    const glm::vec3 out = v.out, side(-out.z, 0.0f, out.x);
    auto groundAt = [&](glm::vec3 p, float& y) {
        const float g = sim.world().groundHeight({p.x, p.z});
        // From just above the pavement (not 6 m up: that finds canopies and podium roofs).
        const redline::physics::RayHit hit = physics.castRay(p + glm::vec3(0.0f, g + 2.0f - p.y, 0.0f), p + glm::vec3(0.0f, g - 3.0f - p.y, 0.0f));
        if (!hit.hit)
            return false;
        y = hit.point.y;
        return true;
    };
    if (v.look == VendorLook::Storefront || v.look == VendorLook::Doorway || v.look == VendorLook::Person) {
        // The wall: look back at the building from the pavement.
        float y = 0.0f;
        const glm::vec3 probe = v.front + out * 3.0f;
        if (!groundAt(probe, y))
            return;
        // Something in the way (a lamp post, a column) is not the wall: try a few spots along the front.
        float best = 1e9f;
        for (float along : {0.0f, -1.2f, 1.2f, -2.4f, 2.4f}) {
            const glm::vec3 from = glm::vec3(probe.x, y + 1.4f, probe.z) + side * along;
            const redline::physics::RayHit wall = physics.castRay(from, from - out * 7.0f);
            if (!wall.hit)
                continue;
            const float behind = glm::dot(glm::vec3(wall.point.x, 0.0f, wall.point.z) - glm::vec3(v.front.x, 0.0f, v.front.z), out);
            if (behind > -4.0f && behind < 0.6f && std::abs(behind) < std::abs(best))
                best = behind;
        }
        if (best < 1e8f) {
            char buf[160];
            std::snprintf(buf, sizeof buf, "%s: wall %.1f m from the lot's edge", v.name.c_str(), double(best));
            redline::log::info(buf);
            v.front += out * best;
        }
        v.front.y = y;
    } else if (v.look == VendorLook::Cart) {
        float y = 0.0f;
        if (!groundAt(v.front, y))
            return;
        v.front.y = y;
    } else if (v.look == VendorLook::Hospital) {
        float y = 0.0f;
        if (!groundAt(v.front + out * 1.2f, y))
            return;
        v.front.y = y;
        v.counter = v.front + out * 1.2f;
        v.placed = true;
        return;
    }
    switch (v.look) {
    case VendorLook::Cart:
        v.staffFeet = v.front - out * 0.85f;
        v.staffYaw = yawFacing(out);
        v.counter = v.front + out * 1.0f;
        break;
    case VendorLook::Storefront:
        v.staffFeet = v.front + out * 0.45f + side * (v.width * 0.25f);
        v.staffYaw = yawFacing(out);
        v.counter = v.front + out * 1.5f + side * (v.width * 0.25f);
        break;
    case VendorLook::Doorway:
        v.staffFeet = v.front + out * 0.5f - side * 1.1f;
        v.staffYaw = yawFacing(out + side * 0.6f);
        v.counter = v.front + out * 1.3f - side * 0.3f;
        break;
    case VendorLook::Person:
        v.staffFeet = v.front + out * 0.45f;
        v.staffYaw = yawFacing(out - side * 0.5f);
        v.counter = v.front + out * 1.5f;
        break;
    default: break;
    }
    v.placed = true;
}

void BodyShops::say(const std::string& s)
{
    m_message = s;
    m_messageAge = 0.0f;
}

namespace {
bool isParlour(VendorId id) { return id == VendorId::InkClippers || id == VendorId::SkinDeep || id == VendorId::LuckyNeedle; }
bool isBarber(VendorId id) { return id == VendorId::InkClippers || id == VendorId::HairForceOne || id == VendorId::FadeRunner; }
bool barberPage(int page) { return page >= BodyShops::kPageCuts && page <= BodyShops::kPageColour; }
} // namespace

void BodyShops::barberMenu(const Simulation& sim, bool withInk)
{
    const Grooming& g = sim.body().grooming();
    auto page = [&](int p, const char* label) { m_menu.push_back({ItemId::Haircut, p, std::string(label) + "  >", 0, MenuAction::Page}); };
    if (m_page == 0) {
        page(kPageCuts, "Cuts: fades, crops and buzzes");
        page(kPageStyled, "Cuts: slicked, parted and long");
        page(kPageTextured, "Curls, waves, twists, braids and locs");
        page(kPageBeard, "Beard trim and shape");
        m_menu.push_back({ItemId::Shave, 0, itemInfo(ItemId::Shave).name, itemInfo(ItemId::Shave).price});
        page(kPageColour, "Hair colour");
        if (withInk) {
            m_menu.push_back({ItemId::Tattoo, kPageSpots, "Tattoos  >", 0, MenuAction::Page});
            m_menu.push_back({ItemId::Tattoo, kPageSets, "Tattoo flash sets  >", 0, MenuAction::Page});
            m_menu.push_back({ItemId::Piercing, kPagePierce, "Piercings  >", 0, MenuAction::Page});
            if (!g.tattoos.empty())
                m_menu.push_back({ItemId::TattooRemoval, kPageRemove, "Laser removal  >", 0, MenuAction::Page});
        }
        return;
    }
    m_menu.push_back({ItemId::Haircut, 0, "<  Back", 0, MenuAction::Page});
    char buf[160];
    if (m_page == kPageCuts || m_page == kPageStyled || m_page == kPageTextured) {
        const auto& t = hairStyleTable();
        for (size_t i = 0; i < t.size(); ++i) {
            const HairFamily f = t[i].family;
            const int p = f == HairFamily::Shaved || f == HairFamily::Crop ? kPageCuts
                          : f == HairFamily::SweptBack || f == HairFamily::SidePart || f == HairFamily::Long ? kPageStyled
                                                                                                             : kPageTextured;
            if (p != m_page)
                continue;
            std::array<float, kHairRegions> after = g.hair;
            const float need = cutTo(after, t[i]);
            if (int(i) == g.hairStyle && grownOut(g.hair, t[i]) < 0.15f)
                std::snprintf(buf, sizeof buf, "%s  (what you have)", t[i].name);
            else if (need > 0.3f)
                std::snprintf(buf, sizeof buf, "%s  (grow out %.0f cm more)", t[i].name, double(std::ceil(need)));
            else
                std::snprintf(buf, sizeof buf, "%s", t[i].name);
            m_menu.push_back({ItemId::Haircut, int(i), buf, t[i].price});
        }
    } else if (m_page == kPageBeard) {
        const auto& t = beardStyleTable();
        for (size_t i = 1; i < t.size(); ++i) {
            std::array<float, kBeardRegions> after = g.beard;
            const float need = trimTo(after, t[i]);
            if (need > 1.0f)
                std::snprintf(buf, sizeof buf, "%s  (about %.0f more days)", t[i].name, double(std::ceil(need / 2.5f)));
            else
                std::snprintf(buf, sizeof buf, "%s", t[i].name);
            m_menu.push_back({ItemId::BeardTrim, int(i), buf, t[i].price});
        }
        m_menu.push_back({ItemId::Shave, 0, itemInfo(ItemId::Shave).name, itemInfo(ItemId::Shave).price});
    } else if (m_page == kPageColour) {
        const auto& t = hairDyeTable();
        for (size_t i = 0; i < t.size(); ++i) {
            if (i == 0 && g.dye == 0)
                continue; // already his own colour
            std::snprintf(buf, sizeof buf, "%s%s", t[i].name, int(i) == g.dye ? "  (touch up the roots)" : "");
            m_menu.push_back({ItemId::HairDye, int(i), buf, t[i].price});
        }
    }
}

void BodyShops::parlourMenu(const Simulation& sim)
{
    const Grooming& g = sim.body().grooming();
    const auto& table = tattooTable();
    auto onSpot = [&](BodySpot spot) -> const Tattoo* {
        for (const Tattoo& t : g.tattoos)
            if (t.spot == spot)
                return &t;
        return nullptr;
    };
    auto nameOf = [&](int design) { return std::string(table[size_t(std::clamp(design, 0, int(table.size()) - 1))].name); };
    if (m_page == 0) {
        m_menu.push_back({ItemId::Tattoo, kPageSpots, "New tattoo: pick a spot  >", 0, MenuAction::Page});
        m_menu.push_back({ItemId::Tattoo, kPageSets, "Flash sets (several at once, 15% off)  >", 0, MenuAction::Page});
        m_menu.push_back({ItemId::Piercing, kPagePierce, "Piercings  >", 0, MenuAction::Page});
        if (!g.tattoos.empty())
            m_menu.push_back({ItemId::TattooRemoval, kPageRemove, "Laser removal  >", 0, MenuAction::Page});
        return;
    }
    if (m_page == kPagePierce) {
        m_menu.push_back({ItemId::Tattoo, 0, "<  Back", 0, MenuAction::Page});
        jewelryRows(sim, true);
        return;
    }
    m_menu.push_back({ItemId::Tattoo, m_page >= kPageSpot ? kPageSpots : 0, "<  Back", 0, MenuAction::Page});
    if (m_page == kPageSpots) {
        // Where it goes, most-asked-for first.
        static const BodySpot order[] = {BodySpot::RightArm, BodySpot::LeftArm, BodySpot::RightForearm, BodySpot::LeftForearm,
                                         BodySpot::Chest, BodySpot::Back, BodySpot::Stomach, BodySpot::Ribs, BodySpot::Neck,
                                         BodySpot::Throat, BodySpot::BehindEar, BodySpot::Face, BodySpot::RightHand,
                                         BodySpot::LeftHand, BodySpot::LeftKnuckles, BodySpot::RightKnuckles,
                                         BodySpot::LeftThigh, BodySpot::RightThigh, BodySpot::LeftLeg, BodySpot::RightLeg};
        for (BodySpot s : order) {
            std::string label = bodySpotName(s);
            label[0] = char(std::toupper(static_cast<unsigned char>(label[0])));
            if (const Tattoo* t = onSpot(s))
                label += " (has " + nameOf(t->design) + ")";
            m_menu.push_back({ItemId::Tattoo, kPageSpot + int(s), label + "  >", 0, MenuAction::Page});
        }
    } else if (m_page == kPageSets) {
        const auto& sets = flashSets();
        for (size_t i = 0; i < sets.size(); ++i) {
            std::string label = std::string(sets[i].name) + ":";
            for (size_t k = 0; k < sets[i].pieces.size(); ++k)
                label += (k ? ", " : " ") + std::string(sets[i].pieces[k].design);
            m_menu.push_back({ItemId::Tattoo, int(i), label, flashSetPrice(sets[i]), MenuAction::FlashSet});
        }
    } else if (m_page == kPageRemove) {
        for (const Tattoo& t : g.tattoos)
            m_menu.push_back({ItemId::TattooRemoval, int(t.spot), "Remove " + nameOf(t.design) + " (" + bodySpotName(t.spot) + ")",
                              itemInfo(ItemId::TattooRemoval).price});
    } else if (m_page >= kPageSpot && m_page < kPageSpot + int(BodySpot::Count)) {
        const BodySpot spot = BodySpot(m_page - kPageSpot);
        const InkSize size = InkSize(std::clamp(m_inkSize, 0, 2));
        const bool knuckles = spot == BodySpot::LeftKnuckles || spot == BodySpot::RightKnuckles;
        if (!knuckles) {
            m_menu.push_back({ItemId::Tattoo, 0, std::string("Size: ") + inkSizeName(size) + "  (E to change)", 0, MenuAction::InkSize});
            m_menu.push_back({ItemId::Tattoo, 0,
                              std::string("Angle: ") + (m_inkTilt == 0 ? "straight" : m_inkTilt < 0 ? "tilted left" : "tilted right") +
                                  "  (E to change)",
                              0, MenuAction::InkTilt});
        }
        for (size_t d = 0; d < table.size(); ++d) {
            if (!tattooFits(int(d), spot))
                continue;
            const InkSize sz = knuckles ? InkSize::Medium : size;
            std::string label = std::string(table[d].name) + "  [" + inkStyleName(table[d].style) + "]";
            m_menu.push_back({ItemId::Tattoo, tattooOption(int(d), spot, sz, knuckles ? 0 : m_inkTilt), label, tattooPrice(int(d), sz)});
        }
    }
}

void BodyShops::jewelryRows(const Simulation& sim, bool piercings)
{
    const Grooming& g = sim.body().grooming();
    const JewelMetal metal = JewelMetal(std::clamp(m_metal, 0, int(JewelMetal::Count) - 1));
    m_menu.push_back({piercings ? ItemId::Piercing : ItemId::Jewel, 0, std::string("Metal: ") + jewelMetalName(metal) + "  (E to change)", 0,
                      MenuAction::Metal});
    auto wearing = [&](JewelPiece p) -> const Jewel* {
        for (const Jewel& j : g.jewels)
            if (j.piece == p)
                return &j;
        return nullptr;
    };
    for (int i = 0; i < kJewelPieces; ++i) {
        const JewelPiece p = JewelPiece(i);
        const JewelDef& def = jewelDef(p);
        if (def.piercing != piercings)
            continue;
        const Jewel* on = wearing(p);
        if (on && on->metal == metal)
            continue; // already wearing just that
        bool owned = false;
        for (const Jewel& j : g.stowed)
            owned = owned || (j.piece == p && j.metal == metal);
        // A healed hole in the same place takes new jewelry without the needle (and costs less).
        bool hole = false;
        for (const Jewel& j : g.jewels)
            hole = hole || (jewelDef(j.piece).slot == def.slot && jewelDef(j.piece).piercing && !j.fresh());
        std::string label = jewelName(p, metal);
        label[0] = char(std::toupper(static_cast<unsigned char>(label[0])));
        int price = jewelPrice(p, metal);
        if (owned) {
            label = "Put back on your " + jewelName(p, metal);
            price = 0;
        } else if (piercings && hole) {
            label += "  (in your healed hole)";
            price = std::max(5, price / 2);
        }
        m_menu.push_back({piercings ? ItemId::Piercing : ItemId::Jewel, jewelOption(p, metal), label, price});
    }
    for (const Jewel& j : g.jewels)
        if (jewelDef(j.piece).piercing == piercings)
            m_menu.push_back({ItemId::TakeOff, jewelOption(j.piece, j.metal),
                              std::string(piercings ? "Take out the " : "Take off the ") + jewelName(j.piece, j.metal), 0});
}

bool BodyShops::act(const MenuEntry& e)
{
    switch (e.action) {
    case MenuAction::Page:
        m_page = e.option;
        m_selected = 0;
        return true;
    case MenuAction::InkSize:
        m_inkSize = (m_inkSize + 1) % 3;
        return true;
    case MenuAction::InkTilt:
        m_inkTilt = m_inkTilt == 0 ? -15 : m_inkTilt == -15 ? 15 : 0;
        return true;
    case MenuAction::Metal:
        m_metal = (m_metal + 1) % int(JewelMetal::Count);
        return true;
    default: return false;
    }
}

void BodyShops::buildMenu(const Simulation& sim, const Vendor& v)
{
    m_menu.clear();
    if (isBarber(v.id) && (m_page == 0 || barberPage(m_page))) {
        barberMenu(sim, v.id == VendorId::InkClippers);
        return;
    }
    if (isParlour(v.id) && (m_page != 0 || v.id != VendorId::InkClippers)) {
        parlourMenu(sim);
        return;
    }
    auto add = [&](ItemId id, int option = 0, std::string label = {}, int price = -1) {
        const ItemInfo& info = itemInfo(id);
        m_menu.push_back({id, option, label.empty() ? info.name : label, price < 0 ? info.price : price});
    };
    switch (v.id) {
    case VendorId::Portlys:
        for (ItemId id : {ItemId::ItalianBeef, ItemId::BeefCombo, ItemId::PolishSausage, ItemId::CheeseFries})
            add(id);
        break;
    case VendorId::SevenElevated:
        for (ItemId id : {ItemId::Hoagie, ItemId::Donut, ItemId::CandyBar, ItemId::ChipsBag, ItemId::Banana,
                          ItemId::Coffee, ItemId::EnergyDrink, ItemId::Beer, ItemId::Cigarettes, ItemId::NicotinePatch,
                          ItemId::ColdMedicine, ItemId::Bandage})
            add(id);
        break;
    case VendorId::ShadyDog:
        for (ItemId id : {ItemId::ShadyDog, ItemId::ChiliCheeseFries, ItemId::MysteryGyro, ItemId::Coffee})
            add(id);
        break;
    case VendorId::DryHeave:
        for (ItemId id : {ItemId::Beer, ItemId::Whiskey, ItemId::Malice, ItemId::CheeseFries, ItemId::Cigarettes,
                          ItemId::Jukebox})
            add(id);
        break;
    case VendorId::IronLung:
        for (ItemId id : {ItemId::Workout, ItemId::Shower, ItemId::ProteinShake, ItemId::Salad, ItemId::Banana})
            add(id);
        break;
    case VendorId::InkClippers:
    case VendorId::HairForceOne:
    case VendorId::FadeRunner: break; // barberMenu() above
    case VendorId::SkinDeep:
    case VendorId::LuckyNeedle: break; // parlourMenu() below
    case VendorId::JewelersThrow: jewelryRows(sim, false); break;
    case VendorId::SecondWind:
        for (ItemId id : {ItemId::Meeting, ItemId::Therapy, ItemId::NicotinePatch, ItemId::Rehab})
            add(id);
        break;
    case VendorId::CatCafe:
        for (ItemId id : {ItemId::CatCafe, ItemId::Coffee, ItemId::Donut})
            add(id);
        break;
    case VendorId::AlleyDoc:
        add(ItemId::AlleyPatchUp, 0, {}, sim.body().treatmentCost(false));
        add(ItemId::Painkillers, 0, "Oxynil, no prescription (10)", 40);
        add(ItemId::Vial9);
        break;
    case VendorId::Dealer:
        add(ItemId::Rush);
        add(ItemId::Haze);
        add(ItemId::Painkillers, 0, "Oxynil, off the books (10)", 55);
        break;
    case VendorId::Hospital:
        add(ItemId::HospitalCare, 0, {}, sim.body().treatmentCost(true));
        if (!sim.body().oldInjuries().empty())
            add(ItemId::Surgery);
        add(ItemId::Painkillers, 0, "Oxynil prescription (10)", 25);
        add(ItemId::ColdMedicine);
        break;
    default: break;
    }
}

void BodyShops::buy(Simulation& sim, PlaceSystem& places, const Vendor& v, const MenuEntry& e)
{
    if (act(e))
        return;
    Body& body = sim.body();
    const bool care = e.item == ItemId::HospitalCare || e.item == ItemId::AlleyPatchUp;
    if (care && body.injuries().empty() && body.sickness(SicknessKind::Cold) < 0.05f &&
        body.sickness(SicknessKind::FoodPoisoning) < 0.05f && body.sickness(SicknessKind::Infection) < 0.05f) {
        say(v.id == VendorId::Hospital ? "\"There's nothing wrong with you. Next!\"" : "\"You look fine to me. Beat it.\"");
        return;
    }
    if (e.item == ItemId::Workout && (body.core(Core::Stamina) < 15.0f || body.has(InjuryKind::BrokenLeg) || body.has(InjuryKind::BrokenArm))) {
        say(body.core(Core::Stamina) < 15.0f ? "You're too drained to work out. Eat something first."
                                             : "\"Not with that cast, champ.\" Heal up first.");
        return;
    }
    // Living city L7: a clerk with a grudge (he hurt someone close to them, or them) won't serve
    // him at all. A hospital always does.
    if (v.id != VendorId::Hospital && sim.refusesService(v.staffFeet)) {
        static const char* const kNo[] = {"\"I'm not serving you. Get out of my store.\"", "\"Not you. Not here. Out.\"",
                                          "\"Your money's no good here. Leave.\"", "\"After what you did? Get out before I call someone.\""};
        say(kNo[uint32_t(v.staffFeet.x * 7.0f + v.staffFeet.z * 3.0f) % 4u]);
        return;
    }
    // How he looks decides whether he gets served (looks/Appearance.h).
    const looks::Appearance look = sim.appearance();
    const bool noQuestions = v.id == VendorId::AlleyDoc || v.id == VendorId::Dealer || v.id == VendorId::Hospital;
    if (!noQuestions && look.bloody > 0.35f) {
        say(v.look == VendorLook::Cart || v.look == VendorLook::Person ? "\"Jesus, man. Is that blood? Keep walking.\""
                                                                      : "\"Whoa. Not like that you're not. Out. Now.\"");
        return;
    }
    if (e.price > 0 && !places.spend(e.price)) {
        char buf[96];
        std::snprintf(buf, sizeof buf, "Not enough cash: that's $%d.", e.price);
        say(buf);
        return;
    }
    const ItemInfo& info = itemInfo(e.item);
    std::string line;
    if (e.action == MenuAction::FlashSet) {
        // One sitting, every piece at once (each takes its spot, over whatever was there).
        const auto& sets = flashSets();
        const FlashSet& set = sets[size_t(std::clamp(e.option, 0, int(sets.size()) - 1))];
        for (const FlashSet::Piece& p : set.pieces)
            body.use(ItemId::Tattoo, tattooOption(findTattoo(p.design), p.spot, p.size));
        line = std::string("The ") + set.name + ", done in one long sitting. Keep it all clean and dry for a few days.";
        m_page = 0;
    } else if (info.kind == ItemKind::Pocket && e.price != info.price) {
        body.stock(e.item, info.pocketCount); // the same pills at another price
        line = std::string("Bought ") + e.label + ". (I: your pocket, U: use)";
    } else {
        line = body.use(e.item, e.option);
    }
    const bool refunded =
        line.rfind("Not enough", 0) == 0 || line.rfind("\"Not enough", 0) == 0 || line.rfind("Your hair's too short", 0) == 0 ||
        line.rfind("You're out of skin", 0) == 0 || line.rfind("\"Your bones look fine", 0) == 0 ||
        line.rfind("\"That won't sit right", 0) == 0 || line.rfind("No tattoo on", 0) == 0 ||
        line.rfind("\"That goes through skin", 0) == 0 || line.rfind("\"That's jewelry", 0) == 0 || line.rfind("You're not wearing", 0) == 0;
    if (refunded) {
        places.addCash(e.price); // it didn't happen: money back
    } else if (e.price > 0 && (v.look == VendorLook::Counter || v.look == VendorLook::Storefront)) {
        // Rung up on the till (audio A3); the convenience store scans it first.
        places.noteSound(PlaceSoundKind::Sale, (v.counter + v.staffFeet) * 0.5f + glm::vec3(0, 1.0f, 0), v.id == VendorId::SevenElevated);
    }
    if (!refunded && e.price > 0)
        sim.noteCustomer(v.staffFeet); // the clerk remembers a regular (memory/)
    if (v.id == VendorId::Hospital && e.item == ItemId::HospitalCare && sim.services().wanted().stars() > 0) {
        sim.reportPlayer(std::max(1, sim.services().wanted().stars()));
        line += " The nurse recognised you from the news. The police are on their way.";
    }
    if (!noQuestions && look.smell > 0.6f && e.item != ItemId::Shower)
        line += v.look == VendorLook::Person ? " They take a step back from you." : " The clerk breathes through their mouth until you're gone.";
    say(line);
    places.persist();
}

void BodyShops::teleport(Simulation& sim, int index)
{
    if (index < 0 || index >= int(m_vendors.size()))
        return;
    Vendor& v = m_vendors[size_t(index)];
    const glm::vec3 look = -v.out;
    if (!v.placed) {
        if (v.place >= 0)
            return; // not set up yet
        // Stand on the pavement first (that loads the collision there), then find the counter.
        const glm::vec3 at = v.front + v.out * 2.5f;
        sim.dropPlayerAt(at.x, at.z, std::atan2(look.x, look.z), sim.world().groundHeight({at.x, at.z}) + 2.5f);
        place(sim, v);
        if (!v.placed)
            return;
    }
    const glm::vec3 at = v.counter;
    const float castFrom = v.place >= 0 ? at.y + 1.5f : at.y + 2.0f;
    sim.dropPlayerAt(at.x, at.z, std::atan2(look.x, look.z), castFrom);
    redline::log::info("At " + v.name);
}

void BodyShops::update(Simulation& sim, PlaceSystem& places, const ShopInput& in, float dt)
{
    m_messageAge += dt;
    const glm::vec3 player = sim.player().feet();

    // The places' counters come from their designs.
    for (Vendor& v : m_vendors) {
        if (v.place < 0 || v.placed)
            continue;
        const auto& all = places.places();
        if (v.place >= int(all.size()) || all[size_t(v.place)].design.id == PlaceId::None)
            continue;
        const PlaceDesign& d = all[size_t(v.place)].design;
        for (const Spot& s : d.spots)
            if ((v.id == VendorId::Portlys && s.kind == SpotKind::FoodCounter) ||
                (v.id == VendorId::SevenElevated && s.kind == SpotKind::Register && s.index == 0)) {
                v.counter = v.front = s.position;
                v.out = {std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
                v.placed = true;
            }
    }

    // Find the ground, and bring the staff out while the player is near.
    for (Vendor& v : m_vendors) {
        const float d = glm::length(glm::vec2(v.front.x - player.x, v.front.z - player.z));
        if (!v.placed && d < 160.0f)
            place(sim, v);
        if (!v.placed || v.look == VendorLook::Counter || v.look == VendorLook::Hospital)
            continue;
        if (!v.staffHere && d < 90.0f && sim.pedestriansEnabled) {
            v.staffId = sim.pedestrians().spawnStaff(v.staffFeet, v.staffYaw, v.staffLook);
            v.staffHere = true;
        } else if (v.staffHere && (d > 140.0f || !sim.pedestriansEnabled)) {
            sim.pedestrians().removeStaff(v.staffId);
            v.staffHere = false;
        }
    }

    // At a counter?
    int open = -1;
    m_note.clear();
    const bool onFoot = !sim.playerCar() && sim.player().state() == Player::State::OnFoot;
    if (onFoot && !sim.wasted() && !sim.busted()) {
        float best = kCounterRadius;
        for (size_t i = 0; i < m_vendors.size(); ++i) {
            const Vendor& v = m_vendors[i];
            if (!v.placed)
                continue;
            const glm::vec3 d = v.counter - player;
            const float flatD = glm::length(glm::vec2(d.x, d.z));
            if (flatD < best && std::abs(d.y) < 1.6f) {
                best = flatD;
                open = int(i);
            }
        }
    }
    if (open >= 0) {
        const Vendor& v = m_vendors[size_t(open)];
        // A gun pointed at the cashier is a hold-up, not shopping (PlaceSystem handles it).
        if (sim.combat().aiming() && v.look != VendorLook::Hospital)
            open = -1;
        else if (v.place >= 0) {
            const PlaceState& p = places.places()[size_t(v.place)];
            if (p.robbedAt >= 0.0f && sim.time() - p.robbedAt < 600.0f)
                m_note = "Closed. Still shaking after the robbery.";
            else if (!p.staffHere)
                m_note = "Nobody's behind the counter.";
        } else if (v.look != VendorLook::Hospital && !v.staffHere && sim.pedestriansEnabled) {
            m_note = "Nobody's here right now.";
        }
    }
    if (open != m_open) {
        m_open = open;
        m_selected = 0;
        m_page = 0;
    }
    if (m_open < 0) {
        m_menu.clear();
        return;
    }
    const Vendor& v = m_vendors[size_t(m_open)];
    buildMenu(sim, v);
    if (m_menu.empty())
        return;
    m_selected = (m_selected + in.browse + int(m_menu.size())) % int(m_menu.size());
    if (in.interact && m_note.empty())
        buy(sim, places, v, m_menu[size_t(m_selected)]);
}

} // namespace sandbox::body
