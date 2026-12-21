#include "Population.h"

#include "Pedestrians.h"
#include "Random.h"
#include "ShyTown.h"
#include "World.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sstream>

namespace sandbox {

namespace {

const char* const kDistrictNames[] = {"downtown", "midrise", "neighbour", "bungalow", "industrial", "park", "town", "country"};
const char* const kStyleNames[] = {"office", "casual", "sporty", "older"};
const char* const kSceneNames[] = {"bench", "group", "loner", "worker", "argument", "busker", "play", "grass", "washer", "point"};
static_assert(sizeof(kDistrictNames) / sizeof(kDistrictNames[0]) == size_t(PopDistrict::Count));
static_assert(sizeof(kStyleNames) / sizeof(kStyleNames[0]) == size_t(LookStyle::Count));
static_assert(sizeof(kSceneNames) / sizeof(kSceneNames[0]) == size_t(PopScene::Count));

using Curve = std::array<float, kPopRows>; // one value per two-hour block, from midnight

struct DistrictCurves {
    Curve people, office, casual, sporty, older;
};

// Who's about, by the hour. Offices fill downtown on weekday hours, older
// people keep to the neighbourhoods and parks in the day, joggers come out
// early and after work, the industrial streets empty at night.
const DistrictCurves kCurves[] = {
    // downtown
    {{0.35f, 0.18f, 0.14f, 0.50f, 1.15f, 1.00f, 1.20f, 1.05f, 1.20f, 0.95f, 0.70f, 0.50f},
     {0.3f, 0.1f, 0.3f, 2.5f, 5.0f, 4.0f, 4.5f, 4.0f, 4.5f, 2.0f, 0.6f, 0.3f},
     {3.0f, 2.5f, 1.5f, 1.5f, 1.5f, 2.0f, 2.5f, 2.0f, 2.0f, 3.0f, 3.5f, 3.5f},
     {0.4f, 0.2f, 0.8f, 1.2f, 0.5f, 0.4f, 0.6f, 0.5f, 0.8f, 0.8f, 0.5f, 0.4f},
     {0.2f, 0.1f, 0.3f, 0.6f, 0.6f, 1.0f, 1.1f, 1.0f, 0.7f, 0.5f, 0.3f, 0.2f}},
    // midrise
    {{0.40f, 0.20f, 0.15f, 0.50f, 1.00f, 0.95f, 1.05f, 1.00f, 1.10f, 1.00f, 0.80f, 0.55f},
     {0.2f, 0.1f, 0.2f, 1.5f, 3.0f, 2.5f, 2.5f, 2.5f, 3.0f, 1.2f, 0.4f, 0.2f},
     {3.0f, 2.5f, 1.5f, 2.0f, 2.5f, 3.0f, 3.0f, 3.0f, 3.0f, 3.5f, 3.5f, 3.5f},
     {0.4f, 0.2f, 0.8f, 1.4f, 0.8f, 0.7f, 0.8f, 0.8f, 1.0f, 1.0f, 0.6f, 0.4f},
     {0.2f, 0.1f, 0.3f, 0.8f, 1.0f, 1.4f, 1.4f, 1.3f, 0.9f, 0.6f, 0.3f, 0.2f}},
    // neighbour
    {{0.30f, 0.12f, 0.10f, 0.40f, 0.80f, 0.85f, 0.90f, 0.95f, 1.00f, 0.95f, 0.70f, 0.45f},
     {0.1f, 0.0f, 0.1f, 1.2f, 1.5f, 0.6f, 0.6f, 0.6f, 1.2f, 0.6f, 0.2f, 0.1f},
     {3.0f, 2.5f, 1.5f, 2.0f, 3.0f, 3.0f, 3.0f, 3.0f, 3.5f, 3.5f, 3.5f, 3.0f},
     {0.4f, 0.2f, 0.8f, 1.5f, 1.0f, 0.8f, 1.0f, 1.2f, 1.2f, 1.0f, 0.6f, 0.4f},
     {0.2f, 0.1f, 0.3f, 1.0f, 1.5f, 2.0f, 2.0f, 1.8f, 1.2f, 0.8f, 0.4f, 0.2f}},
    // bungalow
    {{0.15f, 0.06f, 0.06f, 0.30f, 0.60f, 0.55f, 0.60f, 0.65f, 0.75f, 0.70f, 0.45f, 0.25f},
     {0.1f, 0.0f, 0.1f, 1.2f, 1.2f, 0.3f, 0.3f, 0.4f, 1.0f, 0.4f, 0.1f, 0.1f},
     {2.0f, 1.5f, 1.0f, 1.5f, 2.0f, 2.5f, 2.5f, 2.5f, 3.0f, 3.0f, 2.5f, 2.0f},
     {0.3f, 0.1f, 0.6f, 2.0f, 1.4f, 0.8f, 0.8f, 1.0f, 1.5f, 1.4f, 0.6f, 0.3f},
     {0.3f, 0.1f, 0.4f, 1.2f, 2.0f, 2.5f, 2.5f, 2.2f, 1.5f, 1.0f, 0.5f, 0.3f}},
    // industrial
    {{0.12f, 0.08f, 0.12f, 0.60f, 0.75f, 0.60f, 0.70f, 0.60f, 0.55f, 0.30f, 0.18f, 0.12f},
     {0.1f, 0.1f, 0.2f, 0.8f, 1.2f, 1.0f, 1.0f, 1.0f, 0.8f, 0.3f, 0.1f, 0.1f},
     {2.0f, 2.0f, 2.0f, 3.0f, 3.5f, 3.5f, 3.5f, 3.5f, 3.0f, 2.5f, 2.0f, 2.0f},
     {0.2f, 0.1f, 0.2f, 0.4f, 0.3f, 0.3f, 0.3f, 0.3f, 0.4f, 0.3f, 0.2f, 0.2f},
     {0.1f, 0.1f, 0.2f, 0.5f, 0.6f, 0.6f, 0.6f, 0.5f, 0.4f, 0.2f, 0.1f, 0.1f}},
    // park
    {{0.15f, 0.05f, 0.08f, 0.60f, 0.90f, 1.00f, 1.15f, 1.10f, 1.10f, 0.90f, 0.40f, 0.20f},
     {0.05f, 0.0f, 0.0f, 0.4f, 0.6f, 0.8f, 1.5f, 0.8f, 0.6f, 0.3f, 0.1f, 0.05f},
     {2.0f, 1.5f, 1.0f, 1.5f, 2.0f, 3.0f, 3.0f, 3.5f, 3.5f, 3.0f, 2.5f, 2.0f},
     {0.5f, 0.2f, 1.0f, 4.0f, 3.0f, 1.5f, 1.5f, 2.0f, 3.0f, 2.5f, 1.0f, 0.5f},
     {0.1f, 0.0f, 0.2f, 1.5f, 2.5f, 3.0f, 2.5f, 2.5f, 1.5f, 1.0f, 0.3f, 0.1f}},
    // town (the county towns)
    {{0.25f, 0.10f, 0.08f, 0.35f, 0.70f, 0.75f, 0.80f, 0.80f, 0.85f, 0.80f, 0.55f, 0.35f},
     {0.1f, 0.0f, 0.1f, 1.0f, 1.2f, 0.6f, 0.6f, 0.6f, 1.0f, 0.4f, 0.1f, 0.1f},
     {2.5f, 2.0f, 1.5f, 2.0f, 2.5f, 3.0f, 3.0f, 3.0f, 3.0f, 3.0f, 3.0f, 2.5f},
     {0.3f, 0.1f, 0.6f, 1.5f, 1.0f, 0.8f, 0.8f, 1.0f, 1.2f, 1.0f, 0.5f, 0.3f},
     {0.3f, 0.1f, 0.4f, 1.2f, 2.0f, 2.5f, 2.5f, 2.2f, 1.5f, 1.0f, 0.5f, 0.3f}},
    // country
    {{0.10f, 0.05f, 0.05f, 0.25f, 0.50f, 0.55f, 0.60f, 0.60f, 0.60f, 0.50f, 0.30f, 0.15f},
     {0.0f, 0.0f, 0.0f, 0.3f, 0.3f, 0.2f, 0.2f, 0.2f, 0.3f, 0.1f, 0.0f, 0.0f},
     {2.0f, 1.5f, 1.5f, 2.0f, 2.5f, 2.5f, 2.5f, 2.5f, 2.5f, 2.5f, 2.0f, 2.0f},
     {0.2f, 0.1f, 0.4f, 1.5f, 1.0f, 0.6f, 0.6f, 0.8f, 1.0f, 0.8f, 0.3f, 0.2f},
     {0.4f, 0.2f, 0.5f, 1.5f, 2.0f, 2.5f, 2.5f, 2.2f, 1.6f, 1.0f, 0.6f, 0.4f}},
};
static_assert(sizeof(kCurves) / sizeof(kCurves[0]) == size_t(PopDistrict::Count));

// How busy the roads are, by the hour (1 = midday, which the traffic checks
// run at). Traffic counts on real city streets: a morning peak at 7-9, a
// bigger evening one at 4-6, and a tenth of midday's cars at 3 AM; downtown
// keeps a late crowd, the industrial streets follow the shifts and empty at
// night, the parks' drives fill on weekend-style afternoons.
const Curve kCars[] = {
    {0.42f, 0.20f, 0.22f, 0.95f, 1.20f, 1.00f, 1.00f, 1.10f, 1.30f, 1.00f, 0.80f, 0.62f}, // downtown
    {0.36f, 0.16f, 0.20f, 1.00f, 1.15f, 1.00f, 1.00f, 1.10f, 1.28f, 0.95f, 0.70f, 0.52f}, // midrise
    {0.28f, 0.12f, 0.18f, 0.95f, 1.10f, 1.00f, 1.00f, 1.08f, 1.22f, 0.92f, 0.62f, 0.42f}, // neighbour
    {0.20f, 0.08f, 0.16f, 1.00f, 1.05f, 1.00f, 1.00f, 1.05f, 1.20f, 0.85f, 0.50f, 0.32f}, // bungalow
    {0.22f, 0.15f, 0.45f, 1.25f, 1.10f, 1.00f, 1.00f, 1.15f, 0.95f, 0.50f, 0.32f, 0.26f}, // industrial: shift changes at 6 and 2
    {0.18f, 0.08f, 0.10f, 0.50f, 0.85f, 1.00f, 1.00f, 1.15f, 1.10f, 0.80f, 0.45f, 0.28f}, // park
    {0.22f, 0.10f, 0.18f, 0.90f, 1.10f, 1.00f, 1.00f, 1.05f, 1.15f, 0.80f, 0.48f, 0.30f}, // town
    {0.20f, 0.10f, 0.20f, 0.85f, 1.00f, 1.00f, 1.00f, 1.05f, 1.10f, 0.75f, 0.45f, 0.28f}, // country
};
static_assert(sizeof(kCars) / sizeof(kCars[0]) == size_t(PopDistrict::Count));

// Share of the people in scenes, by the hour.
const Curve kSceneShare = {0.25f, 0.18f, 0.15f, 0.30f, 0.42f, 0.42f, 0.45f, 0.42f, 0.45f, 0.45f, 0.42f, 0.35f};
// How readily people stop at things on the way, by the hour.
const Curve kStops = {0.7f, 0.5f, 0.5f, 0.8f, 1.0f, 1.0f, 1.2f, 1.0f, 1.1f, 1.1f, 1.0f, 0.9f};

// The part of the day a block falls in (as Ambient.cpp's dayPart: 0 morning
// 5-10, 1 midday 10-15, 2 evening 15-20, 3 night), by its middle hour.
int partOf(int row)
{
    if (row <= 2)
        return 3; // midnight to 6 AM: night
    const float h = float(row * 2 + 1);
    if (h >= 5.0f && h < 10.0f) return 0;
    if (h >= 10.0f && h < 15.0f) return 1;
    if (h >= 15.0f && h < 20.0f) return 2;
    return 3;
}

void sceneWeights(PopDistrict d, int row, PopRow& r)
{
    using S = PopScene;
    auto& w = r.scene;
    w.fill(0.0f);
    const int part = partOf(row);
    const bool day = part < 3;
    const bool deepNight = row <= 1 || row == 2; // midnight to 6
    if (d == PopDistrict::Park) {
        w[size_t(S::Bench)] = 1.5f;
        w[size_t(S::Group)] = 2.0f;
        w[size_t(S::Loner)] = 1.0f;
        w[size_t(S::Play)] = day ? 3.0f : 0.2f;
        w[size_t(S::Grass)] = day ? 3.0f : 0.5f;
        w[size_t(S::Worker)] = part <= 1 ? 0.8f : 0.1f;
        w[size_t(S::Busker)] = day ? 0.8f : 0.2f;
        w[size_t(S::Argument)] = part == 3 ? 0.6f : 0.15f;
        w[size_t(S::Point)] = day ? 1.0f : 0.6f;
        return;
    }
    const bool busy = d == PopDistrict::Downtown || d == PopDistrict::Midrise;
    w[size_t(S::Bench)] = deepNight ? 1.0f : 3.0f;
    w[size_t(S::Group)] = part >= 2 ? 5.0f : 3.0f;
    w[size_t(S::Loner)] = deepNight ? 2.5f : 4.0f;
    w[size_t(S::Worker)] = part == 0 ? 3.0f : part == 1 ? 1.5f : part == 2 ? 0.6f : 0.15f;
    w[size_t(S::Washer)] = (busy && part <= 1) ? 1.0f : 0.0f;
    w[size_t(S::Argument)] = part == 3 ? 1.4f : 0.4f;
    w[size_t(S::Busker)] = busy ? (day ? 1.3f : 0.4f) : 0.1f;
    w[size_t(S::Point)] = part == 3 ? 3.5f : 3.0f;
    if (deepNight)
        w[size_t(S::Busker)] = 0.05f;
    if (d == PopDistrict::Industrial) {
        w[size_t(S::Worker)] *= 1.8f;
        w[size_t(S::Worker)] = std::max(w[size_t(S::Worker)], 0.6f); // the night shift
        w[size_t(S::Group)] *= 0.5f;
        w[size_t(S::Bench)] *= 0.4f;
        w[size_t(S::Busker)] = 0.0f;
    } else if (d == PopDistrict::Bungalow || d == PopDistrict::Country) {
        w[size_t(S::Busker)] = 0.0f;
        w[size_t(S::Bench)] *= 0.6f;
    }
}

bool parseFloat(const std::string& s, float& out)
{
    char* end = nullptr;
    const float v = std::strtof(s.c_str(), &end);
    if (end == s.c_str() || *end != '\0' || !std::isfinite(v))
        return false;
    out = v;
    return true;
}

// A key's value in a row (nullptr if there's no such key).
float* field(PopRow& r, const std::string& key)
{
    if (key == "people") return &r.people;
    if (key == "scenes") return &r.scenes;
    if (key == "stops") return &r.stops;
    if (key == "cars") return &r.cars;
    for (size_t i = 0; i < size_t(LookStyle::Count); ++i)
        if (key == kStyleNames[i])
            return &r.style[i];
    for (size_t i = 0; i < size_t(PopScene::Count); ++i)
        if (key == kSceneNames[i])
            return &r.scene[i];
    return nullptr;
}

PopulationTable& liveTable()
{
    // Built in, then the population file over it (if there is one).
    static PopulationTable table = [] {
        PopulationTable t = builtInPopulation();
        if (const std::string path = populationPath(); !path.empty()) {
            if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
                std::string text;
                char buf[4096];
                size_t n;
                while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
                    text.append(buf, n);
                std::fclose(f);
                applyPopulation(text, t);
            }
        }
        return t;
    }();
    return table;
}

} // namespace

