#include "destruction/HeroBake.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

namespace sandbox::destruction {

namespace {

struct FileCloser {
    void operator()(std::FILE* f) const { std::fclose(f); }
};
using File = std::unique_ptr<std::FILE, FileCloser>;

template <class T> bool put(std::FILE* f, const T& v) { return std::fwrite(&v, sizeof(T), 1, f) == 1; }
template <class T> bool get(std::FILE* f, T& v) { return std::fread(&v, sizeof(T), 1, f) == 1; }
bool putVec(std::FILE* f, const glm::vec3& v) { return put(f, v.x) && put(f, v.y) && put(f, v.z); }
bool getVec(std::FILE* f, glm::vec3& v) { return get(f, v.x) && get(f, v.y) && get(f, v.z); }

int16_t packUnit(float v) { return int16_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f)); }
float unpackUnit(int16_t v) { return float(v) / 32767.0f; }

constexpr uint32_t kVersion = 1;

} // namespace

float HeroPiece::radius() const
{
    float r = 0.0f;
    for (const Face& f : faces)
        for (const glm::vec3& p : f.points)
            r = std::max(r, glm::length(p));
    return r;
}

HeroKey HeroBake::sample(size_t piece, float t) const
{
    const std::vector<HeroKey>& k = tracks[piece];
    if (k.empty())
        return {};
    const float f = std::max(0.0f, t * fps);
    const size_t i = size_t(f);
    if (i + 1 >= k.size())
        return k.back();
    const float a = f - float(i);
    return {glm::mix(k[i].position, k[i + 1].position, a), glm::slerp(k[i].rotation, k[i + 1].rotation, a)};
}

bool HeroBake::resting(size_t piece, float t) const { return t * fps >= float(tracks[piece].size()) - 1.0f; }

bool HeroBake::write(const std::string& path) const
{
    File f(std::fopen(path.c_str(), "wb"));
    if (!f)
        return false;
    std::FILE* o = f.get();
    bool ok = std::fwrite("RHB1", 1, 4, o) == 4 && put(o, kVersion) && put(o, fps) && put(o, uint32_t(frames)) &&
              put(o, uint32_t(pieces.size())) && put(o, uint32_t(events.size()));
    for (const HeroPiece& p : pieces) {
        const glm::u8vec3 c = glm::u8vec3(glm::clamp(p.colour, 0.0f, 1.0f) * 255.0f + 0.5f);
        ok = ok && put(o, uint8_t(p.mat)) && put(o, c.x) && put(o, c.y) && put(o, c.z) && put(o, p.mass) && put(o, uint16_t(p.faces.size()));
        for (const Face& face : p.faces) {
            ok = ok && put(o, uint8_t(std::min<size_t>(face.points.size(), 255)));
            for (size_t i = 0; i < std::min<size_t>(face.points.size(), 255); ++i)
                ok = ok && putVec(o, face.points[i]);
        }
    }
    for (const std::vector<HeroKey>& track : tracks) {
        ok = ok && put(o, uint32_t(track.size()));
        for (const HeroKey& k : track) {
            const glm::quat q = glm::normalize(k.rotation);
            ok = ok && putVec(o, k.position) && put(o, packUnit(q.x)) && put(o, packUnit(q.y)) && put(o, packUnit(q.z)) && put(o, packUnit(q.w));
        }
    }
    for (const HeroBakeEvent& e : events)
        ok = ok && put(o, e.time) && put(o, uint8_t(e.kind)) && putVec(o, e.at) && put(o, e.size);
    return ok;
}

bool HeroBake::read(const std::string& path)
{
    *this = HeroBake();
    File f(std::fopen(path.c_str(), "rb"));
    if (!f)
        return false;
    std::FILE* in = f.get();
    char magic[4];
    uint32_t version = 0, nFrames = 0, nPieces = 0, nEvents = 0;
    if (std::fread(magic, 1, 4, in) != 4 || std::memcmp(magic, "RHB1", 4) != 0 || !get(in, version) || version != kVersion || !get(in, fps) ||
        !get(in, nFrames) || !get(in, nPieces) || !get(in, nEvents) || nPieces > 100000 || nEvents > 1000000)
        return false;
    frames = int(nFrames);
    pieces.resize(nPieces);
    for (HeroPiece& p : pieces) {
        uint8_t mat = 0, r = 0, g = 0, b = 0;
        uint16_t nf = 0;
        if (!get(in, mat) || !get(in, r) || !get(in, g) || !get(in, b) || !get(in, p.mass) || !get(in, nf))
            return false;
        p.mat = StructMat(std::min<int>(mat, int(StructMat::Count) - 1));
        p.colour = glm::vec3(r, g, b) / 255.0f;
        p.faces.resize(nf);
        for (Face& face : p.faces) {
            uint8_t n = 0;
            if (!get(in, n))
                return false;
            face.points.resize(n);
            for (glm::vec3& v : face.points)
                if (!getVec(in, v))
                    return false;
        }
    }
    tracks.resize(nPieces);
    for (std::vector<HeroKey>& track : tracks) {
        uint32_t n = 0;
        if (!get(in, n) || n > nFrames + 1)
            return false;
        track.resize(n);
        for (HeroKey& k : track) {
            int16_t q[4];
            if (!getVec(in, k.position) || !get(in, q[0]) || !get(in, q[1]) || !get(in, q[2]) || !get(in, q[3]))
                return false;
            k.rotation = glm::normalize(glm::quat(unpackUnit(q[3]), unpackUnit(q[0]), unpackUnit(q[1]), unpackUnit(q[2])));
        }
    }
    events.resize(nEvents);
    for (HeroBakeEvent& e : events) {
        uint8_t kind = 0;
        if (!get(in, e.time) || !get(in, kind) || !getVec(in, e.at) || !get(in, e.size))
            return false;
        e.kind = HeroBakeEvent::Kind(std::min<int>(kind, int(HeroBakeEvent::Kind::Splash)));
    }
    return true;
}

} // namespace sandbox::destruction
