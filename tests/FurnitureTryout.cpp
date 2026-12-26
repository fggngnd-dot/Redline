// Tries out every piece of the furniture catalogue the way a player would (no window):
// Teo walks up to it in a home, looks at each door, drawer, lamp and lever and presses E,
// then sits in every seat and gets up again. Measures what a picture can't show:
//
//   * a moving part nobody can reach or that never gets where it should;
//   * a lamp that lights nothing, or stays lit when switched off;
//   * hips in the wrong place, and the seat's height against the model's own surface;
//   * a seat he can't get out of.
//
// Run RedlineFurnitureTryout FOLDER [piece...]; non-zero exit if anything failed.

#include "Simulation.h"
#include "World.h"
#include "furniture/FurnitureStream.h"
#include "places/PlaceSystem.h"

#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <redline/Model.h>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::furniture;

namespace {

int g_faults = 0;
void fault(const Piece& p, const std::string& what)
{
    std::printf("  FAULT %s: %s\n", p.id.c_str(), what.c_str());
    ++g_faults;
}
std::string num(float v)
{
    char s[32];
    std::snprintf(s, sizeof s, "%.3f", double(v));
    return s;
}

// The highest point of the model within `reach` of a spot, with its parts posed `open` and below `under`.
float surfaceAt(const Piece& piece, const std::vector<float>& open, float x, float z, float under)
{
    redline::TextureLibrary sets;
    std::vector<std::string> names;
    std::vector<redline::MeshData> meshes;
    if (!redline::loadGltfParts(piece.gltf, sets, names, meshes))
        return -1.0f;
    float top = -1.0f;
    for (size_t i = 0; i < names.size(); ++i) {
        const NodeRole role = nodeRole(names[i], piece.id);
        if (role.lod > 0)
            continue;
        glm::mat3 r(1.0f);
        glm::vec3 o(0.0f);
        for (size_t k = 0; k < piece.moving.size(); ++k)
            if (piece.moving[k].node == role.base)
                piece.partPose(k, open, r, o);
        const redline::MeshData& m = meshes[i];
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            const glm::vec3 a = r * m.vertices[m.indices[t]].position + o, b = r * m.vertices[m.indices[t + 1]].position + o,
                            c = r * m.vertices[m.indices[t + 2]].position + o;
            const float d = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
            if (std::abs(d) < 1e-9f)
                continue;
            const float u = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / d, v = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / d;
            if (u < 0.0f || v < 0.0f || u + v > 1.0f)
                continue;
            const float y = u * a.y + v * b.y + (1.0f - u - v) * c.y;
            if (y < under)
                top = std::max(top, y);
        }
    }
    return top;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::printf("RedlineFurnitureTryout FOLDER [piece...]\n");
        return 2;
    }
    const std::vector<Piece> catalogue = scanCatalogue(argv[1]);
    auto world = std::make_shared<const World>(WorldSettings{});
    Simulation sim(world);
    // A quiet street and a fed Teo: the try-out runs for most of a game day, and a street fight, a car,
    // or going that long without eating or drinking knocks him down mid-sofa, which reads as a seat he
    // can't get up from.
    sim.fightEnabled = false;
    sim.revengeEnabled = false;
    sim.trafficEnabled = false;
    sim.pedestriansEnabled = false;
    sim.servicesEnabled = false;
    sim.bodyEnabled = false;
    sim.godMode = true;
    PlaceSystem places(*world);
    places.setCatalogue(&catalogue);
    // The roomiest floor there is, so nothing is in the way.
    int home = -1;
    FloorArea room{};
    float most = 0.0f;
    for (int i = 0; i < kPlaceCount; ++i)
        for (const FloorArea& f : places.places()[size_t(i)].design.floors)
            if (const float a = std::min(f.max.x - f.min.x, f.max.z - f.min.z); a > most) {
                most = a;
                home = i;
                room = f;
            }
    if (home < 0 || catalogue.empty()) {
        std::printf("Nothing to try\n");
        return 2;
    }
    const glm::vec3 middle{(room.min.x + room.max.x) * 0.5f, room.min.y, (room.min.z + room.max.z) * 0.5f};
    int pieces = 0, parts = 0, lamps = 0, seats = 0;
    for (const Piece& piece : catalogue) {
        bool wanted = argc == 2 && piece.group != "test";
        for (int i = 2; i < argc; ++i)
            wanted |= piece.id == argv[i];
        if (!wanted || (piece.moving.empty() && piece.seats.empty()))
            continue;
        ++pieces;
        std::printf("  tried %s/%s\n", piece.group.c_str(), piece.id.c_str());
        glm::vec3 at = middle, lo, hi;
        piece.extent(lo, hi);
        at.y += piece.stands == Piece::Stands::Wall ? piece.wallHeight : piece.stands == Piece::Stands::Top ? 0.75f : 0.0f;
        PlaceInput look;
        const auto fresh = [&] {
            places.beginLoad();
            places.readLine("home " + std::to_string(home) + " owned");
            std::ostringstream s;
            s << "piece " << home << " " << piece.id << " - " << at.x << " " << at.y << " " << at.z << " 0";
            places.readLine(s.str());
        };
        const auto standing = [&]() -> const HomePiece& { return places.places()[size_t(home)].pieces[0]; };
        const auto frames = [&](int n) {
            for (int i = 0; i < n; ++i) {
                sim.update(SimInput{}, Simulation::kStep);
                places.update(sim, look, Simulation::kStep);
                look.interact = false;
            }
        };
        // Stands at x, z from the piece and looks at a point of it.
        const auto face = [&](float x, float z, const glm::vec3& target) {
            const glm::vec3 feet{at.x + x, middle.y + 0.05f, at.z + z};
            const glm::vec3 to = at + target - feet;
            sim.spawnPlayer(feet, std::atan2(to.x, to.z));
            look.viewPos = feet + glm::vec3(0.0f, 1.6f, 0.0f);
            look.viewDir = glm::normalize(at + target - look.viewPos);
            frames(3);
            look.viewPos = sim.player().feet() + glm::vec3(0.0f, 1.6f, 0.0f);
            look.viewDir = glm::normalize(at + target - look.viewPos);
            frames(1);
        };
        // Spots to stand at: in front, to its sides, behind.
        std::vector<glm::vec2> spots;
        for (const float out : {0.45f, 0.75f}) {
            for (const float x : {0.0f, 0.35f, -0.35f, 0.8f, -0.8f})
                spots.push_back({(lo.x + hi.x) * 0.5f + x, hi.z + out});
            spots.push_back({hi.x + out, (lo.z + hi.z) * 0.5f});
            spots.push_back({lo.x - out, (lo.z + hi.z) * 0.5f});
            spots.push_back({(lo.x + hi.x) * 0.5f, lo.z - out});
        }
        // Where he looks at a part: its front, and for a lid its front edge.
        const auto aim = [](const MovingPart& m) {
            glm::vec3 p = (m.lo + m.hi) * 0.5f;
            if (m.node.find("drawer") != std::string::npos || m.node.find("dial") != std::string::npos)
                p.z = m.hi.z;
            if (m.node.find("lid") != std::string::npos)
                p = {p.x, m.hi.y, m.hi.z - 0.04f};
            return p;
        };
        for (size_t k = 0; k < piece.moving.size(); ++k) {
            const MovingPart& m = piece.moving[k];
            if (!m.action(false) || m.with >= 0)
                continue;
            ++parts;
            const bool lamp = m.lumens > 0.0f;
            lamps += lamp;
            const float rest = piece.rest.empty() ? 0.0f : piece.rest[k];
            bool reached = false, done = false;
            float got = -1.0f;
            for (const glm::vec2& s : spots) {
                fresh();
                // What stands in front of it is opened first.
                if (m.behind >= 0) {
                    const MovingPart& front = piece.moving[size_t(m.behind)];
                    face(s.x, s.y, (front.lo + front.hi) * 0.5f);
                    look.interact = true;
                    frames(200);
                }
                glm::mat3 r;
                glm::vec3 o;
                face(s.x, s.y, (m.lo + m.hi) * 0.5f); // (a piece's parts are set up once he is near)
                if (standing().open.size() != piece.moving.size())
                    continue;
                piece.partPose(k, standing().open, r, o);
                face(s.x, s.y, r * (lamp && m.lo == m.hi ? m.pivot : aim(m)) + o);
                const bool was = standing().opened[k];
                look.interact = true;
                frames(1);
                if (standing().opened[k] == was)
                    continue; // looked at something else from here
                reached = true;
                frames(240);
                got = standing().open[k];
                done = std::abs(got - (1.0f - rest)) < 0.02f;
                if (lamp) {
                    Placed on;
                    on.position = at;
                    on.open = &piece.rest;
                    std::vector<redline::LocalLight> lit, dark;
                    addLamps(piece, on, lit);
                    on.open = &standing().open;
                    addLamps(piece, on, dark);
                    if (dark.size() >= lit.size())
                        fault(piece, m.node + " doesn't go out when switched off");
                }
                break;
            }
            if (!reached)
                fault(piece, "can't reach " + m.node + " with E from any side");
            else if (!done)
                fault(piece, m.node + " stops at " + num(got));
        }
        for (size_t k = 0; k < piece.seats.size(); ++k) {
            ++seats;
            const Seat& s = piece.seats[k];
            const glm::vec3 out{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
            // Walks up to the front edge of that seat.
            float reach = 0.3f;
            while (reach < 1.6f && s.position.x + out.x * reach > lo.x - 0.3f && s.position.x + out.x * reach < hi.x + 0.3f &&
                   s.position.z + out.z * reach > lo.z - 0.3f && s.position.z + out.z * reach < hi.z + 0.3f)
                reach += 0.05f;
            fresh();
            face(s.position.x + out.x * reach, s.position.z + out.z * reach, s.position);
            const std::string said = places.prompt();
            const glm::vec3 stood = sim.player().feet();
            look.interact = true;
            frames(420);
            const std::string name = "seat " + std::to_string(k + 1);
            if (!places.seated()) {
                fault(piece, name + ": E gives \"" + said + "\" instead of sitting");
                continue;
            }
            const glm::vec3 hips = sim.player().bones()[redline::physics::Pelvis].position - at;
            const std::vector<float> open = standing().open;
            float top = -1.0f; // (slats have gaps between them)
            for (const float dx : {0.0f, 0.03f, -0.03f})
                if (top < 0.0f || top < s.position.y - 0.05f)
                    top = std::max(top, surfaceAt(piece, open, s.position.x + dx, s.position.z, s.position.y + 0.15f));
            const float off = glm::length(glm::vec2(hips.x - s.position.x, hips.z - s.position.z));
            if (off > (piece.rockRadius > 0.0f ? 0.1f : 0.06f)) // (a rocker carries him to and fro)
                fault(piece, name + ": hips " + num(off) + " m to the side of it");
            if (top < 0.0f)
                fault(piece, name + ": no surface under it");
            else if (std::abs(top - s.position.y) > 0.035f)
                fault(piece, name + ": he sits at " + num(s.position.y) + " m, the model's surface there is " + num(top) + (top < s.position.y ? " (floats)" : " (sinks in)"));
            for (size_t m = 0; m < piece.moving.size(); ++m)
                if (piece.moving[m].tips == int(k) && open[m] > 0.05f)
                    fault(piece, name + ": didn't fold down under him");
            look.interact = true;
            frames(900);
            if (places.seated() || sim.player().state() != Player::State::OnFoot)
                fault(piece, name + ": can't get up");
            else if (glm::length(sim.player().feet() - stood) > 0.4f)
                fault(piece, name + ": gets up " + num(glm::length(sim.player().feet() - stood)) + " m from where he stood");
            for (size_t m = 0; m < piece.moving.size(); ++m)
                if (piece.moving[m].tips == int(k) && standing().open.size() > m && standing().open[m] < 0.95f)
                    fault(piece, name + ": didn't tip up again");
        }
    }
    places.shutdown(sim);
    std::printf("%d pieces tried: %d moving parts (%d lamps), %d seats, %d faults\n", pieces, parts, lamps, seats, g_faults);
    return g_faults ? 1 : 0;
}
