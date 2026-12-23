#include "furniture/FurnitureStream.h"

#include "furniture/FloorShade.h"

#include <redline/Photometry.h>
#include <redline/Clusters.h>
#include <redline/Log.h>
#include <redline/Model.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <glm/glm.hpp>

namespace sandbox::furniture {

using redline::Material;
using redline::MeshData;

namespace {

// Detail levels: where each hands over to the next (metres from the piece's surface), and the
// length of the cross-fade before it.
constexpr float kLodEnd[2] = {4.0f, 12.0f};
constexpr float kLodFade = 0.6f;
constexpr uint64_t kKeepFrames = 600;          // unused this long: may be dropped
constexpr size_t kMaxMeshBytes = 256ull << 20; // more than this on the card: drop what's unused

// The same images and numbers = the same set, whichever file names them.
std::string setKey(const redline::TextureLayerDesc& d)
{
    auto canonical = [](const std::string& path) -> std::string {
        if (path.empty())
            return "-";
        std::error_code ec;
        const std::filesystem::path given(reinterpret_cast<const char8_t*>(path.c_str()));
        const std::filesystem::path real = std::filesystem::weakly_canonical(given, ec);
        const std::u8string s = (ec ? given.lexically_normal() : real).generic_u8string();
        return {reinterpret_cast<const char*>(s.data()), s.size()};
    };
    char numbers[96];
    std::snprintf(numbers, sizeof numbers, "|%.3f %.3f %.3f %.3f", double(d.normalStrength), double(d.roughness),
                  double(d.metalness), double(d.flatRoughness));
    return canonical(d.albedo) + "|" + canonical(d.normal) + "|" + canonical(d.arm) + numbers;
}

glm::vec3 toSrgb(const glm::vec3& c)
{
    auto one = [](float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f; };
    return {one(c.x), one(c.y), one(c.z)};
}

glm::mat3 yawMatrix(float yaw)
{
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {glm::vec3(c, 0, -s), glm::vec3(0, 1, 0), glm::vec3(s, 0, c)};
}

} // namespace

int lodFor(float distance, int lods, float& fade)
{
    fade = 0.0f;
    for (int l = 0; l < std::min(lods - 1, 2); ++l) {
        if (distance >= kLodEnd[l])
            continue;
        fade = std::clamp((distance - (kLodEnd[l] - kLodFade)) / kLodFade, 0.0f, 0.999f);
        return l;
    }
    return std::clamp(lods - 1, 0, 2);
}

void addContactShade(const Piece& piece, const Placed& at, std::vector<redline::GroundOccluder>& out)
{
    const float c = std::cos(at.yaw), s = std::sin(at.yaw);
    for (const SolidBox& b : piece.boxes) {
        const float gap = b.centre.y - b.half.y; // air under it
        if (gap > 0.8f || std::min(b.half.x, b.half.z) < 0.03f)
            continue;
        redline::GroundOccluder o;
        o.center = at.position + glm::vec3(c * b.centre.x + s * b.centre.z, 0.0f, -s * b.centre.x + c * b.centre.z);
        o.yaw = at.yaw;
        o.halfSize = {b.half.x, b.half.z};
        o.strength = 0.25f * (1.0f - gap); // (the rest is in its own floor shade: FloorShade.h. This one also falls on rugs)
        out.push_back(o);
    }
}

FurnitureStream::FurnitureStream(std::vector<Piece> pieces) : m_pieces(std::move(pieces))
{
    if (!m_pieces.empty())
        for (int i = 0; i < 2; ++i)
            m_threads.emplace_back([this] { worker(); });
}

FurnitureStream::~FurnitureStream()
{
    {
        std::lock_guard lock(m_mutex);
        m_stop = true;
        m_jobs.clear();
    }
    m_wake.notify_all();
    for (std::thread& t : m_threads)
        t.join();
}

int FurnitureStream::find(const std::string& id) const
{
    for (size_t i = 0; i < m_pieces.size(); ++i)
        if (m_pieces[i].id == id)
            return int(i);
    return -1;
}

void FurnitureStream::worker()
{
    std::unique_lock lock(m_mutex);
    for (;;) {
        m_wake.wait(lock, [this] { return m_stop || !m_jobs.empty(); });
        if (m_stop)
            return;
        auto job = std::move(m_jobs.front());
        m_jobs.pop_front();
        ++m_running;
        lock.unlock();
        job();
        lock.lock();
        --m_running;
        m_done.notify_all();
    }
}

void FurnitureStream::push(std::function<void()> job)
{
    {
        std::lock_guard lock(m_mutex);
        m_jobs.push_back(std::move(job));
    }
    m_wake.notify_one();
}

void FurnitureStream::useLayers(uint32_t first, uint32_t count, uint32_t size)
{
    m_entries.clear();
    m_textures.clear();
    m_free.clear();
    ++m_generation; // whatever is still being read is for the old size
    m_layerCount = count;
    m_size = size;
    for (uint32_t i = count; i-- > 0;)
        m_free.push_back(int(first + i));
}

std::unique_ptr<FurnitureStream::Entry> FurnitureStream::load(const Piece& piece, int variant)
{
    auto e = std::make_unique<Entry>();
    const Variant* look = variant >= 0 && size_t(variant) < piece.variants.size() ? &piece.variants[size_t(variant)] : nullptr;
    // The piece's own small library: only to collect its sets, never built.
    redline::TextureLibrary sets;
    redline::ModelLoadOptions opt;
    opt.material = Material::Interior; // lit by the room's lights
    opt.vertexOcclusion = true;
    opt.materials["mirror_silver"] = Material::Metal; // silvered glass, whatever its part is called
    if (look) {
        for (const MaterialSwap& s : look->swaps)
            if (!s.sharedSet.empty())
                opt.tints[s.material] = glm::vec3(1.0f); // the new wood in its own colour, not the old one's
        for (const MaterialSwap& s : look->swaps)
            if (s.tinted)
                opt.tints[s.material] = toSrgb(s.tint);
    }
    std::vector<std::string> names;
    std::vector<MeshData> meshes;
    std::string error;
    if (!redline::loadGltfParts(look && !look->gltf.empty() ? look->gltf : piece.gltf, sets, names, meshes, opt, &error)) {
        redline::log::warn("Furniture: " + error);
        e->state = Entry::State::Failed;
        return e;
    }
    for (size_t i = 0; i < sets.size(); ++i) {
        redline::TextureLayerDesc d = sets.layer(int(i));
        if (look)
            for (const MaterialSwap& s : look->swaps)
                if (!s.sharedSet.empty() && d.name == piece.id + "/" + s.material) {
                    const std::string base = piece.shared + "/" + s.sharedSet + "/" + s.sharedSet;
                    // Woods and metals come as .png, cloths, paints and stones as .jpg.
                    std::error_code ec;
                    const char* ext = std::filesystem::exists(base + "_color.jpg", ec) ? ".jpg" : ".png";
                    d.albedo = base + "_color" + ext;
                    d.normal = base + "_normal" + ext;
                    d.arm = base + "_arm" + ext;
                    d.normalStrength = d.roughness = d.metalness = 1.0f;
                }
        e->keys.push_back(setKey(d));
        e->sets.push_back(std::move(d));
    }
    std::vector<NodeRole> roles;
    for (const std::string& n : names)
        roles.push_back(nodeRole(n, piece.id));
    // "throw", "throw_LOD1", "throw_LOD2": the one without an ending is the finest level, not every level.
    for (NodeRole& r : roles) {
        bool finest = false, lighter = false;
        for (const NodeRole& o : roles)
            if (&o != &r && o.base == r.base && o.surface == r.surface)
                (o.lod == 0 ? finest : lighter) |= o.lod >= 0;
        if (r.lod < 0 && lighter && !finest)
            r.lod = 0;
    }
    // Which detail levels there are.
    bool has[3] = {};
    for (const NodeRole& r : roles)
        if (r.lod >= 0)
            has[r.lod] = true;
    e->lods = has[1] && has[2] ? 3 : has[1] ? 2 : 1;

    // Everything fixed in one detail level is one mesh (one draw); moving parts and glass are their own.
    auto partFor = [&](int lod, int moving, bool glass, bool weave, bool cloth) -> PartMesh& {
        for (PartMesh& p : e->parts)
            if (p.lod == lod && p.moving == moving && p.glass == glass && p.weave == weave && p.cloth == cloth)
                return p;
        PartMesh& p = e->parts.emplace_back();
        p.lod = lod;
        p.moving = moving;
        p.glass = glass;
        p.weave = weave;
        p.cloth = cloth;
        return p;
    };
    for (size_t i = 0; i < names.size(); ++i) {
        MeshData& m = meshes[i];
        if (m.empty())
            continue;
        NodeRole& role = roles[i];
        if (role.surface == NodeRole::Surface::Glass &&
            std::all_of(m.vertices.begin(), m.vertices.end(), [](const redline::Vertex& v) { return v.material == float(uint32_t(Material::Metal)); }))
            role.surface = NodeRole::Surface::Mirror;
        if (role.lod >= e->lods)
            continue; // an LOD2 without an LOD1
        int moving = -1;
        for (size_t k = 0; k < piece.moving.size(); ++k)
            if (piece.moving[k].node == role.base || piece.moving[k].node == names[i])
                moving = int(k);
        const bool glass = role.surface == NodeRole::Surface::Glass;
        if (role.surface == NodeRole::Surface::Mirror)
            for (redline::Vertex& v : m.vertices) { // silvered glass: polished metal, as smooth as it gets
                v.material = float(uint32_t(Material::Metal));
                v.layer = -1.0f;
                v.uv = {0.02f, 0.0f};
                v.color = glm::vec3(0.965f); // (no shade baked into it: it shows other things' shade)
            }
        else if (role.surface != NodeRole::Surface::Solid)
            for (redline::Vertex& v : m.vertices) {
                v.material = float(uint32_t(glass ? Material::Glass : Material::Emissive));
                if (glass)
                    v.layer = -1.0f;
            }
        PartMesh& to = partFor(role.lod, moving, glass, role.base.starts_with("weave_"), role.base.starts_with("cloth_"));
        const auto base = uint32_t(to.data.vertices.size());
        to.data.vertices.insert(to.data.vertices.end(), m.vertices.begin(), m.vertices.end());
        for (uint32_t x : m.indices)
            to.data.indices.push_back(base + x);
        if (role.surface == NodeRole::Surface::Glow)
            to.glow = std::max(to.glow, m.glow);
        for (redline::Bounds* b : {&to.data.bounds, role.lod <= 0 ? &e->bounds : nullptr})
            if (b) {
                b->include(m.bounds.min);
                b->include(m.bounds.max);
            }
        m = {};
    }
    // The shade under it, from its lightest level as it stands closed.
    {
        std::vector<ShadeTriangle> shape;
        for (const PartMesh& p : e->parts)
            if (p.lod < 0 || p.lod == e->lods - 1)
                for (size_t i = 0; i + 2 < p.data.indices.size(); i += 3)
                    if (!p.glass)
                        shape.push_back({p.data.vertices[p.data.indices[i]].position, p.data.vertices[p.data.indices[i + 1]].position,
                                         p.data.vertices[p.data.indices[i + 2]].position});
        if (redline::MeshData shade = floorShade(shape); !shade.indices.empty()) {
            PartMesh p;
            p.data = std::move(shade);
            p.floor = true;
            e->parts.push_back(std::move(p));
        }
    }
    for (PartMesh& p : e->parts) {
        p.triangles = p.data.indices.size() / 3;
        e->bytes += p.data.vertices.size() * sizeof(redline::GpuVertex) + p.data.indices.size() * sizeof(uint32_t);
        p.box = p.data.bounds;
        redline::buildClusters(p.data);
    }
    e->state = Entry::State::NeedsTextures;
    return e;
}

FurnitureStream::Entry& FurnitureStream::want(int piece, int variant)
{
    auto [it, fresh] = m_entries.try_emplace({piece, variant});
    if (fresh) {
        it->second = std::make_unique<Entry>();
        push([this, key = it->first, generation = m_generation] {
            auto e = load(m_pieces[size_t(key.first)], key.second);
            e->generation = generation;
            std::lock_guard lock(m_mutex);
            m_loaded.emplace_back(key, std::move(e));
        });
    }
    it->second->used = m_frame;
    return *it->second;
}

// Before a piece goes: its textures lose a user. (The renderer keeps its meshes until no frame in
// flight draws them.)
void FurnitureStream::drop(Entry& e)
{
    if (e.state == Entry::State::Ready)
        for (const std::string& k : e.keys)
            if (auto t = m_textures.find(k); t != m_textures.end())
                --t->second.users;
}

int FurnitureStream::freeLayer()
{
    while (m_free.empty()) {
        // The set nobody draws with that was wanted the longest ago...
        auto oldest = m_textures.end();
        for (auto it = m_textures.begin(); it != m_textures.end(); ++it)
            if (it->second.ready && it->second.users == 0 && it->second.used + 2 < m_frame &&
                (oldest == m_textures.end() || it->second.used < oldest->second.used))
                oldest = it;
        if (oldest != m_textures.end()) {
            m_free.push_back(oldest->second.layer);
            m_textures.erase(oldest);
            break;
        }
        // ...or drop the piece not drawn for the longest, and look again.
        auto stale = m_entries.end();
        for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
            if (it->second->state == Entry::State::Ready && !it->second->keys.empty() && it->second->used + 2 < m_frame &&
                (stale == m_entries.end() || it->second->used < stale->second->used))
                stale = it;
        if (stale == m_entries.end())
            return -1;
        drop(*stale->second);
        m_entries.erase(stale);
    }
    const int layer = m_free.back();
    m_free.pop_back();
    return layer;
}

// Once all its textures are in: points its vertices at their layers and uploads it. False if one is missing yet.
bool FurnitureStream::finish(Entry& e)
{
    bool all = true;
    for (size_t i = 0; i < e.keys.size(); ++i) {
        auto [it, fresh] = m_textures.try_emplace(e.keys[i]);
        TextureSlot& t = it->second;
        t.used = m_frame;
        if (fresh)
            push([this, desc = e.sets[i], key = e.keys[i], generation = m_generation, size = m_size] {
                auto data = std::make_shared<redline::TextureSetData>();
                if (!redline::TextureLibrary::buildOne(desc, size, *data))
                    redline::log::warn("Furniture: " + desc.name + " is missing an image; a plain stand-in is used");
                std::lock_guard lock(m_mutex);
                m_read.push_back({key, generation, std::move(data)});
            });
        all = all && t.ready;
    }
    if (!all)
        return false;
    for (const std::string& k : e.keys)
        ++m_textures[k].users;
    for (PartMesh& p : e.parts) {
        for (redline::Vertex& v : p.data.vertices)
            if (v.layer >= 0.0f)
                v.layer = float(m_textures[e.keys[size_t(v.layer + 0.5f)]].layer);
        p.mesh = std::make_unique<redline::Mesh>(p.data);
        p.data = {};
    }
    e.state = Entry::State::Ready;
    return true;
}

void FurnitureStream::update(redline::Renderer& renderer, bool wait)
{
    ++m_frame;
    for (int l = 0; l < 3; ++l) {
        m_drawnLast[l] = m_drawn[l];
        m_drawn[l] = 0;
    }
    for (;;) {
        std::vector<std::pair<EntryKey, std::unique_ptr<Entry>>> loaded;
        std::vector<ReadTexture> read;
        {
            std::lock_guard lock(m_mutex);
            loaded.swap(m_loaded);
            read.swap(m_read);
        }
        bool moved = !loaded.empty() || !read.empty();
        for (auto& [key, e] : loaded)
            if (auto it = m_entries.find(key); it != m_entries.end() && e->generation == m_generation) {
                e->used = it->second->used;
                for (const std::string& k : e->keys)
                    m_shared += m_textures.count(k) ? 1 : 0;
                it->second = std::move(e);
            }
        for (ReadTexture& r : read)
            if (auto it = m_textures.find(r.key); it != m_textures.end() && r.generation == m_generation)
                it->second.data = std::move(r.data);
        // Textures: one a frame (about 11 MB at 2048), or all of them while waiting.
        bool sent = false;
        m_waiting = 0;
        for (auto& [key, t] : m_textures) {
            if (t.ready || !t.data)
                continue;
            if (sent && !wait)
                break;
            t.used = m_frame;
            const int layer = freeLayer(); // (can't erase this one: it isn't ready)
            if (layer < 0) {
                m_waiting = 1;
                break;
            }
            if (!renderer.updateTextureLayer(uint32_t(layer), *t.data)) {
                m_free.push_back(layer);
                m_waiting = 1;
                break;
            }
            t.layer = layer;
            t.ready = true;
            t.data.reset();
            sent = moved = true;
        }
        // Pieces: one a frame, or all.
        for (auto& [key, e] : m_entries)
            if (e->state == Entry::State::NeedsTextures && finish(*e)) {
                moved = true;
                if (!wait)
                    break;
            }
        if (!wait)
            break;
        std::unique_lock lock(m_mutex);
        const bool quiet = m_jobs.empty() && m_running == 0 && m_loaded.empty() && m_read.empty();
        if (quiet && !moved)
            break;
        if (!quiet && !moved)
            m_done.wait_for(lock, std::chrono::milliseconds(50));
    }
    // Too much on the card: what hasn't been drawn for a while goes, longest first.
    size_t bytes = 0;
    for (const auto& [key, e] : m_entries)
        bytes += e->state == Entry::State::Ready ? e->bytes : 0;
    while (bytes > kMaxMeshBytes) {
        auto stale = m_entries.end();
        for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
            if (it->second->state == Entry::State::Ready && it->second->used + kKeepFrames < m_frame &&
                (stale == m_entries.end() || it->second->used < stale->second->used))
                stale = it;
        if (stale == m_entries.end())
            break;
        bytes -= stale->second->bytes;
        drop(*stale->second);
        m_entries.erase(stale);
    }
}

void addLamps(const Piece& piece, const Placed& at, std::vector<redline::LocalLight>& out)
{
    for (size_t k = 0; k < piece.moving.size(); ++k) {
        const MovingPart& p = piece.moving[k];
        const float on = p.lumens > 0.0f && at.open && k < at.open->size() ? (*at.open)[k] : 0.0f;
        if (on < 0.01f || p.lumens <= 1.0f) // (1: it only glows, the light comes from the part it follows)
            continue;
        glm::mat3 r;
        glm::vec3 o;
        piece.partPose(k, *at.open, r, o);
        redline::LocalLight l;
        l.position = at.position + yawMatrix(at.yaw) * (r * p.pivot + o);
        l.radius = std::clamp(2.0f + std::sqrt(p.lumens) * 0.12f, 2.5f, 7.0f);
        l.color = redline::photometry::kelvinToRgb(p.kelvin) *
                  (p.lumens / (4.0f * 3.14159265f) * redline::photometry::kEngineUnitsPerCandela * on);
        l.cosOuter = l.cosInner = redline::LocalLight::kRoomLamp;
        out.push_back(l);
    }
}

bool FurnitureStream::draw(const Placed& at, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    if (at.piece < 0 || size_t(at.piece) >= m_pieces.size())
        return false;
    Entry& e = want(at.piece, at.variant);
    if (e.state != Entry::State::Ready)
        return false;
    glm::mat3 turn = at.basis ? *at.basis : yawMatrix(at.yaw);
    glm::vec3 stands = at.position;
    // From the camera to the piece's box, in its own space.
    const glm::vec3 local = glm::transpose(turn) * (viewPos - at.position);
    if (at.rock != 0.0f && m_pieces[size_t(at.piece)].rockRadius > 0.0f) {
        glm::mat3 r;
        glm::vec3 o;
        m_pieces[size_t(at.piece)].rockPose(at.rock, r, o);
        stands += turn * o;
        turn = turn * r;
    }
    float fade = 0.0f;
    const int lod = lodFor(glm::length(local - glm::clamp(local, e.bounds.min, e.bounds.max)) * lens, e.lods, fade);
    ++m_drawn[lod];
    // The lightest level casts the shadows.
    auto shadowOf = [&](int moving) -> const redline::Mesh* {
        for (const PartMesh& p : e.parts)
            if (p.lod == e.lods - 1 && p.lod > 0 && p.moving == moving && !p.glass)
                return p.mesh.get();
        return nullptr;
    };
    for (const PartMesh& p : e.parts) {
        if (p.lod >= 0 && p.lod != lod && !(fade > 0.0f && p.lod == lod + 1))
            continue;
        if (p.cloth && at.hideCloth)
            continue;
        redline::MeshInstance mi;
        mi.mesh = p.mesh.get();
        mi.rotation = turn;
        mi.position = stands;
        if (p.floor) {
            const glm::mat3 flat = at.basis ? *at.basis : yawMatrix(at.yaw);
            if (flat[1].y < 0.995f)
                continue; // knocked over
            mi.rotation = flat; // (a rocking chair's stays put)
            mi.position = at.position;
            mi.params.w = kFloorShadeDraw;
            out.push_back(mi);
            continue;
        }
        if (p.moving >= 0) {
            // Its own movement, then that of whatever it rides on.
            const std::vector<MovingPart>& moving = m_pieces[size_t(at.piece)].moving;
            glm::mat3 r(1.0f);
            glm::vec3 o(0.0f);
            for (int k = p.moving; k >= 0; k = moving[size_t(k)].parent) {
                const MovingPart& part = moving[size_t(k)];
                const float t = at.open && size_t(k) < at.open->size() && (part.seat < 0 || at.satOn) ? (*at.open)[size_t(k)] : 0.0f;
                glm::mat3 r1;
                glm::vec3 o1;
                if (part.seat >= 0) { // a cushion squashes: its underside stays put and its sides swell
                    const float high = std::max(p.box.max.y - p.box.min.y, 0.02f);
                    const float down = std::min(part.open * t / high, 0.6f), wide = 1.0f + 0.06f * down;
                    const glm::vec3 middle = (p.box.min + p.box.max) * 0.5f;
                    r1 = glm::mat3(glm::vec3(wide, 0, 0), glm::vec3(0, 1.0f - down, 0), glm::vec3(0, 0, wide));
                    o1 = {middle.x * (1.0f - wide), p.box.min.y * down, middle.z * (1.0f - wide)};
                } else {
                    part.pose(t, r1, o1);
                }
                o = r1 * o + o1;
                r = r1 * r;
            }
            mi.rotation = turn * r;
            mi.position = stands + turn * o;
        }
        if (p.moving >= 0 && m_pieces[size_t(at.piece)].moving[size_t(p.moving)].lumens > 0.0f) {
            // A shade or a screen: as bright as it is switched on (flag 4194304: params.x times its own colour).
            const float on = at.open && size_t(p.moving) < at.open->size() ? (*at.open)[size_t(p.moving)] : 0.0f;
            mi.params = {2.4f * p.glow * on, 0.0f, 0.0f, 4194304.0f};
        }
        if (p.weave)
            mi.fade = 0.62f; // about two threads for every gap
        if (p.glass) {
            mi.params.w = 32.0f; // see-through
        } else if (p.lod >= 0) {
            if (fade > 0.0f)
                mi.fade = p.lod == lod ? -fade : fade;
            if (const redline::Mesh* s = shadowOf(p.moving); s && s != mi.mesh) {
                mi.shadowMesh = s;
                mi.shadowMeshEverywhere = true;
            }
        }
        out.push_back(mi);
    }
    return true;
}

bool FurnitureStream::bounds(int piece, int variant, redline::Bounds& out) const
{
    const auto it = m_entries.find({piece, variant});
    if (it == m_entries.end() || it->second->state != Entry::State::Ready)
        return false;
    out = it->second->bounds;
    return true;
}

size_t FurnitureStream::triangles(int piece, int variant, int lod) const
{
    size_t n = 0;
    if (const auto it = m_entries.find({piece, variant}); it != m_entries.end())
        for (const PartMesh& p : it->second->parts)
            n += p.lod < 0 || p.lod == lod ? p.triangles : 0;
    return n;
}

int FurnitureStream::lods(int piece, int variant) const
{
    const auto it = m_entries.find({piece, variant});
    return it == m_entries.end() ? 0 : it->second->lods;
}

StreamStats FurnitureStream::stats() const
{
    StreamStats s;
    for (const auto& [key, e] : m_entries) {
        s.pieces += e->state == Entry::State::Ready;
        s.loading += e->state == Entry::State::Loading || e->state == Entry::State::NeedsTextures;
        s.meshBytes += e->state == Entry::State::Ready ? e->bytes : 0;
    }
    s.layers = int(m_layerCount);
    s.layersUsed = int(m_layerCount) - int(m_free.size());
    s.layersShared = m_shared;
    s.waiting = m_waiting;
    for (int l = 0; l < 3; ++l)
        s.drawn[l] = m_drawnLast[l];
    return s;
}

} // namespace sandbox::furniture
