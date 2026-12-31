#include <cstdio>
#include "buildings/Collection.h"

#include "CarModels.h"
#include "Cars.h"
#include "ShyTown.h"
#include "Simulation.h"
#include "IndustrialYards.h"
#include "GroundMeshes.h"
#include "Signs.h"
#include "WorldMeshes.h"
#include "buildings/Catalog.h"
#include "buildings/MarinaPity.h"
#include "buildings/MarinaGarage.h"
#include "story/StoryState.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>
#include <string>
#include <memory>
#include <mutex>
#include <set>
#include <unordered_map>
#include <redline/MeshBuilder.h>
#include <glm/glm.hpp>

namespace sandbox::buildings {

namespace {

// Placeholder models (the roster the cars thread has on main today); the one-offs
// themselves get modelled under their own slugs in the cars overhaul (V5).
constexpr const char* kCoupe = "porch-912-carrion";
constexpr const char* kMuscle = "dodgy-chargeback";
constexpr const char* kSaloon = "bmv-5-serious";
constexpr const char* kElectric = "tezla-model-ex";
constexpr const char* kTruck = "fraud-f-1500";
constexpr const char* kSuv = "fraud-exploiter";
constexpr const char* kSedan = "toyoyo-calmly";
constexpr const char* kCompact = "hondont-civic-duty";

glm::vec3 rgb(uint32_t c) { return glm::vec3(float((c >> 16) & 255), float((c >> 8) & 255), float(c & 255)) / 255.0f; }

// Two to a turn, low in the east cob (turns 2-26, the skybridge's turn left clear), on opposite sides of the core.
std::vector<OneOff> makeCollection()
{
    struct Row {
        const char *id, *plaque, *name, *maker;
        int year;
        const char *story, *slug;
        uint32_t paint;
        bool metallic;
        float mx, my;
    };
    // clang-format off
    const Row rows[] = {
        {"widowmaker", "THE WIDOWMAKER  1961", "The Widowmaker", "Holloway Coachworks", 1961,
         "Built for a Gilt Coast heiress who rolled it twice in one summer. The factory refused to build another.",
         kCoupe, 0x14161A, true, 612.0f, 402.0f},
        {"lakefront-special", "LAKEFRONT SPECIAL  1957", "Lakefront Special", "Kessick Motor Works", 1957,
         "The only car Kessick ever built by hand: a show car that drove Lake Shore Thrive at the opening of the bridge.",
         kSaloon, 0x8FC4C9, false, 742.0f, 520.0f},
        {"night-mayor", "THE NIGHT MAYOR  1968", "The Night Mayor", "Halden Special Vehicles", 1968,
         "Armoured for a mayor who never lost an election and never explained the trunk. Bulletproof to the hubcaps.",
         kMuscle, 0x1B1B1D, false, 560.0f, 655.0f},
        {"stockyard-bull", "STOCKYARD BULL  1972", "Stockyard Bull", "Garland Truck Division", 1972,
         "A packing-house pickup with a V8 from a fire engine. It pulled a loaded reefer trailer out of the river in '79.",
         kTruck, 0x7A1F14, false, 430.0f, 880.0f},
        {"blew-island", "BLEW ISLAND RUNNER  1931", "Blew Island Runner", "Packwood", 1931,
         "A bootlegger's sedan with a false floor for forty cases. The tommy-gun holes are original and stay unfilled.",
         kSedan, 0x1F2A44, false, 520.0f, 1010.0f},
        {"northern-ghost", "NORTHERN GHOST  1988", "Northern Ghost", "Voltaic Prototype Shop", 1988,
         "An electric car thirty years early: it ran on a trunk of forklift batteries and went 41 miles. Silent as snow.",
         kElectric, 0xE8ECEF, true, 300.0f, 300.0f},
        {"hustle-street", "HUSTLE STREET HUSTLER  1976", "Hustle Street Hustler", "Halden", 1976,
         "Won the last legal drag night on Hustle Street before the city paved over the strip. Still on its race tyres.",
         kMuscle, 0xF2A900, false, 470.0f, 560.0f},
        {"ward-boss", "THE WARD BOSS  1955", "The Ward Boss", "Calloway", 1955,
         "Thirty years of a 14th Ward alderman's Sundays. Every pothole on his route got filled; the car never needed to know.",
         kSaloon, 0x2F3B2A, true, 650.0f, 760.0f},
        {"marcade-flyer", "MARCADE FLYER  1964", "Marcade Flyer", "Holloway Coachworks", 1964,
         "Holloway's answer to the Widowmaker: lighter, lower and only slightly less lethal. One of two; the other is in the lake.",
         kCoupe, 0xB0262D, false, 820.0f, 620.0f},
        {"snowbird", "THE SNOWBIRD  1979", "The Snowbird", "Garland", 1979,
         "Ran plough duty on Lake Shore Thrive through the blizzard of '79 with a blade bolted to the bumper. Kept as is.",
         kSuv, 0xD8D3C4, false, 700.0f, 300.0f},
        {"pullmine-parlor", "PULLMINE PARLOR  1926", "Pullmine Parlor", "Pullmine Car Co.", 1926,
         "A railroad builder's touring car, panelled inside like one of his sleeping cars. The clock in the dash still runs.",
         kSaloon, 0x3B1E1A, false, 600.0f, 1180.0f},
        {"corner-kid", "CORNER KID  1993", "Corner Kid", "Sorano", 1993,
         "A neighbourhood build with every part donated by a different garage. The kid who built it now owns six of them.",
         kCompact, 0x5B2A86, true, 455.0f, 470.0f},
        {"gilt-coast", "GILT COAST CABRIOLET  1959", "Gilt Coast Cabriolet", "Calloway", 1959,
         "Parked outside the Ambassadeur every night for a decade. Nobody ever saw who drove it home.",
         kSaloon, 0xC9A14A, true, 690.0f, 410.0f},
        {"fireball", "THE FIREBALL  1970", "The Fireball", "Halden Special Vehicles", 1970,
         "Built to run the Midweigh oval, banned after one season for being 'unsporting'. The rule book still says so.",
         kMuscle, 0xE04E1A, false, 360.0f, 1100.0f},
        {"pemberton-bespoke", "PEMBERTON BESPOKE  2019", "Pemberton Bespoke", "Pemberton Motor Company", 2019,
         "Sterling Pemberton's vanity car, gold-leafed by hand. He has never driven it more than one block.",
         kCoupe, 0xD4AF37, true, 590.0f, 600.0f},
        {"south-shoar", "SOUTH SHOAR SLEEPER  1984", "South Shoar Sleeper", "Hoshida", 1984,
         "Looks like your uncle's sedan; runs eleven-second quarters. Its owner raced it to work and back for twenty years.",
         kSedan, 0x6E6E68, false, 860.0f, 980.0f},
        {"orifice-courier", "OLD POST COURIER  1948", "Old Post Courier", "Garland", 1948,
         "Carried the city's registered mail from the Old Post Orifice. Its strongbox was never opened, and is still locked.",
         kTruck, 0x24452F, false, 520.0f, 720.0f},
        {"lincoln-ghost", "LINKIN' PARK GHOST  1966", "Linkin' Park Ghost", "Lincolnshire", 1966,
         "Found in a coach house off the park with the keys in it and a 1966 parking ticket on the screen. Both kept.",
         kSaloon, 0x101820, true, 640.0f, 250.0f},
        {"tangle-taxi", "TANGLE TAXI  1974", "Tangle Taxi", "Checkered Motors", 1974,
         "A cab that worked the Tangle for 1.2 million miles. The meter reads $1,847,312.40 and cannot be reset.",
         kSedan, 0xF4C430, false, 570.0f, 690.0f},
        {"magnificent", "THE MAGNIFICENT  1953", "The Magnificent", "Packwood", 1953,
         "A department store's parade car, built for one Thanksgiving and kept in the basement for seventy years.",
         kSaloon, 0x8B1E2D, true, 660.0f, 470.0f},
        {"riverboat", "RIVERBOAT  1962", "Riverboat", "Kessick Motor Works", 1962,
         "An amphibious car that crossed the Kessick on its first test and sank on its second. Recovered, dried, never tried again.",
         kSuv, 0x2C6E8F, false, 790.0f, 560.0f},
        {"ironside", "IRONSIDE  1981", "Ironside", "Garland Special Vehicle Ops", 1981,
         "A police interceptor that chased the same getaway driver for three years. She retired; it didn't.",
         kMuscle, 0x0F0F10, false, 400.0f, 640.0f},
        {"millennial", "THE MILLENNIAL  2000", "The Millennial", "Voltaic", 2000,
         "Unveiled at midnight on New Year's 2000 in Millennial Park, a year before the park opened. Never sold.",
         kElectric, 0xA8B4C0, true, 720.0f, 640.0f},
        {"last-run", "LAST RUN  1999", "Last Run", "Sorano", 1999,
         "The final car off the line before the Calamity plant closed. Every worker signed the underside of the hood.",
         kCompact, 0xB7B9BD, true, 900.0f, 1250.0f},
        // The second 24 (12-22): each make's family, one car an era (tools/cars/oneoffs/specs_f.py).
        {"garland-wrecker", "WRECKER  1946", "Wrecker", "Garland", 1946,
         "Towed half the cars on Lake Shore Thrive out of the snow in '67. The hand winch still takes two men to crank.",
         kTruck, 0x1A3324, false, 300.0f, 500.0f},
        {"garland-ambulance", "AMBULANCE  1959", "Ambulance", "Garland", 1959,
         "St. Anselm's first ambulance with a bed you could stand beside. Three babies were born in the back on the way.",
         kSuv, 0xE6E6E0, false, 325.0f, 850.0f},
        {"garland-stepvan", "STEP VAN  1985", "Step Van", "Garland", 1985,
         "Wrap Battle's first truck. It parked outside the Board of Trade every lunch for thirty years and never missed a day.",
         kTruck, 0xF2EDDB, false, 550.0f, 275.0f},
        {"calloway-formal", "SOVEREIGN EIGHT  1938", "Sovereign Eight", "Calloway", 1938,
         "A banker's car with no window behind him. It drove him to work on the day the bank failed, and home again.",
         kSaloon, 0x0A0A0D, false, 425.0f, 1175.0f},
        {"calloway-yacht", "REGATTA  1971", "Regatta", "Calloway", 1971,
         "Two metres of bonnet and a padded roof: the car a union boss bought the week the strike ended.",
         kSaloon, 0x5C0D14, true, 600.0f, 875.0f},
        {"calloway-limo", "SOVEREIGN STRETCH  1989", "Sovereign Stretch", "Calloway", 1989,
         "Ran prom nights, weddings and one funeral a week for twenty years. The bar is stocked; nobody knows by whom.",
         kSaloon, 0xE6E6E0, false, 775.0f, 975.0f},
        {"halden-lakeshore-58", "LAKESHORE  1958", "Lakeshore", "Halden", 1958,
         "Bought new by a drive-in projectionist who washed it every Sunday. Nine hundred Sundays.",
         kMuscle, 0x141A24, true, 850.0f, 900.0f},
        {"halden-brawler-87", "BRAWLER SX  1987", "Brawler SX", "Halden", 1987,
         "The car every kid on the South Shoar had on a poster. This one won the Midweigh street-stock final in '88.",
         kMuscle, 0x0D0D0F, false, 800.0f, 775.0f},
        {"halden-brawler-09", "BRAWLER 440  2009", "Brawler 440", "Halden", 2009,
         "The comeback car. Number one off the line, ordered in the stripes from the '87 poster.",
         kMuscle, 0xCC4C0A, false, 450.0f, 275.0f},
        {"kessick-woodie", "SHORELINE  1949", "Shoreline", "Kessick Motor Works", 1949,
         "A lake-house car: real ash rails, sand still in the seat seams. It carried a lifeguard crew for six summers.",
         kSaloon, 0x1F4C4C, false, 825.0f, 450.0f},
        {"kessick-wayfarer", "WAYFARER  1973", "Wayfarer", "Kessick Motor Works", 1973,
         "A pickup with a house on its back. Its owner drove it to every state and kept a map of each on the ceiling.",
         kTruck, 0x1A7373, false, 475.0f, 1075.0f},
        {"kessick-voyager", "VOYAGER  1978", "Voyager", "Kessick Motor Works", 1978,
         "A band's tour bus for eleven years. The ceiling still has the set lists taped to it.",
         kSuv, 0xEDEBE0, false, 900.0f, 1050.0f},
        {"holloway-1250", "TWELVE-FIFTY  1952", "Twelve-Fifty", "Holloway Coachworks", 1952,
         "Holloway's first road car: twelve built, one survivor. It won its class at the lakefront road races twice.",
         kCoupe, 0x144229, false, 325.0f, 575.0f},
        {"holloway-spectre", "SPECTRE V12  1977", "Spectre V12", "Holloway Coachworks", 1977,
         "A wedge drawn on a napkin and built in nine months. The napkin is framed in the glovebox.",
         kCoupe, 0x9EADB2, true, 725.0f, 725.0f},
        {"holloway-1250r", "TWELVE-FIFTY R  1997", "Twelve-Fifty R", "Holloway Coachworks", 1997,
         "The track car built for the Twelve-Fifty's birthday. Road-legal in one state, briefly.",
         kCoupe, 0x144229, false, 750.0f, 875.0f},
        {"sorano-komachi", "KOMACHI  1977", "Komachi", "Sorano", 1977,
         "The first Sorano sold in Shy Town. The dealer kept it in the window until the day he retired.",
         kCompact, 0xCC801F, false, 375.0f, 375.0f},
        {"sorano-tenbin", "TENBIN  1990", "Tenbin", "Sorano", 1990,
         "A kei truck that worked a flower stall in the Tangle. It still smells of lilies.",
         kCompact, 0xEBEBE6, false, 775.0f, 225.0f},
        {"sorano-kaze", "KAZE RS  2008", "Kaze RS", "Sorano", 2008,
         "Built to go sideways at the Navel Pier car park on Sunday nights, until the city put in speed bumps.",
         kCompact, 0xEDEDEB, false, 675.0f, 975.0f},
        {"voltaic-spark", "SPARK  1957", "Spark", "Voltaic", 1957,
         "Voltaic's first car, two years after the company began. It runs a full day on what a toaster uses.",
         kElectric, 0xB2D6DB, false, 525.0f, 1150.0f},
        {"voltaic-current", "CURRENT  1994", "Current", "Voltaic", 1994,
         "A family van that ran on electricity before anybody asked it to. Forty were leased; this one came back.",
         kElectric, 0xB8BDC2, true, 300.0f, 1225.0f},
        {"voltaic-arc", "ARC  2024", "Arc", "Voltaic", 2024,
         "A launch car that was never sold: it lit the stage at the motor show and went straight into storage.",
         kElectric, 0x1A3352, true, 625.0f, 1100.0f},
        {"packwood-carlisle", "CARLISLE  1940", "Carlisle", "Packwood", 1940,
         "The last Packwood with running boards. A judge rode on them to his own swearing-in.",
         kSaloon, 0x9E947A, false, 700.0f, 1125.0f},
        {"packwood-clermont", "CLERMONT  1962", "Clermont", "Packwood", 1962,
         "A town car for a mayor's wife, with a divider she never once closed.",
         kSaloon, 0xB2B8BD, true, 875.0f, 1125.0f},
        {"packwood-ashgrove", "ASHGROVE  1972", "Ashgrove", "Packwood", 1972,
         "Forty years with the same funeral home on the West Side. It never once went over thirty.",
         kSaloon, 0x999EA3, false, 725.0f, 1050.0f},
    };
    // clang-format on
    std::vector<OneOff> out;
    int k = 0;
    for (const Row& r : rows) {
        OneOff o{r.id, r.plaque, r.name, r.maker, r.year, r.story, r.slug, rgb(r.paint), r.metallic, {r.mx, r.my},
                 2 + k / 2 + (2 + k / 2 >= kBridgeTurn ? 1 : 0), (k % 2) ? 12 : 4}; // the skybridge's turn is skipped
        out.push_back(o);
        ++k;
    }
    // Each car's spot (vvslov 12-26: one fixed spawn each), picked from its story; where the story's place isn't
    // a modelled building, a sign at the spot says what it is. Map points move to where the story says it is.
    using S = OneOff::Spot;
    struct Place {
        const char* id;
        S spot;
        float mx, my;
        const char* clue;
        bool covered;
    };
    // clang-format off
    const Place places[] = {
        {"widowmaker",          S::Garage,   840, 430, "COACH HOUSE", true},              // a Gold Shore mansion's coach house
        {"lakefront-special",   S::Kerb,     742, 520, "RESERVED: KESSICK MOTOR WORKS", false},
        {"night-mayor",         S::Garage,   615, 650, "CITY HALL - OFFICIAL CARS ONLY", false},
        {"stockyard-bull",      S::Yard,     330, 930, "UNION PACKING CO.", true},
        {"blew-island",         S::Garage,   345, 1010, "DELIVERIES AT REAR", false},     // by Packers Tavern, a speakeasy once
        {"northern-ghost",      S::Yard,     300, 870, "FORKLIFT SALES & SERVICE", true},
        {"hustle-street",       S::Kerb,     470, 560, "TYRES NEW & USED", false},
        {"ward-boss",           S::Kerb,     650, 760, "14TH WARD ALDERMAN", false},
        {"marcade-flyer",       S::Garage,   820, 620, "MONTHLY PARKING ONLY", false},
        {"snowbird",            S::Garage,   700, 300, "STREETS & SANITATION", false},
        {"pullmine-parlor",     S::Garage,   600, 1180, "COACH HOUSE", true},
        {"corner-kid",          S::Garage,   455, 470, "KESLER PARK AUTO REPAIR", false},
        {"gilt-coast",          S::Kerb,     690, 410, "HOTEL AMBASSADEUR VALET", false},
        {"fireball",            S::Yard,     305, 1050, "SPEED SHOP - RACE PARTS", true}, // by Lead Foot Raceway
        {"pemberton-bespoke",   S::Garage,   590, 600, "PEMBERTON - PRIVATE", false},
        {"south-shoar",         S::Kerb,     860, 980, nullptr, false},                   // outside a bungalow, in plain sight
        {"orifice-courier",     S::Garage,   520, 720, "OLD POST ORIFICE DOCK", false},
        {"lincoln-ghost",       S::Garage,   640, 250, "COACH HOUSE", true},              // off Lakeview Field's park
        {"tangle-taxi",         S::Yard,     570, 690, "TANGLE CAB CO.", true},
        {"magnificent",         S::Garage,   660, 470, "STORE DELIVERIES", false},
        {"riverboat",           S::Kerb,     790, 560, "BOAT LAUNCH - NO PARKING", false},
        {"ironside",            S::Landmark, 669.5f, 718.4f, nullptr, false},             // outside the 1st District station
        {"millennial",          S::Landmark, 777, 601, nullptr, false},                   // Millennial Park, by the Mirror
        {"last-run",            S::Yard,     750, 1300, "CALAMITY MOTORS", true},
        {"garland-wrecker",     S::Yard,     280, 960, "GARLAND TOWING 24 HR", false},
        {"garland-ambulance",   S::Garage,   325, 850, "ST. ANSELM'S AMBULANCE", false},
        {"garland-stepvan",     S::Kerb,     700, 645, "BOARD OF TRADE", false},
        {"calloway-formal",     S::Landmark, 700, 612, nullptr, false},                   // outside Union Lake Bank
        {"calloway-yacht",      S::Garage,   600, 875, "UNION HALL LOCAL 14", false},
        {"calloway-limo",       S::Kerb,     775, 975, "LIMOUSINE - RESERVED", false},
        {"halden-lakeshore-58", S::Kerb,     850, 900, nullptr, true},                    // under its own Sunday cover
        {"halden-brawler-87",   S::Landmark, 785, 769, nullptr, false},                   // outside Lakefront Stadium
        {"halden-brawler-09",   S::Kerb,     450, 275, "HALDEN NEW CARS", false},
        {"kessick-woodie",      S::Kerb,     880, 450, "BEACH PARKING", false},
        {"kessick-wayfarer",    S::Kerb,     475, 1075, nullptr, false},
        {"kessick-voyager",     S::Kerb,     900, 1050, "TOUR BUS PARKING", false},
        {"holloway-1250",       S::Garage,   325, 575, "HOLLOWAY COACHWORKS", false},
        {"holloway-spectre",    S::Garage,   725, 725, "PRIVATE GARAGE", true},
        {"holloway-1250r",      S::Yard,     850, 1300, "HOLLOWAY COACHWORKS", true},
        {"sorano-komachi",      S::Kerb,     375, 375, "SORANO SALES & SERVICE", false},
        {"sorano-tenbin",       S::Kerb,     775, 225, "FRESH FLOWERS", false},
        {"sorano-kaze",         S::Landmark, 857, 585, nullptr, false},                   // the Navel Pier car park
        {"voltaic-spark",       S::Kerb,     525, 1150, "VOLTAIC MOTORS", false},
        {"voltaic-current",     S::Yard,     600, 1250, "VOLTAIC LEASING DEPOT", true},
        {"voltaic-arc",         S::Garage,   625, 1100, "MOTOR SHOW STORAGE", true},
        {"packwood-carlisle",   S::Kerb,     650, 700, "JUDGES' PARKING ONLY", false},
        {"packwood-clermont",   S::Garage,   875, 1125, "PRIVATE GARAGE", false},
        {"packwood-ashgrove",   S::Garage,   725, 1050, "FUNERAL HOME", false},
    };
    // clang-format on
    for (OneOff& o : out)
        for (const Place& p : places)
            if (std::string(p.id) == o.id) {
                o.spot = p.spot;
                o.hideout = {p.mx, p.my};
                o.clue = p.clue;
                o.covered = p.covered || p.spot == S::Yard;
            }
    return out;
}

float flatLen(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

const Car* findCar(const Simulation& sim, uint32_t id)
{
    if (!id)
        return nullptr;
    for (const auto& c : sim.cars().cars())
        if (c->id == id)
            return c.get();
    return nullptr;
}

} // namespace

const std::vector<OneOff>& collection()
{
    static const std::vector<OneOff> list = makeCollection();
    return list;
}

std::string slugOf(const std::string& make, const std::string& model)
{
    const std::string s = make + " " + model;
    std::string out;
    bool dash = false;
    for (char ch : s) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u)) {
            if (dash && !out.empty())
                out += '-';
            dash = false;
            out += char(std::tolower(u));
        } else if (ch == ' ' || ch == '-') {
            dash = true;
        }
    }
    return out;
}

