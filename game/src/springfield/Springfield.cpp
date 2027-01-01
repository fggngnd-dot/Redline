#include "Springfield.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <glm/glm.hpp>
#include <map>
#include <sstream>

namespace sandbox::springfield {

namespace {

struct Street {
    bool alongX = true;
    int line = 0, from = 0, to = 0, kind = 2;
    std::string name;
};

struct Data {
    std::vector<Street> streets;
    std::map<std::pair<int, int>, std::vector<int>> onLine; // (axis, line) -> streets
    int n = 0;                // heights per side
    float cell = 40.0f;
    std::vector<float> relief; // metres above the valley floors near it
};

// The real land leans: 80 m lower at the James River than at the square. The game's streets are all at one
// height, so what's kept is each hill over its own valley: the height above a smooth floor through the lows.
std::vector<float> reliefOf(const std::vector<int16_t>& h, int n)
{
    std::vector<float> floor(h.begin(), h.end()), next(floor.size());
    auto pass = [&](int r, bool lowest) { // along x, then z
        for (int axis = 0; axis < 2; ++axis) {
            for (int b = 0; b < n; ++b)
                for (int a = 0; a < n; ++a) {
                    float v = lowest ? 1e9f : 0.0f;
                    int c = 0;
                    for (int k = std::max(a - r, 0); k <= std::min(a + r, n - 1); ++k, ++c) {
                        const float s = floor[axis == 0 ? size_t(b * n + k) : size_t(k * n + b)];
                        v = lowest ? std::min(v, s) : v + s;
                    }
                    next[axis == 0 ? size_t(b * n + a) : size_t(a * n + b)] = lowest ? v : v / float(c);
                }
            floor.swap(next);
        }
    };
    pass(30, true); // 1.2 km either way
    pass(20, false);
    pass(20, false);
    std::vector<float> out(floor.size());
    for (size_t i = 0; i < out.size(); ++i) {
        const float d = (float(h[i]) - floor[i]) * 0.1f;
        out[i] = 0.6f + (d > 0.0f ? d : d * 0.08f); // creeks sit just under the fields, never under the water table
    }
    return out;
}

const Data& data()
{
    static const Data d = [] {
        Data out;
        std::ifstream f(redline::assetPath("maps/springfield.txt"));
        std::string text;
        while (std::getline(f, text)) {
            if (text.rfind("street ", 0) != 0)
                continue;
            std::istringstream in(text.substr(7));
            Street s;
            char axis = 'x';
            if (!(in >> axis >> s.line >> s.from >> s.to >> s.kind))
                continue;
            in >> std::ws;
            std::getline(in, s.name);
            if (!s.name.empty() && s.name.back() == '\r')
                s.name.pop_back();
            s.alongX = axis == 'x';
            out.onLine[{s.alongX ? 0 : 1, s.line}].push_back(int(out.streets.size()));
            out.streets.push_back(std::move(s));
        }
        std::ifstream g(redline::assetPath("maps/springfield.heights"), std::ios::binary);
        int32_t n = 0;
        g.read(reinterpret_cast<char*>(&n), 4);
        if (g && n > 1 && n < 4096) {
            std::vector<int16_t> h(size_t(n) * size_t(n));
            g.read(reinterpret_cast<char*>(h.data()), std::streamsize(h.size() * 2));
            if (g) {
                out.n = n;
                out.relief = reliefOf(h, n);
            }
        }
        if (out.streets.empty() || out.n == 0)
            redline::log::warn("Springfield's map is missing (assets/maps/springfield.txt and .heights)");
        return out;
    }();
    return d;
}

std::string nameOn(int axis, int line, int i)
{
    const auto it = data().onLine.find({axis, line - kSquareLine});
    if (it == data().onLine.end())
        return "";
    const int k = i - kSquareLine;
    int best = -1, bestD = 40; // a gap in it still goes by the street's name
    for (int s : it->second) {
        const Street& st = data().streets[size_t(s)];
        const int d = k < st.from ? st.from - k : k >= st.to ? k - st.to + 1 : 0;
        if (d < bestD) {
            bestD = d;
            best = s;
        }
    }
    return best < 0 ? "" : data().streets[size_t(best)].name;
}

} // namespace

const std::vector<District>& districts()
{
    // Neighbourhoods as the city names them, by the streets round them. Lines: x -17 Kansas Expressway, 0 Boonville
    // and South, 13 to 15 National, 26 Glenstone; z -35 Kearney, -23 Commercial, -5 Chestnut Expressway, 12 Grand,
    // 29 to 31 Sunshine, 54 Battlefield, 78 Republic. The first outline a block is in counts.
    using K = DistrictKind;
    auto box = [](float x0, float z0, float x1, float z1) {
        return std::vector<glm::vec2>{{x0, z0}, {x1, z0}, {x1, z1}, {x0, z1}};
    };
    static const std::vector<District> list = {
        {"square", "Park Central Square", K::Midrise, 0.62f, box(-2, -2, 2, 2)},
        {"downtown", "Downtown", K::Midrise, 0.5f, box(-5, -5, 6, 5)},
        {"cstreet", "Commercial Street", K::Neighbour, 0.42f, box(-5, -24, 6, -22)},
        {"jordan", "Jordan Valley", K::Industrial, 0.32f, box(6, -5, 13, 0)},
        {"westrail", "Frisco Yards", K::Industrial, 0.3f, box(-45, -30, -17, -26)},
        {"eastworks", "Partnership Park", K::Industrial, 0.3f, box(35, -26, 58, -7)},
        {"campus", "University", K::Neighbour, 0.42f, box(4, 5, 13, 12)},
        {"kearney", "Kearney Street", K::Neighbour, 0.32f, box(-30, -36, 35, -34)},
        {"glenstone", "Glenstone Avenue", K::Neighbour, 0.32f, box(25, -36, 27, 58)},
        {"sunshine", "Sunshine Street", K::Neighbour, 0.32f, box(-30, 28, 35, 31)},
        {"battlefield", "Battlefield Road", K::Neighbour, 0.34f, box(-20, 53, 40, 56)},
        {"campbell", "South Campbell", K::Neighbour, 0.32f, box(-5, 31, -3, 80)},
        {"grantbeach", "Grant Beach", K::Bungalow, 0.29f, box(-17, -23, 0, -5)},
        {"midtown", "Midtown", K::Bungalow, 0.29f, box(0, -23, 15, -5)},
        {"woodland", "Woodland Heights", K::Bungalow, 0.28f, box(-17, -35, 3, -23)},
        {"robberson", "Robberson", K::Bungalow, 0.27f, box(3, -35, 26, -23)},
        {"weller", "Weller", K::Bungalow, 0.28f, box(15, -23, 26, -5)},
        {"doling", "Doling Park", K::Bungalow, 0.25f, box(-17, -56, 26, -35)},
        {"watkins", "Tom Watkins", K::Bungalow, 0.26f, box(-50, -35, -17, -17)},
        {"westside", "Heart of the Westside", K::Bungalow, 0.27f, box(-50, -17, -17, 0)},
        {"westcentral", "West Central", K::Bungalow, 0.29f, box(-17, -5, -2, 12)},
        {"bissett", "Westside", K::Bungalow, 0.26f, box(-50, 0, -17, 12)},
        {"rountree", "Rountree", K::Bungalow, 0.29f, box(13, 0, 26, 19)},
        {"bingham", "Bingham", K::Bungalow, 0.27f, box(26, -23, 45, 0)},
        {"fassnight", "Fassnight", K::Bungalow, 0.27f, box(-17, 12, -3, 29)},
        {"phelps", "Phelps Grove", K::Bungalow, 0.28f, box(-3, 5, 13, 29)},
        {"delaware", "Delaware", K::Bungalow, 0.27f, box(13, 19, 26, 31)},
        {"oakgrove", "Oak Grove", K::Bungalow, 0.26f, box(26, 0, 59, 31)},
        {"marktwain", "Mark Twain", K::Bungalow, 0.26f, box(-17, 29, -3, 55)},
        {"seminole", "Seminole Holland", K::Bungalow, 0.26f, box(-3, 29, 13, 55)},
        {"meador", "Meador Park", K::Bungalow, 0.26f, box(13, 31, 26, 55)},
        {"southern", "Southern Hills", K::Bungalow, 0.24f, box(26, 31, 59, 55)},
        {"younglilly", "Young Lilly", K::Bungalow, 0.25f, box(-50, 12, -17, 45)},
        {"parkcrest", "Parkcrest", K::Bungalow, 0.25f, box(-17, 55, -3, 80)},
        {"primrose", "Primrose", K::Bungalow, 0.26f, box(-3, 55, 26, 80)},
        {"galloway", "Galloway", K::Bungalow, 0.24f, box(26, 55, 59, 82)},
        {"southside", "South Springfield", K::Bungalow, 0.23f, box(-99, 45, 99, 99)},
        {"outskirts", "Greene County", K::Bungalow, 0.22f, box(-99, -99, 99, 99)},
    };
    return list;
}

const std::vector<int>& changeYears()
{
    static const std::vector<int> years = {1910, 1914, 1924, 1930, 1941, 1949, 1953, 1955, 1960, 1965, 1968, 1970, 1980, 1990, 2001};
    return years;
}

std::string streetAlongX(int lineZ, int bx) { return nameOn(0, lineZ, bx); }
std::string streetAlongZ(int lineX, int bz) { return nameOn(1, lineX, bz); }

Map::Map(int year) : m_year(year)
{
    const Data& d = data();
    const size_t cells = size_t(kBlocks) * size_t(kBlocks);
    m_x.assign(cells + size_t(kBlocks), 0);
    m_z.assign(cells + size_t(kBlocks), 0);
    m_ground.assign(cells, uint8_t(Ground::Country));
    m_district.assign(cells, -1);
    m_density.assign(cells, 0.0f);
    m_flat.assign(cells, 0.0f);
    if (d.streets.empty() || d.n == 0)
        return;
    m_ok = true;
    for (const Street& s : d.streets)
        for (int i = std::max(s.from + kSquareLine, 0); i < std::min(s.to + kSquareLine, kBlocks); ++i) {
            const int l = s.line + kSquareLine;
            if (l > 0 && l < kBlocks)
                (s.alongX ? m_x : m_z)[line(l, i)] = uint8_t(s.kind);
        }
    classify();

    // The freeways, one centre line each (from the Census: tools/springfield/bake_map.py's "freeway" lines).
    // I-44 opened in sections through 1965; US 65 as a freeway in the 1960s; James River Freeway from the 1970s.
    if (m_year == 0 || m_year >= 1965)
        m_freeways.push_back({"Interstate 44", "I-44", 2,
                              {{-10000, 520}, {-8700, 60}, {-8290, -420}, {-4700, -4420}, {-4300, -4580}, {9000, -4590}, {10000, -4720}}});
    if (m_year == 0 || m_year >= 1968)
        m_freeways.push_back({"Schoolcraft Freeway", "US 65", 2,
                              {{5970, -10000}, {5970, -5400}, {5940, -2000}, {5830, 1500}, {5960, 3300}, {5960, 7900}, {5100, 9400}, {5080, 10000}}});
    if (m_year == 0 || m_year >= 1980)
        m_freeways.push_back({"James River Freeway", "US 60", 2,
                              {{-10000, 5080}, {-9000, 5440}, {-7550, 5460}, {-7200, 5560}, {-5250, 7300}, {-4900, 7380}, {-2350, 7380},
                               {-1200, 8200}, {-900, 8230}, {1500, 7420}, {2300, 7400}, {3650, 7720}, {4400, 8650}, {5300, 9000}}});
}

void Map::classify()
{
    // Town is where the streets are close together: a block with a street on most of its sides and more round it.
    // In the 1950s the city stopped about at Kearney, Glenstone, Sunshine and the west side's rail yards
    // (66,731 people in 1950, 95,865 in 1960: US Census), the rest being farms along the section roads.
    const bool early = m_year > 0 && m_year < 1965;
    std::vector<uint8_t> town(m_ground.size(), 0);
    for (int bz = 2; bz < kBlocks - 2; ++bz)
        for (int bx = 2; bx < kBlocks - 2; ++bx) {
            if (early && (bx < kSquareLine - 32 || bx >= kSquareLine + 27 || bz < kSquareLine - 37 || bz >= kSquareLine + 31))
                continue;
            const int sides = (m_x[line(bz, bx)] != 0) + (m_x[line(bz + 1, bx)] != 0) + (m_z[line(bx, bz)] != 0) + (m_z[line(bx + 1, bz)] != 0);
            int round = 0;
            for (int j = -2; j <= 2; ++j)
                for (int i = -2; i <= 2; ++i)
                    round += (m_x[line(bz + j, bx + i)] != 0) + (m_z[line(bx + i, bz + j)] != 0);
            town[at(bx, bz)] = sides >= 1 && round >= 14; // of 50
        }
    // No lone blocks, no one-block holes.
    for (int pass = 0; pass < 2; ++pass) {
        const std::vector<uint8_t> was = town;
        for (int bz = 1; bz < kBlocks - 1; ++bz)
            for (int bx = 1; bx < kBlocks - 1; ++bx) {
                int n = 0;
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i)
                        n += (i || j) && was[at(bx + i, bz + j)];
                town[at(bx, bz)] = was[at(bx, bz)] ? n >= 3 : n >= 7;
            }
    }
    // Real parks (Springfield-Greene County Park Board), by the blocks they cover: x0 z0 x1 z1 from the square.
    static const int parks[][5] = {
        {-3, -47, 1, -44, 1882},   // Doling Park, on its spring lake
        {5, -21, 8, -19, 1930},    // Silver Springs Park
        {-9, -9, -7, -7, 1910},    // Grant Beach Park
        {2, 23, 6, 25, 1914},      // Phelps Grove Park
        {-5, 16, -2, 19, 1924},    // Fassnight Park
        {3, -4, 6, -2, 2001},      // Jordan Valley Park
        {-14, 36, -8, 41, 1970},   // Nathanael Greene Park
        {30, 53, 33, 57, 1990},    // Sequiota Park, by its cave
        {24, 40, 26, 43, 1960},    // Meador Park
    };
    for (int bz = 0; bz < kBlocks; ++bz)
        for (int bx = 0; bx < kBlocks; ++bx) {
            if (!town[at(bx, bz)])
                continue;
            const glm::vec2 c(float(bx - kSquareLine) + 0.5f, float(bz - kSquareLine) + 0.5f);
            const auto& all = districts();
            for (size_t k = 0; k < all.size(); ++k)
                if (shytown::pointInPolygon(all[k].poly, c)) {
                    m_district[at(bx, bz)] = int8_t(k);
                    m_density[at(bx, bz)] = all[k].density;
                    break;
                }
            bool park = false;
            for (const auto& p : parks)
                park = park || ((m_year == 0 || m_year >= p[4]) && c.x > float(p[0]) && c.x < float(p[2]) && c.y > float(p[1]) && c.y < float(p[3]));
            m_ground[at(bx, bz)] = uint8_t(park ? Ground::Park : Ground::Town);
        }
    // Where the ground is held level: the town and a block round it, easing into the hills over the next few.
    for (size_t i = 0; i < town.size(); ++i)
        m_flat[i] = town[i] ? 1.0f : 0.0f;
    std::vector<float> next = m_flat;
    for (int pass = 0; pass < 7; ++pass) {
        for (int bz = 0; bz < kBlocks; ++bz)
            for (int bx = 0; bx < kBlocks; ++bx) {
                float most = 0.0f, sum = 0.0f;
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i) {
                        const float v = m_flat[at(std::clamp(bx + i, 0, kBlocks - 1), std::clamp(bz + j, 0, kBlocks - 1))];
                        most = std::max(most, v);
                        sum += v;
                    }
                const float v = m_flat[at(bx, bz)];
                next[at(bx, bz)] = pass < 2 ? most : v >= 1.0f ? 1.0f : std::max(sum / 9.0f, v);
            }
        m_flat = next;
    }
}

