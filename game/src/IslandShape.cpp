#include "IslandShape.h"
#include "ShyTown.h"

namespace sandbox::islandshape {

namespace {
using V = std::vector<glm::vec2>;
using W = std::vector<float>;
} // namespace

namespace {

// The outlines below were drawn for the 15 km world; the state has since
// grown north and south (shytown::growState).
std::vector<std::vector<glm::vec2>> grown(std::vector<std::vector<glm::vec2>> polys)
{
    for (auto& poly : polys)
        for (glm::vec2& p : poly)
            p = shytown::growState(p);
    return polys;
}
std::vector<IsleSpec> grown(std::vector<IsleSpec> isles)
{
    for (IsleSpec& s : isles)
        for (glm::vec2& p : s.spine)
            p = shytown::growState(p);
    return isles;
}

} // namespace

const std::vector<std::vector<glm::vec2>>& mainland()
{
    static const std::vector<V> list = grown(std::vector<V>{
        // The main body, from the Kaskaw Narrows west along the north shore,
        // down the Ironback coast, round the toe and up the Saltmarsh coast.
        // The last points run through Lake Kaskaw (cut out afterwards) back
        // to the start.
        V{
            // North shore: long and nearly straight (Illinois's top edge),
            // dunes and low bluffs.
            {1400, -6680}, {700, -6560}, {-150, -6620}, {-900, -6540}, {-1700, -6580}, {-2500, -6500},
            {-3300, -6460}, {-4000, -6380},
            // Wrenfield Point, the north-west corner.
            {-4600, -6250}, {-4950, -5900},
            // The Ironback coast: bluffs and coves, bulging out to Ironback
            // Head mid-island like the Mississippi's big western bend.
            {-5150, -5300}, {-5350, -4600}, {-5600, -3900}, {-5850, -3200}, {-6100, -2500}, {-6400, -1800},
            {-6650, -1050}, {-6800, -300}, {-6800, 400}, {-6650, 1100}, {-6400, 1750}, {-6100, 2400},
            {-5800, 3050}, {-5450, 3650}, {-5000, 4250},
            // The Neverglades' south-west lobe (map milestone 9): low swamp
            // country bulging out past Redwater's hills, its coast broken into
            // the Thousand-ish Islands, curving back in to the toe.
            {-5250, 4800}, {-5410, 5020}, {-5370, 5230}, {-5540, 5470}, {-5470, 5720}, {-5600, 5930}, {-5390, 6170}, {-5180, 6330}, {-4900, 6500}, {-4250, 6880}, {-3450, 7120},
            {-2600, 7200}, {-1850, 7080}, {-1250, 6860},
            // The toe: Confluence Point, where the Cedar River meets the sea.
            {-650, 6850}, {-200, 6960}, {150, 6970}, {450, 6850},
            // The south-east shore, nearly straight, behind the Lost Keys
            // (Loose Change Bay), then out round the airport's new fill (map
            // milestone 10: Kaskaw International grown over the bay's head,
            // round the south tip of the Saltmarsh hills).
            {900, 6450}, {1450, 6080}, {2000, 5760}, {2550, 5450}, {2950, 5445}, {3300, 5434}, {3500, 5377},
            {3560, 5252}, {3700, 5246}, {4050, 5259}, {4400, 5232}, {4470, 5047}, {4460, 4760}, {4700, 4680},
            {5050, 4640}, {5150, 4450}, {5180, 4200}, {5300, 3550}, {5800, 3000}, {6250, 2450},
            // Saltmarsh County's ocean coast: straight north, behind the Outer Blanks.
            {6550, 1850}, {6650, 1100}, {6700, 300}, {6700, -450}, {6680, -1200}, {6650, -1950}, {6600, -2650},
            {6450, -3200}, {6050, -3650}, {5400, -3980},
            // The Saltmarsh Cut (the gap in the crescent), then back through the lake.
            {4250, -4250}, {2600, -4800}, {1450, -5300}, {1400, -6400}},
        // The Saltmarsh spit, between the Cut and the Narrows.
        V{{4300, -5050}, {3850, -5400}, {3400, -5680}, {2950, -5930}, {2500, -6170}, {2050, -6380}, {1760, -6520},
          {1650, -6000}, {2500, -5300}, {3700, -4700}},
    });
    return list;
}

const std::vector<IsleSpec>& isles()
{
    static const std::vector<IsleSpec> list = grown(std::vector<IsleSpec>{
        // ---- The Lost Keys: off the toe, arcing east to Master Key ----
        // Upper Keys run along the chain; the last few before Master Key lie
        // across it, as the lower Florida Keys do (tidal channels cut them).
        {"Spare Key", "The Lost Keys", IsleKind::Key, V{{820, 6900}, {1050, 6800}, {1300, 6670}, {1520, 6550}},
         W{60, 140, 160, 70}, {0, 1}, 2.4f},
        {"Low Key", "The Lost Keys", IsleKind::Key, V{{1680, 6470}, {1900, 6350}, {2100, 6230}}, W{50, 90, 55}, {0, 1}, 2.0f},
        {"Off Key", "The Lost Keys", IsleKind::Key, V{{2230, 6160}, {2360, 6090}}, W{40, 35}, {0, 1}, 1.4f},
        {"Turnkey", "The Lost Keys", IsleKind::Key, V{{2500, 6020}, {2720, 5900}, {2950, 5770}, {3150, 5650}},
         W{50, 130, 115, 55}, {0, 1}, 2.6f},
        {"Skeleton Key", "The Lost Keys", IsleKind::Key, V{{3270, 5590}, {3370, 5530}}, W{30, 28}, {0, 1}, 1.2f},
        // The long gap: open water for the chain's big bridge. Past it the
        // keys lie across the chain, as the lower Florida Keys do.
        {"Passkey", "The Lost Keys", IsleKind::Key, V{{3980, 5720}, {4060, 5540}}, W{70, 55}, {1, 1}, 1.9f},
        {"Key Lime", "The Lost Keys", IsleKind::Key, V{{4200, 5640}, {4290, 5450}, {4340, 5320}}, W{60, 85, 50}, {1, 1}, 2.0f},
        {"Monkey Key", "The Lost Keys", IsleKind::Key, V{{4480, 5480}, {4550, 5330}}, W{45, 40}, {1, 1}, 1.6f},
        // The end of the road: the biggest key, room for a town.
        {"Master Key", "The Lost Keys", IsleKind::Key,
         V{{4880, 5360}, {5080, 5230}, {5350, 5020}, {5640, 4760}, {5860, 4500}}, W{120, 270, 310, 240, 110}, {1, 1},
         3.0f},
        // Little mangrove keys out in Loose Change Bay.
        {"Lint Key", "The Lost Keys", IsleKind::Key, V{{3700, 5388}, {3790, 5353}}, W{32, 26}, {0, 1}, 1.0f},
        {"Coin Key", "The Lost Keys", IsleKind::Key, V{{5080, 4850}}, W{45}, {1, 1}, 1.1f},

        // Sandbars where the Cedar River's delta meets the sea.
        {"Confluence Bar", "", IsleKind::Barrier, V{{180, 7230}, {420, 7260}, {620, 7200}}, W{25, 45, 25}, {0, 1}, 2.0f},
        {"Silt Bar", "", IsleKind::Barrier, V{{-520, 7130}, {-360, 7230}}, W{22, 30}, {0, 1}, 1.6f},

        // ---- The Outer Blanks: barrier islands off Saltmarsh County ----
        {"Blank Island", "The Outer Blanks", IsleKind::Barrier,
         V{{6520, -3500}, {6800, -2900}, {6980, -2250}, {7080, -1550}, {7110, -900}}, W{55, 90, 110, 100, 70}, {1, 0},
         7.0f},
        // Drumstick-shaped: wide at the inlet end, where the ebb shoal feeds it.
        {"Hat-Trick Island", "The Outer Blanks", IsleKind::Barrier, V{{7130, -700}, {7150, -250}, {7130, 120}},
         W{60, 95, 170}, {1, 0}, 6.0f},
        // Halcyon Inlet (y ~150..520) lets the port's ships out to sea.
        {"Okay-Coke Island", "The Outer Blanks", IsleKind::Barrier,
         V{{7110, 520}, {7140, 1150}, {7040, 1850}, {6800, 2600}, {6430, 3300}, {6020, 3850}},
         W{130, 110, 100, 95, 85, 55}, {1, 0.3f}, 8.0f},

        // ---- Lake Kaskaw: the Many-Two Islands on the drowned escarpment ----
        {"Eager Beaver Island", "The Many-Two Islands", IsleKind::Bluff,
         V{{2950, -2350}, {3250, -2750}, {3550, -3150}, {3800, -3500}}, W{260, 420, 380, 200}, {-1, -0.6f}, 22.0f},
        {"North Many-Two Island", "The Many-Two Islands", IsleKind::Bluff, V{{2350, -3850}, {2600, -4050}},
         W{190, 150}, {-1, -0.6f}, 18.0f},
        {"South Many-Two Island", "The Many-Two Islands", IsleKind::Bluff, V{{2800, -800}, {2980, -1020}},
         W{150, 120}, {-1, -0.6f}, 14.0f},
        {"Gull Rock", "The Many-Two Islands", IsleKind::Rock, V{{4150, -3900}}, W{45}, {0, 0}, 9.0f},
        // In the Narrows: a car-free island of fudge shops and horse carts.
        {"Snack Island", "", IsleKind::Bluff, V{{1330, -6950}, {1450, -7120}}, W{110, 90}, {-1, 0}, 16.0f},

        // ---- Off the Ironback coast ----
        {"Hermit's Thumb", "", IsleKind::Rock, V{{-7080, -950}, {-7150, -750}}, W{95, 70}, {0, 0}, 38.0f},
        {"The Molars", "", IsleKind::Rock, V{{-7120, 300}}, W{40}, {0, 0}, 26.0f},
        {"The Molars", "", IsleKind::Rock, V{{-7180, 420}}, W{32}, {0, 0}, 22.0f},
        {"The Molars", "", IsleKind::Rock, V{{-7090, 520}}, W{28}, {0, 0}, 18.0f},
        {"Widowmaker Stack", "", IsleKind::Rock, V{{-5900, 3500}}, W{35}, {0, 0}, 30.0f},
    });
    return list;
}

} // namespace sandbox::islandshape
