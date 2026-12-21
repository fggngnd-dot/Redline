#pragma once
// Who is out on the street, where and when (perf/feel step 9): a population
// table by kind of district and two-hour block of the day, like the
// popcycle tables of the big open-world games, kept as plain text in
// assets/population/population.txt so it can be tuned without a rebuild:
//
//     [downtown]
//     08  people=1.15  scenes=0.40  stops=1.0  office=5 casual=1.5 sporty=0.4 older=0.6  bench=2 group=3 ...
//     10  people=0.95  office=4
//
// Each row is the hour it starts (00, 02, .. 22) and any keys to change; a
// key left out keeps the value of the row above (or the built-in value for
// the first row). Each row holds the middle of its two hours and the numbers
// blend between rows, so 09:00 is the 08 row and 10:00 is half 08, half 10.
//
//   people   how full the sidewalks are (times the street's own density)
//   scenes   share of the people taken up by scenes (benches, groups, ...)
//   cars     how busy the roads are (times the street's own traffic; 1 at
//            midday): rush hours above 1, small hours well below
//   stops    how readily someone walking by stops at a scenario point
//            (ScenarioPoints.h: a payphone, a bench, a smoke by the dumpster)
//   office casual sporty older      how likely each kind of look is
//   bench group loner worker argument busker play grass washer point
//            how likely each kind of scene is (point: someone already
//            using a scenario point)
//
// The game watches the file while it runs (like the handling file).

#include <array>
#include <cstdint>
#include <glm/vec2.hpp>
#include <string>

namespace sandbox {

class World;
struct PedLook;

enum class PopDistrict : uint8_t { Downtown, Midrise, Neighbour, Bungalow, Industrial, Park, Town, Country, Count };
enum class LookStyle : uint8_t { Office, Casual, Sporty, Older, Count };
// The scenes of Ambient.cpp, in the same order as PedestrianSystem::Scene::Kind.
enum class PopScene : uint8_t { Bench, Group, Loner, Worker, Argument, Busker, Play, Grass, Washer, Point, Count };

const char* popDistrictName(PopDistrict d);
const char* lookStyleName(LookStyle s);
const char* popSceneName(PopScene s);

struct PopRow {
    float people = 1.0f;
    float scenes = 0.42f;
    float stops = 1.0f;
    float cars = 1.0f;
    std::array<float, size_t(LookStyle::Count)> style{1.0f, 1.0f, 1.0f, 1.0f};
    std::array<float, size_t(PopScene::Count)> scene{};
};

constexpr int kPopRows = 12; // two-hour blocks, starting at midnight

struct PopulationTable {
    std::array<std::array<PopRow, kPopRows>, size_t(PopDistrict::Count)> rows{};
    // The row for this district at this hour (0..24), blended between blocks.
    PopRow at(PopDistrict d, float hour) const;
};

// The values built into the game (what the shipped file was written from).
PopulationTable builtInPopulation();
// Reads a population file over `table`. Returns false if nothing could be
// read; `report` lists unknown districts, keys and bad values.
bool applyPopulation(const std::string& text, PopulationTable& table, std::string* report = nullptr);
// The whole table as a population file (`RedlineSandbox --write-population FILE`).
std::string writePopulation(const PopulationTable& table);
// The file the game reads (the repository's copy from a local build, else
// the one next to the game), or empty.
std::string populationPath();

// The table in use (built in until a file is loaded).
const PopulationTable& population();
void setPopulation(const PopulationTable& table);

// What kind of place a point is.
PopDistrict popDistrict(const World& world, glm::vec2 p);
// What kind of look someone is (by their clothes and age).
LookStyle lookStyle(const PedLook& look);
// One of the first `civilians` looks, picked by the row's style weights.
int pickLook(const PopRow& row, uint64_t seed, int civilians);

} // namespace sandbox
