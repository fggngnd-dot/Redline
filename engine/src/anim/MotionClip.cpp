#include "redline/anim/MotionClip.h"

#include "redline/Log.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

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

// Motion capture's head joint is its least trusted: markers on a cap slip,
// the solver flips the neck through 180 degrees for a frame, and a retarget
// onto our one-joint neck can pile a whole turn into a sideways roll. In the
// stock idle (CMU 113_21) that laid the head on the shoulder for seconds at a
// time: "his neck is always broken". So every clip's head is held to what a
// neck can do: single-frame flips mended from their neighbours, then each
// component of the turn (nod, shake, tilt) eased into a real range of motion
// (nod 55, turn 70, ear-to-shoulder 9 degrees; a relaxed person tilts far less
// than the 45 a neck can reach, and more reads as injured).
void keepHeadOnNeck(MotionClip& clip)
{
    auto& fr = clip.frames;
    const size_t head = size_t(physics::Head);
    const size_t n = fr.size();
    auto angle = [](const glm::quat& a, const glm::quat& b) {
        return 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(a, b))));
    };
    // 1) Flips: a frame far from both neighbours, which agree with each other.
    for (int pass = 0; pass < 2 && n >= 3; ++pass)
        for (size_t i = 0; i < n; ++i) {
            if (!clip.loops && (i == 0 || i + 1 == n))
                continue;
            const glm::quat& a = fr[(i + n - 1) % n].local[head];
            const glm::quat& c = fr[(i + 1) % n].local[head];
            glm::quat& q = fr[i].local[head];
            if (angle(q, a) > 0.45f && angle(q, c) > 0.45f && angle(a, c) < 0.45f)
                q = nlerpShortest(a, c, 0.5f);
        }
    // 2) A standing loop (idles, waiting, chatting) looks ahead on the whole:
    //    take away its average head turn, so the capture actor glancing at
    //    someone off to one side for the whole take doesn't become a person
    //    staring over their shoulder for ever. The glances around it stay.
    //    Standing idles and waits also stand up straight on the whole: the
    //    capture actor's lean (CMU 113_21 leans the chest back 15 degrees and
    //    sideways 12, which read as a broken neck) is taken off the spine and
    //    chest the same way. (Not sitting or other loops: there the lean is the pose.)
    auto recentre = [&](size_t bone) {
        glm::vec4 sum(0.0f);
        const glm::quat ref = fr[0].local[bone];
        for (const auto& f : fr) {
            glm::quat q = f.local[bone];
            if (glm::dot(q, ref) < 0.0f)
                q = -q;
            sum += glm::vec4(q.x, q.y, q.z, q.w);
        }
        if (glm::length(sum) > 1e-4f) {
            const glm::quat undo = glm::inverse(glm::normalize(glm::quat(sum.w, sum.x, sum.y, sum.z)));
            for (auto& f : fr)
                f.local[bone] = glm::normalize(undo * f.local[bone]);
        }
    };
    if (clip.loops && clip.speed < 0.1f && n > 0) {
        recentre(head);
        const bool standing = clip.name.rfind("idle", 0) == 0 || clip.name.rfind("wait", 0) == 0 ||
                              clip.name.rfind("talk", 0) == 0;
        if (standing) {
            recentre(size_t(physics::Spine));
            recentre(size_t(physics::Chest));
            // The pelvis keeps its own tilt, so stand the chest itself upright:
            // the average chest-up is swung back to vertical through the spine.
            const size_t P = size_t(physics::Pelvis), S = size_t(physics::Spine), C = size_t(physics::Chest);
            glm::vec3 up(0.0f);
            for (const auto& f : fr)
                up += f.local[P] * f.local[S] * f.local[C] * glm::vec3(0, 1, 0);
            if (glm::length(up) > 1e-4f) {
                const glm::quat fix = glm::quat(glm::normalize(up), glm::vec3(0, 1, 0));
                for (auto& f : fr)
                    f.local[S] = glm::normalize(glm::inverse(f.local[P]) * fix * f.local[P] * f.local[S]);
            }
        }
    }
    // 3) Range: soft limits on the rotation vector (x nod, y turn, z tilt).
    const glm::vec3 limit(glm::radians(55.0f), glm::radians(70.0f), glm::radians(9.0f));
    auto soft = [](float v, float lim) { return lim * std::tanh(v / lim); };
    for (auto& f : fr) {
        glm::quat q = glm::normalize(f.local[head]);
        if (q.w < 0.0f)
            q = -q;
        const float a = 2.0f * std::acos(std::min(1.0f, q.w));
        const float s = std::sqrt(std::max(1.0f - q.w * q.w, 0.0f));
        if (s < 1e-5f)
            continue;
        glm::vec3 rv = glm::vec3(q.x, q.y, q.z) / s * a;
        rv = {soft(rv.x, limit.x), soft(rv.y, limit.y), soft(rv.z, limit.z)};
        const float na = glm::length(rv);
        f.local[head] = na < 1e-6f ? glm::quat(1, 0, 0, 0) : glm::angleAxis(na, rv / na);
    }
    // 4) Smooth what's left of the jerks (a light 1-2-1 pass).
    if (n >= 3) {
        std::vector<glm::quat> h(n);
        for (size_t i = 0; i < n; ++i) h[i] = fr[i].local[head];
        for (size_t i = 0; i < n; ++i) {
            if (!clip.loops && (i == 0 || i + 1 == n))
                continue;
            const glm::quat mid = nlerpShortest(h[(i + n - 1) % n], h[(i + 1) % n], 0.5f);
            fr[i].local[head] = nlerpShortest(h[i], mid, 0.5f);
        }
    }
}

