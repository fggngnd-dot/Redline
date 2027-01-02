#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <vector>
#include <string>

namespace redline {

// What a surface is made of. The shader uses this to add detail such as
// windows on building walls or grain on asphalt.
enum class Material : uint32_t {
    Plain = 0,
    Facade = 1,   // building wall: gets procedural windows
    Asphalt = 2,  // road surface
    Concrete = 3, // sidewalks, kerbs
    Foliage = 4,  // trees, grass
    Glass = 5,    // glass towers: reflective curtain wall
    Emissive = 6, // light sources, glows
    Interior = 7, // indoor surfaces: lit by room lights, not the sun
    Window = 8,   // a real window pane: glass with a lit room behind it ("interior mapping")
    Skin = 9,     // people's skin: soft light that bleeds through (subsurface look)
    Hair = 10,    // hair: dark, with a sheen running along the strands
    Paint = 11,   // car paint under a clear coat. uv.x = metallic flake (0 solid .. 1 metallic, -1 - flake = a fixed colour the instance doesn't tint; or
                  // per instance). Multiplied by the instance's paint colour (MeshInstance::params)
                  // unless uv.x is 2: a two-tone's second colour, the same on every one. uv.y = where road
                  // grime collects (0..1), -1 a skin's inner face, 2..3 crash damage (how much has scraped off)
    Metal = 12,   // bare metal: chrome, alloy wheels, brake discs. uv.x = roughness (0 = 0.25)
    CarGlass = 13,// tinted vehicle glass: dark, mirror-like
    Lamp = 14,    // a car light behind its lens. uv.x = kind: 0 headlight, 1 tail/brake, 2 reversing, 3 indicator,
                  // 4 a dash display, 5 a daytime running light (both lit in the vertex colour with the ignition),
                  // 7 a thin LED tail strip, 8 a truck's clearance or marker lamp (lit in the vertex colour with the lights).
                  // Lit by the instance's light switches (MeshInstance::params.w)
    Sign = 15,    // a printed or lit shop sign: its texture, glowing at night
    Water = 16,   // the lake, rivers and sea: moving waves that mirror the sky (and, in Direct3D 12, the city)
    Terrain = 17, // natural ground: blends three texture sets. layer = the base (grass);
                  // uv.x = rock layer + 256 x sand layer; uv.y = how rocky (0..1);
                  // colour.r = how sandy (0..1), colour.g = how lush the grass is (0 dry .. 1 green)
    Leaves = 18,  // leaf cards on trees and bushes: needs a texture layer whose ARM red channel is the
                  // leaf's outline (below 0.5 = a hole, cut out, also in the shadows). Lit from both
                  // sides, and sunlight glows through it from behind
    Strands = 19, // hair cards (and eyelashes): cut out like Leaves (ARM red = outline), with a
                  // sheen that runs along the strands (the texture's v direction)
    LightSprite = 21, // a far-off light (street lamp) as a glowing disc: every vertex sits at the light's
                      // centre with uv = its corner (-1..1); the vertex shader turns it to face the camera,
                      // at least ~2 pixels across. Colour = the light's. Only at night; casts no shadow
    Decal = 22,   // a mark laid on a surface (oil stain, crack, tyre marks, graffiti...): a card a
                  // centimetre or two off the surface, pulled a little toward the camera so it never
                  // fights the surface, its texture layer's ARM red = how much shows (soft, dithered
                  // with temporal AA). Casts no shadow; fades out by ~120 m
    Blood = 20,   // blood: the vertex colour, glossy while wet (a soft sheen, not a mirror), matt as it
                  // dries. uv.x = how dry (0 wet .. 1 dry). No texture
    Rain = 23,    // falling rain (look step 12): each drop a streak, 4 corners sharing one spot in a
                  // camera-centred box (position, metres from the box centre); uv = its corner (x -1..1
                  // across, y 0..1 along). The vertex shader drops it with the wind and wraps it round the
                  // camera; colour red = when it shows (drops show while red < rain). See-through
    Ice = 26,     // ice on the water (winter S5): clear black ice with its bubbles and cracks, white
                  // snow ice, snow drifted over it. Colour: r = snow cover (0..1), g = how white the
                  // ice is (0 clear .. 1 white), b = how rotten (thawing: grey, wet, candled).
                  // uv.x = thickness (m); uv.y = 0 the top, 1 a broken edge, 2 a pancake
    Eye = 24,     // an eyeball: its texture (sclera, iris, pupil) under a wet, mirror-smooth cornea
                  // that catches the sky and lights. Colour darkens it where the lids shade it
    Gem = 28,     // a gemstone (GemProject): flat facets that flash with fire (each colour bent its own way)
                  // and brilliance, lit from inside by whatever light falls on it. Colour = the body colour
                  // (or MeshInstance::params rgb if set). uv.x = optics: 0 clear faceted, 1 included
                  // faceted, 2 opaque polished, 3 opal play of colour, 4 star stone, 5 cat's eye, 6 pearl,
                  // 7 banded, 8 glittering (aventurine, sunstone), 9 labradorite flash. uv.y = refractive index
    Rock = 25,    // natural stone (boulders, crags, scree): its texture set projected from all three
                  // directions in the world (no UVs; for things that don't move), lichen-spotted,
                  // mossy on top by MeshInstance params.x (0..1). Colour multiplies it
    Fur = 27,     // an animal's coat: hairs grown in the shader in the coat's own surface coordinates
                  // (uv, metres; u runs the way the hair lies, root to tip), layer = -1 - the fur's
                  // length in millimetres (no texture). The mesh itself is the dense undercoat;
                  // copies drawn with MeshInstance params.w flag 8192 are fur shells, pushed out
                  // along the normal by params.x (0..1) of the length, showing only the hairs that
                  // reach that high. Colour = the coat's
    Neon = 29,    // a neon sign's glass tube (redline/Neon.h): glows its gas's colour, flickers by its
                  // state. Colour = linear glow colour x brightness (not sRGB: may go over 1).
                  // uv.x = state (0..7) + 8 blockout-painted + 16 phosphor-coated + seed (0..1);
                  // uv.y = blink code (neon::blinkCode, whole number); layer = -(1 + tube radius x 10).
                  // MeshInstance params.x = how much of the sign is switched on (hours x grid power)
};

// Fur's length rides in Vertex::layer (see Material::Fur).
inline float furLayer(float lengthMetres) { return -1.0f - float(int(lengthMetres * 1000.0f + 0.5f)); }
inline float furLengthOf(float layer) { return layer < -1.0f ? (-layer - 1.0f) * 0.001f : 0.0f; }
// A character's own wetness (rain soaking in, sweat, fresh blood: the game's
// CharacterGrime) rides in the fractional part of Vertex::material, so the
// vertex stays 52 bytes: material = M + 0.01 + 0.47 x wet (0..1). The whole
// number is still the Material (everything reads it rounded). Surfaces without
// it (a whole number, all the world) take the weather's wetness instead.
// packVertices moves it into the GPU vertex's spare normal.w for the shaders.
//
// Skin detail (hair/skin thread HF1): skin on a character pack's layers also
// carries how its face is moving, for expression wrinkles and blood flow. Then
// the fraction is NEGATIVE and packs three numbers: own wetness (none, or 0..1
// in 62 steps), strain (-1 stretched .. 0 at rest .. +1 bunched up, 63 steps)
// and flush (0..1, 16 steps: blood in the face from effort or anger). The
// shaders read the skin's detail layer (the next texture layer) for these
// vertices: packVertices puts strain and flush in the GPU vertex's colour.w.
namespace skindetail {
constexpr int kWetSteps = 64, kStrainSteps = 64, kFlushSteps = 16;
constexpr float kSpan = 0.47f, kBase = 0.01f;
constexpr int kCount = kWetSteps * kStrainSteps * kFlushSteps;
inline float clamp01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
inline int roundi(float x) { return int(x + (x < 0.0f ? -0.5f : 0.5f)); }
struct Fields {
    float wet = -1.0f;  // -1: none (takes the weather's)
    float strain = 0.0f;
    float flush = 0.0f;
};
inline float encode(float material, const Fields& f)
{
    const float m = float(int(material + 0.5f));
    const int wq = f.wet < 0.0f ? 0 : 1 + roundi(clamp01(f.wet) * 62.0f);
    const float s = f.strain < -1.0f ? -1.0f : (f.strain > 1.0f ? 1.0f : f.strain);
    const int sq = roundi(s * 31.0f) + 31;
    const int fq = roundi(clamp01(f.flush) * 15.0f);
    const int idx = (wq * kStrainSteps + sq) * kFlushSteps + fq;
    return m - (kBase + kSpan * float(idx) / float(kCount - 1));
}
inline bool has(float material) { return material - float(int(material + 0.5f)) < -0.005f; }
inline Fields decode(float material)
{
    Fields f;
    const float frac = -(material - float(int(material + 0.5f)));
    int idx = roundi((frac - kBase) / kSpan * float(kCount - 1));
    idx = idx < 0 ? 0 : (idx >= kCount ? kCount - 1 : idx);
    const int fq = idx % kFlushSteps, sq = (idx / kFlushSteps) % kStrainSteps, wq = idx / (kFlushSteps * kStrainSteps);
    f.wet = wq == 0 ? -1.0f : float(wq - 1) / 62.0f;
    f.strain = float(sq - 31) / 31.0f;
    f.strain = f.strain > 1.0f ? 1.0f : f.strain;
    f.flush = float(fq) / 15.0f;
    return f;
}
} // namespace skindetail

inline float withOwnWetness(float material, float wet)
{
    wet = wet < 0.0f ? 0.0f : (wet > 1.0f ? 1.0f : wet);
    if (skindetail::has(material)) {
        skindetail::Fields f = skindetail::decode(material);
        f.wet = wet;
        return skindetail::encode(material, f);
    }
    const float m = float(int(material + 0.5f));
    return m + 0.01f + 0.47f * wet;
}
// -1 = none (takes the weather's), else 0..1.
inline float ownWetness(float material)
{
    if (skindetail::has(material))
        return skindetail::decode(material).wet;
    const float f = material - float(int(material + 0.5f));
    if (f < 0.005f)
        return -1.0f;
    const float w = (f - 0.01f) / 0.47f;
    return w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w);
}
// Marks skin as reading its detail layer, keeping any own wetness; strain -1..1, flush 0..1.
inline float withSkinDetail(float material, float strain, float flush)
{
    skindetail::Fields f;
    f.wet = ownWetness(material);
    f.strain = strain;
    f.flush = flush;
    return skindetail::encode(material, f);
}
// The GPU vertex's colour.w: 1 = no skin detail, else 2 + (strain step x 16 + flush step) / 512.
inline float skinDetailColourW(float material)
{
    if (!skindetail::has(material))
        return 1.0f;
    const skindetail::Fields f = skindetail::decode(material);
    const int sq = skindetail::roundi(f.strain * 31.0f) + 31;
    const int fq = skindetail::roundi(f.flush * 15.0f);
    return 2.0f + float(sq * 16 + fq) / 512.0f;
}