const char* popDistrictName(PopDistrict d) { return kDistrictNames[std::min(size_t(d), size_t(PopDistrict::Count) - 1)]; }
const char* lookStyleName(LookStyle s) { return kStyleNames[std::min(size_t(s), size_t(LookStyle::Count) - 1)]; }
const char* popSceneName(PopScene s) { return kSceneNames[std::min(size_t(s), size_t(PopScene::Count) - 1)]; }

PopRow PopulationTable::at(PopDistrict d, float hour) const
{
    const auto& r = rows[std::min(size_t(d), size_t(PopDistrict::Count) - 1)];
    hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    // Each row holds the middle of its two hours; blend toward the next.
    const float f = (hour - 1.0f) / 2.0f;
    const float fl = std::floor(f);
    const float t = f - fl;
    const PopRow& a = r[size_t((int(fl) + kPopRows) % kPopRows)];
    const PopRow& b = r[size_t((int(fl) + 1 + kPopRows) % kPopRows)];
    PopRow out;
    auto mix = [t](float x, float y) { return x + (y - x) * t; };
    out.people = mix(a.people, b.people);
    out.scenes = mix(a.scenes, b.scenes);
    out.stops = mix(a.stops, b.stops);
    out.cars = mix(a.cars, b.cars);
    for (size_t i = 0; i < out.style.size(); ++i)
        out.style[i] = mix(a.style[i], b.style[i]);
    for (size_t i = 0; i < out.scene.size(); ++i)
        out.scene[i] = mix(a.scene[i], b.scene[i]);
    return out;
}

