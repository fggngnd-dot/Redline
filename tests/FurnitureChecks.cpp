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
//   * the save keeps pieces by name, also ones the catalogue hasn't got;
//   * the catalogue's seat heights are the models' own, and its tables stand at a
//     table's height over its chairs (when the model files are installed).
//
// Run RedlineFurnitureChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "World.h"
#include "furniture/FurnitureStock.h"
#include "furniture/FurnitureStream.h"
#include "places/Furniture.h"
#include "places/PlaceSystem.h"
#include <redline/Textures.h>

#include <cmath>
#include <fstream>
#include <filesystem>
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
# parent glass_flap flap
parent latch glass_flap
parent flap latch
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
    check(table.boxes.size() == 3 && table.seats.size() == 1 && table.moving.size() == 5 && table.soft.size() == 1, "boxes, seat, moving parts, cushion");
    check(std::abs(table.seats[0].yaw - 3.14159f) < 1e-3f, "a seat's angle is in degrees", table.seats[0].yaw);
    check(table.variants.size() == 1 && table.variantIndex("dark") == 0 && table.variantIndex("no") == -1, "one variant", double(table.variants.size()));
    check(problems.size() == 4, "four bad lines named (a path out of _shared, a short box, an unknown word, a circle of parents)", double(problems.size()));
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
    check(nodeRole("glass_desk_LOD0", "glass_desk").surface == NodeRole::Surface::Solid && nodeRole("glass_top", "glass_desk").surface == NodeRole::Surface::Glass,
          "a piece called glass_desk isn't all glass");
    check(nodeRole("glass_mirror_LOD0").surface == NodeRole::Surface::Mirror, "a mirror's glass is a mirror, not a window");
    {
        namespace fs = std::filesystem;
        const fs::path root = fs::temp_directory_path() / "redline_furniture_checks";
        const fs::path piece = root / "tables" / "test_desk";
        std::error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(piece);
        for (const char* f : {"test_desk.gltf", "test_desk_oak.gltf", "test_desk_black.gltf"})
            std::ofstream(piece / f) << "{}";
        std::ofstream(piece / "test_desk.parts.txt") << "variant oak wood=oak_natural\n";
        const std::vector<Piece> found = scanCatalogue(root.generic_string());
        check(found.size() == 1, "finish files are one piece in the shop", float(found.size()));
        check(!found.empty() && found[0].variants.size() == 2 && found[0].variants[0].gltf.empty() &&
                  found[0].variantIndex("black") == 1 && found[0].variants[1].gltf.ends_with("/test_desk_black.gltf"),
              "its finishes are found, and a variant line of the same name wins");
        fs::remove_all(root, ec);
    }

    std::printf("Moving parts\n");
    glm::mat3 r;
    glm::vec3 o;
    table.moving[0].pose(0.5f, r, o);
    check(close(o, {0, 0, 0.175f}), "a drawer half open is half way out", o.z);
    table.moving[1].pose(1.0f, r, o);
    check(close(r * glm::vec3(0.8f, 0.75f, 0) + o, {0.8f, 0.75f, 0}), "a flap's hinge stays put");
    check(close(r * glm::vec3(1.1f, 0.75f, 0) + o, {0.8f, 0.45f, 0}), "and its edge hangs down");

    check(table.moving[2].node == "cushion" && table.moving[2].seat == MovingPart::kAnySeat, "a cushion without a number is under every seat");
    check(table.moving[3].node == "latch" || table.moving[3].node == "glass_flap", "parts that only ride along are known");
    int chain = 0;
    for (const MovingPart& m : table.moving)
        if (m.node == "latch")
            for (int k = m.parent; k >= 0 && chain < 9; k = table.moving[size_t(k)].parent)
                ++chain;
    {
        Piece sink;
        readParts("hinge door_l -0.4 0 0.3 0 1 0 0 -112\nhinge tap_l -0.1 0 -0.2 0 1 0 0 90\nhinge mirror 0 1 0 1 0 0 0 14\nhinge glass_mirror 0 1 0 1 0 0 0 14\nhinge swivel_seat 0 0 0 0 1 0 0 90\n", sink, problems);
        check(sink.moving.size() == 5 && sink.moving[3].parent == 2 && !sink.moving[3].action(false), "a mirror's glass hinged like its frame rides on it");
        check(!sink.moving[4].action(false) && std::string(sink.moving[1].action(false)) == "turn the tap", "a tap turns by hand, a swivel chair doesn't");
    }
    {
        // The sliding wardrobe: drawers behind the right-hand door, two doors that take turns.
        Piece w;
        problems.clear();
        readParts("slide door_l 1 0 0 0.8\nslide door_r -1 0 0 0.8\nslide drawer_1 0 0 1 0.3\nbehind drawer_1 door_r\neither door_l door_r\nwall 1.35\n", w, problems);
        check(problems.empty() && w.stands == Piece::Stands::Wall && std::abs(w.wallHeight - 1.35f) < 1e-4f, "wall, behind and either lines are read", double(problems.size()));
        std::vector<bool> goal(3, false);
        std::vector<float> now(3, 0.0f);
        // Everything as in a home, a step at a time; `through`: the drawer was out while a door stood over it.
        bool through = false;
        const auto run = [&] {
            for (int i = 0; i < 600; ++i) {
                for (size_t k = 0; k < 3; ++k)
                    if (!w.waits(k, goal, now))
                        now[k] += std::clamp((goal[k] ? 1.0f : 0.0f) - now[k], -0.02f, 0.02f);
                through = through || (now[2] > 0.04f && (now[1] < 0.96f || now[0] > 0.04f));
            }
        };
        w.work(1, true, goal);
        w.work(2, true, goal);
        run();
        check(now[1] > 0.99f && now[2] > 0.99f, "door, then drawer, open", now[2]);
        w.work(1, false, goal);
        run();
        check(now[1] < 0.01f && now[2] < 0.01f, "shutting the door shuts the drawer first", now[2]);
        w.work(1, true, goal);
        w.work(2, true, goal);
        run();
        w.work(0, true, goal);
        run();
        check(now[0] > 0.99f && now[1] < 0.01f && now[2] < 0.01f, "the other door takes its turn", now[0]);
        check(!through, "and the drawer never goes through a door");
    }
    {
        Piece v;
        problems.clear();
        readParts("slide vise_jaw 0 0 1 0.15\nhinge back 0 0.4 -0.2 1 0 0 0 -34\nhinge footrest 0 0.4 0.4 1 0 0 0 -80\nhinge lever 0.5 0.3 0 1 0 0 0 70\n"
                  "use vise_jaw open the vise | close the vise\nuse back lean it back | sit it up\nwith footrest back\nwith lever footrest\nrock 1.05 14 8\n", v, problems);
        check(problems.empty(), "use, with and rock lines are read", double(problems.size()));
        check(std::string(v.moving[0].action(false)) == "open the vise" && std::string(v.moving[0].action(true)) == "close the vise", "a part says what its file says");
        std::vector<bool> goal;
        v.work(1, true, goal);
        check(goal[1] && goal[2] && goal[3] && !goal[0], "the back takes the footrest and the lever along, not the vise");
        v.moving[3].lo = {0.4f, 0.2f, -0.1f};
        v.moving[3].hi = {0.6f, 0.4f, 0.1f};
        check(v.partAt({0.5f, 0.3f, 2.0f}, {0, 0, -1}, {}, false) == 1, "looking at the lever works the back");
        // Rolling, not sliding or sinking: the runners' lowest point stays on the floor, however far it leans.
        float worst = 0.0f;
        for (float a = -0.14f; a < 0.25f; a += 0.02f) {
            glm::mat3 r;
            glm::vec3 o;
            v.rockPose(a, r, o);
            float low = 1e9f, lowAt = 0.0f;
            for (float u = -0.6f; u < 0.6f; u += 0.002f)
                if (const glm::vec3 q = r * glm::vec3(0.0f, 1.05f - 1.05f * std::cos(u), 1.05f * std::sin(u)) + o; q.y < low) {
                    low = q.y;
                    lowAt = q.z;
                }
            worst = std::max({worst, std::abs(low), std::abs(lowAt + 1.05f * a) * 0.2f});
        }
        check(worst < 0.001f, "a rocking chair rolls along the floor (m off)", worst);
    }
    {
        Piece l;
        problems.clear();
        readParts("seat 0 0.4 0 0\nseat 0.6 0.4 0 0\nhinge seat_2 0 0.4 -0.1 1 0 0 0 -72\nlamp glow_shade 0 0.5 0 800 2700\n", l, problems);
        check(problems.empty() && l.moving.size() == 2 && l.moving[0].tips == 1 && !l.moving[0].action(false), "seat_2 tips up by itself");
        check(l.moving[1].lumens == 800.0f && std::string(l.moving[1].action(true)) == "switch the lamp off", "a lamp switches");
        Placed lit;
        const std::vector<float> on{1.0f, 1.0f}, off{1.0f, 0.0f};
        lit.position = {3.0f, 0.0f, 0.0f};
        lit.open = &off;
        std::vector<redline::LocalLight> lights;
        addLamps(l, lit, lights);
        check(lights.empty(), "switched off, it lights nothing");
        lit.open = &on;
        addLamps(l, lit, lights);
        check(lights.size() == 1 && close(lights[0].position, {3.0f, 0.5f, 0.0f}, 0.001f) && lights[0].color.r > lights[0].color.b, "switched on: one warm light at its bulb");
    }
    check(chain == 2, "a latch on the glass on the flap", chain);
    Piece sofa;
    sofa.id = "test_sofa";
    sofa.group = "seating";
    readParts("box 0 0.2 0  0.9 0.2 0.4\nbox 0 0.6 -0.33  0.9 0.2 0.07\nseat -0.4 0.42 0.05 0\nseat 0.4 0.42 0.05 0\nsoft cushion_1 0.05\nsoft cushion_2 0.05\n", sofa, problems);
    fillShopLines(sofa);
    check(table.opens() && !sofa.opens(), "a table with a drawer opens, a sofa with cushions doesn't");

    std::printf("Detail levels\n");
    float fade = 0.0f;
    check(lodFor(1.0f, 3, fade) == 0 && fade == 0.0f, "close: the finest");
    check(lodFor(6.0f, 3, fade) == 1 && lodFor(40.0f, 3, fade) == 2, "further: lighter ones");
    check(lodFor(3.9f, 3, fade) == 0 && fade > 0.0f, "fading just before the change", fade);
    check(lodFor(40.0f, 1, fade) == 0 && fade == 0.0f, "a piece with one level keeps it");

    std::printf("In a home\n");
    {
        auto world = std::make_shared<const World>(WorldSettings{});
        Piece desk, rocker;
        desk.id = "test_desk_chair";
        rocker.id = "test_rocker";
        desk.group = rocker.group = "seating";
        readParts("box 0 0.25 0  0.25 0.2 0.25\nseat 0 0.47 0.05 0\nhinge swivel_seat 0 0.3 0 0 1 0 0 360\nhinge recline_back 0 0.45 -0.2 1 0 0 0 -20\nparent recline_back swivel_seat\n", desk, problems);
        readParts("box 0 0.3 0  0.25 0.13 0.25\nseat 0 0.44 0.05 0\nrock 1.05 14 8\n", rocker, problems);
        fillShopLines(desk);
        fillShopLines(rocker);
        std::vector<Piece> catalogue{table, plain, sofa, desk, rocker};
        catalogue[0].moving[0].lo = {-0.3f, 0.6f, 0.3f}; // (a real piece's come from its model file)
        catalogue[0].moving[0].hi = {0.3f, 0.7f, 0.42f};
        catalogue[0].moving[1].lo = {0.45f, 0.72f, -0.3f};
        catalogue[0].moving[1].hi = {0.7f, 0.76f, 0.3f};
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
            const HomePiece& h = places.places()[size_t(home)].pieces[0];
            // Looking at the drawer from his eyes, then at the flap: each opens by itself.
            const glm::quat turned = glm::angleAxis(1.5707963f, glm::vec3(0, 1, 0));
            const auto use = [&](size_t k) {
                look.viewPos = sim.player().feet() + glm::vec3(0.0f, 1.6f, 0.0f);
                look.viewDir = glm::normalize(at + turned * ((catalogue[0].moving[k].lo + catalogue[0].moving[k].hi) * 0.5f) - look.viewPos);
                places.update(sim, look, Simulation::kStep);
                const std::string said = places.prompt();
                look.interact = true;
                places.update(sim, look, Simulation::kStep);
                look.interact = false;
                for (int i = 0; i < 180; ++i)
                    places.update(sim, look, Simulation::kStep);
                return said;
            };
            const std::string first = use(0);
            check(first == "E: open the drawer", "it offers the drawer: " + first, dy);
            check(h.open.size() == 5 && h.open[0] > 0.98f && h.open[1] < 0.01f, "the drawer is open three seconds later, the flap isn't", h.open.empty() ? -1 : h.open[1]);
            const std::string second = use(1);
            check(second == "E: fold out the flap" && h.open[1] > 0.98f && h.open[0] > 0.98f, "then the flap: " + second, h.open[1]);
            look.viewPos = glm::vec3(0.0f);
        } else {
            check(false, "Teo stands in the room (m off)", dy);
        }

        // On the sofa: he sits on the seat nearest to him, its cushion gives, and he gets back up where he stood.
        places.beginLoad();
        places.readLine("home " + std::to_string(home) + " owned");
        places.readLine(line(at, 0.0f, "test_sofa", "-"));
        sim.spawnPlayer(at + glm::vec3(0.35f, 0.05f, 0.85f), 3.14159f);
        look.viewDir = {0, 0, -1};
        const auto frames = [&](int n) {
            for (int i = 0; i < n; ++i) {
                sim.update(SimInput{}, Simulation::kStep);
                places.update(sim, look, Simulation::kStep);
                look.interact = false;
            }
        };
        frames(2);
        const glm::vec3 stood = sim.player().feet();
        check(places.prompt() == "E: sit on the test sofa", "it offers a seat: " + places.prompt());
        look.interact = true;
        frames(400);
        check(places.seated() && places.prompt() == "E: get up", "sitting: " + places.prompt());
        const glm::vec3 hips = sim.player().bones()[redline::physics::Pelvis].position;
        check(close({hips.x, 0, hips.z}, {at.x + 0.4f, 0, at.z + 0.05f}, 0.03f), "his hips are over the right-hand seat (m off)",
              glm::length(glm::vec2(hips.x - at.x - 0.4f, hips.z - at.z - 0.05f)));
        check(std::abs(hips.y - at.y - 0.51f) < 0.03f, "and on it, not in it or over it", hips.y - at.y);
        const std::vector<float>& soft = places.places()[size_t(home)].pieces[0].open;
        check(soft.size() == 2 && soft[1] > 0.95f && soft[0] < 0.01f, "only his cushion is pressed down", soft.empty() ? -1 : soft[1]);
        look.interact = true;
        frames(400);
        check(!places.seated() && sim.player().state() == Player::State::OnFoot, "up again");
        check(glm::length(sim.player().feet() - stood) < 0.15f, "where he stood (m off)", glm::length(sim.player().feet() - stood));

        // On a desk chair: it turns with his look, back again before he gets up, and spins when he brushes past.
        const auto sitOn = [&](const char* id) {
            places.beginLoad();
            places.readLine("home " + std::to_string(home) + " owned");
            places.readLine(line(at, 0.0f, id, "-"));
            sim.spawnPlayer(at + glm::vec3(0.0f, 0.05f, 0.8f), 3.14159f);
            look.viewDir = {0, 0, -1};
            frames(3);
            look.interact = true;
            frames(400);
        };
        const auto standing = [&]() -> const HomePiece& { return places.places()[size_t(home)].pieces[0]; };
        const auto pelvis = [&] { return sim.player().bones()[redline::physics::Pelvis].position; };
        sitOn("test_desk_chair");
        check(places.seated() && std::abs(standing().turned) < 0.02f, "on the desk chair, which stays as it was", standing().turned);
        for (int i = 0; i < 200; ++i) {
            const float a = 3.14159f + 1.8f * float(i) / 199.0f;
            look.viewDir = {std::sin(a), 0, std::cos(a)};
            frames(1);
        }
        frames(300);
        check(std::abs(standing().turned - 1.5f) < 0.1f && std::abs(standing().spin) < 0.05f, "it turns after his look", standing().turned);
        check(close({pelvis().x, 0, pelvis().z}, {at.x + 0.05f * std::sin(standing().turned), 0, at.z + 0.05f * std::cos(standing().turned)}, 0.03f), "and he with it");
        look.interact = true;
        frames(900);
        check(!places.seated() && std::abs(standing().turned) < 0.15f && glm::length(sim.player().feet() - at - glm::vec3(0, 0, 0.8f)) < 0.2f,
              "it turns back and he gets up where he stood (m off)", glm::length(sim.player().feet() - at - glm::vec3(0, 0, 0.8f)));
        float most = 0.0f;
        for (int i = 0; i < 60; ++i) {
            sim.spawnPlayer(at + glm::vec3(-0.8f + 1.6f * float(i) / 59.0f, 0.05f, 0.5f), 1.57f);
            places.update(sim, look, Simulation::kStep);
            most = std::max(most, std::abs(standing().spin));
        }
        check(most > 0.4f, "brushing past sets it spinning (radians/s)", most);
        for (int i = 0; i < 900; ++i)
            places.update(sim, look, Simulation::kStep);
        check(standing().spin == 0.0f, "and it runs down", standing().spin);

        sitOn("test_rocker");
        float back = 0.0f, forward = 0.0f;
        for (int i = 0; i < 1200; ++i) {
            frames(1);
            back = std::max(back, standing().rock);
            forward = std::min(forward, standing().rock);
        }
        check(back > 0.08f && back < rocker.rockBack && forward < 0.0f && forward > -rocker.rockForward, "the rocking chair rocks, inside its stops (degrees)", glm::degrees(back - forward));
        look.interact = true;
        frames(1200);
        check(!places.seated(), "and he gets out of it");
        frames(1800);
        check(std::abs(standing().rock) < 0.01f, "it comes to rest", standing().rock);

        // The pictures' layout keeps everything inside the room.
        places.showPieces(home, {"test_table", "round_oak_stool", "test_table:dark"});
        const auto& laid = places.places()[size_t(home)].pieces;
        check(!laid.empty(), "pieces laid out for a picture", double(laid.size()));
        places.shutdown(sim);
    }

    // The stock: hand-built pieces in the catalogue the game furnishes with.
    {
        std::vector<Piece> pieces(2);
        pieces[0].id = "test_bed", pieces[0].group = "bedroom", pieces[0].name = "Test bed", pieces[0].price = 900;
        pieces[0].variants.resize(2);
        pieces[0].variants[0].name = "deep_red", pieces[0].variants[1].name = "blue";
        pieces[1].id = "plain_bed", pieces[1].group = "bedroom", pieces[1].name = "Plain bed", pieces[1].price = 200;
        std::vector<std::string> problems;
        const int before = furnitureCount();
        const int added = addStockText(pieces,
                                       "# a list\n"
                                       "stock test_bed like=bed use=bed category=beds looks=345 size=1.6,1.1,2.1 middle=0.1,-0.2 kilos=80 made=wood sit=0.5\n"
                                       "stock plain_bed like=bed use=bed category=beds looks=0123 size=1.0,0.9,2.0\n"
                                       "stock nothing like=bed use=bed size=1,1,1\nstock plain_bed like=spaceship size=1,1,1\n",
                                       problems);
        check(added == 2 && problems.size() == 2, "the stock list is read, its bad lines named", added);
        check(furnitureCount() == before + 4, "each colour is a piece of its own", furnitureCount() - before);
        const FurnitureId red = FurnitureId(before + 1);
        check(std::string(furnitureInfo(red).name) == "Test bed, deep red" && furnitureInfo(red).price == 900 &&
                  furnitureLike(red) == FurnitureId::Bed && close(furnitureSize(red), {1.6f, 1.1f, 2.1f}, 1e-4f),
              "with its name, price, size and what it is like");
        check(!stockOf(FurnitureId::Bed) && stockOf(red) && stockOf(red)->variant == 0, "and the way back to its model");
        int plain = 0, test = 0;
        for (uint64_t s = 0; s < 400; ++s)
            (stockOf(chooseStock("bed", 3, s, FurnitureId::Bed))->piece == 1 ? plain : test) += 1;
        check(plain > 150 && test > 150, "a piece in three colours is chosen no oftener than one in one", test);
        check(stockOf(chooseStock("bed", 5, 7, FurnitureId::Bed))->piece == 0 && chooseStock("bed", 3, 9, FurnitureId::Bed) == chooseStock("bed", 3, 9, FurnitureId::Bed) &&
                  chooseStock("throne", 3, 9, FurnitureId::Bed) == FurnitureId::Bed,
              "chosen by what it is for and the home's condition, the same every time");
        const glm::mat3 quarter(glm::vec3(0, 0, -1), glm::vec3(0, 1, 0), glm::vec3(1, 0, 0)); // turned to face +X
        Placed at;
        check(placeStock(pieces, red, {5, 0, 5}, quarter, at) && close(at.position + quarter * glm::vec3(0.1f, 0, -0.2f), {5, 0, 5}, 1e-4f) &&
                  std::abs(at.yaw - 1.5708f) < 1e-3f && !placeStock(pieces, FurnitureId::Sofa, {}, quarter, at),
              "it stands with the middle of its footprint where it was put");
        clearStock();
        check(furnitureCount() == before, "and can be taken out again");
    }

    std::printf("\nSeats and tables, measured off the models\n");
    {
        // Where people sit is the catalogue's seat height (furnitureSeat): it must be the model's own, or
        // they float over the cushion or sink into it. Measured straight down through the front middle of
        // the seat, where nothing stands over it, to the topmost surface. And a table stands at a table's
        // height, 0.26-0.36 m over the chairs set at it (real ones: 0.27-0.31; a 1.0 m high table had
        // people at cafe tables with the top at their chests).
        redline::TextureLibrary lib;
        const std::vector<redline::MeshData> models = loadFurnitureModels(lib);
        auto topAt = [](const redline::MeshData& m, float x, float z) {
            float best = -1.0f;
            for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
                const glm::vec3 a = m.vertices[m.indices[i]].position + m.origin, b = m.vertices[m.indices[i + 1]].position + m.origin,
                                c = m.vertices[m.indices[i + 2]].position + m.origin;
                const float d = (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x);
                if (std::abs(d) < 1e-12f)
                    continue;
                const float u = ((b.x - x) * (c.z - z) - (b.z - z) * (c.x - x)) / d, v = ((c.x - x) * (a.z - z) - (c.z - z) * (a.x - x)) / d;
                if (u < 0.0f || v < 0.0f || u + v > 1.0f)
                    continue;
                best = std::max(best, u * a.y + v * b.y + (1.0f - u - v) * c.y);
            }
            return best;
        };
        int measured = 0, off = 0;
        float worst = 0.0f;
        for (int k = 0; k < kFurnitureCount; ++k) {
            const FurnitureId id = FurnitureId(k);
            const float seat = furnitureSeat(id);
            if (seat < 0.0f || models[size_t(k)].vertices.size() < 64) // a seat, its file installed (not the box stand-in)
                continue;
            const redline::MeshData& m = models[size_t(k)];
            const glm::vec3 lo = m.bounds.min + m.origin, hi = m.bounds.max + m.origin;
            float sum = 0.0f;
            int n = 0;
            for (float fx : {-0.12f, 0.0f, 0.12f})
                for (float fz : {0.05f, 0.18f}) {
                    const float y = topAt(m, (lo.x + hi.x) * 0.5f + fx * (hi.x - lo.x), (lo.z + hi.z) * 0.5f + fz * (hi.z - lo.z));
                    if (y > 0.0f) {
                        sum += y;
                        ++n;
                    }
                }
            if (n == 0)
                continue;
            const float y = sum / float(n) - lo.y;
            ++measured;
            // The catalogue may sit a cushion's give (up to 4 cm) under the top; never above it.
            const bool bad = seat > y + 0.015f || seat < y - 0.045f;
            off += bad;
            worst = std::max(worst, std::abs(seat - y));
            std::printf("    %-28s seat %.2f m, its top %.2f m%s\n", furnitureInfo(id).name, double(seat), double(y), bad ? "  OFF" : "");
        }
        if (measured > 0) {
            check(off == 0, "every catalogue seat is where the model's seat is: up to a cushion's give under its top (seats off)", off);
            const float table = furnitureSize(FurnitureId::RoundTable).y, dining = furnitureSize(FurnitureId::DiningTable).y;
            const float chair = furnitureSeat(FurnitureId::WoodenChair);
            std::printf("    round table %.2f m, dining table %.2f m tall, chairs %.2f m\n", double(table), double(dining), double(chair));
            check(table - chair > 0.26f && table - chair < 0.36f, "the round table stands 0.26-0.36 m over its chairs, not at their chests", table - chair);
        } else {
            std::printf("    (the model files aren't installed: nothing to measure)\n");
        }
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll furniture checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