// One corner of a triangle. 52 bytes.
struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec3 color;     // sRGB, 0..1. Multiplies the texture (white = the texture's own colour)
    float material;      // a Material value
    glm::vec2 uv{0.0f};  // texture coordinates (in metres for world surfaces: see TextureLayerDesc::tileMetres)
    float layer = -1.0f; // which texture set paints it (an index from TextureLibrary), -1 = none
};
static_assert(sizeof(Vertex) == 52, "the renderers' vertex layouts assume 52 bytes");

// The compact copy of a Vertex the graphics card keeps: 40 bytes instead of
// 52 (less video memory, less to read per vertex). The renderers' vertex
// layouts unpack it for the shaders, which see the same values as before.
struct GpuVertex {
    glm::vec3 position;
    int16_t normal[4];   // normalised direction, snorm16; w: own wetness (0 = none, else 0.002 + 0.998 x wet)
    uint16_t color[4];   // half floats (w unused)
    glm::vec2 uv;        // full floats: the terrain packs layer numbers into uv.x
    uint16_t material;   // half float (exact for whole numbers up to 2048)
    uint16_t layer;      // half float
};
static_assert(sizeof(GpuVertex) == 40, "the renderers' vertex layouts assume 40 bytes");
void packVertices(const Vertex* in, size_t count, GpuVertex* out);
// The same, in pieces on the worker pool (redline/Parallel.h): for big meshes
// re-packed every frame on the main thread (Teo, crumpled cars).
void packVerticesParallel(const Vertex* in, size_t count, GpuVertex* out);

