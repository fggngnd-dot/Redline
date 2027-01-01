// The walk-in plans (vehicles/WalkIn.h): read here, apart from the cabins, so the checks that build the car
// models alone (tests/CMakeLists.txt) need nothing of the physics or the player.
#include <algorithm>
#include "vehicles/WalkIn.h"

#include "CarModels.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <fstream>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace sandbox {

namespace {

constexpr float kPi = 3.14159265f;

glm::vec3 read3(std::istream& in)
{
    glm::vec3 v(0.0f);
    in >> v.x >> v.y >> v.z;
    return v;
}

} // namespace

std::shared_ptr<WalkInPlan> readWalkInPlan(const std::string& slug)
{
    static std::mutex lock;
    static std::unordered_map<std::string, std::shared_ptr<WalkInPlan>> cache;
    std::lock_guard<std::mutex> l(lock);
    if (const auto it = cache.find(slug); it != cache.end())
        return it->second;
    std::shared_ptr<WalkInPlan> plan;
    std::ifstream f(redline::assetPath("walk-in/" + slug + ".walk"));
    if (f) {
        plan = std::make_shared<WalkInPlan>();
        bool hasFloor = false;
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#')
                continue;
            std::istringstream in(line);
            std::string key;
            in >> key;
            if (key == "box") {
                plan->lo = read3(in);
                plan->hi = read3(in);
            } else if (key == "low") {
                plan->low = true;
            } else if (key == "door") {
                in >> plan->door;
                plan->doorLo = read3(in);
                plan->doorHi = read3(in);
            } else if (key == "floor") {
                in >> plan->floor;
                hasFloor = true;
            } else if (key == "nowheel") {
                plan->noWheel = true;
            } else if (key == "duck") {
                plan->duck = true;
            } else if (key == "deck") {
                float y = 0.0f;
                in >> y;
                plan->decks.push_back(y);
            } else if (key == "stairs" || key == "ladder") {
                float x = 0.0f, y = 0.0f, z = 0.0f;
                while (in >> x >> y >> z)
                    (key == "stairs" ? plan->stairs : plan->ladder).emplace_back(x, y, z);
            } else if (key == "opening") {
                plan->opening = true;
            } else if (key == "camp") {
                plan->camp = true;
            } else if (key == "headroom") {
                in >> plan->headroom;
            } else if (key == "doorway") {
                in >> plan->doorway;
            } else if (key == "doorpiece") {
                std::string piece;
                in >> piece;
                plan->doorPieces.push_back(piece);
            } else if (key == "outside") {
                plan->outside = read3(in);
            } else if (key == "ramp") {
                plan->ramp = true;
                plan->rampLo = read3(in);
                plan->rampHi = read3(in);
                in >> plan->rampWidth;
            } else if (key == "wheel") {
                plan->wheel = read3(in);
            } else if (key == "sit" || key == "bed") {
                WalkInPlan::Spot s;
                s.kind = key == "sit" ? WalkInPlan::Spot::Kind::Sit : WalkInPlan::Spot::Kind::Bed;
                float deg = 0.0f;
                in >> s.name;
                s.at = read3(in);
                in >> deg;
                s.yaw = deg * kPi / 180.0f;
                plan->spots.push_back(s);
            } else if (key == "use" || key == "usedoor") {
                WalkInPlan::Use u;
                u.door = key == "usedoor";
                in >> u.piece;
                u.lo = read3(in);
                u.hi = read3(in);
                std::getline(in >> std::ws, u.words);
                plan->uses.push_back(u);
            }
        }
        if (!hasFloor)
            plan->floor = plan->doorLo.y + 0.75f;
        if (plan->door < 0 || plan->hi.x <= plan->lo.x) {
            redline::log::warn("Walk-in plan for " + slug + " has no box or no door: left out");
            plan.reset();
        }
    }
    cache[slug] = plan;
    return plan;
}

void applyWalkInPlan(WalkInPlan& plan, std::vector<PiecePart>& parts)
{
    for (PiecePart& p : parts)
        if (std::find(plan.doorPieces.begin(), plan.doorPieces.end(), p.name) != plan.doorPieces.end()) {
            p.driver = PieceDriver::Door;
            p.which = plan.door & 3;
        }
    for (size_t u = 0; u < plan.uses.size(); ++u) {
        plan.uses[u].part = -1;
        for (size_t k = 0; k < parts.size(); ++k)
            if (parts[k].name == plan.uses[u].piece && parts[k].driver == PieceDriver::Fixed) {
                parts[k].driver = PieceDriver::Use;
                parts[k].which = int(u);
                plan.uses[u].part = int(k);
            }
    }
}

} // namespace sandbox
