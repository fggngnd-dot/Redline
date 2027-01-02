#pragma once
// vvslov's street props (the props project, private repository Redline-Environment-Props; fetched into
// assets/street-props/ by cmake/PropPacks.cmake, list in assets/props/street-pieces.txt) standing in for
// the older street furniture of StreetProps.cpp: cobra-head and heritage lamps, the city hydrant, litter
// bins, benches, meters, racks, newsracks, collection boxes, payphones, dumpsters, bags, manhole covers and
// the boxes on the sidewalk.
//
// Each piece is read from its .gltf in the states fetched (new, worn; derelict later), each state in its
// three levels of detail (<piece>_LOD0/1/2; the parts without a suffix, such as the stump, lamp lenses and a
// dumpster's lids and wheels, go with every level). Shared images (street-props/_shared/<set>/) are one texture
// set however many pieces use them. glow_ parts light up (Emissive), glass_ parts are glass, and the red of
// each vertex's COLOR_0 is its baked shade. The .parts.txt gives the solid boxes, the lights and the paint
// colour variants.
//
// Which piece and state a prop gets is chosen from its district and its own spot (so it never changes), in
// streetPropsForBlock. Without the files every prop keeps its older model: nothing here is needed to play.

#include "StreetProps.h"

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <redline/Mesh.h>
#include <redline/Photometry.h>
#include <redline/Textures.h>
#include <vector>

