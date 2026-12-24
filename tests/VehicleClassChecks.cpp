// Every vehicle in the catalogue has a class (CarDesign::vehicleClass): the dev menu's VEHICLES tab lists them by it,
// so a new vehicle without one would be missing from the menu. Also checks the class agrees with what the entry
// says it is (a supercar flagged exotic is on Supercars, a trailer on Trailers...), which catches an entry copied
// from another one that kept the other's class. Prints every vehicle by class.
#include "../game/src/CarModels.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace sandbox;

int main()
{
    addTimeCarToCatalogue(); // as the game does: the period cars and the time car on the end
    const std::vector<CarDesign>& cat = carCatalogue();
    int failures = 0;
    auto fail = [&](size_t i, const CarDesign& d, const char* why) {
        std::printf("FAIL %zu %s %s (%s): %s\n", i, d.make.c_str(), d.model.c_str(), d.slug.c_str(), why);
        ++failures;
    };
    for (int c = 1; c < int(VehicleClass::Count); ++c)
        if (std::string(vehicleClassName(VehicleClass(c))).empty()) {
            std::printf("FAIL class %d has no name in vehicleClassName\n", c);
            ++failures;
        }
    for (size_t i = 0; i < cat.size(); ++i) {
        const CarDesign& d = cat[i];
        if (d.slug == "reserved")
            continue; // a hidden placeholder holding a number for a block that hasn't landed (never spawned)
        const VehicleClass c = d.vehicleClass;
        if (c == VehicleClass::None || c >= VehicleClass::Count) {
            fail(i, d, "no vehicleClass: set d.vehicleClass on the entry (CarModels.h VehicleClass)");
            continue;
        }
        if (d.oneOff && c != VehicleClass::Collection)
            fail(i, d, "one of The Collection's one-offs, but not on The Collection");
        if (d.exotic && c != VehicleClass::Supercar)
            fail(i, d, "flagged exotic (a supercar), but not on Supercars");
        if (trailerLivery(d.livery) != (c == VehicleClass::Trailer))
            fail(i, d, "a trailer must be on Trailers, and only trailers");
        if (d.livery == Livery::SemiTractor && c != VehicleClass::SemiTractor)
            fail(i, d, "a semi tractor, but not on Semi trucks");
        if (armyLivery(d.livery) && c != VehicleClass::Military)
            fail(i, d, "in National Guard colours, but not on Military");
        const bool emergency = d.livery == Livery::Police || d.livery == Livery::Ambulance || d.livery == Livery::FireEngine ||
                               d.duty == Livery::Police || d.duty == Livery::Ambulance;
        if (emergency && c != VehicleClass::Emergency)
            fail(i, d, "police, ambulance or fire, but not on Emergency");
        if (cityLivery(d.livery) && c != VehicleClass::CityService && c != VehicleClass::Work && c != VehicleClass::Transit)
            fail(i, d, "one of the city's trucks, but not on City & service, Construction & work or Taxis & buses");
    }
    // The lists, as the dev menu shows them.
    size_t shown = 0;
    for (int c = 1; c < int(VehicleClass::Count); ++c) {
        std::string line;
        int n = 0;
        for (size_t i = 0; i < cat.size(); ++i)
            if (cat[i].vehicleClass == VehicleClass(c) && cat[i].slug != "reserved") {
                line += (n ? ", " : "") + cat[i].make + " " + cat[i].model + (cat[i].hidden ? " (hidden)" : "");
                ++n;
            }
        if (n) {
            std::printf("%s (%d): %s\n", vehicleClassName(VehicleClass(c)), n, line.c_str());
            shown += size_t(n);
        }
    }
    std::printf("%zu vehicles in %zu catalogue entries\n", shown, cat.size());
    if (failures) {
        std::printf("VehicleClassChecks: %d FAILED\n", failures);
        return 1;
    }
    std::printf("VehicleClassChecks: all passed\n");
    return 0;
}
