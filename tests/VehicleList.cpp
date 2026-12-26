// Writes every vehicle in the game as JSON, for the wiki's vehicle catalogue (tools/wiki/build_wiki.py).
// The list is the vehicle showroom's (showroom/VehicleShowroom.h layoutShowroom()): every vehicle the
// game has, row by row by class, so the wiki shows what the game itself has and can't fall behind it; then
// what the showroom doesn't hold: every aircraft (aircraft/Aircraft.h aircraftCatalogue()), a row per kind,
// and the machines Teo can work (the building sites' excavator).
// The Linux CI job runs it on main after the build and hands the file to the Wiki workflow.
//
//   RedlineVehicleList vehicles.json
//
// Only names and facts: no slugs, file names or paths (the wiki is public).
#include "CarModels.h"
#include "aircraft/Aircraft.h"
#include "aircraft/FlightModel.h"
#include "bikes/Bikes.h"
#include "showroom/VehicleShowroom.h"
#include "water/Boats.h"

#include <cstdio>
#include <string>

using namespace sandbox;

namespace {
std::string quoted(const std::string& s)
{
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\')
            o += '\\', o += c;
        else if (static_cast<unsigned char>(c) < 0x20)
            o += ' ';
        else
            o += c;
    }
    return o + "\"";
}

const char* bikeKind(bikes::BikeKind k)
{
    switch (k) {
    case bikes::BikeKind::Bicycle: return "bicycle";
    case bikes::BikeKind::EBike: return "e-bike";
    case bikes::BikeKind::Scooter: return "e-scooter";
    case bikes::BikeKind::Moped: return "moped";
    case bikes::BikeKind::Motorbike: return "motorbike";
    case bikes::BikeKind::DirtBike: return "dirt bike";
    }
    return "";
}
} // namespace

