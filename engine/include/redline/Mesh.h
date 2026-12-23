#pragma once
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <vector>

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
    Paint = 11,   // car paint under a clear coat. uv.x = metallic flake (0 solid .. 1 metallic; or
                  // per instance). Multiplied by the instance's paint colour (MeshInstance::params)
                  // unless uv.x is 2: a two-tone's second colour, the same on every one
    Metal = 12,   // bare metal: chrome, alloy wheels, brake discs. uv.x = roughness (0 = 0.25)
    CarGlass = 13,// tinted vehicle glass: dark, mirror-like
    Lamp = 14,    // a car light behind its lens. uv.x = kind: 0 headlight, 1 tail/brake, 2 reversing, 3 indicator.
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
inline float withOwnWetness(float material, float wet)
{
    const float m = float(int(material + 0.5f));
    wet = wet < 0.0f ? 0.0f : (wet > 1.0f ? 1.0f : wet);
    return m + 0.01f + 0.47f * wet;
}
// -1 = none (takes the weather's), else 0..1.
inline float ownWetness(float material)
{
    const float f = material - float(int(material + 0.5f));
    if (f < 0.005f)
        return -1.0f;
    const float w = (f - 0.01f) / 0.47f;
    return w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w);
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
};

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
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    const GpuMesh* gpu() const { return m_gpu.get(); }
    // Its data has reached video memory (always, except just after a streamed upload).
    bool resident() const { return !m_gpu || m_gpu->resident(); }
    const Bounds& bounds() const { return m_bounds; }
    const glm::vec3& origin() const { return m_origin; }
    size_t vertexCount() const { return m_vertexCount; }
    size_t triangleCount() const { return m_indexCount / 3; }
    bool skinned() const { return m_skinned; }
    // The clusters, if it was built with any (empty = always drawn whole).
    const ClusterSet& clusters() const { return m_clusters; }

private:
    std::unique_ptr<GpuMesh> m_gpu;
    size_t m_indexCount = 0;
    size_t m_vertexCount = 0;
    Bounds m_bounds;
    glm::vec3 m_origin{0.0f};
    bool m_skinned = false;
    ClusterSet m_clusters;
};

} // namespace redline
