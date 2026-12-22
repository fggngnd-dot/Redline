#include "redline/anim/MotionMatching.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <limits>

namespace redline::anim {

using physics::BoneCount;
using physics::BoneTransform;
using physics::HumanoidPose;
using physics::HumanoidRig;

namespace {

constexpr int kDims = MatchFeatures::kDims;
constexpr float kPi = 3.14159265f;

glm::quat yawRot(float yaw) { return glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)); }

float wrapAngle(float a)
{
    a = std::fmod(a + kPi, 2.0f * kPi);
    if (a < 0.0f)
        a += 2.0f * kPi;
    return a - kPi;
}

// Root (x, z, yaw) of a clip at frame j, which may run past the end: loops
// carry on by whole laps; one-shots stop at the last frame.
glm::vec3 rootAtFrame(const MotionClip& c, int j)
{
    const int n = int(c.frames.size());
    if (!c.loops || n < 2)
        return c.frames[size_t(std::clamp(j, 0, n - 1))].root;
    // One lap moves on by last - first plus one more frame's step.
    const glm::vec3 lap = c.frames[size_t(n - 1)].root - c.frames[0].root + (c.frames[size_t(n - 1)].root - c.frames[size_t(n - 2)].root);
    int laps = j >= 0 ? j / n : -((-j + n - 1) / n);
    const int r = j - laps * n;
    return c.frames[size_t(r)].root + lap * float(laps);
}

int wrapFrame(const MotionClip& c, int j)
{
    const int n = int(c.frames.size());
    if (!c.loops)
        return std::clamp(j, 0, n - 1);
    return ((j % n) + n) % n;
}

void framePose(const MotionClip& c, int j, HumanoidPose& out)
{
    const MotionClip::Frame& f = c.frames[size_t(wrapFrame(c, j))];
    out.local = f.local;
    out.pelvisOffset = f.pelvis;
}

struct Joints {
    glm::vec3 footL, footR, hip;
};

Joints jointsAt(const MotionClip& c, int j, const HumanoidRig& rig)
{
    HumanoidPose pose;
    framePose(c, j, pose);
    const glm::vec3 r = rootAtFrame(c, j);
    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, glm::vec3(r.x, 0.0f, r.y), yawRot(r.z), world);
    return {world[physics::FootL].position, world[physics::FootR].position, world[physics::Pelvis].position};
}

} // namespace

void MotionDatabase::add(const MotionClip& clip, int tag)
{
    if (clip.frames.size() < 4)
        return;
    ClipRef ref{&clip, tag, int(m_entries.size())};
    m_clips.push_back(ref);
    const int n = int(clip.frames.size());
    // One-shots that end on the move: the last 0.4 s can't see a second ahead,
    // so they are never jumped to. Takes that end standing still (a stop) keep
    // them: standing on is exactly what their end says.
    const glm::vec3 last = clip.frames[size_t(n - 1)].root, before = clip.frames[size_t(std::max(0, n - 6))].root;
    const float endSpeed = glm::length(glm::vec2(last.x - before.x, last.y - before.y)) * clip.fps / 5.0f;
    const int tail = clip.loops ? 0 : endSpeed < 0.3f ? 3 : std::min(n / 3, int(clip.fps * 0.4f));
    for (int k = 0; k < n; ++k) {
        Entry e;
        e.clip = int(m_clips.size()) - 1;
        e.frame = k;
        e.searchable = k < n - tail;
        m_entries.push_back(e);
    }
}

int MotionDatabase::index(int clip, int frame) const
{
    const ClipRef& r = m_clips[size_t(clip)];
    return r.first + wrapFrame(*r.clip, frame);
}

int MotionDatabase::next(int i) const
{
    const Entry& e = m_entries[size_t(i)];
    const ClipRef& r = m_clips[size_t(e.clip)];
    const int n = int(r.clip->frames.size());
    if (e.frame + 1 < n)
        return i + 1;
    return r.clip->loops ? r.first : -1;
}