int main(int argc, char** argv)
{
    addTimeCarToCatalogue(); // as the game does (hidden: it stays off the list, but the model ids match)
    const showroom::ShowroomLayout lay = showroom::layoutShowroom();
    const std::vector<CarDesign>& cars = carCatalogue();
    const auto& bikeCat = bikes::bikeCatalogue();
    const auto& boatCat = water::boatCatalogue();
    std::FILE* f = argc > 1 ? std::fopen(argv[1], "w") : stdout;
    if (!f) {
        std::fprintf(stderr, "can't write %s\n", argv[1]);
        return 1;
    }
    std::fprintf(f, "{\"rows\": [\n");
    size_t total = 0;
    for (size_t r = 0; r < lay.rows.size(); ++r) {
        const showroom::ShowroomRow& row = lay.rows[r];
        // A class too long for one row of the hall is split ("Sedans (2)"): one class on the wiki.
        std::string name = row.name;
        const size_t cut = name.find(" (");
        if (cut != std::string::npos && name.back() == ')')
            name = name.substr(0, cut);
        std::fprintf(f, "%s {\"class\": %s, \"vehicles\": [\n", r ? ",\n" : "", quoted(name).c_str());
        size_t first = 0;
        for (size_t q = 0; q < r; ++q)
            first += lay.rows[q].count;
        for (size_t i = 0; i < row.count; ++i) {
            const showroom::ShowroomSlot& s = lay.slots[first + i];
            std::string o = "{\"name\": " + quoted(s.name) + ", \"detail\": " + quoted(s.detail);
            char buf[256];
            if (s.boat) {
                const water::BoatDesign& d = boatCat[size_t(s.model)];
                const auto& b = lay.boatSizes[size_t(s.model)];
                std::snprintf(buf, sizeof buf, ", \"kind\": \"boat\", \"length\": %.2f, \"width\": %.2f, \"mass\": %.0f, \"power_kw\": %.0f, \"top_kmh\": %.0f",
                              b.length, b.width, d.mass, d.power / 1000.0f, d.topSpeed * 3.6f);
                o += ", \"make\": " + quoted(d.maker) + buf;
            } else if (s.bike) {
                const bikes::BikeDesign& d = bikeCat[size_t(s.model)];
                std::snprintf(buf, sizeof buf, ", \"kind\": %s, \"length\": %.2f, \"mass\": %.0f", quoted(bikeKind(d.kind)).c_str(),
                              d.wheelbase + d.frontRadius + d.rearRadius, d.mass);
                o += ", \"make\": " + quoted(d.maker) + buf;
                if (d.topSpeed > 0.0f) {
                    std::snprintf(buf, sizeof buf, ", \"top_kmh\": %.0f", d.topSpeed * 3.6f);
                    o += buf;
                }
            } else {
                const CarDesign& d = cars[size_t(s.model)];
                std::snprintf(buf, sizeof buf, ", \"kind\": \"car\", \"length\": %.2f, \"width\": %.2f, \"height\": %.2f, \"mass\": %.0f, \"cylinders\": %d, \"year\": %d",
                              d.length, d.width, d.roofHeight, d.physics.mass, d.cylinders, d.year ? d.year : d.madeFrom);
                // slug: the model's id, matched to the vehicle repository's packs by the wiki builder (never shown).
                o += ", \"make\": " + quoted(d.make) + ", \"model\": " + quoted(d.model) + ", \"slug\": " + quoted(d.slug) + buf;
                std::string flags;
                auto flag = [&](bool on, const char* what) {
                    if (on)
                        flags += std::string(flags.empty() ? "" : ", ") + quoted(what);
                };
                flag(d.convertible, "folding roof");
                flag(d.scissorDoors, "scissor doors");
                flag(d.gullwing, "gullwing doors");
                flag(d.nitrous, "nitrous");
                flag(d.openCockpit, "open cockpit");
                flag(d.astride, "ridden astride");
                flag(d.aerialLadder, "aerial ladder");
                flag(d.transitBus, "runs a bus route");
                flag(d.oneOff, "one of a kind");
                flag(d.piecePack || d.heavyPack, "every piece modelled");
                flag(d.fifthWheelZ != 0.0f && d.vehicleClass == VehicleClass::SemiTractor, "pulls trailers");
                flag(d.pourKind != 0, "tips its load");
                o += ", \"features\": [" + flags + "]";
            }
            o += "}";
            std::fprintf(f, "%s  %s", i ? ",\n" : "", o.c_str());
            ++total;
        }
        std::fprintf(f, "\n ]}");
    }
    // Aircraft: a row per kind, in the catalogue's order.
    {
        const auto& air = aircraft::aircraftCatalogue();
        const std::pair<aircraft::AircraftKind, const char*> kinds[] = {
            {aircraft::AircraftKind::Airliner, "Airliners"},     {aircraft::AircraftKind::Jet, "Jets"},
            {aircraft::AircraftKind::LightPlane, "Light planes"}, {aircraft::AircraftKind::Warbird, "Warbirds"},
            {aircraft::AircraftKind::Helicopter, "Helicopters"}, {aircraft::AircraftKind::Airship, "Airships"},
        };
        for (const auto& [kind, rowName] : kinds) {
            std::string items;
            for (const aircraft::AircraftDesign& d : air) {
                if (d.kind != kind)
                    continue;
                char buf[256];
                std::snprintf(buf, sizeof buf, ", \"kind\": \"aircraft\", \"span\": %.1f, \"mass\": %.0f, \"year\": %d",
                              d.flight ? d.flight->span : 0.0f, d.flight ? d.flight->mass : 0.0f, d.year);
                items += std::string(items.empty() ? "" : ",\n") + "  {\"name\": " + quoted(d.name) + ", \"detail\": " +
                         quoted(rowName) + ", \"make\": " + quoted(d.maker) + ", \"model\": " + quoted(d.model) +
                         ", \"slug\": " + quoted(d.slug) + buf + "}";
                ++total;
            }
            if (!items.empty())
                std::fprintf(f, ",\n {\"class\": %s, \"vehicles\": [\n%s\n ]}", quoted(rowName).c_str(), items.c_str());
        }
    }
    // Machines Teo can climb into and work, which aren't vehicles of the showroom (ExcavatorRide.cpp).
    std::fprintf(f, ",\n {\"class\": \"Machines\", \"vehicles\": [\n  {\"name\": \"Cattypillar 320\", \"detail\": "
                    "\"Tracked excavator on the building sites: climb into the cab and work the boom, stick and bucket\", "
                    "\"kind\": \"machine\", \"make\": \"Cattypillar\", \"model\": \"320\", \"slug\": \"excavator\"}\n ]}");
    ++total;
    // The secret ones (the time car): never shown, named only so the wiki doesn't call them "coming next".
    std::string hidden, hiddenSlugs;
    for (const CarDesign& d : cars)
        if (d.hidden) {
            hidden += std::string(hidden.empty() ? "" : ", ") + quoted(d.make + " " + d.model);
            hiddenSlugs += std::string(hiddenSlugs.empty() ? "" : ", ") + quoted(d.slug);
        }
    std::fprintf(f, "\n], \"hidden\": [%s], \"hidden_slugs\": [%s], \"total\": %zu}\n", hidden.c_str(), hiddenSlugs.c_str(),
                 total);
    if (f != stdout)
        std::fclose(f);
    std::fprintf(stderr, "%zu vehicles in %zu rows\n", total, lay.rows.size());
    return total ? 0 : 1;
}