PopulationTable builtInPopulation()
{
    PopulationTable t;
    for (size_t d = 0; d < size_t(PopDistrict::Count); ++d) {
        const DistrictCurves& c = kCurves[d];
        for (int i = 0; i < kPopRows; ++i) {
            PopRow& r = t.rows[d][size_t(i)];
            r.people = c.people[size_t(i)];
            r.scenes = kSceneShare[size_t(i)];
            r.stops = kStops[size_t(i)];
            r.cars = kCars[d][size_t(i)];
            r.style = {c.office[size_t(i)], c.casual[size_t(i)], c.sporty[size_t(i)], c.older[size_t(i)]};
            sceneWeights(PopDistrict(d), i, r);
        }
    }
    return t;
}

bool applyPopulation(const std::string& text, PopulationTable& table, std::string* report)
{
    std::istringstream in(text);
    std::string line, problems;
    int district = -1, rowsRead = 0, lineNo = 0, lastRow = -1;
    auto problem = [&](const std::string& what) { problems += "line " + std::to_string(lineNo) + ": " + what + "\n"; };
    while (std::getline(in, line)) {
        ++lineNo;
        if (const size_t hash = line.find('#'); hash != std::string::npos)
            line.erase(hash);
        std::istringstream words(line);
        std::string first;
        if (!(words >> first))
            continue;
        if (first.front() == '[') {
            std::string name = first.substr(1);
            if (!name.empty() && name.back() == ']')
                name.pop_back();
            district = -1;
            lastRow = -1;
            for (size_t d = 0; d < size_t(PopDistrict::Count); ++d)
                if (name == kDistrictNames[d])
                    district = int(d);
            if (district < 0)
                problem("unknown district [" + name + "]");
            continue;
        }
        if (district < 0)
            continue; // under an unknown district (already reported)
        float hourValue = -1.0f;
        if (!parseFloat(first, hourValue) || hourValue < 0.0f || hourValue >= 24.0f) {
            problem("a row starts with its hour (00, 02, .. 22), not \"" + first + "\"");
            continue;
        }
        const int row = int(hourValue) / 2;
        PopRow& r = table.rows[size_t(district)][size_t(row)];
        // Keys left out keep the value of the row above.
        if (lastRow >= 0 && lastRow != row)
            r = table.rows[size_t(district)][size_t(lastRow)];
        std::string kv;
        while (words >> kv) {
            const size_t eq = kv.find('=');
            if (eq == std::string::npos) {
                problem("expected key=value, got \"" + kv + "\"");
                continue;
            }
            const std::string key = kv.substr(0, eq), value = kv.substr(eq + 1);
            float* f = field(r, key);
            float v = 0.0f;
            if (!f)
                problem("unknown key \"" + key + "\"");
            else if (!parseFloat(value, v) || v < 0.0f || v > 100.0f)
                problem("bad value for " + key + ": \"" + value + "\" (0 to 100)");
            else
                *f = v;
        }
        lastRow = row;
        ++rowsRead;
    }
    if (report)
        *report = problems;
    return rowsRead > 0;
}