namespace sandbox::streetkit {

// The pieces the game knows (a table in StreetKit.cpp, one entry per line of assets/props/street-pieces.txt).
int pieceCount();
const char* pieceName(int piece); // e.g. "cobra_head_lamp_single"
StreetPropKind pieceKind(int piece); // Count: not a street prop (a signal's mast arm, a power pole)

// Are the piece's files there (its .parts.txt and new-state .gltf)? Safe from any thread; read once.
bool available(int piece);
// Any piece at all (the fetch ran).
bool anyAvailable();
// Do this world's modern streets get vvslov's lamps (their lenses glow themselves: the chunk's baked bulb,
// made for the older lamp's head, is left out)? Shy Town today, with the lamps fetched.
bool lampsFor(const WorldSettings& settings);

struct Box {
    glm::vec3 centre, half; // in the piece's own frame (front +Z, origin at its foot)
};
struct Light {
    glm::vec3 position;  // in the piece's own frame
    glm::vec3 color;     // linear
    float range = 10.0f; // metres
    float cone = 360.0f; // degrees (360: all round)
    glm::vec3 direction{0.0f, -1.0f, 0.0f};
};
struct PartsInfo {
    std::vector<Box> boxes;
    std::vector<Light> lights;
    float snap = -1.0f; // snaps off at this height (below 0: doesn't)
    int variants = 0;   // paint colour variants listed (besides the file's own colours)
};
// The piece's .parts.txt (empty if it isn't available). Safe from any thread.
const PartsInfo& parts(int piece);

// Picks a piece, state and colour for each prop from out[first..] (modern streets only: a past year keeps its
// own), and moves any that need more room than the older model so they stand where they should. Called by
// streetPropsForBlock: deterministic, the same on every thread.
void dress(const World& world, const BlockPlan& block, std::vector<StreetProp>& out, size_t first);

// The prop's solid box in the world (its boxes that reach below 1.2 m, turned by its yaw), if it has a piece.
bool collider(const StreetProp& prop, glm::vec3& min, glm::vec3& max);
// Its main light in the world (a lamp's head), if it has a piece with a light.
bool lightAt(const StreetProp& prop, glm::vec3& position, glm::vec3& direction);
// The fixture in its head: a cobra head holds the bigger road lamp of the same kind (a 150 W sodium or an LED
// cobra head for the post-top lantern `postTop` the district would have), the acorn post keeps the lantern.
redline::photometry::Fixture lampFixture(const StreetProp& prop, redline::photometry::Fixture postTop);
// Its loose body when knocked over: half sizes across, full height, as PropKnocks uses (false: no piece).
bool looseBox(const StreetProp& prop, glm::vec3& half, float& height);

// One piece in one state and paint variant (0 = the file's own), its three levels of detail as the game draws
// them (what Models holds on the GPU). For checks and tools. False with a reason if it can't be read.
bool readLevels(int piece, int state, int variant, redline::TextureLibrary& textures, std::array<redline::MeshData, 3>& out,
                std::string* error = nullptr);
constexpr int kStateCount = 2; // new, worn

// Do Shy Town's quiet all-way-stop corners get their stop signs (vvslov's; the older streets had none)?
bool stopSignsFor(const World& world);

// Power poles (PowerLines.cpp): vvslov's wooden pole, with a transformer where the line has one. Ready when
// fetched (any town, any year: wooden poles are as old as the wires).
bool polesReady();
constexpr float kKitPoleHeight = 12.2f; // to the pole-top pin
// The four points PowerLines hangs its wires from, in the pole's frame (X along the line, Z across it): the
// crossarm's two ends, the pole-top pin, the neutral lower down.
void poleWirePoints(glm::vec3 out[4]);

// One piece as it stands: which, its state and paint variant (a StreetProp carries the same three).
struct PieceLook {
    int16_t piece = -1; // -1: none (the older, code-built model)
    uint8_t state = 0, variant = 0;
};

// Traffic signals: vvslov's mast arm on TrafficLights.cpp's corner poles, the same at all four corners of a
// junction (the heritage arm on some of the Loop's), worn by district. Modern Shy Town only; piece -1 keeps the
// code-built pole. Main thread (remembers each junction's district).
PieceLook signalAt(const World& world, int lx, int lz, int corner);
// What of a kit signal stops people, cars, bullets and rockets (its parts.txt boxes, in the piece's frame: turn it
// by the light's yaw + kSignalYaw, as main draws it). False where the world's signals aren't vvslov's. Any thread.
bool signalColliders(const World& world, std::vector<redline::Bounds>& out);
// The pole for a site of PowerLines.h (id, transformer), and how it's turned (its X along the line).
PieceLook poleAt(uint64_t id, bool transformer);
// Street name signs: the name on a piece's blades (face_street_a, face_street_b), as numbers of the street name
// sheet (services::streetNumberAlongX/Z; -1: no blade there). For a stop sign's post (its corner's two streets)
// and the sign hanging from a signal's mast arm (the street it crosses).
void streetNames(const World& world, const StreetProp& prop, int names[2]);
int crossStreetName(const World& world, int lx, int lz, int corner);
// Where the hanging name sign goes on a signal's arm, in the arm's frame (between the pole and the first head).
PieceLook mastArmNameSign();
glm::vec3 mastArmNameSignAt(int armPiece);
float poleYaw(const glm::vec3& along);
// Its model stands turned half round from TrafficLights.cpp's frame: its arm reaches -X, its heads face +Z.
constexpr float kSignalYaw = 3.14159265f;
// A signal's lenses and walk lights, each drawn by itself lit or dark.
enum SignalLens { LensRed, LensAmber, LensGreen, LensWalk, LensDontWalk, kSignalLensCount };
// Where the lens's glow on the road comes from, in the piece's frame: the head out over the road.
glm::vec3 signalGlowPoint(int piece, SignalLens lens);

// The meshes, loaded once (registering texture sets: before the texture library is built). Main thread.
class Models {
public:
    // Reads every available piece. Returns how many were read.
    int load(redline::TextureLibrary& textures);
    bool empty() const { return m_meshes.empty(); }
    // The mesh to draw for the prop `distance` metres away (null: no piece, use the older one), and the one its
    // shadow uses.
    const redline::Mesh* mesh(const StreetProp& prop, float distance, const redline::Mesh** shadow = nullptr) const;
    const redline::Mesh* mesh(PieceLook look, float distance, const redline::Mesh** shadow = nullptr) const;
    // A signal's lens (null: the piece has none of that kind).
    const redline::Mesh* lens(PieceLook look, SignalLens lens, bool lit) const;
    // A name sign's blade (0: face_street_a, 1: face_street_b) printed with street `name` (null: none).
    const redline::Mesh* nameFace(int piece, int blade, int name) const;
    // Triangles at each level, summed over what was loaded (for the log).
    size_t triangles(int lod) const;

private:
    struct Look {
        int lod[3] = {-1, -1, -1};
        int lens[kSignalLensCount][2] = {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}}; // [lens][dark, lit]
    };
    const Look* find(PieceLook look) const;
    // [piece][state * (1 + variants) + variant]
    std::vector<std::vector<Look>> m_looks;
    std::vector<std::array<std::vector<int>, 2>> m_faces; // [piece][blade][name] -> mesh
    std::vector<std::unique_ptr<redline::Mesh>> m_meshes;
    size_t m_triangles[3] = {};
};

} // namespace sandbox::streetkit