// Which bones move a vertex of a skinned mesh, and how much (GPU skinning).
// Weights are 0..255 and add up to 255. 8 bytes.
struct SkinVertex {
    uint8_t bone[4] = {0, 0, 0, 0};
    uint8_t weight[4] = {255, 0, 0, 0};
};
static_assert(sizeof(SkinVertex) == 8, "the renderers' skin layouts assume 8 bytes");

struct Bounds {
    glm::vec3 min{1e30f};
    glm::vec3 max{-1e30f};
    void include(const glm::vec3& p);
    bool valid() const { return min.x <= max.x; }
};

// A small piece of a big static mesh (virtual geometry, see redline/Clusters.h):
// up to 124 triangles that sit next to each other, stored as one run of the
// mesh's index buffer, with a sphere round them and a cone holding all their
// facing directions, so the renderer can skip the piece when it is off
// screen, hidden, or turned away. Positions are like the mesh's vertices
// (relative to MeshData::origin).
//
// Detail levels (milestone G3): a clustered mesh also holds simpler versions
// of itself, cluster by cluster (meshoptimizer's cluster LOD DAG, the way
// Nanite does it). Each cluster carries two spheres with an error in metres:
// `coarse`, how far the simpler version that replaces this cluster's group
// strays from it (huge for the simplest level: nothing replaces it), and
// `finer`, how far this cluster strays from the more detailed clusters it
// replaced (negative for the original triangles). A cluster is drawn where
// the coarse error would show (over a pixel on screen) and its own error
// would not, so exactly one version of every part of the mesh is drawn, with
// no cracks between neighbours that picked different levels. 80 bytes.
struct Cluster {
    glm::vec3 center{0.0f};
    float radius = 0.0f;
    glm::vec3 coneAxis{0.0f, 1.0f, 0.0f}; // the average facing direction
    float coneCutoff = 1.0f;              // cos of the cone's half angle; 1 or more = facing every way (never skipped as facing away)
    uint32_t firstIndex = 0;              // into the mesh's index buffer
    uint32_t indexCount = 0;              // 3 per triangle
    float coarseError = 3.0e38f;          // metres; 3e38 = the simplest level
    float finerError = -1.0f;             // metres; negative = the original triangles
    glm::vec3 coarseCenter{0.0f};
    float coarseRadius = 0.0f;
    glm::vec3 finerCenter{0.0f};
    float finerRadius = 0.0f;
};
static_assert(sizeof(Cluster) == 80, "the Direct3D 12 culling shader's cluster layout assumes 80 bytes");
// Neighbouring clusters under one sphere: one test skips (or keeps) them all.
// With detail levels a group is the clusters simplified together, so they
// share their coarse sphere and error (copied here for the group test).
struct ClusterGroup {
    glm::vec3 center{0.0f};
    float radius = 0.0f;
    uint32_t firstCluster = 0;
    uint32_t clusterCount = 0;
    float coarseError = 3.0e38f;
    glm::vec3 coarseCenter{0.0f};
    float coarseRadius = 0.0f;
    uint32_t level = 0; // 0 = the original triangles
};
struct ClusterSet {
    std::vector<Cluster> clusters;
    std::vector<ClusterGroup> groups;
    // Groups [0, baseGroups) hold the original triangles, which are indices
    // [0, baseIndexCount) of the mesh; simpler levels follow (detail levels only).
    uint32_t baseGroups = 0;
    uint32_t baseIndexCount = 0;
    bool lod() const { return baseGroups < groups.size(); }
    bool empty() const { return clusters.empty(); }
};
// A run of a mesh's index buffer to draw: indices [first, first + count).
struct IndexRange {
    uint32_t first = 0;
    uint32_t count = 0;
};