std::string slugOf(const CarDesign& design) { return design.slug.empty() ? slugOf(design.make, design.model) : design.slug; }

int catalogueIndex(const std::string& slug)
{
    const auto& cat = carCatalogue();
    for (size_t i = 0; i < cat.size(); ++i)
        if (slugOf(cat[i]) == slug && !cat[i].hidden)
            return int(i);
    return -1;
}

int collectionModel(const OneOff& car)
{
    const int own = catalogueIndex(slugOf(car.maker, car.name));
    return own >= 0 ? own : catalogueIndex(car.slug);
}

glm::vec3 collectionBay(const World& world, const OneOff& car, float* yaw)
{
    // Too long for a petal bay: its own bay down in the big-vehicle garage (MarinaGarage.h).
    const int g = marinaPlacement(world) ? marinaGarageReserved(world, car.id) : -1;
    if (g >= 0) {
        const GarageBay& b = marinaGarageBays(world)[size_t(g)];
        if (yaw)
            *yaw = b.yaw;
        return b.at;
    }
    return cobBay(world, 1, car.turn, car.bay, yaw);
}

glm::vec3 collectionPlaque(const World& world, const OneOff& car, glm::vec3* facing)
{
    float yaw = 0.0f;
    const glm::vec3 bay = collectionBay(world, car, &yaw);
    const glm::vec3 out(std::sin(yaw), 0.0f, std::cos(yaw)); // nose out, away from the core
    const glm::vec3 side(out.z, 0.0f, -out.x);
    if (facing)
        *facing = -out; // toward the lane
    // At the lane end of the bay, beside where the tail sits: a panel on a post at eye-ish height.
    return bay - out * 3.05f + side * 1.55f + glm::vec3(0.0f, 1.05f, 0.0f);
}

