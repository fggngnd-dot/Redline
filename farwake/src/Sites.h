#pragma once
// Places worth finding on a planet: crash sites with a story, sealed vaults,
// caves under slabs of rock, settlements, and old standing stones. Where they
// are and what is in them follows from the planet's seed.
#include "Ships.h"
#include "Solids.h"

namespace farwake {

enum class SiteKind { Wreck, Vault, Cave, Settlement, Obelisk, Count };
const char* siteName(SiteKind k);

struct SiteThing { // something at a site to use, relative to the site
    enum Kind { Log, Crate, Survivor, Relic, Trader, Settler, Stone, Raider } kind = Log;
    glm::vec3 at{0.0f};
    float yaw = 0.0f;
    int item = -1, amount = 0;
    uint64_t id = 0;
};

struct Site {
    uint64_t id = 0;
    SiteKind kind = SiteKind::Wreck;
    glm::dvec3 at{0.0}; // from the planet's centre, on the ground
    glm::dmat3 axes{1.0};
    std::string name;
    float radius = 20.0f;
    // Wrecks
    int ship = 0;
    glm::mat3 lie{1.0f};       // how the hull lies
    glm::vec3 sunk{0.0f};
    std::string who, log, cause;
    bool survivor = false, ambush = false;
    std::vector<SiteThing> things;
    std::vector<Edit> edits;   // what it did to the ground
    sandbox::destruction::StructureSpec spec; // elements empty: nothing to break
};

// The sites within `radius` metres of a point (from the planet's centre).
std::vector<Site> sitesNear(const Globe& globe, const StarSystem& system, const glm::dvec3& at, double radius, const Look& look);
Site makeSite(const Globe& globe, const StarSystem& system, SiteKind kind, uint64_t id, const glm::dvec3& dir, const Look& look);

// Pieces for building bases.
enum class Piece { Floor, Wall, Door, Window, Roof, Ramp, Pillar, Dome, // structure
                   Storage, Refiner, Workbench, Bed, Lamp, Beacon, Turret, Planter, Pad, Count };
struct PieceInfo {
    const char* name;
    const char* about;
    bool structure;
    std::array<std::pair<Item, int>, 3> cost; // Item::Count = none
};
const PieceInfo& pieceInfo(Piece p);
// The elements of a structural piece at a place in its base (quarter turns), added to a spec.
void addPiece(sandbox::destruction::StructureSpec& spec, Piece p, const glm::vec3& at, int turns, const Look& look);
redline::MeshData pieceMesh(Piece p, const Look& look); // the others, and ghosts of any

} // namespace farwake