std::string writePopulation(const PopulationTable& table)
{
    std::string out =
        "# Redline population table: who is out on the street, where and when.\n"
        "# Rows start with the hour (00 = midnight to 2 AM, .. 22); the numbers blend\n"
        "# between rows. A key left out keeps the value of the row above.\n"
        "#   people  how full the sidewalks are (times the street's own density)\n"
        "#   scenes  share of the people in scenes (benches, groups, workers, ...)\n"
        "#   stops   how readily passers-by stop at a payphone, a bench, a shop window\n"
        "#   cars    how busy the roads are (times the street's own traffic; 1 at midday)\n"
        "#   office casual sporty older    how likely each kind of look is\n"
        "#   bench group loner worker argument busker play grass washer point\n"
        "#           how likely each kind of scene is (point: someone at a scenario point)\n"
        "# Saved while the game runs, it reloads within a second. Rewrite it with\n"
        "#   RedlineSandbox --write-population FILE\n";
    char buf[96];
    for (size_t d = 0; d < size_t(PopDistrict::Count); ++d) {
        out += "\n[";
        out += kDistrictNames[d];
        out += "]\n";
        for (int i = 0; i < kPopRows; ++i) {
            const PopRow& r = table.rows[d][size_t(i)];
            std::snprintf(buf, sizeof buf, "%02d  people=%g scenes=%g stops=%g cars=%g ", i * 2, double(r.people), double(r.scenes),
                          double(r.stops), double(r.cars));
            out += buf;
            for (size_t s = 0; s < r.style.size(); ++s) {
                std::snprintf(buf, sizeof buf, " %s=%g", kStyleNames[s], double(r.style[s]));
                out += buf;
            }
            out += " ";
            for (size_t s = 0; s < r.scene.size(); ++s) {
                std::snprintf(buf, sizeof buf, " %s=%g", kSceneNames[s], double(r.scene[s]));
                out += buf;
            }
            out += "\n";
        }
    }
    return out;
}

