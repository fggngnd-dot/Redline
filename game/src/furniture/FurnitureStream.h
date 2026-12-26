#pragma once
// Loads the furniture catalogue's models and textures only while something
// wants them drawn, so the catalogue's size costs nothing: background threads
// read and compress, then a texture and a piece a frame go to the graphics
// card. Texture sets live in the renderer's spare layers and are shared by
// their image files' paths: any number of pieces in the same oak or linen
// take one layer. Pieces (then textures) unused the longest make room.

#include "furniture/FurnitureCatalog.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <redline/Renderer.h>
#include <redline/Textures.h>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace sandbox::furniture {

// One copy of a piece standing somewhere.
struct Placed {
    int piece = 0;    // index into the catalogue
    int variant = -1; // -1 = as modelled
    glm::vec3 position{0.0f};
    float yaw = 0.0f;
    const glm::mat3* basis = nullptr;         // its axes instead of `yaw`: lying where it was knocked over
    const std::vector<float>* open = nullptr; // per moving part, 0..1 (null = all shut)
    float rock = 0.0f;                        // a rocking chair: rocked back this far (radians)
    bool satOn = false;                       // do `open`'s cushions count (someone may be sitting)?
    bool hideCloth = false;                   // leave out its loose bedding (cloth_ nodes): someone's asleep under covers of their own
};

struct StreamStats {
    int pieces = 0, loading = 0;    // on the graphics card; on their way
    int layersUsed = 0, layers = 0; // spare texture layers
    int layersShared = 0;           // times a piece wanted a set another had already brought in
    size_t meshBytes = 0;
    size_t drawn[3] = {};           // copies drawn last frame, by detail level
    int waiting = 0;                // 1 if a texture is waiting for a free layer
};

// The detail level for a copy this far from its surface (metres), and how far through the
// cross-fade to the next one it is (0 = not fading).
int lodFor(float distance, int lods, float& fade);

// The soft shade a piece throws on the floor round it: one patch per solid box that
// reaches down to it (or nearly: a table's top shades a little too).
void addLamps(const Piece& piece, const Placed& at, std::vector<redline::LocalLight>& out); // what its lit lamps throw into the room
void addContactShade(const Piece& piece, const Placed& at, std::vector<redline::GroundOccluder>& out);

class FurnitureStream {
public:
    // Texture layers to ask TextureLibrary::build for.
    static constexpr uint32_t kLayers = 48;

    explicit FurnitureStream(std::vector<Piece> pieces);
    ~FurnitureStream();
    FurnitureStream(const FurnitureStream&) = delete;
    FurnitureStream& operator=(const FurnitureStream&) = delete;

    const std::vector<Piece>& pieces() const { return m_pieces; }
    int find(const std::string& id) const;

    // After each Renderer::setTextures: which layers are free, and their size.
    // (Everything on the card is dropped and comes back at the new size.)
    void useLayers(uint32_t first, uint32_t count, uint32_t size);

    // Once a frame, before draw(). `wait` finishes everything asked for so far (loading, pictures).
    void update(redline::Renderer& renderer, bool wait = false);
    // Adds the copy's meshes, at the detail its distance needs. Not loaded yet: asks for it, draws
    // nothing and returns false.
    bool draw(const Placed& at, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    // Its box (the piece's own space), once loaded.
    bool bounds(int piece, int variant, redline::Bounds& out) const;
    size_t triangles(int piece, int variant, int lod) const;
    int lods(int piece, int variant) const;

    StreamStats stats() const;

    // How much narrower than the usual 70 degrees the picture is (1 = not): a long lens sees detail from further off.
    float lens = 1.0f;

private:
    struct PartMesh {
        redline::MeshData data; // until it is on the card
        std::unique_ptr<redline::Mesh> mesh;
        size_t triangles = 0;
        int lod = -1;
        int moving = -1; // index into Piece::moving
        redline::Bounds box;
        float glow = 1.0f; // a glow_ part: how much brighter it is lit than its own colour
        bool glass = false;
        bool floor = false; // the shade it throws on the floor (FloorShade.h)
        bool weave = false; // weave_...: an open mesh, seen through between its threads
        bool cloth = false; // cloth_...: loose bedding, left out while someone sleeps in the bed
    };
    // A piece in one variant.
    struct Entry {
        enum class State { Loading, NeedsTextures, Ready, Failed } state = State::Loading;
        std::vector<PartMesh> parts;
        std::vector<redline::TextureLayerDesc> sets; // Vertex::layer counts into these until the upload
        std::vector<std::string> keys;               // the same, as m_textures knows them
        redline::Bounds bounds;
        int lods = 1;
        uint64_t used = 0; // the frame it was last wanted
        size_t bytes = 0;
        uint32_t generation = 0;
    };
    struct TextureSlot {
        int layer = -1;
        bool ready = false;
        int users = 0; // pieces on the card drawing with it
        uint64_t used = 0;
        std::shared_ptr<redline::TextureSetData> data; // read, waiting for its upload
    };
    struct ReadTexture {
        std::string key;
        uint32_t generation = 0;
        std::shared_ptr<redline::TextureSetData> data;
    };
    using EntryKey = std::pair<int, int>;

    void worker();
    void push(std::function<void()> job);
    Entry& want(int piece, int variant);
    void drop(Entry& e);
    int freeLayer();
    bool finish(Entry& e);
    static std::unique_ptr<Entry> load(const Piece& piece, int variant);

    std::vector<Piece> m_pieces; // never changes: the threads read it
    std::map<EntryKey, std::unique_ptr<Entry>> m_entries;
    std::map<std::string, TextureSlot> m_textures;
    std::vector<int> m_free;
    uint32_t m_layerCount = 0, m_size = 0;
    uint32_t m_generation = 0;
    uint64_t m_frame = 1;
    int m_shared = 0;
    size_t m_drawn[3] = {}, m_drawnLast[3] = {};
    int m_waiting = 0;

    std::mutex m_mutex; // guards what is below
    std::condition_variable m_wake, m_done;
    std::deque<std::function<void()>> m_jobs;
    int m_running = 0;
    bool m_stop = false;
    std::vector<std::pair<EntryKey, std::unique_ptr<Entry>>> m_loaded;
    std::vector<ReadTexture> m_read;
    std::vector<std::thread> m_threads; // last: started when the rest is ready
};

} // namespace sandbox::furniture
