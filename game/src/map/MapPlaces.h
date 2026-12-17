#pragma once
// What the map shows as icons: every place on the Shy Town map draft (rob
// targets with their tier, stores, food, gas, garages, homes, activities,
// landmarks, car storage, impounds, parking, dives and water sports), plus
// what the game itself has built: the enterable places (places/), police
// stations, hospitals and firehouses (services/), and the wild country's
// spots (the outdoors store, trails, cabins, the mine...).
//
// The draft's list is generated into MapPlaceData.cpp by
// tools/make_map_places.py, so the game's map matches the draft artifact.

#include "../World.h"

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
}

namespace sandbox::map {

// The draft's categories (in its order), then the game's own.
enum class PlaceCategory : uint8_t {
    Rob, Shop, Food, Gas, Garage, Home, Activity, Landmark, CarStorage, Impound, Parking, Dive, Water,
    Services, // police, hospitals, fire
    Wild,     // the wild country: outdoors store, trails, hunting spots, oddities
    Count
};
constexpr int kCategoryCount = int(PlaceCategory::Count);

struct CategoryInfo {
    const char* name;  // for the legend
    float r, g, b;     // icon colour (sRGB)
};
const CategoryInfo& categoryInfo(PlaceCategory c);

// The little picture inside an icon.
enum class Glyph : uint8_t {
    Dollar, Bag, Fork, Pump, Wrench, House, Flag, Diamond, GarageDoor, Lock, LetterP, Wave, Sail,
    Shield, Cross, Flame, Crosshair, Peak, Cabin, Pin, Star, Question, Paw, Bank,
};

const char* tierName(int tier); // "Stick-up", "Crew job", "Big score", "Heist"

// One place on the draft (map units: see ShyTown.h).
struct DraftPlace {
    PlaceCategory category;
    const char* type;
    const char* name;
    const char* note;
    int robTier;
    glm::vec2 map;
    int carSlots;
    int district; // index into draftDistricts()
};
struct DraftDistrict {
    const char* id;
    const char* name;
    bool rural;
    bool water;
};
const std::vector<DraftPlace>& draftPlaces();
const std::vector<DraftDistrict>& draftDistricts();

// A place as the map shows it.
struct MapPlace {
    PlaceCategory category = PlaceCategory::Landmark;
    Glyph glyph = Glyph::Pin;
    std::string name, type, note, area; // area: district or county
    int robTier = 0;
    int carSlots = 0;
    int price = 0;            // homes for sale
    glm::vec2 position{0.0f}; // world metres (x, z)
    int gamePlace = -1;       // a hand-built place (PlaceId), or -1
    bool enterable = false;   // walk right in (a hand-built place, a station...)
    int priority = 0;         // which icon wins where they crowd
};

// Every place on the map, for this world. `owned` marks the hand-built
// homes the player owns (looked up again as it changes: see MapPlaces::refresh).
class MapPlaces {
public:
    explicit MapPlaces(const World& world);
    const std::vector<MapPlace>& all() const { return m_places; }
    // Owned homes show as yours (green, "Owned").
    void refresh(const PlaceSystem* places);
    bool owned(const MapPlace& p) const;
    int count(PlaceCategory c) const { return m_counts[size_t(c)]; }

private:
    std::vector<MapPlace> m_places;
    std::vector<bool> m_owned; // by PlaceId
    int m_counts[kCategoryCount] = {};
};

} // namespace sandbox::map
