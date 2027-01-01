#include "ShyTown.h"
#include "Random.h"

namespace sandbox::shytown {

namespace {
using V = std::vector<glm::vec2>;
using K = DistrictKind;
} // namespace

const std::vector<District>& districts()
{
    // Outlines straight from the map draft. Density is how tall and packed
    // the blocks are; the kind picks the building types.
    static const std::vector<District> list = {
        {"kowal", "Kowal Park", K::Bungalow, 0.26f, V{{150, 0}, {430, 0}, {430, 240}, {150, 240}}},
        {"edgemere", "Edgemere", K::Midrise, 0.5f, V{{560, 0}, {1000, 0}, {1000, 95}, {560, 95}}},
        {"devour", "Devour Avenue", K::Bungalow, 0.34f, V{{430, 0}, {560, 0}, {560, 95}, {430, 95}}},
        {"lincolnsq", "Lincoln Squared", K::Neighbour, 0.36f, V{{430, 95}, {610, 95}, {610, 170}, {430, 170}}},
        {"upturn", "Upturn", K::Midrise, 0.5f, V{{610, 95}, {1000, 95}, {1000, 170}, {610, 170}}},
        {"ivy", "Ivy Heights", K::Neighbour, 0.42f, V{{430, 170}, {1000, 170}, {1000, 330}, {430, 330}}},
        {"logan", "Logan Fields", K::Neighbour, 0.34f, V{{250, 240}, {430, 240}, {430, 400}, {250, 400}}},
        {"cragmore", "Cragmore", K::Bungalow, 0.27f, V{{100, 240}, {250, 240}, {250, 520}, {100, 520}}},
        {"wicker", "Wicker Row", K::Neighbour, 0.45f, V{{430, 330}, {540, 330}, {560, 440}, {560, 560}, {430, 560}}},
        {"kesler", "Kesler Park", K::Neighbour, 0.33f, V{{250, 400}, {430, 400}, {430, 560}, {250, 560}}},
        {"linden", "Linden Park", K::Midrise, 0.52f,
         V{{540, 330}, {1000, 330}, {1000, 400}, {730, 400}, {730, 440}, {560, 440}}},
        {"rivermark", "Rivermark", K::Midrise, 0.78f, V{{560, 440}, {650, 440}, {650, 560}, {560, 560}}},
        {"mile", "The Mile", K::Downtown, 0.95f, V{{650, 440}, {730, 440}, {730, 560}, {650, 560}}},
        {"gold", "Gold Shore", K::Midrise, 0.72f, V{{730, 400}, {1000, 400}, {1000, 560}, {730, 560}}},
        {"oakview", "Oakview", K::Bungalow, 0.28f,
         V{{60, 520}, {250, 520}, {250, 560}, {200, 560}, {200, 720}, {60, 720}}},
        {"austen", "Austen", K::Bungalow, 0.3f, V{{200, 560}, {290, 560}, {290, 690}, {200, 690}}},
        {"garfield", "Garfield Flats", K::Neighbour, 0.34f, V{{290, 560}, {430, 560}, {430, 635}, {290, 635}}},
        {"lawnview", "Lawnview", K::Neighbour, 0.32f, V{{290, 635}, {430, 635}, {430, 690}, {290, 690}}},
        {"westgate", "West Gate", K::Midrise, 0.62f, V{{430, 560}, {565, 560}, {565, 690}, {430, 690}}},
        {"ring", "The Ring", K::Downtown, 1.0f, V{{565, 560}, {1000, 560}, {1000, 690}, {565, 690}}},
        {"southring", "South Ring", K::Midrise, 0.74f, V{{565, 690}, {1000, 690}, {1000, 810}, {565, 810}}},
        {"lantern", "Lantern Quarter", K::Neighbour, 0.46f, V{{480, 690}, {565, 690}, {565, 840}, {480, 840}}},
        {"pilsner", "Pilsner", K::Neighbour, 0.4f, V{{390, 690}, {480, 690}, {480, 840}, {390, 840}}},
        {"villita", "La Villita", K::Neighbour, 0.36f, V{{300, 690}, {390, 690}, {390, 840}, {300, 840}}},
        {"cisney", "Cisney", K::Neighbour, 0.32f,
         V{{60, 720}, {200, 720}, {200, 690}, {300, 690}, {300, 880}, {60, 880}}},
        {"bridgehill", "Bridgehill", K::Neighbour, 0.35f, V{{400, 840}, {565, 840}, {565, 960}, {400, 960}}},
        {"stockyards", "Stockyards", K::Industrial, 0.32f,
         V{{250, 880}, {300, 880}, {300, 840}, {400, 840}, {400, 1030}, {250, 1030}}},
        {"bronze", "Bronze Hill", K::Neighbour, 0.38f, V{{565, 810}, {1000, 810}, {1000, 980}, {565, 980}}},
        {"ashgrove", "Ashgrove", K::Bungalow, 0.29f,
         V{{400, 960}, {520, 960}, {520, 1110}, {360, 1110}, {360, 1030}, {400, 1030}}},
        {"chatterham", "Chatterham", K::Bungalow, 0.29f,
         V{{520, 960}, {565, 960}, {565, 980}, {640, 980}, {640, 1110}, {520, 1110}}},
        {"midway", "Midway Park", K::Neighbour, 0.4f, V{{640, 980}, {1000, 980}, {1000, 1110}, {640, 1110}}},
        {"jackson", "Jackson Shore", K::Neighbour, 0.33f, V{{640, 1110}, {1000, 1110}, {1000, 1220}, {640, 1220}}},
        {"southfield", "Southfield", K::Bungalow, 0.27f, V{{180, 1030}, {360, 1030}, {360, 1170}, {180, 1170}}},
        {"archway", "Archway", K::Bungalow, 0.26f,
         V{{180, 1170}, {360, 1170}, {360, 1110}, {500, 1110}, {500, 1260}, {360, 1260}, {360, 1400}, {180, 1400}}},
        {"beverly", "Beverly Chills", K::Bungalow, 0.22f, V{{360, 1260}, {500, 1260}, {500, 1400}, {360, 1400}}},
        {"pullbrook", "Pullbrook", K::Neighbour, 0.3f, V{{500, 1110}, {640, 1110}, {640, 1220}, {500, 1220}}},
        {"steel", "Steel Harbor", K::Industrial, 0.3f, V{{500, 1220}, {1000, 1220}, {1000, 1400}, {500, 1400}}},
    };
    return list;
}

int landmarkYear(LandmarkId id)
{
    // Tallest buildings: en.wikipedia.org/wiki/List_of_tallest_buildings_in_Chicago. Museums, ballparks,
    // the library, Cloud Gate: en.wikipedia.org/wiki/Timeline_of_Chicago_history. The pier:
    // wttw.com/navypier/timeline.
    switch (id) {
    case LandmarkId::WheeliesTower: return 1974;      // Willis (Sears) Tower
    case LandmarkId::HandcuffTower: return 1969;      // John Hancock Center
    case LandmarkId::WrigglyBuilding: return 1922;    // Wrigley Building (the city's tallest from 1922)
    case LandmarkId::TribulationTower: return 1925;   // Tribune Tower
    case LandmarkId::WashingtomeLibrary: return 1991; // Harold Washington Library
    case LandmarkId::TheLegume: return 2006;          // Cloud Gate
    case LandmarkId::CourtlandFountain: return 1927;  // Buckingham Fountain
    case LandmarkId::NavelPier: return 1916;          // Municipal (Navy) Pier; its wheel is really 1995
    case LandmarkId::FieldMuseum: return 1921;
    case LandmarkId::SheddingAquarium: return 1930;
    case LandmarkId::AddledPlanetarium: return 1930;
    case LandmarkId::WrigglyField: return 1914;       // Weeghman Park, now Wrigley Field
    case LandmarkId::ShoulderField: return 1924;      // Soldier Field
    // Drawn like Byron or Braidwood, dated as Illinois's first, Dresden 1 (en.wikipedia.org/wiki/Dresden_Generating_Station).
    case LandmarkId::KaskawPoint: return 1960;
    case LandmarkId::MarinaPity: return 1964;         // Marina City
    default: return 0;
    }
}

// Shy Town's past years follow its real model's:
// - The L: the South Side Rapid Transit opened in 1892.
// - Expressways: the Edens opened December 20, 1951, the first; the tollways
//   in 1958. The lakefront drive was a boulevard through the parks from the
//   1880s (the Outer Drive, 1937, only widened it). State roads were paved from
//   the 1918 bond issue on. (Chicago Public Library, "Connecting Chicago for
//   over 70 years: expressways"; Encyclopedia of Chicago, "Expressways".)
// - Heights: none of the 1871 city stood over six or seven storeys (brick and
//   stone downtown, wood everywhere else). In 1893 the city set a 130 ft limit
//   (10-12 storeys), then moved it between 200 and 260 ft; from 1923 zoning
//   let a building rise past that cornice in an occupied tower of limited
//   volume, stepped back, which gave the 1920s towers of 30-40 storeys.
//   (Skyscraper Museum, "Chicago Jumbos and Super Jumbos"; Chicago Detours,
//   "1920s towers of downtown Chicago".) From 1930 main's rule in World.cpp
//   takes over (World::planBlock).
bool elIn(int year) { return year == 0 || year >= 1892; }
bool expresswaysIn(int year) { return year == 0 || year >= 1951; }
bool tollwaysIn(int year) { return year == 0 || year >= 1958; }
bool parkwayIn(int year) { return year == 0 || year >= 1880; }
bool highwaysIn(int year) { return year == 0 || year >= 1918; }
bool setbacksIn(int year) { return year >= 1923 && year < 1957; }
// In 1871 "more than two-thirds of the structures" were entirely wood (balloon-frame
// cottages, shops and sheds under tar or shingle roofs), with brick and stone blocks
// downtown; "all of the city's sidewalks and many roads" were wood too. The rebuilt city
// was held to brick and stone (Wikipedia, "Great Chicago Fire"; National Geographic
// Education, "Chicago Fire of 1871 and the Great Rebuilding").
bool woodenCity(int year) { return year != 0 && year < 1872; }

bool woodenLot(int year, uint64_t lotSeed, float density)
{
    // By district: the business core south of the river was brick, stone and cast iron, four and five
    // storeys (Lake Street's wholesale blocks, the "marble fronts" of State Street); frame shops and cottages
    // crowded in around it and filled the outer wards.
    const float wood = density >= 0.85f ? 0.04f : density >= 0.7f ? 0.15f : density >= 0.55f ? 0.5f : 0.9f;
    return woodenCity(year) && Random(hashOf(lotSeed, 1871)).chance(wood);
}

bool businessCore(int year, float density) { return woodenCity(year) && density >= 0.7f; }

int heightLimitFloors(int year, uint64_t seed)
{
    if (year == 0 || year >= 1930)
        return 0;
    Random rng(hashOf(seed, 1893));
    if (year < 1885)
        return rng.chance(0.06f) ? 6 + rng.range(0, 1) : 3 + rng.range(0, 2); // the odd hotel or business block of six or seven
    if (year < 1893)
        return rng.chance(0.1f) ? 12 + rng.range(0, 4) : 6 + rng.range(0, 4); // the first skyscrapers
    if (year < 1923)
        return 10 + rng.range(0, 6);
    // Over the cornice line (about 22 storeys) only on a few lots: a tower.
    return rng.chance(0.08f) ? 30 + rng.range(0, 10) : 0;
}

const std::vector<LandmarkSite>& landmarks()
{
    // Centres from the map draft where it places them; sizes are true to the
    // real buildings they parody where a block allows.
    static const std::vector<LandmarkSite> list = {
        {LandmarkId::WheeliesTower, "Sentinel Tower", {577, 625}, {130, 130}},
        {LandmarkId::HandcuffTower, "Streeter Tower", {713, 490}, {60, 60}},
        {LandmarkId::WrigglyBuilding, "Clocktower Building", {745, 553}, {60, 60}},
        {LandmarkId::TribulationTower, "Herald Tower", {761, 553}, {60, 60}},
        {LandmarkId::WashingtomeLibrary, "Shy Town Central Library", {649, 649}, {60, 60}},
        {LandmarkId::TheLegume, "The Mirror", {777, 601}, {60, 60}},
        {LandmarkId::CourtlandFountain, "Courtland Fountain", {793, 649}, {60, 60}},
        {LandmarkId::NavelPier, "Navel Pier", {857, 585}, {470, 60}},
        {LandmarkId::FieldMuseum, "Shy Town Museum of Natural History", {777, 729}, {60, 60}},
        {LandmarkId::SheddingAquarium, "Lakefront Aquarium", {825, 713}, {60, 60}},
        {LandmarkId::AddledPlanetarium, "Shy Town Planetarium", {841, 729}, {60, 60}},
        {LandmarkId::WrigglyField, "Lakeview Field", {601, 257}, {130, 130}},
        {LandmarkId::ShoulderField, "Lakefront Stadium", {785, 769}, {130, 130}},
        // Out on the shore east of the city: ~650 x 520 m inside its fence, like Byron or Braidwood.
        // North bank of the Kessick, one block east of the Crimson Line subway (x 704): two blocks.
        {LandmarkId::MarinaPity, "Marina Towers", {721, 553}, {130, 60}},
        {LandmarkId::KaskawPoint, "Kaskaw Point Nuclear Generating Station", {1790, 880}, {650, 520}},
    };
    return list;
}

const std::vector<ElLine>& elLines()
{
    static const std::vector<ElLine> list = {
        {"The Ring loop", {}, V{{608, 592}, {752, 592}, {752, 672}, {608, 672}, {608, 592}}},
        {"Crimson Line north", {}, V{{704, 592}, {704, 450}, {688, 330}, {656, 170}, {624, -20}}},
        {"Crimson Line south", {}, V{{688, 672}, {688, 704}, {608, 768}, {608, 1180}}},
        {"Blue Line northwest", {}, V{{608, 624}, {520, 544}, {352, 392}, {200, 230}, {96, 110}}},
        {"Blue Line west", {}, V{{608, 640}, {64, 640}}},
        {"Green Line west", {}, V{{608, 608}, {64, 608}}},
        {"Green Line south", {}, V{{736, 672}, {720, 960}, {512, 1056}}},
        {"Green Line east branch", {}, V{{720, 960}, {816, 1040}}},
        {"Brown Line", {}, V{{640, 592}, {608, 480}, {480, 336}, {368, 160}, {304, 64}}},
        {"Orange Line", {}, V{{752, 672}, {624, 768}, {480, 864}, {272, 1072}}},
        {"Pink Line", {}, V{{608, 656}, {480, 704}, {304, 768}, {128, 800}}},
    };
    return list;
}

const std::vector<Park>& parks()
{
    static const std::vector<Park> list = {
        {{330, 470}, {42, 30}}, {{300, 625}, {30, 22}}, {{855, 1060}, {30, 45}}, {{320, 1310}, {42, 30}},
        {{260, 115}, {30, 20}}, {{470, 920}, {16, 12}}, {{30, 420}, {40, 130}}, {{560, 95}, {30, 18}},
    };
    return list;
}

const std::vector<glm::vec2>& lakeShore()
{
    static const V shore = {{720, 0},   {735, 120}, {760, 260}, {790, 400},  {808, 500},  {805, 560},
                            {810, 700}, {830, 820}, {860, 950}, {890, 1080}, {930, 1180}, {1000, 1240}};
    return shore;
}

const std::vector<std::vector<glm::vec2>>& rivers()
{
    // The Kessick River runs straight along the street grid downtown (its
    // banks are the riverside drives), then winds off as in the draft.
    // 569.4 is the middle of a block row/column (a block's centre sits
    // 9.44 map units past a street line).
    constexpr float c = 569.44f;
    static const std::vector<V> list = {
        V{{830, c}, {c, c}},                                                                        // main stem
        V{{c, c}, {c, 500}, {548, 455}, {512, 360}, {455, 250}, {425, 120}, {405, -50}},           // north branch
        V{{c, c}, {c, 745}, {545, 800}, {500, 850}, {420, 880}, {300, 950}, {180, 1000}, {-50, 1045}}, // south branch
        V{{975, 1228}, {850, 1290}, {720, 1330}, {600, 1420}},                                     // Calder River
    };
    return list;
}

bool pointInPolygon(const std::vector<glm::vec2>& poly, glm::vec2 p)
{
    bool inside = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const glm::vec2 a = poly[i], b = poly[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)
            inside = !inside;
    }
    return inside;
}

} // namespace sandbox::shytown