void MotionDatabase::build(const HumanoidRig& rig, const MatchWeights& w)
{
    m_features.assign(m_entries.size() * size_t(kDims), 0.0f);
    std::vector<float> raw(static_cast<size_t>(kDims), 0.0f);
    for (size_t c = 0; c < m_clips.size(); ++c) {
        const MotionClip& clip = *m_clips[c].clip;
        const int n = int(clip.frames.size());
        const float dt = 1.0f / clip.fps;
        std::vector<Joints> joints(size_t(n) + 2);
        // Joints at frames -1 .. n (padding for the velocities).
        for (int k = -1; k <= n; ++k)
            joints[size_t(k + 1)] = jointsAt(clip, clip.loops ? k : std::clamp(k, 0, n - 1), rig);
        for (int k = 0; k < n; ++k) {
            const glm::vec3 root = rootAtFrame(clip, k);
            const glm::quat inv = glm::inverse(yawRot(root.z));
            const glm::vec3 origin(root.x, 0.0f, root.y);
            const Joints& j = joints[size_t(k + 1)];
            const Joints& a = joints[size_t(k)];
            const Joints& b = joints[size_t(k + 2)];
            const float span = 2.0f * dt;
            const glm::vec3 fl = inv * (j.footL - origin), fr = inv * (j.footR - origin);
            const glm::vec3 vl = inv * ((b.footL - a.footL) / span), vr = inv * ((b.footR - a.footR) / span);
            const glm::vec3 vh = inv * ((b.hip - a.hip) / span);
            float* f = raw.data();
            f[0] = fl.x, f[1] = fl.y, f[2] = fl.z, f[3] = fr.x, f[4] = fr.y, f[5] = fr.z;
            f[6] = vl.x, f[7] = vl.y, f[8] = vl.z, f[9] = vr.x, f[10] = vr.y, f[11] = vr.z;
            f[12] = vh.x, f[13] = vh.y, f[14] = vh.z;
            for (int s = 0; s < 3; ++s) {
                const glm::vec3 fut = rootAtFrame(clip, k + MatchFeatures::kFutureFrames[s]);
                const glm::vec3 p = inv * (glm::vec3(fut.x, 0.0f, fut.y) - origin);
                const glm::vec3 d = inv * glm::vec3(std::sin(fut.z), 0.0f, std::cos(fut.z));
                f[MatchFeatures::kTrajPos + 2 * s] = p.x;
                f[MatchFeatures::kTrajPos + 2 * s + 1] = p.z;
                f[MatchFeatures::kTrajDir + 2 * s] = d.x;
                f[MatchFeatures::kTrajDir + 2 * s + 1] = d.z;
            }
            const size_t i = size_t(m_clips[c].first + k);
            std::copy(raw.begin(), raw.end(), m_features.begin() + long(i * size_t(kDims)));
        }
    }
    // Planted feet: low and nearly still. "Low" is measured from how high an
    // ankle sits on the ground in this capture (a low percentile of all heights).
    {
        std::vector<float> heights;
        heights.reserve(m_entries.size() * 2);
        for (size_t i = 0; i < m_entries.size(); ++i) {
            heights.push_back(m_features[i * kDims + 1]);
            heights.push_back(m_features[i * kDims + 4]);
        }
        if (!heights.empty()) {
            const size_t at = heights.size() / 50;
            std::nth_element(heights.begin(), heights.begin() + long(at), heights.end());
            m_ankleGround = heights[at];
        }
        for (size_t i = 0; i < m_entries.size(); ++i) {
            const float* f = &m_features[i * kDims];
            const float sl = glm::length(glm::vec2(f[6], f[8])), sr = glm::length(glm::vec2(f[9], f[11]));
            m_entries[i].contact[0] = f[1] < m_ankleGround + 0.05f && sl < 0.5f;
            m_entries[i].contact[1] = f[4] < m_ankleGround + 0.05f && sr < 0.5f;
        }
    }

    // Normalize: each group of dims shares one scale (the mean of its dims'
    // spread), divided by the group's weight, so groups count as set.
    const size_t count = m_entries.size();
    if (count == 0)
        return;
    std::array<double, kDims> mean{}, var{};
    for (size_t i = 0; i < count; ++i)
        for (int d = 0; d < kDims; ++d)
            mean[size_t(d)] += m_features[i * kDims + size_t(d)];
    for (double& m : mean)
        m /= double(count);
    for (size_t i = 0; i < count; ++i)
        for (int d = 0; d < kDims; ++d) {
            const double x = m_features[i * kDims + size_t(d)] - mean[size_t(d)];
            var[size_t(d)] += x * x;
        }
    struct Group {
        int from, to;
        float weight;
    };
    const Group groups[] = {{0, 6, w.footPos}, {6, 12, w.footVel}, {12, 15, w.hipVel}, {15, 21, w.trajPos}, {21, 27, w.trajDir}};
    for (const Group& g : groups) {
        double sd = 0.0;
        for (int d = g.from; d < g.to; ++d)
            sd += std::sqrt(var[size_t(d)] / double(count));
        sd /= double(g.to - g.from);
        const float scale = float(std::max(sd, 1e-4)) / std::max(g.weight, 1e-4f);
        for (int d = g.from; d < g.to; ++d) {
            m_offset[size_t(d)] = float(mean[size_t(d)]);
            m_scale[size_t(d)] = scale;
        }
    }
    for (size_t i = 0; i < count; ++i)
        normalize(&m_features[i * kDims]);

    // Bounds per block (within a clip, so a block never mixes clips).
    const size_t blocks = (count + kBlock - 1) / kBlock;
    m_blockMin.assign(blocks * kDims, std::numeric_limits<float>::max());
    m_blockMax.assign(blocks * kDims, -std::numeric_limits<float>::max());
    for (size_t i = 0; i < count; ++i) {
        const size_t b = i / kBlock;
        for (int d = 0; d < kDims; ++d) {
            const float v = m_features[i * kDims + size_t(d)];
            m_blockMin[b * kDims + size_t(d)] = std::min(m_blockMin[b * kDims + size_t(d)], v);
            m_blockMax[b * kDims + size_t(d)] = std::max(m_blockMax[b * kDims + size_t(d)], v);
        }
    }
}

