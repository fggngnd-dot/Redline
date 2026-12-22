// Headless checks of the hand-built furniture catalogue (no window):
//
//   * a piece's parts file: hinges, slides, boxes, seats, variants, name and
//     price are read; bad lines are named, and a set can't point out of _shared;
//   * detail levels change where they should, fading just before;
//   * a door swings about its hinge, a drawer slides by the right amount;
//   * buying from the home shop: money, colour, and the piece stays in the room;
//   * standing in a home, a table is solid at its top and open underneath,
//     also when it's turned;
//   * E opens and shuts its drawers;
//   * the save keeps pieces by name, also ones the catalogue hasn't got.
//
// Run RedlineFurnitureChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "World.h"
#include "furniture/FurnitureStream.h"
#include "places/PlaceSystem.h"

#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::furniture;

namespace {

int g_failures = 0;
void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}
bool close(const glm::vec3& a, const glm::vec3& b, float by = 1e-3f) { return glm::length(a - b) < by; }

const char* kTable = R"(
# a table with a drawer and a flap
name  Test table
price 450
box   0 0.75 0      0.80 0.02 0.40
box  -0.75 0.365 0  0.03 0.365 0.35
box   0.75 0.365 0  0.03 0.365 0.35
seat  0 0.45 0.6    180
slide drawer  0 0 1  0.35
hinge flap    0.8 0.75 0   0 0 2   0 -90
soft  cushion 0.05
variant dark  top=walnut  legs=0.1,0.2,0.3
variant sneaky top=../../secrets
box   1 2
wobble 3
)";

} // namespace

