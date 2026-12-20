#include "AnimalPack.h"

#include <redline/Textures.h>

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>

namespace sandbox::wildlife {

std::string animalPackName(SpeciesId id)
{
    // "Black bear" -> "black_bear", "White-tailed deer" -> "white_tailed_deer".
    std::string out;
    for (const char* c = species(id).name; *c; ++c) {
        const unsigned char ch = static_cast<unsigned char>(*c);
        if (std::isalnum(ch))
            out += char(std::tolower(ch));
        else if (!out.empty() && out.back() != '_')
            out += '_';
    }
    while (!out.empty() && out.back() == '_')
        out.pop_back();
    return out;
}

namespace {

struct Reader {
    const std::vector<uint8_t>& b;
    size_t at = 0;
    bool ok = true;
    template <class T> T get()
    {
        T v{};
        if (at + sizeof(T) > b.size()) {
            ok = false;
            return v;
        }
        std::memcpy(&v, b.data() + at, sizeof(T));
        at += sizeof(T);
        return v;
    }
    void vec3s(std::vector<glm::vec3>& out, uint32_t n)
    {
        if (at + size_t(n) * 12 > b.size()) {
            ok = false;
            return;
        }
        out.resize(n);
        std::memcpy(out.data(), b.data() + at, size_t(n) * 12);
        at += size_t(n) * 12;
    }
};

} // namespace

bool parseAnimalPack(const std::vector<uint8_t>& bytes, AnimalPack& out)
{
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RLA1", 4) != 0)
        return false;
    Reader r{bytes, 4};
    out = {};
    out.size = r.get<float>();
    const uint32_t groups = r.get<uint32_t>();
    if (groups > 64)
        return false;
    size_t total = 0;
    for (uint32_t g = 0; g < groups && r.ok; ++g) {
        AnimalPack::Group grp;
        grp.part = r.get<int32_t>();
        const uint32_t nb = r.get<uint32_t>();
        if (nb > 32)
            return false;
        for (uint32_t i = 0; i < nb; ++i)
            grp.bones.push_back(r.get<int32_t>());
        const uint32_t nv = r.get<uint32_t>();
        if (nv > 2000000)
            return false;
        r.vec3s(grp.positions, nv);
        r.vec3s(grp.normals, nv);
        const uint32_t ni = r.get<uint32_t>();
        if (ni > 6000000 || r.at + size_t(ni) * 4 > bytes.size())
            return false;
        grp.indices.resize(ni);
        std::memcpy(grp.indices.data(), bytes.data() + r.at, size_t(ni) * 4);
        r.at += size_t(ni) * 4;
        for (uint32_t i : grp.indices)
            if (i >= nv)
                return false;
        total += nv;
        out.groups.push_back(std::move(grp));
    }
    const uint32_t nw = r.get<uint32_t>();
    if (!r.ok || nw != total || r.at + size_t(nw) * 4 > bytes.size())
        return false;
    out.weld.resize(nw);
    std::memcpy(out.weld.data(), bytes.data() + r.at, size_t(nw) * 4);
    for (int w : out.weld)
        if (w < 0 || size_t(w) >= total)
            return false;
    return r.ok;
}

const AnimalPack* animalPack(SpeciesId id, bool male)
{
    static std::mutex lock;
    static std::map<int, std::unique_ptr<AnimalPack>> cache;
    static const bool off = [] {
        const char* e = std::getenv("REDLINE_ANIMAL_PACKS");
        return e && std::strcmp(e, "off") == 0;
    }();
    if (off)
        return nullptr;
    std::lock_guard<std::mutex> guard(lock);
    const int key = int(id) * 2 + (male ? 1 : 0);
    auto it = cache.find(key);
    if (it != cache.end())
        return it->second.get();
    std::unique_ptr<AnimalPack> pack;
    const std::string path = redline::assetPath("animals/" + animalPackName(id) + (male ? "_m" : "_f") + ".apack");
    std::ifstream f(path, std::ios::binary);
    if (f) {
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        auto p = std::make_unique<AnimalPack>();
        if (parseAnimalPack(bytes, *p))
            pack = std::move(p);
    }
    const AnimalPack* result = pack.get();
    cache[key] = std::move(pack);
    return result;
}

} // namespace sandbox::wildlife
