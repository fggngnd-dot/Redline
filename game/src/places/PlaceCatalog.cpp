#include "places/PlaceCatalog.h"

namespace sandbox {

namespace {

// Rob tiers and prices follow the map draft (redline/mile-city): apartment
// 1 car, house 2, mansion 6.
const PlaceInfo kPlaces[kPlaceCount] = {
    {PlaceId::PortlysBeef, "Portly's Italian Beef", "rivermark", PlaceKind::Business, {606, 498},
     13.0f, 22.0f, 15.0f, 30.0f, 1, 0, 0},
    {PlaceId::SevenElevated, "7-Elevated #3", "rivermark", PlaceKind::Business, {590, 470},
     14.0f, 26.0f, 16.0f, 30.0f, 1, 0, 0},
    {PlaceId::ChasedBankHQ, "Union Lake Bank HQ", "ring", PlaceKind::Business, {700, 612},
     22.0f, 42.0f, 24.0f, 44.0f, 3, 0, 0},
    {PlaceId::MillAveTwoFlat, "Mill Ave Two-Flat, 2nd floor", "kowal", PlaceKind::Home, {300, 104},
     12.0f, 19.0f, 25.0f, 36.0f, 0, 68000, 1},
    {PlaceId::LorranceBungalow, "Lorrance Ave Bungalow", "kowal", PlaceKind::Home, {276, 120},
     13.5f, 21.0f, 27.0f, 38.0f, 0, 245000, 2},
    {PlaceId::PoliceHQ, "Shy Town P.D. 1st District", "ring", PlaceKind::Business, {669.5f, 718.4f},
     22.0f, 40.0f, 22.0f, 40.0f, 0, 0, 0},
    {PlaceId::PackersTavern, "Packers Tavern", "stockyards", PlaceKind::Business, {330.1f, 1018.8f},
     11.0f, 20.0f, 20.0f, 32.0f, 1, 0, 0},
    {PlaceId::KessickYard, "Kessick Yard Beer Garden", "stockyards", PlaceKind::Business, {352.0f, 1004.0f},
     16.0f, 26.0f, 22.0f, 34.0f, 1, 0, 0},
    {PlaceId::SweetSpot, "Sweet Spot Batting Cages", "gold", PlaceKind::Business, {885.0f, 560.0f},
     24.0f, 34.0f, 26.0f, 40.0f, 1, 0, 0},
    {PlaceId::BogeyBay, "Bogey Bay Mini Golf", "gold", PlaceKind::Business, {870.0f, 520.0f},
     22.5f, 44.0f, 31.5f, 52.0f, 1, 0, 0},
    {PlaceId::CheckPoint, "Check Point Chess Pavilion", "jackson", PlaceKind::Business, {760.0f, 1150.0f},
     16.0f, 40.0f, 16.0f, 40.0f, 0, 0, 0},
    {PlaceId::LeadFoot, "Lead Foot Raceway", "stockyards", PlaceKind::Business, {300.0f, 1060.0f},
     53.5f, 58.0f, 54.5f, 58.0f, 1, 0, 0},
    {PlaceId::Grindhouse, "Grindhouse Skate Plaza", "wicker", PlaceKind::Business, {490.0f, 450.0f},
     38.0f, 56.0f, 32.0f, 46.0f, 0, 0, 0},
};

} // namespace

const PlaceInfo* placeCatalog() { return kPlaces; }

const PlaceInfo& placeInfo(PlaceId id) { return kPlaces[int(id)]; }

} // namespace sandbox