namespace {

// ---- Finding each car's spot -------------------------------------------------
//
// Worked out once per world, every car in turn (collection() order), so no two
// share a street, a yard or a building: each takes the nearest free spot of its
// kind to its map point.

constexpr float kWalk = 4.5f;      // the sidewalk: a block's lots stand this far in from its kerb
constexpr float kApart = 40.0f;    // no two cars nearer than this
constexpr float kDoorW = 3.8f, kDoorH = 3.1f; // a collection garage's roll-up door (fits the Collection's widest, 2.05 m)

glm::vec2 outward(int side)
{
    switch (side) {
    case 0: return {0.0f, -1.0f};
    case 1: return {0.0f, 1.0f};
    case 2: return {-1.0f, 0.0f};
    default: return {1.0f, 0.0f};
    }
}
// Parked along a kerb on this side of a block, the kerb on the car's right (right-hand traffic, as Cars.cpp's kerb slots).
float kerbYaw(int side)
{
    const glm::vec2 n = outward(side);
    return std::atan2(-n.y, n.x);
}
RoadKind roadBeside(const World& w, int bx, int bz, int side)
{
    switch (side) {
    case 0: return w.roadX(bx, bz);
    case 1: return w.roadX(bx, bz + 1);
    case 2: return w.roadZ(bx, bz);
    default: return w.roadZ(bx + 1, bz);
    }
}
bool elBeside(const World& w, int bx, int bz, int side)
{
    switch (side) {
    case 0: return w.elX(bx, bz);
    case 1: return w.elX(bx, bz + 1);
    case 2: return w.elZ(bx, bz);
    default: return w.elZ(bx + 1, bz);
    }
}
// A block's kerb as WorldMeshes' sidewalkProps walks it: lamps at 9 + 22n metres along it, street trees at 20 + 22n.
struct Edge {
    glm::vec2 start, dir;
    float length;
    float t(glm::vec2 p) const { return glm::dot(p - start, dir); }
    glm::vec2 at(float t) const { return start + dir * t; }
};
Edge edgeOf(const BlockPlan& b, int side)
{
    switch (side) {
    case 0: return {{b.x0, b.z0}, {1.0f, 0.0f}, b.x1 - b.x0};
    case 1: return {{b.x1, b.z1}, {-1.0f, 0.0f}, b.x1 - b.x0};
    case 2: return {{b.x0, b.z1}, {0.0f, -1.0f}, b.z1 - b.z0};
    default: return {{b.x1, b.z0}, {0.0f, 1.0f}, b.z1 - b.z0};
    }
}
bool lotOnEdge(const BlockPlan& b, const Lot& lot, int side)
{
    const float e = kWalk + 0.5f; // (WorldMeshes' streetSides)
    switch (side) {
    case 0: return lot.z0 < b.z0 + e;
    case 1: return lot.z1 > b.z1 - e;
    case 2: return lot.x0 < b.x0 + e;
    default: return lot.x1 > b.x1 - e;
    }
}
// The lot's wall on that side (its door plane): a point on it level with `along`, and how deep the lot goes.
glm::vec2 lotWall(const Lot& lot, int side, glm::vec2 along)
{
    switch (side) {
    case 0: return {along.x, lot.z0};
    case 1: return {along.x, lot.z1};
    case 2: return {lot.x0, along.y};
    default: return {lot.x1, along.y};
    }
}
float lotDepth(const Lot& lot, int side) { return side < 2 ? lot.z1 - lot.z0 : lot.x1 - lot.x0; }

struct Taken {
    std::vector<glm::vec2> at;
    std::set<uint64_t> lots;
    bool clear(glm::vec2 p) const
    {
        for (const glm::vec2& q : at)
            if (glm::length(p - q) < kApart)
                return false;
        return true;
    }
};

const CarDesign* designOf(const OneOff& car)
{
    const int m = collectionModel(car);
    return m >= 0 ? &carCatalogue()[size_t(m)] : nullptr;
}

// Squares of blocks round the map point, nearest first; `visit` returns true to stop.
template <class F> void rings(const World& w, glm::vec2 p, int reach, F visit)
{
    const int bx0 = w.blockX(p.x), bz0 = w.blockZ(p.y);
    for (int r = 0; r <= reach; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx)
                if (std::max(std::abs(dx), std::abs(dz)) == r && visit(bx0 + dx, bz0 + dz, r))
                    return;
}

// A kerb: the nearest free stretch of a street beside a city block to `p` (for a landmark, to its ground).
bool findKerb(const World& w, glm::vec2 p, const glm::vec2* rectMin, const glm::vec2* rectMax, float length, const Taken& taken, CollectionSpot& out)
{
    float best = 1e9f;
    int bestRing = -1;
    const float kerb = 1.25f; // car centre off the kerb (Cars.cpp)
    rings(w, p, 8, [&](int bx, int bz, int r) {
        if (bestRing >= 0 && r > bestRing + 1)
            return true;
        const bool urban = w.isUrban(bx, bz);
        if (!urban && !rectMin)
            return false;
        const BlockPlan b = w.planBlock(bx, bz);
        if (!urban && b.kind != BlockKind::Landmark && b.kind != BlockKind::Park)
            return false;
        for (int side = 0; side < 4; ++side) {
            if (roadBeside(w, bx, bz, side) != RoadKind::Street || elBeside(w, bx, bz, side))
                continue;
            const Edge e = edgeOf(b, side);
            for (float f : {0.5f, 0.62f, 0.38f, 0.72f, 0.28f}) {
                const float t = e.length * f;
                if (t < length * 0.5f + 9.0f || t > e.length - length * 0.5f - 9.0f)
                    continue; // clear of the corners' crossings
                const glm::vec2 c = e.at(t) + outward(side) * kerb;
                if (!taken.clear(c))
                    continue;
                float d = glm::length(c - p);
                if (rectMin) // to the landmark's ground
                    d = glm::length(c - glm::clamp(c, *rectMin, *rectMax));
                if (d < best) {
                    best = d;
                    bestRing = r;
                    out.found = true;
                    out.at = {c.x, w.groundHeight(c), c.y};
                    out.yaw = kerbYaw(side);
                    out.bx = bx;
                    out.bz = bz;
                    out.side = side;
                    // The clue: on a post at the kerb's edge beside the car, as a parking sign stands, facing the street.
                    const glm::vec2 s = e.at(t + length * 0.5f + 1.1f) - outward(side) * 0.45f; // (just past its nose)
                    out.sign = {s.x, w.settings().kerbHeight + 2.05f, s.y};
                    out.signFacing = glm::vec3(outward(side).x, 0.0f, outward(side).y);
                }
            }
        }
        return false;
    });
    return out.found;
}

// A yard: the gateway bay of the nearest free fenced yard in an industrial block that opens onto a street.
bool findYard(const World& w, glm::vec2 p, const Taken& taken, CollectionSpot& out)
{
    rings(w, p, 48, [&](int bx, int bz, int) {
        if (!w.isUrban(bx, bz))
            return false;
        const BlockPlan b = w.planBlock(bx, bz);
        if (b.style != DistrictKind::Industrial)
            return false;
        for (const Lot& lot : b.lots) {
            glm::vec2 c;
            float yaw = 0.0f;
            int side = 0;
            if (taken.lots.count(lot.seed) || !isYardLot(b, lot) || !yardGateBay(lot, c, yaw, side) || !lotOnEdge(b, lot, side) ||
                !taken.clear(c) || roadBeside(w, bx, bz, side) != RoadKind::Street)
                continue;
            out.found = true;
            out.at = {c.x, w.groundHeight(c) + 0.1f, c.y};
            out.yaw = yaw;
            out.bx = bx;
            out.bz = bz;
            out.lot = lot.seed;
            out.side = side;
            // The clue: on its own post outside the gate, on the sidewalk, facing the street.
            const glm::vec2 n = outward(side);
            const glm::vec2 along(-n.y, n.x);
            const glm::vec2 s = lotWall(lot, side, c) + n * 0.6f + along * 3.4f;
            out.sign = {s.x, w.settings().kerbHeight + 1.95f, s.y};
            out.signFacing = glm::vec3(n.x, 0.0f, n.y);
            return true;
        }
        return false;
    });
    return out.found;
}

// A garage: the nearest free city building with a wall on a street, deep enough for the car, whose ground
// floor can take an open roll-up door (not a shop, a glass tower, a real interior, a house or a place). The door
// goes between the sidewalk's lamps and trees, so the car drives straight out to the street.
bool findGarage(const World& w, glm::vec2 p, float length, const Taken& taken, CollectionSpot& out)
{
    float best = 1e9f;
    int bestRing = -1;
    rings(w, p, 10, [&](int bx, int bz, int r) {
        if (bestRing >= 0 && r > bestRing + 1)
            return true;
        if (!w.isUrban(bx, bz))
            return false;
        const BlockPlan b = w.planBlock(bx, bz);
        if (b.kind != BlockKind::Urban)
            return false;
        for (const Lot& lot : b.lots) {
            if (lot.house || lot.shop != ShopKind::None || lot.place != PlaceId::None || lot.utility || lot.fuel || lot.front != Front::None ||
                taken.lots.count(lot.seed) || isYardLot(b, lot) || lotShape(lot, b.density).glass)
                continue;
            const BuildingInfo info = catalogEntry(b, lot);
            if (info.access == Access::Interior || info.use == Use::Place || info.use == Use::Yard)
                continue;
            for (int side = 0; side < 4; ++side) {
                if (!lotOnEdge(b, lot, side) || roadBeside(w, bx, bz, side) != RoadKind::Street || elBeside(w, bx, bz, side))
                    continue;
                const float depth = std::min(lotDepth(lot, side) - 0.8f, length + 2.4f);
                if (depth < length + 1.4f)
                    continue;
                const Edge e = edgeOf(b, side);
                const float ta = e.t(glm::vec2(lot.x0, lot.z0)), tb = e.t(glm::vec2(lot.x1, lot.z1));
                const float t0 = std::min(ta, tb) + kDoorW * 0.5f + 0.9f, t1 = std::max(ta, tb) - kDoorW * 0.5f - 0.9f;
                for (int k = 0; k < 12; ++k) {
                    const float t = 14.5f + 11.0f * float(k); // halfway between a lamp and a tree
                    if (t < t0 || t > t1 || t > e.length - 9.0f)
                        continue;
                    const glm::vec2 door = lotWall(lot, side, e.at(t));
                    const glm::vec2 n = outward(side);
                    const glm::vec2 c = door - n * (length * 0.5f + 0.55f);
                    if (!taken.clear(c))
                        continue;
                    const float d = glm::length(c - p);
                    if (d >= best)
                        continue;
                    best = d;
                    bestRing = r;
                    out.found = true;
                    out.at = {c.x, w.settings().kerbHeight + 0.04f, c.y}; // (on the garage's floor slab)
                    out.yaw = std::atan2(n.x, n.y); // nose out through the door
                    out.bx = bx;
                    out.bz = bz;
                    out.lot = lot.seed;
                    out.side = side;
                    out.depth = depth;
                    out.door = door;
                    out.sign = {door.x + n.x * 0.05f, w.settings().kerbHeight + kDoorH + 0.62f, door.y + n.y * 0.05f};
                    out.signFacing = glm::vec3(n.x, 0.0f, n.y);
                    out.signOnWall = true;
                }
            }
        }
        return false;
    });
    return out.found;
}

// The modelled landmark or place nearest the map point: its ground.
void nearestLandmark(const World& w, glm::vec2 p, glm::vec2& lo, glm::vec2& hi)
{
    float best = 1e9f;
    auto consider = [&](glm::vec2 a, glm::vec2 b) {
        const float d = glm::length(p - glm::clamp(p, a, b));
        if (d < best) {
            best = d;
            lo = a;
            hi = b;
        }
    };
    for (const LandmarkPlacement& l : w.landmarks())
        consider(l.min, l.max);
    for (const PlaceSite& s : w.placeSites())
        if (s.valid())
            consider({s.x0, s.z0}, {s.x1, s.z1});
}

std::vector<CollectionSpot> findSpots(const World& w)
{
    const auto& list = collection();
    std::vector<CollectionSpot> spots(list.size());
    if (!marinaPlacement(w))
        return spots; // (not Shy Town)
    Taken taken;
    for (size_t i = 0; i < list.size(); ++i) {
        const OneOff& car = list[i];
        const CarDesign* d = designOf(car);
        const float length = d ? d->length : 5.0f;
        const glm::vec2 p = w.fromDraft(car.hideout);
        CollectionSpot& s = spots[i];
        switch (car.spot) {
        case OneOff::Spot::Garage:
            if (findGarage(w, p, length, taken, s))
                break;
            [[fallthrough]]; // (no building deep enough near: its kerb)
        case OneOff::Spot::Kerb: findKerb(w, p, nullptr, nullptr, length, taken, s); break;
        case OneOff::Spot::Landmark: {
            glm::vec2 lo(0.0f), hi(0.0f);
            nearestLandmark(w, p, lo, hi);
            findKerb(w, (lo + hi) * 0.5f, &lo, &hi, length, taken, s);
            break;
        }
        case OneOff::Spot::Yard:
            if (!findYard(w, p, taken, s))
                findKerb(w, p, nullptr, nullptr, length, taken, s);
            break;
        }
        if (s.found) {
            taken.at.push_back({s.at.x, s.at.z});
            if (s.lot)
                taken.lots.insert(s.lot);
        }
    }
    return spots;
}

struct SpotCache {
    std::pair<uint64_t, int> world;
    std::vector<CollectionSpot> spots;
};
std::mutex g_spotLock;
std::vector<std::unique_ptr<SpotCache>> g_spotCache;
// Every world's collection garages (lot seed -> door side, depth and middle), for World's buildings.
struct Garage {
    int side;
    float depth;
    glm::vec2 door;
};
std::mutex g_garageLock;
std::unordered_map<uint64_t, Garage> g_garages;

} // namespace

