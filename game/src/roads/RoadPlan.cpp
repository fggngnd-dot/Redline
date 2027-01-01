// The Kaskaw road plan: every expressway, tollway, parkway and state highway,
// as control points in Shy Town map units (1 unit = 4.875 m; The Ring at
// 690, 630; the island spans x -1040..2032, y -800..2272). Same units as the
// "Kaskaw and Shy Town map" artifact: move a point there, copy it here.
//
// Plan doc: "Kaskaw's roads and dense city: research and build plan", Part 5.
// Names are playful parodies (GTA-style); the shields' numbers are Kaskaw's own.

#include "RoadNetwork.h"

namespace sandbox::roads {

namespace {
using V = std::vector<glm::vec2>;
using K = RouteKind;
using F = RouteForm;
} // namespace

const std::vector<RouteSpec>& RoadNetwork::plan()
{
    static const std::vector<RouteSpec> list = {
        // ---- Expressways out of The Ring (the spokes) ----
        // Kennedy: trenched, Blue Line and two reversible express lanes in the median.
        {"Kennerly Expressway", "K-90", K::Expressway, 4, 90.0f, F::Trench, "Blue Line + reversible express lanes",
         V{{552, 650}, {552, 598}, {500, 520}, {420, 420}, {300, 300}, {150, 160}, {80, 120}}},
        // Jane Addams Tollway: on out of the city past Kaskaw International to Millbrook.
        {"Northworst Tollway", "K-90", K::Tollway, 3, 110.0f, F::AtGrade, "grass",
         V{{80, 120}, {-20, 60}, {-130, -60}, {-205, -150}}},
        // Edens: north from The Junction to Wrenfield.
        {"Edems Expressway", "K-94", K::Expressway, 3, 100.0f, F::AtGrade, "concrete wall",
         V{{300, 300}, {290, 180}, {260, 40}, {220, -150}, {192, -282}}},
        // Eisenhower: trenched west, Blue Line in the median, through the Old Post Orifice.
        {"Ironside Expressway", "K-290", K::Expressway, 4, 90.0f, F::Trench, "Blue Line",
         V{{552, 650}, {530, 640}, {300, 640}, {-20, 640}, {-120, 632}, {-190, 616}}},
        // Stevenson: southwest beside the river and canal, on to Garnet.
        {"Steward Expressway", "K-55", K::Expressway, 3, 100.0f, F::AtGrade, "concrete wall",
         V{{598, 800}, {540, 836}, {420, 866}, {300, 906}, {180, 955}, {-50, 1000}, {-200, 1110}, {-330, 1230},
           {-400, 1258}}},
        // Dan Ryan: fourteen lanes south, Crimson Line in the median, on to Cedar Falls.
        {"Ryland Expressway", "K-94", K::Expressway, 4, 90.0f, F::Trench, "Crimson Line",
         V{{552, 650}, {552, 700}, {600, 772}, {600, 1150}, {620, 1420}, {580, 1620}, {470, 1742}}},
        // Chicago Skyway: the high toll bridge over Steel Harbor.
        {"Calder Skyway", "K-90 Toll", K::Tollway, 3, 90.0f, F::Elevated, "concrete wall",
         V{{600, 1150}, {800, 1260}, {1020, 1300}}},
        // Round the south of Lake Kaskaw to the east shore.
        {"Saltmarsh Tollway", "K-90", K::Tollway, 2, 110.0f, F::AtGrade, "grass",
         V{{1020, 1300}, {1180, 1400}, {1400, 1380}, {1580, 1180}, {1660, 950}, {1690, 880}}},
        // Tri-State: the western beltway linking every spoke outside the city.
        {"Tri-Stake Tollway", "K-294", K::Tollway, 4, 110.0f, F::AtGrade, "grass",
         V{{-58, 30}, {-45, 300}, {-40, 640}, {-35, 900}, {-25, 1170}, {40, 1450}, {250, 1640}, {525, 1690}}},
        // North over the Kaskaw Narrows on the island's postcard bridge to the Saltmarsh spit,
        // where it meets the Coast Highway down the east shore.
        {"North Shore Tollway", "K-41", K::Tollway, 2, 110.0f, F::AtGrade, "grass",
         V{{220, -150}, {400, -330}, {560, -450}, {700, -500}, {880, -500}, {1000, -456}}},
        // Lake Shore Drive: the lakefront parkway, end to end.
        {"Shore Parkway", "US-41", K::Parkway, 4, 70.0f, F::AtGrade, "landscaped",
         V{{704, -10}, {718, 120}, {743, 260}, {773, 400}, {790, 500}, {788, 560}, {790, 690}, {812, 820},
           {842, 950}, {872, 1080}, {915, 1170}}},

        // ---- State highways: two lanes, following the land ----
        // Round the island's ocean coast; its points are worked out from the coastline.
        {"Kaskaw Coast Highway", "Route 1", K::Highway, 1, 65.0f, F::AtGrade, "", V{}},
        // Over the Ironbacks from Fairhaven to the west coast: up the Fairhaven
        // valley, over the saddle and down to the sea by switchbacks ("the
        // Corkscrew"), steep, snowy at the top. Its way is found over the land
        // as it lies (LandRouter): only the ends and Corkscrew Saddle, the
        // low point of the ridge (232 m), are planned.
        {"Ironback Pass Road", "Route 20", K::Highway, 1, 50.0f, F::AtGrade, "",
         V{{-380, 613}, {-571, 471}, {-770, 615}}},
        // Along the eastern foot of the mountains, town to town; between the
        // towns it keeps to the low ground the land offers.
        {"Foothill Road", "Route 12", K::Highway, 1, 80.0f, F::AtGrade, "",
         V{{-242, -207}, {-314, 613}, {-437, 1280}, {-160, 1669}, {100, 1780}, {434, 1854}}},
        // The old lake road north, the slow way to the Narrows.
        {"Old Shore Road", "Route 41", K::Highway, 1, 70.0f, F::AtGrade, "",
         V{{690, -10}, {675, -150}, {630, -290}, {575, -405}}},
        // Down the river valley from Cedar Falls to Pike's Landing (world
        // metres: it used to end where the airport's south field is now).
        {"Pike Road", "Route 30", K::Highway, 1, 80.0f, F::AtGrade, "", V{}, V{},
         V{{-302, 5653}, {200, 6000}, {700, 6350}, {1100, 6617}}},
        // Kaskaw International's landside gates (world metres; the roads
        // inside the fence are the airport's own): the east gate up to the
        // Coast Highway on the Saltmarsh hills, the west gate (Terminal 3)
        // onto the county road west of the field, the South Terminal's gate
        // down through the glades to the Coast Highway, the cargo city's onto
        // the Coast Highway along the fill.
        {"KIA East Gate Road", "Airport Rd", K::Highway, 1, 50.0f, F::AtGrade, "", V{}, V{},
         V{{4252, 3950}, {4450, 3925}, {4640, 3885}, {4790, 3845}}},
        {"KIA West Gate Road", "Airport Rd", K::Highway, 1, 40.0f, F::AtGrade, "", V{}, V{},
         V{{828, 3950}, {770, 4005}, {716, 4068}}},
        {"KIA South Terminal Road", "Airport Rd", K::Highway, 1, 40.0f, F::AtGrade, "", V{}, V{},
         V{{1400, 5852}, {1420, 6080}, {1460, 6275}}},
        {"KIA Cargo Road", "Airport Rd", K::Highway, 1, 40.0f, F::AtGrade, "", V{}, V{},
         V{{4296, 5120}, {4405, 5112}}},

        // ---- Out to the islands (points as the islands are authored) ----
        // The Overseize Highway: off the Coast Highway at the toe, over the
        // Toe Bridge and key to key down the Lost Keys, bridge after low
        // bridge, to Deadbolt on Master Key. Between Skeleton Key and Passkey
        // the chain breaks for 600 m of open water: the Seven-ish Mile Bridge,
        // humped in the middle for the boats. Past it the keys lie across the
        // chain and the road hops their middles.
        {"Overseize Highway", "Route 101", K::Highway, 1, 80.0f, F::AtGrade, "", V{},
         V{{472, 6450}, {640, 6740}, {860, 6890}, {1050, 6800}, {1300, 6670}, {1520, 6550}, {1680, 6470},
           {1900, 6350}, {2100, 6230}, {2230, 6160}, {2360, 6090}, {2500, 6020}, {2720, 5900}, {2950, 5770},
           {3150, 5650}, {3270, 5590}, {3370, 5530}, {4020, 5630}, {4290, 5450}, {4515, 5405}, {4880, 5360},
           {5080, 5230}, {5350, 5020}, {5600, 4800}}},
        // The Outer Blanks: one road down the length of Blank Island and over
        // the little bridge to Hat-Trick Island, ending at Halcyon Inlet, which
        // stays open water for the port's ships (no bridge over it).
        {"Outer Blanks Road", "Route 13", K::Highway, 1, 70.0f, F::AtGrade, "", V{},
         V{{6560, -3420}, {6800, -2900}, {6980, -2250}, {7080, -1550}, {7110, -900}, {7130, -700}, {7150, -250},
           {7135, 90}}},
        // Out to it over the salt marsh and the sound, from the Coast Highway.
        {"Blank Island Causeway", "Route 13", K::Highway, 1, 80.0f, F::AtGrade, "", V{},
         V{{6142, -1900}, {6600, -1900}, {7030, -1900}}},
        // Okay-Coke Island, the other side of the inlet: its own causeway in
        // from the south and a beach road up to the edge of Kitty Squawk,
        // whose own streets carry on to the inlet.
        {"Okay-Coke Road", "Route 14", K::Highway, 1, 70.0f, F::AtGrade, "", V{},
         V{{6060, 3800}, {6430, 3300}, {6800, 2600}, {7040, 1850}, {7140, 1150}, {7138, 1100}}},
        {"Okay-Coke Causeway", "Route 14", K::Highway, 1, 80.0f, F::AtGrade, "", V{},
         V{{5904, 2000}, {6450, 2000}, {6990, 2000}}},
        // Down to the ferry docks (ferries() below).
        {"Snackinaw Ferry Road", "Route 41A", K::Highway, 1, 50.0f, F::AtGrade, "", V{},
         V{{433, -6193}, {640, -6341}, {852, -6513}}},
        {"Beaver Landing Road", "Route 1A", K::Highway, 1, 50.0f, F::AtGrade, "", V{},
         V{{5975, -2780}, {5500, -2780}, {5056, -2783}}},
    };
    return list;
}

// The island ferries. Snack Island keeps cars off (fudge shops, horse
// carts, bicycles), so its boat carries people and bikes only; Eager Beaver
// Island's takes cars over the lake to Dam Fine.
const std::vector<FerryLine>& RoadNetwork::ferries()
{
    static const std::vector<FerryLine> list = [] {
        std::vector<FerryLine> l = {
            {"Fudge Run Ferry", "Snackinaw Landing Ferry Dock", "Snack Island Ferry Pier", {850, -6530}, {1240, -6950}, 5.0f, false},
            {"Dam Fine Ferry", "Beaver Landing Ferry Dock", "Eager Beaver Harbor Pier", {5030, -2780}, {3700, -2800}, 8.0f, true},
        };
        for (FerryLine& f : l) {
            f.from = shytown::growState(f.from);
            f.to = shytown::growState(f.to);
        }
        return l;
    }();
    return list;
}

// Scamtrak, the state's passenger railroad: out of Union Terminal by the
// river, round the island through every major town. Map units. Along the
// foot of the Ironbacks only the towns are planned: the line's way between
// them is found over the land (gentle grades, long curves, a tunnel through
// a spur where it must). The line
// stops at Sable Creek for now; the Kaskaw Narrows Bridge (R6) will close
// the circle back to Wrenfield.
const std::vector<RailSpec>& RoadNetwork::railPlan()
{
    static const std::vector<RailSpec> list = {
        {"Lakeshore Circle", "Scamtrak", 130.0f,
         {{494, 628}, {440, 590}, {330, 470}, {240, 260}, {215, 40}, {200, -250}, {150, -400}, {0, -380}, {-150, -300},
          {-242, -208}, {-314, 613}, {-437, 1280}, {-160, 1669}, {100, 1790}, {420, 1830},
          // (round Kaskaw International, inside the Coast Highway: never across the field)
          {578, 1906}, {721, 1947}, {865, 1887}, {968, 1883}, {968, 1839}, {1193, 1836}, {1226, 1800}, {1376, 1798},
          {1391, 1787}, {1392, 1679}, {1392, 1671}, {1511, 1673}, {1531, 1653}, {1531, 1577}, {1560, 1220}, {1690, 900},
          {1700, 600}, {1660, 380}},
         {{"Union Terminal", {494, 628}},
          {"Wrenfield", {188, -382}},
          {"Millbrook", {-242, -208}},
          {"Fairhaven", {-314, 613}},
          {"Garnet", {-437, 1280}},
          {"Redwater", {-160, 1669}},
          {"Cedar Falls", {434, 1854}},
          {"Pike's Landing", {721, 1947}},
          {"Port Halcyon", {1717, 797}},
          {"Sable Creek", {1655, 367}}}},
    };
    return list;
}

} // namespace sandbox::roads