void MotionDatabase::rawFeatures(int i, float* out) const
{
    const float* f = features(i);
    for (int d = 0; d < kDims; ++d)
        out[d] = f[d] * m_scale[size_t(d)] + m_offset[size_t(d)];
}

void MotionDatabase::normalize(float* f) const
{
    for (int d = 0; d < kDims; ++d)
        f[d] = (f[d] - m_offset[size_t(d)]) / m_scale[size_t(d)];
}

float MotionDatabase::cost(const float* q, int i) const
{
    const float* f = features(i);
    float c = 0.0f;
    for (int d = 0; d < kDims; ++d) {
        const float x = q[d] - f[d];
        c += x * x;
    }
    return c;
}

int MotionDatabase::search(const float* q, float& bestCost, int avoidClip, int avoidFrom, int avoidTo, uint32_t tagMask) const
{
    int best = -1;
    bestCost = std::numeric_limits<float>::max();
    const size_t count = m_entries.size();
    for (size_t b0 = 0; b0 < count; b0 += kBlock) {
        const size_t blk = b0 / kBlock;
        float bound = 0.0f;
        for (int d = 0; d < kDims && bound < bestCost; ++d) {
            const float lo = m_blockMin[blk * kDims + size_t(d)], hi = m_blockMax[blk * kDims + size_t(d)];
            const float x = q[d] < lo ? lo - q[d] : q[d] > hi ? q[d] - hi : 0.0f;
            bound += x * x;
        }
        if (bound >= bestCost)
            continue;
        const size_t end = std::min(count, b0 + kBlock);
        for (size_t i = b0; i < end; ++i) {
            const Entry& e = m_entries[i];
            if (!e.searchable || !(tagMask & (1u << uint32_t(m_clips[size_t(e.clip)].tag))))
                continue;
            if (e.clip == avoidClip && e.frame >= avoidFrom && e.frame <= avoidTo)
                continue;
            const float* f = &m_features[i * kDims];
            float c = 0.0f;
            for (int d = 0; d < kDims && c < bestCost; ++d) {
                const float x = q[d] - f[d];
                c += x * x;
            }
            if (c < bestCost) {
                bestCost = c;
                best = int(i);
            }
        }
    }
    return best;
}