const std::vector<CollectionSpot>& collectionSpots(const World& world)
{
    const auto key = world.settings().key();
    std::lock_guard<std::mutex> lock(g_spotLock);
    for (const auto& c : g_spotCache)
        if (c->world == key)
            return c->spots;
    auto c = std::make_unique<SpotCache>();
    c->world = key;
    c->spots = findSpots(world);
    {
        std::lock_guard<std::mutex> g(g_garageLock);
        const auto& list = collection();
        for (size_t i = 0; i < c->spots.size(); ++i)
            if (c->spots[i].found && c->spots[i].depth > 0.0f && list[i].spot == OneOff::Spot::Garage)
                g_garages[c->spots[i].lot] = {c->spots[i].side, c->spots[i].depth, c->spots[i].door};
    }
    g_spotCache.push_back(std::move(c));
    return g_spotCache.back()->spots;
}

int collectionGarageSide(uint64_t lotSeed, float* depth, glm::vec2* door)
{
    std::lock_guard<std::mutex> g(g_garageLock);
    const auto it = g_garages.find(lotSeed);
    if (it == g_garages.end())
        return -1;
    if (depth)
        *depth = it->second.depth;
    if (door)
        *door = it->second.door;
    return it->second.side;
}

bool collectionHideout(const World& world, const OneOff& car, glm::vec3& at, float& yaw)
{
    const auto& list = collection();
    size_t i = 0;
    while (i < list.size() && std::string(list[i].id) != car.id)
        ++i;
    if (i >= list.size())
        return false;
    const CollectionSpot& s = collectionSpots(world)[i];
    at = s.at;
    yaw = s.yaw;
    return s.found;
}

