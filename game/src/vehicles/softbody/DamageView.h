#pragma once
// Drawing crashed cars: the body mesh bent to follow its crash lattice
// (CrashSystem.h), with creases where the metal folded and bare metal where
// the paint scraped off; hood, trunk, doors and bumpers drawn as their own
// pieces so they can swing and fall off; shattered side windows gone and
// windscreens crazed; the engine block showing when the hood is open or gone;
// steam and smoke from a hurt engine; fuel puddles; and the pieces lying in
// the road.
//
// Meshes are only re-bent when a car's shape changes (a crash), spread over
// the worker threads; swinging panels just move their piece.

#include "CrashSystem.h"
#include "../DoorCuts.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <future>
#include <thread>
#include <unordered_map>
#include <vector>

namespace sandbox::softbody {

// Which piece each triangle of a car's mesh is drawn with: -1 the shell, else the part (CarStructure::parts).
// The mesh is sorted by where each triangle sits (CarStructure::partOf), then piece by piece: each separate
// bit of mesh (a trim strip, a hinge, a handle, a mirror, a badge, a panel cut from the skin) goes whole with
// whatever holds most of it, so nothing stays half on the car and half on a panel that came off. (vvslov
// 12-24: "a trim piece going over a door or a hinge", "the vehicles need to come apart cleaner".) A big
// stretch of skin that runs past a panel's edges (a body built as one skin) is still cut triangle by triangle.
struct PieceStats {
    size_t bitsMadeWhole = 0, trianglesMoved = 0;
};
std::vector<int> pieceOfTriangles(const CarStructure& st, const CarShape& shape, const redline::MeshData& mesh, bool glass,
                                  PieceStats* stats = nullptr);

// How many triangles a model's light body has once cut for the damage view (its long triangles split, so a dent
// bends only the skin near it): for checks that a crashed car draws its own body and nothing else.
size_t cutTriangleCount(const redline::MeshData& body);

class DamageView {
public:
    DamageView(const std::vector<CarModelData>& models, const CrashSystem& crashes);
    ~DamageView();