std::string populationPath()
{
    namespace fs = std::filesystem;
    std::error_code ec;
#ifdef REDLINE_SOURCE_DIR
    const fs::path source = fs::path(REDLINE_SOURCE_DIR) / "assets" / "population" / "population.txt";
    if (fs::exists(source, ec))
        return source.string();
#endif
    const std::string copy = redline::assetPath("population/population.txt");
    return fs::exists(copy, ec) ? copy : std::string();
}

const PopulationTable& population()
{
    return liveTable();
}

void setPopulation(const PopulationTable& table)
{
    liveTable() = table;
}

PopDistrict popDistrict(const World& world, glm::vec2 p)
{
    const BlockKind bk = world.blockKind(world.blockX(p.x), world.blockZ(p.y));
    if (bk == BlockKind::Park || bk == BlockKind::Shore)
        return PopDistrict::Park;
    if (const District* d = world.districtAt(p)) {
        switch (d->kind) {
        case DistrictKind::Downtown: return PopDistrict::Downtown;
        case DistrictKind::Midrise: return PopDistrict::Midrise;
        case DistrictKind::Neighbour: return PopDistrict::Neighbour;
        case DistrictKind::Bungalow: return PopDistrict::Bungalow;
        case DistrictKind::Industrial: return PopDistrict::Industrial;
        default: return PopDistrict::Neighbour;
        }
    }
    return world.settlementAt(p) ? PopDistrict::Town : PopDistrict::Country;
}