// ---------------------------------------------------------------------------

void MotionMatcher::update(const MotionDatabase& db, const DesiredTrajectory& desired, const glm::vec3& velocity, float dt,
                           HumanoidPose& out, bool force, float scale)
{
    if (db.empty())
        return;
    const float fps = db.clip(0).fps;
    bool search = force || m_index < 0;
    // Play on.
    if (m_index >= 0) {
        m_frac += dt * fps * m_rate;
        while (m_frac >= 1.0f) {
            const int n = db.next(m_index);
            if (n < 0) {
                m_frac = 0.0f;
                search = true;
                break;
            }
            m_index = n;
            m_frac -= 1.0f;
        }
        if (!db.entry(m_index).searchable)
            search = true; // running out of clip
    }
    m_sinceSearch += dt;
    if (m_sinceSearch >= searchInterval)
        search = true;

    if (search) {
        float q[kDims];
        if (m_index >= 0) {
            db.rawFeatures(m_index, q);
        } else {
            // From nothing: stand still, feet under the hips.
            std::fill(q, q + kDims, 0.0f);
            q[0] = 0.11f, q[1] = db.ankleGround(), q[3] = -0.11f, q[4] = db.ankleGround();
        }
        for (int s = 0; s < 3; ++s) {
            q[MatchFeatures::kTrajPos + 2 * s] = desired.position[size_t(s)].x;
            q[MatchFeatures::kTrajPos + 2 * s + 1] = desired.position[size_t(s)].y;
            q[MatchFeatures::kTrajDir + 2 * s] = desired.direction[size_t(s)].x;
            q[MatchFeatures::kTrajDir + 2 * s + 1] = desired.direction[size_t(s)].y;
        }
        db.normalize(q);
        float bestCost = 0.0f;
        int avoidClip = -1, from = 0, to = -1;
        if (m_index >= 0) {
            const MotionDatabase::Entry& e = db.entry(m_index);
            avoidClip = e.clip;
            from = e.frame - 10;
            to = e.frame + 15;
        }
        const int best = db.search(q, bestCost, avoidClip, from, to, tagMask);
        m_lastBest = best;
        const float currentCost = m_index >= 0 && db.entry(m_index).searchable ? db.cost(q, m_index)
                                                                             : std::numeric_limits<float>::max();
        if (best >= 0 && bestCost + switchMargin < currentCost) {
            if (m_index >= 0)
                inertia.transition();
            m_index = best;
            m_frac = 0.0f;
            ++m_switches;
        }
        m_sinceSearch = 0.0f;
    }

    // Rate warping: step to the speed really moved.
    {
        float raw[kDims];
        db.rawFeatures(m_index, raw);
        const float clipSpeed = glm::length(glm::vec2(raw[MatchFeatures::kHipVel], raw[MatchFeatures::kHipVel + 2]));
        const float moving = glm::length(glm::vec2(velocity.x, velocity.z));
        float rate = 1.0f;
        if (clipSpeed > 0.4f && moving > 0.2f)
            rate = std::clamp(moving / clipSpeed, minRate, maxRate);
        m_rate += (rate - m_rate) * std::min(1.0f, dt * 6.0f);
    }

    const MotionDatabase::Entry& e = db.entry(m_index);
    const MotionClip& c = db.clip(e.clip);
    HumanoidPose a, b;
    framePose(c, e.frame, a);
    const int ni = db.next(m_index);
    if (ni >= 0)
        framePose(c, db.entry(ni).frame, b);
    else
        b = a;
    for (size_t k = 0; k < out.local.size(); ++k) {
        glm::quat qb = b.local[k];
        if (glm::dot(a.local[k], qb) < 0.0f)
            qb = -qb;
        out.local[k] = glm::normalize(glm::slerp(a.local[k], qb, m_frac));
    }
    out.pelvisOffset = glm::mix(a.pelvisOffset, b.pelvisOffset, m_frac) * scale;
    inertia.update(out, dt);
}