// The rest of the body gets the same mending (people playtesting saw arms and legs "snap"): the
// captures carry single-frame flips (rake: a thigh turned 178 degrees for one frame) and jerks
// of 40-80 degrees in a thirtieth of a second (argue, laugh, dance, drums: 1,200-2,400 degrees a
// second, far past a real arm's ~700) that read as a limb jumping from one place to the next.
// A flip is mended from its neighbours; a jerk is spread over the frames round it (a light 1-2-1
// pass on those frames only), so the move still happens, just in the time a body takes.
void mendLimbJerks(MotionClip& clip)
{
    auto& fr = clip.frames;
    const size_t n = fr.size();
    if (n < 3)
        return;
    auto angle = [](const glm::quat& a, const glm::quat& b) {
        return 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(a, b))));
    };
    const float flip = 0.45f;                  // 26 degrees
    const float jerk = 0.6f * 30.0f / clip.fps; // 34 degrees a thirtieth of a second
    for (size_t bone = 0; bone < size_t(physics::BoneCount); ++bone) {
        if (bone == size_t(physics::Head))
            continue; // (keepHeadOnNeck)
        for (int pass = 0; pass < 2; ++pass)
            for (size_t i = 0; i < n; ++i) {
                if (!clip.loops && (i == 0 || i + 1 == n))
                    continue;
                const glm::quat& a = fr[(i + n - 1) % n].local[bone];
                const glm::quat& c = fr[(i + 1) % n].local[bone];
                glm::quat& q = fr[i].local[bone];
                if (angle(q, a) > flip && angle(q, c) > flip && angle(a, c) < flip)
                    q = nlerpShortest(a, c, 0.5f);
            }
        for (int pass = 0; pass < 6; ++pass) {
            std::vector<char> near(n, 0);
            bool any = false;
            for (size_t i = 0; i + 1 < n + (clip.loops ? 1 : 0); ++i) {
                const size_t j = (i + 1) % n;
                if (angle(fr[i].local[bone], fr[j].local[bone]) > jerk) {
                    near[i] = near[j] = 1;
                    near[(i + n - 1) % n] = near[(j + 1) % n] = 1;
                    any = true;
                }
            }
            if (!any)
                break;
            std::vector<glm::quat> was(n);
            for (size_t i = 0; i < n; ++i)
                was[i] = fr[i].local[bone];
            for (size_t i = 0; i < n; ++i) {
                if (!near[i] || (!clip.loops && (i == 0 || i + 1 == n)))
                    continue;
                const glm::quat mid = nlerpShortest(was[(i + n - 1) % n], was[(i + 1) % n], 0.5f);
                fr[i].local[bone] = nlerpShortest(was[i], mid, 0.5f);
            }
        }
    }
}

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
    keepHeadOnNeck(out);
    if (!std::getenv("REDLINE_RAW_CLIPS"))
        mendLimbJerks(out);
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