bool collectionKeepsClear(const World& world, glm::vec2 p, float radius, bool kerbs)
{
    if (!marinaPlacement(world))
        return false;
    const auto& spots = collectionSpots(world);
    const auto& list = collection();
    for (size_t i = 0; i < spots.size(); ++i) {
        const CollectionSpot& s = spots[i];
        if (!s.found)
            continue;
        const glm::vec2 c(s.at.x, s.at.z);
        if (list[i].spot == OneOff::Spot::Kerb || list[i].spot == OneOff::Spot::Landmark || s.lot == 0) {
            if (kerbs && glm::length(p - c) < 7.5f + radius) // its stretch of kerb
                return true;
            continue;
        }
        // A garage's or a yard's way out: from the car to the far side of the kerb lane.
        const glm::vec2 n = outward(s.side), along(-n.y, n.x);
        const glm::vec2 d = p - c;
        const float out = glm::dot(d, n), across = std::abs(glm::dot(d, along));
        if (out > -4.0f && out < 12.0f + radius && across < 2.6f + radius)
            return true;
    }
    return false;
}

void collectionDressing(redline::MeshBuilder& mb, const World& world, int bx, int bz)
{
    const auto& spots = collectionSpots(world);
    const auto& list = collection();
    for (size_t i = 0; i < spots.size(); ++i) {
        const CollectionSpot& s = spots[i];
        if (!s.found || !list[i].clue || s.bx != bx || s.bz != bz)
            continue;
        const SignRef* sign = signNamed(list[i].clue);
        const glm::vec3 n = s.signFacing, side(n.z, 0.0f, -n.x);
        const float k = world.settings().kerbHeight;
        mb.texture = -1;
        if (s.signOnWall) {
            // A painted board over the garage door, screwed to the wall.
            const float half = kDoorW * 0.5f + 0.1f;
            const glm::vec3 a = s.sign - side * half - glm::vec3(0, 0.27f, 0), b = s.sign + side * half + n * 0.05f + glm::vec3(0, 0.27f, 0);
            mb.box(glm::min(a, b), glm::max(a, b), glm::vec3(0.05f, 0.05f, 0.045f), redline::Material::Plain);
            if (sign)
                wallSign(mb, s.sign + n * 0.03f, n, 0.46f, *sign, kDoorW + 0.1f);
            continue;
        }
        // A sign on a square steel post at the back of the sidewalk, a backing board a little bigger than the panel.
        const glm::vec3 post = s.sign - n * 0.05f;
        mb.box(glm::vec3(post.x - 0.035f, k, post.z - 0.035f), glm::vec3(post.x + 0.035f, s.sign.y + 0.2f, post.z + 0.035f),
               glm::vec3(0.06f, 0.07f, 0.06f), redline::Material::Metal);
        const glm::vec3 a = s.sign - side * 0.72f - glm::vec3(0, 0.2f, 0), b = s.sign + side * 0.72f - n * 0.03f + glm::vec3(0, 0.2f, 0);
        mb.box(glm::min(a, b), glm::max(a, b), glm::vec3(0.05f, 0.05f, 0.045f), redline::Material::Metal);
        if (sign)
            wallSign(mb, s.sign, n, 0.34f, *sign, 1.38f);
        // (and its back, plain, for whoever walks past the other way)
    }
}