// CPU-side geometry: build it, then upload it as a Mesh.
//
// Vertex positions are relative to `origin`. Keeping each chunk's numbers
// small (a few hundred metres at most) keeps them precise even far from the
// centre of a big map. `bounds` is always in world space.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Bounds bounds;
    glm::vec3 origin{0.0f};
    // How much brighter it shines when lit than its own colour (a glTF material's
    // emissive factor over its base colour): a dark bulb or pixel that lights up.
    float glow = 1.0f;
    // Optional, one per vertex: a skinned mesh (people, animals), bent by
    // bones on the GPU. Draw it with MeshInstance::bones set.
    std::vector<SkinVertex> skin;
    // Optional: the mesh cut into clusters (buildClusters in redline/Clusters.h,
    // which also reorders `indices` to match). Kept by the Mesh so the renderer
    // can draw only the pieces that show. Rebuild it after changing the indices.
    // With detail levels, `indices` also holds the simpler levels after
    // clusters.baseIndexCount: drawn whole, a mesh draws only that first part.
    ClusterSet clusters;
    // The indices of the mesh drawn whole (all of them unless it has detail levels).
    size_t drawnIndexCount() const { return clusters.baseIndexCount ? clusters.baseIndexCount : indices.size(); }

    // Re-expresses every vertex relative to a new origin (same world positions).
    void rebase(const glm::vec3& newOrigin);
    bool empty() const { return indices.empty(); }
};