LookStyle lookStyle(const PedLook& l)
{
    if (l.older)
        return LookStyle::Older;
    const CharacterLook& c = l.look;
    if (c.shorts || (!c.wearsJacket && c.shortSleeves && !c.denim))
        return LookStyle::Sporty;
    if (c.wearsJacket && !c.denim)
        return LookStyle::Office;
    return LookStyle::Casual;
}

int pickLook(const PopRow& row, uint64_t seed, int civilians)
{
    const auto& looks = pedLooks();
    const int n = std::min(civilians, int(looks.size()));
    if (n <= 0)
        return 0;
    // Each look weighs its style's weight shared among the looks of that style.
    std::array<int, size_t(LookStyle::Count)> perStyle{};
    for (int i = 0; i < n; ++i)
        ++perStyle[size_t(lookStyle(looks[size_t(i)]))];
    float total = 0.0f;
    std::array<float, 64> weight{};
    const int m = std::min(n, int(weight.size()));
    for (int i = 0; i < m; ++i) {
        const size_t s = size_t(lookStyle(looks[size_t(i)]));
        weight[size_t(i)] = row.style[s] / float(perStyle[s]) + 1e-4f; // never quite impossible
        total += weight[size_t(i)];
    }
    Random rng(hashOf(seed, 0x9091u));
    float r = rng.range(0.0f, total);
    for (int i = 0; i < m; ++i) {
        if (r < weight[size_t(i)])
            return i;
        r -= weight[size_t(i)];
    }
    return m - 1;
}

} // namespace sandbox
