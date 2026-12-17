#include "redline/anim/MotionClip.h"

#include "redline/Log.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace redline::anim {

namespace {

template <typename T> T readValue(const uint8_t*& p)
{
    T v;
    std::memcpy(&v, p, sizeof v);
    p += sizeof v;
    return v;
}

glm::quat nlerpShortest(const glm::quat& a, glm::quat b, float t)
{
    if (glm::dot(a, b) < 0.0f)
        b = -b;
    return glm::normalize(glm::slerp(a, b, t));
}

} // namespace

bool loadMotionClip(const std::string& path, MotionClip& out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        log::warn("Motion clip missing: " + path);
        return false;
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < 24 || std::memcmp(data.data(), "RMC1", 4) != 0) {
        log::warn("Not a motion clip: " + path);
        return false;
    }
    const uint8_t* p = data.data() + 4;
    const uint16_t bones = readValue<uint16_t>(p);
    const uint16_t flags = readValue<uint16_t>(p);
    out.fps = readValue<float>(p);
    const uint32_t count = readValue<uint32_t>(p);
    out.speed = readValue<float>(p);
    out.distance = readValue<float>(p);
    out.loops = (flags & 1) != 0;
    out.cycle = (flags & 2) != 0;
    const size_t frameBytes = 12 + 6 + size_t(bones) * 8;
    if (bones != physics::BoneCount || out.fps <= 0.0f || count == 0 || data.size() < 24 + frameBytes * count) {
        log::warn("Damaged motion clip: " + path);
        return false;
    }
    out.frames.resize(count);
    for (MotionClip::Frame& fr : out.frames) {
        const float rx = readValue<float>(p), rz = readValue<float>(p), ryaw = readValue<float>(p);
        fr.root = {rx, rz, ryaw};
        const int16_t px = readValue<int16_t>(p), py = readValue<int16_t>(p), pz = readValue<int16_t>(p);
        fr.pelvis = glm::vec3(px, py, pz) * 0.001f;
        for (int b = 0; b < physics::BoneCount; ++b) {
            const float w = readValue<int16_t>(p) / 32767.0f, x = readValue<int16_t>(p) / 32767.0f;
            const float y = readValue<int16_t>(p) / 32767.0f, z = readValue<int16_t>(p) / 32767.0f;
            fr.local[size_t(b)] = glm::normalize(glm::quat(w, x, y, z));
        }
    }
    out.name = std::filesystem::path(path).stem().string();
    return true;
}

void MotionClip::sample(float seconds, physics::HumanoidPose& out, float scale) const
{
    if (frames.empty())
        return;
    const float n = float(frames.size());
    float f = seconds * fps;
    if (loops) {
        f = std::fmod(f, n);
        if (f < 0.0f)
            f += n;
    } else {
        f = std::clamp(f, 0.0f, n - 1.0f);
    }
    const size_t i0 = std::min(size_t(f), frames.size() - 1);
    const size_t i1 = loops ? (i0 + 1) % frames.size() : std::min(i0 + 1, frames.size() - 1);
    const float t = f - float(i0);
    const Frame& a = frames[i0];
    const Frame& b = frames[i1];
    for (size_t k = 0; k < out.local.size(); ++k)
        out.local[k] = nlerpShortest(a.local[k], b.local[k], t);
    out.pelvisOffset = glm::mix(a.pelvis, b.pelvis, t) * scale;
}

void MotionClip::samplePhase(float phase, physics::HumanoidPose& out, float scale) const
{
    sample(phase * float(frames.size()) / fps, out, scale);
}

glm::vec3 MotionClip::rootAt(float seconds) const
{
    if (frames.empty())
        return glm::vec3(0.0f);
    const float f = std::clamp(seconds * fps, 0.0f, float(frames.size() - 1));
    const size_t i0 = size_t(f);
    const size_t i1 = std::min(i0 + 1, frames.size() - 1);
    return glm::mix(frames[i0].root, frames[i1].root, f - float(i0));
}

int MotionLibrary::load(const std::string& folder)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(folder, ec))
        if (e.path().extension() == ".rmc")
            files.push_back(e.path());
    std::sort(files.begin(), files.end());
    int loaded = 0;
    for (const fs::path& path : files) {
        auto clip = std::make_unique<MotionClip>();
        if (loadMotionClip(path.string(), *clip)) {
            m_clips.push_back(std::move(clip));
            ++loaded;
        }
    }
    return loaded;
}

const MotionClip* MotionLibrary::find(const std::string& name) const
{
    for (const auto& c : m_clips)
        if (c->name == name)
            return c.get();
    return nullptr;
}

} // namespace redline::anim
