#include <cstdio>
#include "buildings/Collection.h"

#include "CarModels.h"
#include "Cars.h"
#include "ShyTown.h"
#include "Simulation.h"
#include "IndustrialYards.h"
#include "buildings/MarinaPity.h"
#include "story/StoryState.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>
#include <string>
#include <mutex>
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
        o.backLot = std::string(r.id) == "tangle-taxi"; // (OneOff::backLot)
        out.push_back(o);
        ++k;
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

glm::vec3 collectionBay(const World& world, const OneOff& car, float* yaw) { return cobBay(world, 1, car.turn, car.bay, yaw); }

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
// A back lot's yard, worked out once per world (the search reaches far past
// the hideout, so it isn't redone every frame).
struct BackLotSpot {
    std::pair<uint64_t, int> world;
    std::string car;
    bool found = false;
    glm::vec3 at{0.0f};
    float yaw = 0.0f;
};
std::mutex g_backLotLock;
std::vector<BackLotSpot> g_backLots;
} // namespace

static bool findBackLot(const World& world, const OneOff& car, glm::vec3& at, float& yaw);

bool collectionBackLot(const World& world, const OneOff& car, glm::vec3& at, float& yaw)
{
    if (!car.backLot)
        return false;
    const auto key = world.settings().key();
    {
        std::lock_guard<std::mutex> lock(g_backLotLock);
        for (const BackLotSpot& s : g_backLots)
            if (s.world == key && s.car == car.id) {
                at = s.at;
                yaw = s.yaw;
                return s.found;
            }
    }
    BackLotSpot s;
    s.world = key;
    s.car = car.id;
    s.found = findBackLot(world, car, s.at, s.yaw);
    at = s.at;
    yaw = s.yaw;
    std::lock_guard<std::mutex> lock(g_backLotLock);
    g_backLots.push_back(s);
    return s.found;
}

static bool findBackLot(const World& world, const OneOff& car, glm::vec3& at, float& yaw)
{
    // The nearest industrial block to the hideout with an open yard whose gate
    // opens onto one of its streets. The hideout can sit well inside a district
    // with no industry (the Tangle Taxi's is downtown), so look a long way out.
    const glm::vec2 p = world.fromDraft(car.hideout);
    const int bx0 = world.blockX(p.x), bz0 = world.blockZ(p.y);
    for (int r = 0; r <= 48; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r || !world.isUrban(bx0 + dx, bz0 + dz))
                    continue;
                const BlockPlan b = world.planBlock(bx0 + dx, bz0 + dz);
                if (b.style != DistrictKind::Industrial)
                    continue;
                for (const Lot& lot : b.lots) {
                    glm::vec2 c;
                    int side = 0;
                    if (!isYardLot(b, lot) || !yardGateBay(lot, c, yaw, side))
                        continue;
                    const float edge = 4.5f + 0.5f; // the sidewalk (Catalog.cpp's street test)
                    const bool street = side == 0 ? lot.z0 < b.z0 + edge : side == 1 ? lot.z1 > b.z1 - edge
                                        : side == 2 ? lot.x0 < b.x0 + edge : lot.x1 > b.x1 - edge;
                    if (!street)
                        continue;
                    at = {c.x, world.groundHeight(c) + 0.1f, c.y};
                    return true;
                }
            }
    return false;
}

bool collectionHideout(const World& world, const OneOff& car, glm::vec3& at, float& yaw)
{
    if (collectionBackLot(world, car, at, yaw))
        return true;
    const glm::vec2 p = world.fromDraft(car.hideout);
    const int bx0 = world.blockX(p.x), bz0 = world.blockZ(p.y);
    const float kerbSide = world.roadWidth() * 0.5f - 1.25f;
    for (int r = 0; r <= 4; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r)
                    continue;
                const int bx = bx0 + dx, bz = bz0 + dz;
                if (world.roadX(bx, bz) != RoadKind::Street || !world.isUrban(bx, bz))
                    continue;
                // The street on the block's low-Z side; parked at its kerb, nose along +X, a
                // little past the middle of the block (clear of the corners).
                const glm::vec2 m = world.blockMin(bx, bz);
                const float x = m.x + world.settings().blockSize * 0.62f;
                const float z = m.y - world.roadWidth() * 0.5f + kerbSide;
                at = {x, world.groundHeight({x, z}), z};
                yaw = 1.5707963f;
                return true;
            }
    return false;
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
            if (!s.wild && collectionHideout(m_world, c, at, yaw) && flatLen(me, at) < kHideoutRange)
                if (Car* car = sim.spawnCar(model, 0u, at, yaw)) {
                    s.wild = car->id;
                    paintIt(s.wild, c);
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