int Map::maxFloors(int bx, int bz) const
{
    // Low, but for the middle: Heer's and the Woodruff Building round the square (6 to 10 floors), the few towers of
    // the 1960s to 1980s since (Park Central, Hammons Tower's 22 in 1987).
    const int x = bx - kSquareLine, z = bz - kSquareLine;
    const int d = std::max(x < 0 ? -x - 1 : x, z < 0 ? -z - 1 : z);
    if (d <= 1)
        return m_year == 0 || m_year >= 1965 ? 8 : 6;
    if (d <= 3)
        return 4;
    return d <= 5 ? 3 : 2;
}

float Map::height(glm::vec2 p) const
{
    const Data& d = data();
    if (!m_ok)
        return 0.0f;
    auto sample = [](const auto& v, int n, glm::vec2 g) {
        g = glm::clamp(g, glm::vec2(0.0f), glm::vec2(float(n) - 1.001f));
        const int x = int(g.x), z = int(g.y);
        const glm::vec2 f = g - glm::vec2(float(x), float(z));
        const auto* r = &v[size_t(z) * size_t(n) + size_t(x)];
        return glm::mix(glm::mix(float(r[0]), float(r[1]), f.x), glm::mix(float(r[n]), float(r[n + 1]), f.x), f.y);
    };
    const float half = 0.5f * float(kBlocks) * kPitch;
    const float land = sample(d.relief, d.n, (p + glm::vec2(half)) / d.cell);
    const float flat = sample(m_flat, kBlocks, (p + glm::vec2(half)) / kPitch - glm::vec2(0.5f));
    const float t = std::clamp(1.0f - flat, 0.0f, 1.0f);
    return land * t * t * (3.0f - 2.0f * t);
}

} // namespace sandbox::springfield