// A mesh's copy on the graphics card. Each renderer (Direct3D 12, OpenGL)
// has its own kind; only that renderer looks inside.
class GpuMesh {
public:
    virtual ~GpuMesh() = default;
    // Dynamic meshes only: replaces every vertex (same count; the triangles stay).
    virtual void updateVertices(const Vertex* vertices, size_t count) = 0;
    // The same with the vertices already packed (packVertices, e.g. on a worker thread).
    virtual void updatePacked(const GpuVertex* vertices, size_t count) { (void)vertices, (void)count; }
    // Dynamic meshes: from now on also work out how far each vertex moved since last frame (Mesh::trackMotion).
    virtual void trackMotion() {}
    // False while its data is still on the way to video memory (a streamed
    // upload on the copy queue): drawing it now would show garbage. Callers
    // that stream keep drawing what they had until this turns true.
    virtual bool resident() const { return true; }
};

// The part of an upload that can run on any thread (packing the vertices
// into the GPU's format, writing them into upload memory, reserving video
// memory), made by MeshUploader::prepare. Only its renderer looks inside.
class PreparedUpload {
public:
    virtual ~PreparedUpload() = default;
    std::vector<struct LayerDensity> layerDensity; // texture use (below), worked out on the worker too
    bool hasLayerDensity = false;
};

// How finely a mesh's surfaces use a texture set: texture coordinates per metre of surface (an area-weighted
// high end over its triangles; world surfaces in metres give 1). With the set's tiling and size it says how close
// the camera must come before the set's top mip shows (redline/TextureUse.h).
struct LayerDensity {
    uint16_t layer = 0;
    float uvPerMetre = 1.0f;
    glm::vec3 min{0.0f}, max{0.0f}; // where on the mesh it is: the box round its triangles (vertex + origin)
};
std::vector<LayerDensity> layerDensities(const MeshData& data);

// Static meshes are uploaded once. Dynamic ones (skinned characters) get new
// vertex positions every frame.
enum class MeshUsage { Static, Dynamic };

// Something that can put geometry on the graphics card: the running renderer.
class MeshUploader {
public:
    virtual ~MeshUploader() = default;
    virtual std::unique_ptr<GpuMesh> upload(const MeshData& data, MeshUsage usage) = 0;
    // Static meshes only, from ANY thread (the world streamer's workers):
    // everything but the last step. Null = not supported (OpenGL), then the
    // whole upload happens on the main thread as before.
    virtual std::unique_ptr<PreparedUpload> prepare(const MeshData&) { return nullptr; }
    // Main thread: the last step. The copy may still be in flight
    // (GpuMesh::resident() says when it has landed).
    virtual std::unique_ptr<GpuMesh> finish(std::unique_ptr<PreparedUpload>) { return nullptr; }
    // Main thread: sends the copies finish() recorded so far to the GPU
    // (else they go with the next frame).
    virtual void flushPrepared() {}
};

// The renderer calls this when it starts (and with nullptr when it stops).
// Every Mesh made after that goes to it. Meshes must be made and destroyed
// on the main thread, while the renderer exists.
void setMeshUploader(MeshUploader* uploader);

// Runs MeshUploader::prepare on the current uploader, from any thread
// (null if there is none or it can't). setMeshUploader waits for calls in
// progress, so the renderer can't go away under one.
std::unique_ptr<PreparedUpload> prepareMeshUpload(const MeshData& data);
// Main thread: MeshUploader::flushPrepared on the current uploader.
void flushMeshUploads();

// Meshes put on the graphics card since the last call, and how big they were:
// the hitch detector names first-use work with it (a mesh built and uploaded
// in the middle of play is a common cause of a stutter).
struct UploadCounters {
    uint32_t meshes = 0;
    uint64_t bytes = 0;
};
UploadCounters takeUploadCounters();