glm::vec3 MotionMatcher::rootVelocity(const MotionDatabase& db) const
{
    if (m_index < 0)
        return glm::vec3(0.0f);
    const MotionDatabase::Entry& e = db.entry(m_index);
    const MotionClip& c = db.clip(e.clip);
    const glm::vec3 a = rootAtFrame(c, e.frame), b = rootAtFrame(c, e.frame + 1);
    const glm::vec3 step = glm::inverse(yawRot(a.z)) * glm::vec3(b.x - a.x, 0.0f, b.y - a.y);
    return step * (c.fps * m_rate);
}

void MotionMatcher::lockFeet(const MotionDatabase& db, const HumanoidRig& rig, HumanoidPose& pose, const glm::vec3& feet,
                             const glm::quat& facing, float dt, float maxSlip)
{
    if (m_index < 0)
        return;
    const MotionDatabase::Entry& e = db.entry(m_index);
    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, feet, facing, world);
    const glm::vec3 forward = facing * glm::vec3(0.0f, 0.0f, 1.0f);
    const int ankles[2] = {physics::FootL, physics::FootR};
    const int knees[2] = {physics::ShinL, physics::ShinR};
    for (int s = 0; s < 2; ++s) {
        Lock& l = m_lock[s];
        const glm::vec3 ankle = world[size_t(ankles[s])].position;
        if (e.contact[s] && !l.active) {
            l.active = true;
            l.at = ankle;
        }
        if (l.active) {
            const glm::vec2 slip(l.at.x - ankle.x, l.at.z - ankle.z);
            if (!e.contact[s] || glm::length(slip) > maxSlip)
                l.active = false;
        }
        const float goal = l.active ? 1.0f : 0.0f;
        l.weight += (goal - l.weight) * std::min(1.0f, dt / 0.08f);
        if (l.weight < 0.01f)
            continue;
        glm::vec3 target = l.at;
        target.y = ankle.y; // the clip's height (ground contact itself is the game's job)
        const glm::vec3 knee = world[size_t(knees[s])].position;
        solveLegIK(rig, pose, feet, facing, s == 0 ? Side::Left : Side::Right, target, knee + forward * 0.6f, l.weight);
    }
}

DesiredTrajectory predictTrajectory(const glm::vec3& velocity, const glm::vec3& targetVelocity, float accel, float yaw,
                                    float targetYaw, float turnRate, bool linearTurn)
{
    DesiredTrajectory t;
    const glm::quat inv = glm::inverse(yawRot(yaw));
    glm::vec3 p(0.0f), v(velocity.x, 0.0f, velocity.z);
    const glm::vec3 goal(targetVelocity.x, 0.0f, targetVelocity.z);
    float y = yaw;
    const float dt = 1.0f / 30.0f;
    int sample = 0;
    for (int k = 1; k <= MatchFeatures::kFutureFrames[2]; ++k) {
        const glm::vec3 d = goal - v;
        const float len = glm::length(d);
        const float step = accel * dt;
        v = len <= step ? goal : v + d * (step / len);
        p += v * dt;
        const float diff = wrapAngle(targetYaw - y);
        y = wrapAngle(y + (linearTurn ? std::clamp(diff, -turnRate * dt, turnRate * dt) : diff * std::min(1.0f, turnRate * dt)));
        if (k == MatchFeatures::kFutureFrames[sample]) {
            const glm::vec3 lp = inv * p;
            const glm::vec3 ld = inv * glm::vec3(std::sin(y), 0.0f, std::cos(y));
            t.position[size_t(sample)] = {lp.x, lp.z};
            t.direction[size_t(sample)] = glm::normalize(glm::vec2(ld.x, ld.z));
            ++sample;
        }
    }
    return t;
}

} // namespace redline::anim
