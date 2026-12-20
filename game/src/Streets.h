#pragma once
// The street network as traffic and people use it: which way each road
// leaves a junction, where the lanes and the stop lines are, which junctions
// have traffic lights and what colour they show, and where the sidewalks and
// crosswalks are. All of it is worked out from the world plan (World.h) on
// the fly, so nothing has to be stored and any street on the island works.
//
// Junctions sit where the grid lines cross: junction (lx, lz) is the square
// of road at grid line X = lx and grid line Z = lz. Traffic drives on the
// right, one moving lane each way on city streets (the kerb lanes are for
// parking).

#include "World.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace sandbox {

// The four ways along the grid.
enum class Heading : uint8_t { PosX, NegX, PosZ, NegZ };

inline glm::vec2 headingDir(Heading h)
{
    switch (h) {
    case Heading::PosX: return {1, 0};
    case Heading::NegX: return {-1, 0};
    case Heading::PosZ: return {0, 1};
    default: return {0, -1};
    }
}
// The right-hand side of a heading (where its lane is).
inline glm::vec2 rightOf(glm::vec2 d) { return {-d.y, d.x}; }
inline bool alongX(Heading h) { return h == Heading::PosX || h == Heading::NegX; }
inline Heading opposite(Heading h)
{
    switch (h) {
    case Heading::PosX: return Heading::NegX;
    case Heading::NegX: return Heading::PosX;
    case Heading::PosZ: return Heading::NegZ;
    default: return Heading::PosZ;
    }
}
// Turning right / left from a heading.
Heading turnRight(Heading h);
Heading turnLeft(Heading h);
// The junction one block on from (lx, lz) going `h`.
inline void step(int& lx, int& lz, Heading h)
{
    const glm::vec2 d = headingDir(h);
    lx += int(d.x);
    lz += int(d.y);
}

enum class Signal : uint8_t { None, Green, Yellow, Red };

namespace streets {

// Centre of junction (lx, lz) on the ground plane.
glm::vec2 junctionCentre(const World& w, int lx, int lz);
// The road leaving junction (lx, lz) going `h` (None if there isn't one).
RoadKind roadFrom(const World& w, int lx, int lz, Heading h);
// How many roads meet at a junction (0 if it isn't one).
int armCount(const World& w, int lx, int lz);
// Distance from the road's centre line to the middle of the moving lane.
float laneOffset(const World& w);
// A sensible speed limit on a road (m/s).
float speedLimit(RoadKind kind);

// Busy city junctions have traffic lights; the rest are all-way stops.
bool hasSignals(const World& w, int lx, int lz);
// Is there power to the lights here? A blacked-out district's signals go
// dark and its junctions turn into all-way stops (power/PowerGrid). The game
// sets where there is power; without it, everywhere has.
using PowerQuery = bool (*)(const void* context, glm::vec2 point);
void setPowerQuery(PowerQuery query, const void* context);
bool hasPower(glm::vec2 point);
// Lights that exist and are on.
bool signalsWorking(const World& w, int lx, int lz);
// The light facing traffic that travels along X (or along Z) into the
// junction, `time` seconds into the game.
Signal signalFor(const World& w, int lx, int lz, bool travellingAlongX, float time);
// Seconds until that light next changes (for drivers deciding whether to go on yellow).
float signalTimeLeft(const World& w, int lx, int lz, bool travellingAlongX, float time);
// Walking across a road is safe when the traffic along that road has a red light.
bool walkSignal(const World& w, int lx, int lz, bool crossingRoadAlongX, float time);

// Movable bridges (infra/Bridges.h): is the road leaving junction (lx, lz)
// going `h` shut by a bridge's gates right now? Traffic waits at the stop
// line for it, as for a red light. The game sets who answers; unset, never.
using BridgeQuery = bool (*)(const void* context, int axis, int line, int k);
void setBridgeQuery(BridgeQuery query, const void* context);
bool bridgeClosed(const World& w, int lx, int lz, Heading h);
// The strip the road leaving junction (lx, lz) going `h` runs on: axis 0 =
// roadX(k, line), axis 1 = roadZ(line, k) (World::movableBridgeAt's terms).
void roadStrip(int lx, int lz, Heading h, int& axis, int& line, int& k);

// Height of the road surface at a point on a road (bridges and country roads
// aren't at street level).
float roadHeight(const World& w, glm::vec2 p);

// How busy the streets are around a point: 0 open country .. 1 downtown.
float trafficDensity(const World& w, glm::vec2 p);

// Blocks with sidewalks people walk around (city blocks and parks).
bool hasSidewalk(const World& w, int bx, int bz);
// A corner of a block's sidewalk, inset `inset` metres from the kerb.
// corner: 0 (low x, low z), 1 (high x, low z), 2 (high x, high z), 3 (low x, high z): counter-clockwise seen from above.
glm::vec2 sidewalkCorner(const World& w, int bx, int bz, int corner, float inset);

} // namespace streets
} // namespace sandbox