    // Draws a crashed car's body, glass and panels (not its wheels). `near`:
    // the detailed model (with see-through glass) or the far one. Returns
    // false (and draws nothing) if the car hasn't crashed: draw it as usual.
    bool drawBody(const Car& car, const glm::vec3& pos, const glm::quat& rot, const glm::vec4& params, bool near,
                  const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    // A car's own engine bay for a wreck whose hood has sprung or torn off (main: OneOffDetail::bay), null when it
    // isn't at hand: the generic stand-in is drawn then.
    std::function<const redline::Mesh*(int model, float dist)> ownBay;
    // Pieces in the road and fuel on the ground.
    void drawDebris(float blend, const glm::vec3& viewPos, const std::vector<std::unique_ptr<Car>>& cars,
                    const std::vector<const redline::Mesh*>& wheelMeshes, std::vector<redline::MeshInstance>& out);
    // An undamaged car with a door open: the body as built with its doors swung on their
    // hinges (out, or up and forward for scissor doors). Called by drawBody.
    bool drawOpenDoors(const Car& car, const glm::vec3& pos, const glm::quat& rot, const glm::vec4& params, bool near,
                       std::vector<redline::MeshInstance>& out);
    // Forget cars not drawn since the last call (they've been tidied away or are far off).
    void endFrame();
    // Bend in the frame that asks (checks and tools: the bent body is there as soon as drawBody returns) rather
    // than on a thread of its own, the bent meshes put in over the next frames (the game: main.cpp turns this
    // off). The vertices come out the same either way.
    bool inlineBends = true;

    // Waits for every body still being cut in the background and puts the pieces in (for checks and tools: the
    // game draws a car as it was meanwhile), and for every bend still being worked out (drawn at the next draw).
    void finishCuts();
    // How long the last re-bend took (ms: working out its vertices, plus putting them on the card when inline).
    float lastBendMs() const { return m_lastBendMs; }
    // Of the last bend's vertices, how many were worked out again (the rest kept from the bend before).
    size_t lastBendRedone() const { return m_lastBendRedone; }
    size_t lastBendVertices() const { return m_lastBendVertices; }
    // For checks: a crashed car's near body shell (not its panels), as built and as last bent, vertex for vertex,
    // both in the car's frame. False if it hasn't been bent yet.
    // For checks: the area (m2) of a part's piece of the model's light body as cut now, or -1 if not cut.
    double pieceArea(int model, int part) const;
    bool shellBuiltAndBent(const Car& car, std::vector<redline::Vertex>& built, std::vector<redline::Vertex>& bent,
                           std::vector<uint32_t>& indices) const;

private:
    // One model's meshes split into the shell and each part, tied to the lattice.
    struct Piece {
        redline::MeshData data;                // vertices in the car frame, as built
        std::vector<SkinWeights> skin;
        bool glass = false;
    };
    struct Split {
        std::vector<Piece> shell;              // [near body, near glass, far body]
        std::vector<std::vector<Piece>> parts; // [part][near body, near glass, far body]
        bool built[3] = {false, false, false};
        // The model's packVersion each variant was cut from: a supercar's or heavy truck's light copy is read
        // only when one is about (CarPacks.h), so its pieces are cut again once the real mesh is in.
        int version[3] = {-1, -1, -1};
        // The near body's long triangles split (splitLongEdges): only for a model that has crashed, cut again in
        // the background at its first hit, so the hundreds of models cut at start-up don't carry the extra skin.
        bool fine = false;
        int doorGen[3] = {0, 0, 0}; // the DoorCut::generation each variant was cut with (0: CarStructure's panels)
        int stamp[3] = {0, 0, 0};   // a new number each time a variant is cut (what was bent or uploaded from it follows)
    };
    struct Bent {
        std::unique_ptr<redline::Mesh> mesh;
        std::vector<redline::Vertex> vertices;
        bool hidden = false;                   // shattered side window, gone
        size_t indexCount = 0;                 // of the piece it was made from
        float putAt = 0.0f;                    // when its vertices last went in (game time)
        bool still = false;                    // settled into a still mesh (no per-frame copies kept for it)
        bool behind = false;                   // its mesh is an older shape than its vertices (no room on the card then)
        // The still mesh being packed on another thread (prepareMeshUpload), for the vertices put in at settleFor.
        std::shared_future<std::shared_ptr<std::pair<redline::MeshData, std::unique_ptr<redline::PreparedUpload>>>> settling;
        float settleFor = -1.0f;
    };
    // The nodes and dents that changed since a variant's last bend (all of them: nothing to keep).
    struct Changes {
        bool all = true;
        std::vector<uint8_t> nodes;    // per node: 1 = moved or folded since
        std::vector<Dent> dents;       // dents new, grown or gone since (their reach is redone)
        std::vector<uint8_t> parts;    // per part: 1 = swung since (its piece is redone)
    };
    // A bend worked out on a thread of its own (inlineBends off): what it was given, and what came of it.
    struct BendWork {
        int model = 0, variant = 0;
        int stamp = 0; // the pieces' Split::stamp it was bent from
        DamageSnapshot snap;
        std::vector<Dent> dents;
        Changes changes;
        std::vector<std::vector<redline::Vertex>> vertices; // [0] the shell, [p + 1] part p (last bend's, then this one's)
        std::vector<uint8_t> keep;                           // per piece: may keep last bend's vertices where nothing moved
        std::vector<uint8_t> shattered;                      // per part: its window broke
        size_t redone = 0, total = 0;
        std::vector<size_t> pieceRedone;                     // per piece: vertices worked out again (0: as it was)
        // Per piece that moved: its still mesh, packed on the bend's thread (no per-frame copies, nothing made on
        // the main thread but the copy). Empty with REDLINE_BEND_DYNAMIC=1 (the old dynamic meshes).
        std::vector<std::unique_ptr<redline::MeshData>> meshes;
        std::vector<std::unique_ptr<redline::PreparedUpload>> prepared;
        std::vector<uint8_t> behind;  // per piece: its mesh was left behind last time (packed again, moved or not)
        std::vector<uint8_t> noRoom;  // per piece: packed, but the card had no room ready for it
        float ms = 0.0f;
    };
    struct BendJob {
        std::shared_ptr<BendWork> work;
        std::future<void> done;
        size_t next = 0;    // pieces put in so far (a first bend makes its meshes a few a frame)
        bool first = false; // the car's first bend: not drawn bent until all of it is in
        int behind = 0;     // pieces left at their last shape (no room on the card)
    };
    struct CarMeshes {
        BendJob jobs[3];
        uint32_t shapeVersion[3] = {0, 0, 0};
        uint32_t dentVersion[3] = {0, 0, 0};
        int behind[3] = {0, 0, 0}; // pieces whose mesh is an older shape: bent again as soon as it's due
        int splitVersion[3] = {-1, -1, -1};    // the Split::version its meshes were bent from
        Bent shell[3];
        std::vector<std::array<Bent, 3>> parts;
        std::vector<bool> shattered;           // per part: its window has gone
        bool seen = false;
        float bentAt = -1e9f;                  // when it was last bent (drawBody's time)
        float nearAt = -1e9f;                  // when its near body and glass were last drawn
        // What each variant was last bent from: the next bend redoes only the vertices whose nodes or dents changed
        // since (a crash bends the metal where it hit; the rest of the body keeps last time's vertices).
        struct Basis {
            std::vector<glm::vec3> pos;
            std::vector<glm::mat3> grad;
            std::vector<float> crumple;
            std::vector<glm::mat3> partRot;
            std::vector<glm::vec3> partPos;
            std::vector<Dent> dents;
        };
        Basis basis[3];
    };
    struct DebrisMesh {
        std::unique_ptr<redline::Mesh> mesh;
        std::future<redline::MeshData> job; // its shape, being worked out on a thread of its own
        bool seen = false;
    };

    // Splits a model's mesh into shell and parts, once (the prewarm thread or
    // the first crash, whichever comes first; the other waits for it).
    void build(int model, int variant, bool parallel = true);
    // Cuts a split's variant from `src` (any thread: it reads only what it's given).
    static void cutInto(Split& split, const CarStructure& st, const CarShape& shape, const redline::MeshData& src, int variant,
                        bool parallel, bool fine, const DoorCut* doors = nullptr);
    // A handed-over car's real doors, hood and trunk for that variant (DoorCuts.h), if matched to its light copy.
    std::shared_ptr<const DoorCut> doorsFor(int model, int variant) const;
    std::atomic<int> m_stamps{0};
    // On the main thread: true once the model's pieces for that variant can be drawn. A model read on demand is
    // cut in the background (false until then, unless an older cut still stands). fine: the near body split
    // fine (a crashed car); recut: take a newer door match too (else the older cut stands).
    bool cutReady(int model, int variant, bool fine = false, bool recut = false);
    struct Cut {
        std::future<Split> result;
        int version = -1;
        bool fine = false;
        int doorGen = 0;
    };
    std::unordered_map<size_t, Cut> m_cuts; // model * 3 + variant
    void bend(const Car& car, CarMeshes& cm, int variant);
    void bendPiece(const Piece& piece, const CarStructure& st, const DamageSnapshot& snap, const std::vector<Dent>& dents,
                   int part, Bent& out, bool* shatteredOut, const Changes* changes = nullptr);
    // Works out a piece's bent vertices into `vertices` (any thread: it reads only what it's given). `keep`: the
    // vertices hold this piece's last bend, so only those that `changes` reach are worked out again.
    static void bendVertices(const Piece& piece, const CarStructure& st, const DamageSnapshot& snap, const std::vector<Dent>& dents,
                             int part, std::vector<redline::Vertex>& vertices, bool keep, const Changes* changes, bool parallel,
                             bool* shatteredOut, size_t* redoneOut);
    // Puts a piece's bent vertices on the card (main thread): its mesh made the first time, updated after.
    void putIn(const Piece& piece, Bent& out, bool changed = true);
    // A bent piece left alone a while becomes a still mesh: a dynamic one keeps three CPU-side copies of its
    // vertices and of their motion, and a second copy of them on the card, for every piece of every wreck.
    bool settle(const Piece& piece, Bent& b, int& starts);
    // What a bend works from (main thread): what changed since the last one, and the basis kept for the next.
    Changes changesSince(const Car& car, CarMeshes& cm, int variant);
    // Starts a variant's bend on a thread of its own; true if it did. And puts in a finished one: true once all of
    // its pieces are in (`first`: its meshes are being made, a few a frame, within this frame's budget).
    bool startBend(const Car& car, CarMeshes& cm, int variant);
    bool finishBend(CarMeshes& cm, int variant);
    std::unique_ptr<std::atomic<int>[]> m_bending; // per model: bends being worked out from its pieces (they stay put meanwhile)
    std::vector<BendJob> m_orphans;                // bends of cars no longer drawn, left to finish

    const std::vector<CarModelData>& m_models;
    const CrashSystem& m_crashes;
    std::vector<Split> m_split;
    std::unique_ptr<std::mutex[]> m_splitLocks; // one per model
    // Splits every model in the background after start-up, so the first
    // crash doesn't stall a frame (~90 ms in the cloud).
    std::thread m_prewarm;
    std::atomic<bool> m_stopPrewarm{false};
    std::unordered_map<uint32_t, CarMeshes> m_cars;
    // Per model: the pieces as built, uploaded once (drawn for doors opening on undamaged cars).
    struct RestMeshes {
        std::unique_ptr<redline::Mesh> shell[3];
        std::vector<std::array<std::unique_ptr<redline::Mesh>, 3>> parts;
        int version[3] = {-1, -1, -1}; // the Split::version they were uploaded from
    };
    std::vector<RestMeshes> m_rest;
    std::unordered_map<uint32_t, DebrisMesh> m_debris;
    std::unique_ptr<redline::Mesh> m_engine, m_radiator, m_steam, m_smoke, m_puddle;
    std::vector<int8_t> m_ownCooling; // per model: -1 not known yet, 1 its light body has a radiator of its own
    bool hasOwnCooling(int model);
    std::unique_ptr<redline::Mesh> m_shardMesh[size_t(ShardKind::Count)]; // glass and bits on the road (one unit-sized mesh a kind)
    float m_lastBendMs = 0.0f;
    std::atomic<size_t> m_lastBendRedone{0};
    size_t m_lastBendVertices = 0;
    // Re-bending a car is ~1-3 ms. A wreck that keeps getting knocked (lying on rubble,
    // in a pile of other wrecks, burning) changed its shape every frame and was bent every
    // frame: "car damage: bend" 12-26 ms in the Tuesday playtest. Each car is bent at most
    // every kBendEvery seconds, and a frame spends at most kBendBudgetMs on re-bends.
    static constexpr float kBendEvery = 0.12f;
    static constexpr float kBendBudgetMs = 3.0f;
    static constexpr float kSettleAfter = 2.0f; // s without a bend before a piece becomes a still mesh
    static constexpr int kSettleStarts = 4;     // still meshes started packing a frame (on other threads)
    // A wreck only seen from past the near distance for this long lets its bent near body and glass go (each a
    // copy of the car's near model, ~1 MB on the card and three more in shared memory: 537 of them, 341 MB on
    // the card, after the PC's blast run on 12-28); they are bent again from scratch if it comes near.
    static constexpr float kForgetNearAfter = 8.0f;
    float m_bendSpentMs = 0.0f;
    float m_now = 0.0f; // game time of the frame being drawn (drawBody's)
    int m_settleStarts = 0; // still meshes started packing this frame
    size_t m_bendBytes = 0; // bent pieces' bytes sent to the card this frame
    static constexpr size_t kBendBytesPerFrame = 12u << 20; // (the first piece of a frame always goes)
    // And at most kDebrisBudgetMs making the meshes of newly thrown panels.
    static constexpr float kDebrisBudgetMs = 4.0f;
    float m_debrisSpentMs = 0.0f;
};

} // namespace sandbox::softbody
