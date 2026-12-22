#include "MeshPack.h"

#include <redline/Log.h>

#include <glm/geometric.hpp>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "../../engine/third_party/stb_image.h" // stbi_zlib_decode (built into the engine with stb_image)

namespace sandbox::meshpack {

using redline::MeshData;
using redline::Vertex;

namespace {

template <class T> bool readPod(std::istream& f, T& v) { return bool(f.read(reinterpret_cast<char*>(&v), sizeof(T))); }

bool inflate(const std::vector<char>& zipped, size_t expected, std::vector<uint8_t>& out)
{
    if (zipped.size() > size_t(INT32_MAX) || expected > size_t(INT32_MAX))
        return false;
    int len = 0;
    char* raw = stbi_zlib_decode_malloc_guesssize(zipped.data(), int(zipped.size()), int(expected), &len);
    if (!raw)
        return false;
    out.assign(reinterpret_cast<uint8_t*>(raw), reinterpret_cast<uint8_t*>(raw) + len);
    std::free(raw);
    return true;
}

} // namespace

bool readPackMesh(std::istream& f, std::string& name, MeshData& m)
{
    uint32_t nameLen = 0, vcount = 0, icount = 0, packed = 0;
    if (!readPod(f, nameLen) || nameLen > 64)
        return false;
    name.assign(nameLen, '\0');
    if (!f.read(name.data(), nameLen) || !readPod(f, vcount) || !readPod(f, icount) || !readPod(f, packed) ||
        vcount > 4000000u || icount > 12000000u || packed > 400000000u || icount % 3u != 0u)
        return false;
    std::vector<char> zipped(packed);
    if (!f.read(zipped.data(), std::streamsize(packed)))
        return false;
    const size_t want = size_t(vcount) * 34u + size_t(icount) * 4u;
    std::vector<uint8_t> raw;
    if (!inflate(zipped, want, raw) || raw.size() != want)
        return false;
    const uint8_t* at = raw.data();
    auto take = [&](void* dst, size_t bytes) {
        std::memcpy(dst, at, bytes);
        at += bytes;
    };
    std::vector<float> pos(size_t(vcount) * 3u), uv(size_t(vcount) * 2u);
    std::vector<int16_t> nrm(size_t(vcount) * 3u);
    std::vector<uint16_t> col(size_t(vcount) * 3u), mat(vcount);
    take(pos.data(), pos.size() * 4u);
    take(nrm.data(), nrm.size() * 2u);
    take(col.data(), col.size() * 2u);
    take(mat.data(), mat.size() * 2u);
    take(uv.data(), uv.size() * 4u);
    m.indices.resize(icount);
    take(m.indices.data(), size_t(icount) * 4u);
    m.vertices.resize(vcount);
    for (size_t i = 0; i < vcount; ++i) {
        Vertex& v = m.vertices[i];
        v.position = {pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]};
        const glm::vec3 n{float(nrm[i * 3]) / 32767.0f, float(nrm[i * 3 + 1]) / 32767.0f, float(nrm[i * 3 + 2]) / 32767.0f};
        v.normal = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
        v.color = {float(col[i * 3]) / 65535.0f, float(col[i * 3 + 1]) / 65535.0f, float(col[i * 3 + 2]) / 65535.0f};
        v.material = float(mat[i]);
        v.uv = {uv[i * 2], uv[i * 2 + 1]};
        v.layer = -1.0f;
        m.bounds.include(v.position);
    }
    for (uint32_t i : m.indices)
        if (i >= vcount)
            return false;
    return true;
}

std::vector<std::pair<std::string, MeshData>> readMeshPack(const std::string& path, const char* magic)
{
    std::vector<std::pair<std::string, MeshData>> out;
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return out;
    char got[8];
    uint32_t count = 0;
    if (!f.read(got, 8) || std::memcmp(got, magic, 8) != 0 || !readPod(f, count) || count > 24) {
        redline::log::warn("Mesh pack " + path + " is not a " + std::string(magic, 8) + " pack");
        return out;
    }
    for (uint32_t k = 0; k < count; ++k) {
        std::pair<std::string, MeshData> e;
        if (!readPackMesh(f, e.first, e.second)) {
            redline::log::warn("Mesh pack " + path + " is cut short");
            return {};
        }
        out.push_back(std::move(e));
    }
    return out;
}

} // namespace sandbox::meshpack
