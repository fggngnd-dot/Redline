#include "map/MapPlaces.h"

#include "../places/PlaceSystem.h"
#include "../services/Stations.h"
#include "../wild/WildCountry.h"

#include <algorithm>
#include <glm/glm.hpp>
#include <cstring>

namespace sandbox::map {

namespace {

// Colours picked to stay apart from each other and from the map's own
// greys, greens and blues (and to match the draft artifact's legend).
const CategoryInfo kCategories[kCategoryCount] = {
    {"Robbery targets", 0.94f, 0.27f, 0.27f},
    {"Stores", 0.96f, 0.77f, 0.26f},
    {"Food & nightlife", 1.00f, 0.60f, 0.29f},
    {"Gas stations", 0.21f, 0.82f, 0.86f},
    {"Garages & cars", 0.70f, 0.55f, 1.00f},
    {"Homes & property", 1.00f, 0.50f, 0.77f},
    {"Sports & activities", 0.49f, 0.88f, 0.51f},
    {"Landmarks", 0.85f, 0.87f, 0.89f},
    {"Car storage", 0.25f, 0.72f, 1.00f},
    {"Impounds", 1.00f, 0.69f, 0.13f},
    {"Public parking", 0.55f, 0.60f, 0.65f},
    {"Underwater & wrecks", 0.24f, 0.88f, 0.78f},
    {"Water sports", 0.44f, 0.55f, 1.00f},
    {"Police, hospitals, fire", 0.36f, 0.56f, 1.00f},
    {"Wild country & hunting", 0.62f, 0.78f, 0.35f},
};

bool has(const char* type, const char* word) { return std::strstr(type, word) != nullptr; }

Glyph glyphFor(PlaceCategory c, const char* type)
{
    switch (c) {
    case PlaceCategory::Rob:
        if (has(type, "Bank") || has(type, "Federal") || has(type, "Credit") || has(type, "bank"))
            return Glyph::Bank;
        if (has(type, "Jewel") || has(type, "Watch") || has(type, "Gold"))
            return Glyph::Diamond;
        return Glyph::Dollar;
    case PlaceCategory::Shop: return Glyph::Bag;
    case PlaceCategory::Food: return Glyph::Fork;
    case PlaceCategory::Gas: return Glyph::Pump;
    case PlaceCategory::Garage: return Glyph::Wrench;
    case PlaceCategory::Home: return has(type, "Cabin") ? Glyph::Cabin : Glyph::House;
    case PlaceCategory::Activity:
        if (has(type, "Hunting")) return Glyph::Crosshair;
        if (has(type, "Stadium") || has(type, "Ballpark") || has(type, "Arena") || has(type, "Speedway"))
            return Glyph::Star;
        return Glyph::Flag;
    case PlaceCategory::Landmark:
        if (has(type, "Peak") || has(type, "Lookout") || has(type, "Mountain")) return Glyph::Peak;
        if (has(type, "Town")) return Glyph::Pin;
        return Glyph::Diamond;
    case PlaceCategory::CarStorage: return Glyph::GarageDoor;
    case PlaceCategory::Impound: return Glyph::Lock;
    case PlaceCategory::Parking: return Glyph::LetterP;
    case PlaceCategory::Dive: return Glyph::Wave;
    case PlaceCategory::Water: return Glyph::Sail;
    default: return Glyph::Pin;
    }
}

// Which icon wins where they crowd together on a zoomed-out map.
int priorityFor(const MapPlace& p)
{
    switch (p.category) {
    case PlaceCategory::Rob: return 40 + p.robTier * 10;
    case PlaceCategory::Home: return p.gamePlace >= 0 ? 75 : 30;
    case PlaceCategory::Activity: return 45;
    case PlaceCategory::Landmark: return p.type == "Town" ? 85 : 35;
    case PlaceCategory::Services: return 38;
    case PlaceCategory::Wild: return p.type == "Outdoors store" ? 70 : 32;
    case PlaceCategory::CarStorage: return 34;
    case PlaceCategory::Gas: return 33;
    case PlaceCategory::Shop:
    case PlaceCategory::Food: return 25;
    case PlaceCategory::Parking: return 10;
    default: return 20;
    }
}

} // namespace

const CategoryInfo& categoryInfo(PlaceCategory c) { return kCategories[std::clamp(int(c), 0, kCategoryCount - 1)]; }

const char* tierName(int tier)
{
    static const char* names[] = {"", "Stick-up", "Crew job", "Big score", "Heist"};
    return names[std::clamp(tier, 0, 4)];
}

MapPlaces::MapPlaces(const World& world) : m_owned(size_t(kPlaceCount), false)
{
    const auto& districts = draftDistricts();
    const glm::vec2 origin = world.origin();

    // The hand-built places stand where the world found them a plot; they
    // replace the draft's entry of the same name (if it has one).
    std::vector<bool> built(size_t(kPlaceCount), false);
    std::vector<MapPlace> game;
    for (int i = 0; i < kPlaceCount; ++i) {
        const PlaceInfo& info = placeInfo(PlaceId(i));
        const PlaceSite& site = world.placeSite(PlaceId(i));
        if (!site.valid())
            continue;
        MapPlace p;
        p.name = info.name;
        p.gamePlace = i;
        p.enterable = true;
        p.position = {(site.x0 + site.x1) * 0.5f, (site.z0 + site.z1) * 0.5f};
        p.robTier = info.robTier;
        p.price = info.price;
        p.carSlots = info.carSlots;
        if (const District* d = world.districtAt(p.position))
            p.area = d->name;
        if (info.kind == PlaceKind::Home) {
            p.category = PlaceCategory::Home;
            p.type = info.carSlots >= 2 ? "House" : "Apartment";
            p.note = "For sale. Walk in to look around.";
        } else {
            p.category = info.robTier > 0 ? PlaceCategory::Rob : PlaceCategory::Shop;
            p.type = info.robTier >= 3 ? "Bank" : "Business";
        }
        game.push_back(p);
    }

    // The draft's places, stations and the wild country's sights are Kaskaw's (Shy Town's map and
    // its lore): the states across the water show their own towns until theirs are built (S4+).
    const bool home = world.kaskaw();
    for (const DraftPlace& d : home ? draftPlaces() : std::vector<DraftPlace>{}) {
        // The game has its own stations (with the real doors): skip the draft's.
        if (d.category == PlaceCategory::Landmark && (!std::strcmp(d.type, "Police") || !std::strcmp(d.type, "Hospital")))
            continue;
        MapPlace p;
        p.category = d.category;
        p.type = d.type;
        p.name = d.name;
        p.note = d.note;
        p.robTier = d.robTier;
        p.carSlots = d.carSlots;
        p.position = world.fromDraft(d.map);
        if (d.district >= 0 && d.district < int(districts.size()))
            p.area = districts[size_t(d.district)].name;
        for (MapPlace& g : game)
            if (g.name == p.name) {
                // Keep the draft's words, the game's spot.
                g.type = p.type;
                if (!p.note.empty())
                    g.note = p.note + (g.category == PlaceCategory::Home ? " For sale." : "");
                if (g.area.empty())
                    g.area = p.area;
                built[size_t(g.gamePlace)] = true;
                p.name.clear();
            }
        if (p.name.empty())
            continue;
        m_places.push_back(std::move(p));
    }
    for (MapPlace& g : game) {
        if (g.note.empty())
            g.note = g.robTier >= 3 ? "Tellers, the vault, a guard. Enterable." : "Enterable.";
        m_places.push_back(std::move(g));
    }

    // Police, hospitals and firehouses.
    for (const Station& s : home ? services::stations(world) : std::vector<Station>{}) {
        MapPlace p;
        p.category = PlaceCategory::Services;
        p.name = s.name;
        p.position = s.door;
        p.type = s.kind == StationKind::Police ? "Police station" : s.kind == StationKind::Hospital ? "Hospital"
               : s.kind == StationKind::Army ? "National Guard" : "Firehouse";
        p.glyph = s.kind == StationKind::Police || s.kind == StationKind::Army ? Glyph::Shield : s.kind == StationKind::Hospital ? Glyph::Cross : Glyph::Flame;
        p.note = s.kind == StationKind::Police ? "Units roll out of here when you're wanted."
               : s.kind == StationKind::Hospital ? "Patients come here. So do you, if you're wasted."
               : s.kind == StationKind::Army ? "Troop trucks and armoured cars roll out of here at six stars."
                                               : "Engines and ambulances.";
        if (const District* d = world.districtAt(p.position))
            p.area = d->name;
        else if (const Settlement* t = world.settlementAt(p.position))
            p.area = t->name;
        m_places.push_back(std::move(p));
    }

    // The wild country.
    for (const wild::Poi& w : home ? wild::wildCountry(world).pois() : std::vector<wild::Poi>{}) {
        MapPlace p;
        p.category = PlaceCategory::Wild;
        p.name = w.name;
        p.position = w.position;
        switch (w.kind) {
        case wild::PoiKind::OutdoorStore:
            p.type = "Outdoors store";
            p.glyph = Glyph::Crosshair;
            p.note = "Guns, bows, hunting licences. Sells pelts and meat.";
            p.enterable = true;
            break;
        case wild::PoiKind::Trailhead: p.type = "Trailhead"; p.glyph = Glyph::Peak; p.note = "A trail up to the mountain lakes."; break;
        case wild::PoiKind::HuntingStand: p.type = "Hunting stand"; p.glyph = Glyph::Crosshair; p.note = "A ladder stand at the wood's edge."; break;
        case wild::PoiKind::Cabin: p.type = "Cabin"; p.glyph = Glyph::Cabin; p.note = "An old hunting cabin by the lake."; break;
        case wild::PoiKind::Mine: p.type = "Abandoned mine"; p.glyph = Glyph::Question; p.note = "Closed for decades."; break;
        case wild::PoiKind::PlaneCrash: p.type = "Plane crash"; p.glyph = Glyph::Question; p.note = "It never made it over the ridge."; break;
        case wild::PoiKind::Bigfoot: p.type = "Strange tracks"; p.glyph = Glyph::Question; p.note = "Very big footprints."; break;
        case wild::PoiKind::BearDen: p.type = "Legendary animal"; p.glyph = Glyph::Paw; p.note = "Old Ironjaw sleeps here."; break;
        case wild::PoiKind::ElkMeadow: p.type = "Legendary animal"; p.glyph = Glyph::Paw; p.note = "The Kessick Ghost grazes here."; break;
        }
        const int county = world.countyAt(p.position);
        if (county >= 0 && county < int(world.counties().size()))
            p.area = world.counties()[size_t(county)].name;
        m_places.push_back(std::move(p));
    }

    for (MapPlace& p : m_places) {
        if (p.glyph == Glyph::Pin && p.category != PlaceCategory::Services && p.category != PlaceCategory::Wild)
            p.glyph = glyphFor(p.category, p.type.c_str());
        if (p.gamePlace >= 0 && p.category == PlaceCategory::Home)
            p.glyph = Glyph::House;
        p.priority = priorityFor(p);
        ++m_counts[size_t(p.category)];
    }
}

void MapPlaces::refresh(const PlaceSystem* places)
{
    if (!places)
        return;
    const auto& states = places->places();
    for (size_t i = 0; i < states.size() && i < m_owned.size(); ++i)
        m_owned[i] = states[i].owned;
}

bool MapPlaces::owned(const MapPlace& p) const
{
    return p.gamePlace >= 0 && size_t(p.gamePlace) < m_owned.size() && m_owned[size_t(p.gamePlace)];
}

} // namespace sandbox::map