bool inMarinaPity(const World& world, const glm::vec3& p)
{
    const TowerLayout& L = marinaLayout(world);
    if (!marinaPlacement(world))
        return false;
    const glm::vec2 d = glm::abs(glm::vec2(p.x, p.z) - L.frame.centre);
    return d.x <= L.halfExtent.x && d.y <= L.halfExtent.y;
}

std::string collectionKey(const OneOff& car) { return std::string("collection.") + car.id; }
bool collectionFound(const story::StoryState& story, const OneOff& car) { return story.get(collectionKey(car)) > 0; }
int collectionFoundCount(const story::StoryState& story)
{
    int n = 0;
    for (const OneOff& c : collection())
        n += collectionFound(story, c) ? 1 : 0;
    return n;
}

CollectionSystem::CollectionSystem(const World& world) : m_world(world)
{
    const auto& list = collection();
    m_slots.resize(list.size());
    for (const OneOff& c : list) {
        float yaw = 0.0f;
        m_bays.push_back(marinaPlacement(world) ? collectionBay(world, c, &yaw) : glm::vec3(0.0f));
        m_bayYaw.push_back(yaw);
    }
}

void CollectionSystem::reset() { std::fill(m_slots.begin(), m_slots.end(), Slot{}); }

int CollectionSystem::nearBay(const glm::vec3& p) const
{
    int best = -1;
    float bestD = 4.5f;
    if (!marinaPlacement(m_world))
        return best;
    for (size_t i = 0; i < m_bays.size(); ++i) {
        if (std::abs(p.y - m_bays[i].y) > 2.4f)
            continue;
        const float d = flatLen(p, m_bays[i]);
        if (d < bestD) {
            bestD = d;
            best = int(i);
        }
    }
    return best;
}