// What kind of thing a new mesh is, for the video memory breakdown (meshBytesByKind): set for a scope with
// MeshKind ("cars: near bodies"); without one a mesh counts under the frame section it was made in (the
// profiler's open Scope) or, before the first frame, the default kind (the loading screen's stage). Names
// must outlive the meshes (string literals, or internKind()).
class MeshKind {
public:
    explicit MeshKind(const char* kind);
    ~MeshKind();
    MeshKind(const MeshKind&) = delete;
    MeshKind& operator=(const MeshKind&) = delete;

private:
    const char* m_previous;
};
void setDefaultMeshKind(const char* kind);
const char* internKind(const std::string& kind); // a name that lives as long as the program
struct MeshKindBytes {
    const char* kind;
    size_t bytes;  // about what the graphics card holds for them (packed vertices, indices, clusters)
    size_t meshes;
};
// Every live mesh's bytes summed by kind, biggest first.
std::vector<MeshKindBytes> meshBytesByKind();
size_t liveMeshBytes();

// True while `mesh` is a Mesh that exists (any thread). The renderer skips a
// draw of a mesh that has been destroyed (a pointer kept past its mesh's life)
// and logs it, instead of reading freed memory; meshesDrawnAfterFree() counts
// those (checks and CI fail on it).
class Mesh;
bool meshAlive(const Mesh* mesh);
uint64_t meshesDrawnAfterFree();
void noteMeshDrawnAfterFree(const Mesh* mesh = nullptr);
// Window::endFrame calls this: the memory of meshes destroyed two or more frames ago goes back to the system.
// all = everything held (the renderer is stopping: nothing can be drawn any more).
void releaseFreedMeshes(bool all = false);

// Geometry stored on the GPU, ready to draw.
class Mesh {
public:
    explicit Mesh(const MeshData& data, MeshUsage usage = MeshUsage::Static);
    // A static mesh whose upload was prepared on another thread
    // (prepareMeshUpload of the same data; null = upload it here as usual).
    Mesh(const MeshData& data, std::unique_ptr<PreparedUpload> prepared);
    ~Mesh();
    // Dynamic meshes: new positions for every vertex (same count), and the new world bounds.
    void updateVertices(const std::vector<Vertex>& vertices, const Bounds& bounds);
    // The same, packed already (packVertices): the packing can run on any thread, this only hands them over.
    void updatePackedVertices(const std::vector<GpuVertex>& vertices, const Bounds& bounds);
    // Dynamic meshes whose vertices keep their meaning from frame to frame (a skinned body, not a pool of
    // particles): the renderer gets each vertex's own motion, so temporal anti-aliasing and upscaling keep a
    // turning face sharp instead of smearing it (Direct3D 12).
    void trackMotion();
    bool tracksMotion() const { return m_tracksMotion; }
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    // A destroyed Mesh's memory is held back until two frames have ended (releaseFreedMeshes), wherever it was
    // destroyed from: a draw list made earlier in the frame may still name it, and the renderer skips it
    // (meshAlive) instead of finding a new mesh, or another object, at the same address. Make shared ones with
    // std::shared_ptr<Mesh>(new Mesh(...)), not std::make_shared, which goes round this.
    static void* operator new(std::size_t size);
    static void operator delete(void* p) noexcept;

    const GpuMesh* gpu() const { return m_gpu.get(); }
    // Its data has reached video memory (always, except just after a streamed upload).
    bool resident() const { return !m_gpu || m_gpu->resident(); }
    const Bounds& bounds() const { return m_bounds; }
    const glm::vec3& origin() const { return m_origin; }
    size_t vertexCount() const { return m_vertexCount; }
    size_t triangleCount() const { return m_indexCount / 3; }
    bool skinned() const { return m_skinned; }
    // About what it takes on the card (vertices, indices, clusters; the memory breakdown's count).
    size_t gpuBytes() const { return m_gpuBytes; }
    // The clusters, if it was built with any (empty = always drawn whole).
    const ClusterSet& clusters() const { return m_clusters; }
    // The texture sets it uses and how finely (layerDensities).
    const std::vector<LayerDensity>& layerDensity() const { return m_layerDensity; }

private:
    std::unique_ptr<GpuMesh> m_gpu;
    bool m_tracksMotion = false;
    size_t m_indexCount = 0;
    size_t m_vertexCount = 0;
    Bounds m_bounds;
    glm::vec3 m_origin{0.0f};
    bool m_skinned = false;
    size_t m_gpuBytes = 0;
    ClusterSet m_clusters;
    std::vector<LayerDensity> m_layerDensity;
};

} // namespace redline