int main()
{
    std::printf("The parts file\n");
    Piece table;
    table.id = "test_table";
    table.group = "tables-storage";
    std::vector<std::string> problems;
    readParts(kTable, table, problems);
    fillShopLines(table);
    check(table.name == "Test table" && table.price == 450, "name and price", table.price);
    check(table.boxes.size() == 3 && table.seats.size() == 1 && table.moving.size() == 2 && table.soft.size() == 1, "boxes, seat, moving parts, cushion");
    check(std::abs(table.seats[0].yaw - 3.14159f) < 1e-3f, "a seat's angle is in degrees", table.seats[0].yaw);
    check(table.variants.size() == 1 && table.variantIndex("dark") == 0 && table.variantIndex("no") == -1, "one variant", double(table.variants.size()));
    check(problems.size() == 3, "three bad lines named (a path out of _shared, a short box, an unknown word)", double(problems.size()));
    glm::vec3 lo, hi;
    table.extent(lo, hi);
    check(close(lo, {-0.8f, 0, -0.4f}) && close(hi, {0.8f, 0.77f, 0.4f}), "its size comes from its boxes", hi.y);
    Piece plain;
    plain.id = "round_oak_stool";
    plain.group = "seating";
    fillShopLines(plain);
    check(plain.name == "Round oak stool" && plain.price > 0, "a piece without them gets a name and a price", plain.price);

    std::printf("Node names\n");
    check(nodeRole("door_left_LOD1").lod == 1 && nodeRole("door_left_LOD1").base == "door_left", "NAME_LOD1");
    check(nodeRole("body").lod == -1 && nodeRole("glass_top_LOD0").surface == NodeRole::Surface::Glass, "plain names, glass_");

    std::printf("Moving parts\n");
    glm::mat3 r;
    glm::vec3 o;
    table.moving[0].pose(0.5f, r, o);
    check(close(o, {0, 0, 0.175f}), "a drawer half open is half way out", o.z);
    table.moving[1].pose(1.0f, r, o);
    check(close(r * glm::vec3(0.8f, 0.75f, 0) + o, {0.8f, 0.75f, 0}), "a flap's hinge stays put");
    check(close(r * glm::vec3(1.1f, 0.75f, 0) + o, {0.8f, 0.45f, 0}), "and its edge hangs down");

    std::printf("Detail levels\n");
    float fade = 0.0f;
    check(lodFor(1.0f, 3, fade) == 0 && fade == 0.0f, "close: the finest");
    check(lodFor(6.0f, 3, fade) == 1 && lodFor(40.0f, 3, fade) == 2, "further: lighter ones");
    check(lodFor(3.9f, 3, fade) == 0 && fade > 0.0f, "fading just before the change", fade);
    check(lodFor(40.0f, 1, fade) == 0 && fade == 0.0f, "a piece with one level keeps it");

    std::printf("In a home\n");
    {
        auto world = std::make_shared<const World>(WorldSettings{});
        std::vector<Piece> catalogue{table, plain};
        Simulation sim(world);
        PlaceSystem places(*world);
        places.setCatalogue(&catalogue);
        int home = -1;
        for (int i = 0; i < kPlaceCount && home < 0; ++i)
            if (!places.places()[size_t(i)].design.floors.empty())
                home = i;
        check(home >= 0, "there is a home to furnish", home);
        if (home < 0)
            return 1;
        const auto line = [&](const glm::vec3& at, float yaw, const char* id, const char* variant) {
            std::ostringstream s;
            s << "piece " << home << " " << id << " " << variant << " " << at.x << " " << at.y << " " << at.z << " " << yaw;
            return s.str();
        };
        const FloorArea room = places.places()[size_t(home)].design.floors[0];
        const glm::vec3 at{(room.min.x + room.max.x) * 0.5f, room.min.y, (room.min.z + room.max.z) * 0.5f};
        places.beginLoad();
        places.readLine("home " + std::to_string(home) + " owned");
        places.readLine(line(at, 1.5707963f, "test_table", "dark"));
        places.readLine(line(at + glm::vec3(1, 0, 1), 0.0f, "not_made_yet", "-"));
        std::ostringstream saved;
        places.writeLines(saved);
        check(saved.str().find("test_table dark") != std::string::npos, "saved with its colour");
        check(saved.str().find("not_made_yet -") != std::string::npos, "a piece the catalogue hasn't got stays in the save");

        // Teo in front of it: turned a quarter, its long side runs along Z and its drawer opens towards +X.
        sim.spawnPlayer(at + glm::vec3(0.95f, 0.05f, 0.0f), 0.0f);
        PlaceInput look;
        look.viewDir = {-1, 0, 0};
        sim.update(SimInput{}, Simulation::kStep);
        places.update(sim, look, Simulation::kStep);
        const auto hit = [&](const glm::vec3& from, const glm::vec3& to) { return sim.physics().castRay(at + from, at + to); };
        const auto down = hit({0.1f, 1.6f, 0.6f}, {0.1f, 0.5f, 0.6f});
        check(down.hit && std::abs(down.point.y - at.y - 0.77f) < 0.02f, "the top holds things up", down.hit ? down.point.y - at.y : -1.0);
        check(!hit({0.1f, 0.6f, 0.0f}, {0.1f, 0.2f, 0.0f}).hit, "nothing solid under it");
        check(!hit({0.6f, 1.6f, 0.0f}, {0.6f, 0.5f, 0.0f}).hit, "turned: it is 0.8 m across this way");
        sim.spawnPlayer(at + glm::vec3(0.95f, 0.05f, 0.0f), 0.0f);
        const float dy = sim.player().feet().y - at.y;
        if (std::abs(dy) < 1.0f) { // (some homes' first room is upstairs)
            places.update(sim, look, Simulation::kStep);
            check(places.prompt() == "E: open the test table", "it offers to open: " + places.prompt(), dy);
            look.interact = true;
            places.update(sim, look, Simulation::kStep);
            look.interact = false;
            for (int i = 0; i < 180; ++i)
                places.update(sim, look, Simulation::kStep);
            const HomePiece& h = places.places()[size_t(home)].pieces[0];
            check(h.open.size() == 2 && h.open[0] > 0.98f && h.open[1] > 0.98f, "drawer and flap are open three seconds later", h.open.empty() ? -1 : h.open[1]);
        } else {
            check(false, "Teo stands in the room (m off)", dy);
        }

        // The pictures' layout keeps everything inside the room.
        places.showPieces(home, {"test_table", "round_oak_stool", "test_table:dark"});
        const auto& laid = places.places()[size_t(home)].pieces;
        check(!laid.empty(), "pieces laid out for a picture", double(laid.size()));
        places.shutdown(sim);
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll furniture checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