void CollectionSystem::update(Simulation& sim, story::StoryState& story, std::vector<std::string>& messages)
{
    if (!marinaPlacement(m_world))
        return;
    const auto& list = collection();
    const Car* driving = sim.playerCar();
    const glm::vec3 me = driving ? driving->current.position : sim.player().feet();
    auto paintIt = [&](uint32_t id, const OneOff& c) {
        for (const auto& car : sim.cars().cars())
            if (car->id == id) {
                car->paint.linear = glm::pow(c.paint, glm::vec3(2.2f));
                car->paint.metallic = c.metallic;
                car->keep = true;
            }
    };
    auto drop = [&](uint32_t id) {
        for (const auto& car : sim.cars().cars())
            if (car->id == id && car.get() != sim.playerCar()) {
                sim.cars().remove(car.get());
                return;
            }
    };
    for (size_t i = 0; i < list.size(); ++i) {
        const OneOff& c = list[i];
        Slot& s = m_slots[i];
        const int model = collectionModel(c);
        if (model < 0)
            continue;
        // Forget cars that are gone (towed, tidied away, a load).
        if (s.bay && !findCar(sim, s.bay))
            s.bay = 0;
        if (s.out && !findCar(sim, s.out))
            s.out = 0;
        if (s.wild && !findCar(sim, s.wild))
            s.wild = 0;

        if (!collectionFound(story, c)) {
            // Waiting at its kerb for whoever finds it.
            glm::vec3 at;
            float yaw = 0.0f;
            const bool garage = c.spot == OneOff::Spot::Garage && collectionSpots(m_world)[i].depth > 0.0f;
            // (Onto the ground only once the ground's collision is there: spawnCar would wait for it, 0.9 s in the
            // first frame of vvslov's drive, for a car 120 m off. It comes a frame or a few later instead.)
            if (!s.wild && collectionHideout(m_world, c, at, yaw) && flatLen(me, at) < kHideoutRange &&
                (garage || sim.collisionWarm(at, 60.0f))) {
                // In a garage straight onto its floor (a ray from above would find the roof); elsewhere onto the ground.
                Car* car = garage ? sim.cars().spawn(model, 0u, at + glm::vec3(0.0f, 0.05f, 0.0f), yaw)
                                  : sim.spawnCar(model, 0u, at, yaw);
                if (car) {
                    s.wild = car->id;
                    paintIt(s.wild, c);
                }
            }
            if (s.wild) {
                const Car* car = findCar(sim, s.wild);
                const bool mine = driving && driving->id == s.wild;
                if (mine && inMarinaPity(m_world, car->current.position)) {
                    story.set(collectionKey(c), 1);
                    s.delivered = true;
                    messages.push_back(std::string("THE COLLECTION: ") + c.name + " (" + std::to_string(collectionFoundCount(story)) + " OF " +
                                       std::to_string(list.size()) + ")");
                } else if (!mine && flatLen(me, car->current.position) > kHideoutRange + 60.0f) {
                    drop(s.wild); // (back at its kerb next time)
                    s.wild = 0;
                }
            }
            continue;
        }

        // Found. The delivered car: once you're out of it, it's taken up to its bay.
        if (s.wild) {
            if (driving && driving->id == s.wild)
                continue;
            drop(s.wild);
            s.wild = 0;
        }
        // Taken out for a drive: once it has left its bay it's an ordinary car until it's gone.
        if (s.bay) {
            const Car* car = findCar(sim, s.bay);
            if (car && flatLen(car->current.position, m_bays[i]) > 4.0f) {
                for (const auto& cc : sim.cars().cars())
                    if (cc->id == s.bay)
                        cc->keep = false;
                s.out = s.bay;
                s.bay = 0;
            } else if (car && !car->driven && flatLen(me, m_bays[i]) > kBayRange + 50.0f) {
                drop(s.bay);
                s.bay = 0;
            }
        }
        // (Straight onto the bay's floor: a ray from above would find the turn overhead.)
        if (!s.bay && !s.out && flatLen(me, m_bays[i]) < kBayRange)
            if (Car* car = sim.cars().spawn(model, 0u, m_bays[i] + glm::vec3(0.0f, 0.05f, 0.0f), m_bayYaw[i])) {
                s.bay = car->id;
                paintIt(s.bay, c);
            }
    }
}

} // namespace sandbox::buildings
