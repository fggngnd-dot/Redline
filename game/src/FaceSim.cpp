#include "FaceSim.h"

#include "VoiceFace.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox {

namespace {

float hash01(uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return float(h & 0xFFFFFF) / float(0xFFFFFF);
}

// Smooth value noise in time: a slow drift for idle life.
float drift(uint32_t seed, int channel, float t)
{
    const float i = std::floor(t);
    const float f = t - i;
    const float a = hash01(seed + uint32_t(channel) * 7919u, uint32_t(int(i)));
    const float b = hash01(seed + uint32_t(channel) * 7919u, uint32_t(int(i) + 1));
    const float s = f * f * (3.0f - 2.0f * f);
    return a + (b - a) * s;
}

} // namespace

void updateFace(FaceState& s, const FaceRig& rig, const FaceInputs& in, float dt)
{
    dt = std::clamp(dt, 0.0f, 0.1f);
    s.weight.resize(rig.units.size(), 0.0f);
    s.time += dt;
    std::vector<float> target(rig.units.size(), 0.0f);
    auto add = [&](const char* name, float w) {
        const int u = rig.find(name);
        if (u >= 0)
            target[size_t(u)] += w;
    };
    auto both = [&](const char* left, const char* right, float w) {
        add(left, w);
        add(right, w);
    };

    // Breath: faster and deeper while puffed.
    s.puff = in.effort > s.puff ? std::min(in.effort, s.puff + dt * 0.25f) : std::max(in.effort, s.puff - dt * 0.06f);
    s.breath += dt * 6.2831853f * (0.25f + 0.55f * s.puff);
    const float inhale = 0.5f + 0.5f * std::sin(s.breath);
    both("nose-left-dilatation", "nose-right-dilatation", inhale * (0.12f + 0.6f * s.puff));
    add("mouth-open", s.puff * (0.15f + 0.25f * inhale));
    add("mouth-part-later", s.puff * 0.2f);
    add("neck-platysma", s.puff * 0.25f * inhale);

    // Pain: held for a moment, then fades.
    s.pain = std::max(s.pain - dt * 0.5f, in.pain);
    const float p = std::clamp(s.pain, 0.0f, 1.0f);
    both("eye-left-slit", "eye-right-slit", p * 0.8f);
    add("mouth-retraction", p * 0.7f);
    add("mouth-upward-retraction", p * 0.35f);
    add("neck-platysma", p * 0.6f);
    add("nose-compression", p * 0.5f);
    both("eyebrows-left-down", "eyebrows-right-down", p * 0.5f);

    // Anger and fear.
    const float a = std::clamp(in.anger, 0.0f, 1.0f) * (1.0f - p);
    both("eyebrows-left-down", "eyebrows-right-down", a * 0.75f);
    add("mouth-compression", a * 0.55f);
    both("nose-left-elevation", "nose-right-elevation", a * 0.25f);
    both("eye-left-slit", "eye-right-slit", a * 0.3f);
    const float f = std::clamp(in.fear, 0.0f, 1.0f) * (1.0f - a) * (1.0f - p);
    both("eyebrows-left-inner-up", "eyebrows-right-inner-up", f * 0.7f);
    both("eye-left-opened-up", "eye-right-opened-up", f * 0.45f);
    add("mouth-depression", f * 0.25f);

    // Talking: about eight sounds a second, each with its own mouth, in phrases with a breath between them.
    if (in.line) {
        const MouthShape& m = *in.line;
        add("mouth-open", m.open);
        add("mouth-part-later", m.part);
        add("mouth-retraction", m.wide);
        add("mouth-elevation", m.raise);
        add("mouth-pursing", m.purse);
        add("mouth-compression", m.press);
        add("mouth-lip-tuck", m.tuck);
        add("mouth-tongue-up", m.tongueUp);
        add("mouth-tongue-out", m.tongueOut);
        both("eyebrows-left-down", "eyebrows-right-down", 0.03f * (1.0f - m.stress));
        // The word that matters: brows up, one a little more than the other, or drawn together; the cheeks lift, the
        // lower lids and nostrils go with them.
        const float side = hash01(s.seed + 51u, uint32_t(m.word)), frown = hash01(s.seed + 61u, uint32_t(m.word)) < 0.22f ? 1.0f : 0.0f;
        // Between those words the brows are never parked: they ride up and down a little with the thought.
        const float ride = 0.30f * std::max(0.0f, drift(s.seed, 14, s.time * 0.8f) - 0.35f);
        both("eyebrows-left-up", "eyebrows-right-up", ride * (1.0f - m.stress));
        add("eyebrows-left-up", m.stress * (1.0f - frown) * (0.70f + 0.45f * side));
        add("eyebrows-right-up", m.stress * (1.0f - frown) * (1.15f - 0.45f * side));
        both("eyebrows-left-down", "eyebrows-right-down", m.stress * frown * 0.55f);
        both("eye-left-slit", "eye-right-slit", 0.02f + m.stress * (0.10f + 0.22f * frown));
        both("nose-left-dilatation", "nose-right-dilatation", 0.25f * m.stress);
        both("nose-left-elevation", "nose-right-elevation", 0.24f * m.raise + 0.18f * m.stress);
        add("mouth-corner-puller", 0.12f * m.wide + 0.20f * m.stress * (1.0f - frown));
        add("neck-platysma", 0.22f * m.stress + 0.10f * m.open);
        if (m.pause && s.blinkT < 0.0f && !in.noBlink && s.nextBlink < 2.2f) // people blink where they'd put a comma
            s.nextBlink = 0.0f;
    } else if (in.talk > 0.0f) {
        both("eyebrows-left-down", "eyebrows-right-down", in.talk * 0.24f); // attending to what he says: level brows, not worried ones
        const float beat = s.time * 8.0f + 0.7f * std::sin(s.time * 3.1f); // never quite regular
        const uint32_t sound = uint32_t(beat);
        const uint32_t word = sound / 14u; // a phrase, then two or three beats of quiet
        const uint32_t quiet = 2u + uint32_t(hash01(s.seed + 21u, word) * 2.0f);
        if (sound % 14u < 14u - quiet) {
            const float r = hash01(s.seed + 31u, sound), loud = in.talk * (0.90f + 0.50f * hash01(s.seed + 41u, sound));
            if (r < 0.24f) { // m, b, p: the lips meet
                add("mouth-compression", loud * 0.25f);
            } else if (r < 0.50f) { // ah
                add("mouth-open", loud * 0.58f);
            } else if (r < 0.68f) { // ee, s: narrow and wide
                add("mouth-open", loud * 0.17f);
                add("mouth-retraction", loud * 0.28f);
                add("mouth-elevation", loud * 0.30f);
            } else if (r < 0.86f) { // oh, oo: round
                add("mouth-open", loud * 0.32f);
                add("mouth-pursing", loud * 0.55f);
            } else { // f, v, t: barely parted
                add("mouth-part-later", loud * 0.26f);
            }
        }
        both("eyebrows-left-up", "eyebrows-right-up", in.talk * 0.18f * std::max(0.0f, drift(s.seed, 12, s.time * 1.6f) - 0.55f) * 2.0f); // stress on a word
    }

    // A smile on purpose (for the camera): lips closed, mouth corners up and the cheeks lift into the eyes.
    if (in.smile > 0.0f) {
        // It is never quite still: it swells and eases a little, and the eyes and nose join in, or it reads as a mask.
        const float sm = std::clamp(in.smile, 0.0f, 1.0f) * (1.0f - p) * (0.90f + 0.10f * drift(s.seed, 15, s.time * 0.5f));
        add("mouth-corner-puller", sm * 0.80f);
        both("eye-left-slit", "eye-right-slit", sm * 0.55f);
        add("nose-left-elevation", sm * 0.30f);
        add("nose-right-elevation", sm * 0.18f);
        add("eyebrows-left-up", sm * 0.24f);
        add("eyebrows-right-up", sm * 0.12f);
    }

    if (in.content > 0.0f && !in.out)
        add("mouth-corner-puller", in.content * (1.0f - std::max({a, f, p})) * (1.0f - std::clamp(in.smile, 0.0f, 1.0f)));
    // At rest: drifting brows, a half smile now and then.
    const float calm = in.line ? 0.0f : (1.0f - a) * (1.0f - f) * (1.0f - p) * (1.0f - s.puff);
    if (calm > 0.0f) {
        const float smile = std::max(0.0f, drift(s.seed, 1, s.time * 0.07f) - 0.6f) * 2.0f;
        add("mouth-corner-puller", calm * smile * 0.6f);
        add("mouth-elevation", calm * smile * 0.15f);
        both("eye-left-slit", "eye-right-slit", calm * smile * 0.25f);
        both("eyebrows-left-up", "eyebrows-right-up", calm * std::max(0.0f, drift(s.seed, 2, s.time * 0.2f) - 0.7f) * 1.2f);
        add("mouth-compression", calm * drift(s.seed, 3, s.time * 0.13f) * 0.15f);
    }

    // Lips meet at rest (a sculpted head is modelled with them a hair apart) and part with anything that opens the mouth.
    if (const int shut = rig.find("mouth-closed"); shut >= 0) {
        float apart = in.out ? 1.0f : 0.0f;
        for (const char* name : {"mouth-open", "mouth-part-later", "mouth-lip-tuck"})
            if (const int u = rig.find(name); u >= 0)
                apart += target[size_t(u)] * 8.0f;
        target[size_t(shut)] = std::clamp(1.0f - apart, 0.0f, 1.0f);
        if (const int corners = rig.find("mouth-corners-closed"); corners >= 0) // the very corners never let go
            target[size_t(corners)] = 1.0f - target[size_t(shut)];
    }

    // Blinks: 2-6 s apart (quicker when stressed), sometimes doubled.
    const float stress = std::max({a, f, p, s.puff});
    if (s.blinkT < 0.0f && !in.noBlink) {
        s.nextBlink -= dt * (1.0f + stress);
        if (s.nextBlink <= 0.0f) {
            s.blinkT = 0.0f;
            const float r = hash01(s.seed, uint32_t(s.time * 10.0f));
            s.doubleBlink = r < 0.15f;
            s.nextBlink = 2.0f + 4.0f * hash01(s.seed + 1, uint32_t(s.time * 10.0f));
        }
    }
    float blink = 0.0f;
    if (s.blinkT >= 0.0f) {
        s.blinkT += dt;
        // Close in 60 ms, hold 30 ms, open in 120 ms.
        const float t = s.blinkT;
        blink = t < 0.06f ? t / 0.06f : t < 0.09f ? 1.0f : std::max(0.0f, 1.0f - (t - 0.09f) / 0.12f);
        if (t > 0.21f) {
            if (s.doubleBlink) {
                s.blinkT = 0.0f;
                s.doubleBlink = false;
            } else {
                s.blinkT = -1.0f;
            }
        }
    }
    if (in.out)
        blink = 1.0f;
    both("eye-left-closure", "eye-right-closure", std::max(blink, std::min(1.0f, in.lids + 0.42f * s.lidsDown)));
    if (in.out)
        add("mouth-open", 0.25f);

    for (size_t u = 0; u < target.size(); ++u) {
        const float goal = std::clamp(target[u], 0.0f, 1.0f);
        const bool lid = rig.units[u].name.rfind("eye-", 0) == 0 && rig.units[u].name.find("closure") != std::string::npos;
        const bool speech = in.talk > 0.0f && rig.units[u].name.rfind("mouth-", 0) == 0;
        const bool said = in.line && rig.units[u].name.rfind("mouth-", 0) == 0; // timed to the sound already: no easing on top
        const float rate = lid || said ? 60.0f : speech ? 20.0f : in.line ? 15.0f : 6.0f; // (a brow keeps up with the word it goes with) blinks are instant, speech is quick, moods ease
        s.weight[u] += (goal - s.weight[u]) * std::min(1.0f, dt * rate);
    }
}

void applyFace(const FaceRig& rig, const FaceState& s, const redline::SkinnedMeshData& skin,
               const std::vector<glm::mat4>& boneMatrices, std::vector<redline::Vertex>& skinned)
{
    if (s.weight.size() != rig.units.size())
        return;
    bool any = false;
    for (size_t u = 0; u < rig.units.size() && !any; ++u)
        any = s.weight[u] >= 0.002f;
    if (!any)
        return; // a still face: nothing to move
    // Every unit's push on each vertex added up first (in the bind pose), then turned with the vertex's
    // bones once: the same as turning each unit's push on its own, without doing it for every unit.
    static thread_local std::vector<glm::vec3> push;
    static thread_local std::vector<uint32_t> touched;
    if (push.size() < skinned.size())
        push.resize(skinned.size(), glm::vec3(0.0f));
    touched.clear();
    const size_t limit = std::min(skinned.size(), skin.weights.size());
    for (size_t u = 0; u < rig.units.size(); ++u) {
        const float w = s.weight[u];
        if (w < 0.002f)
            continue;
        for (const auto& [v, d] : rig.units[u].offsets) {
            if (v >= limit)
                continue;
            glm::vec3& p = push[v];
            if (p.x == 0.0f && p.y == 0.0f && p.z == 0.0f)
                touched.push_back(v);
            p += d * w;
        }
    }
    const size_t bones = std::min(boneMatrices.size(), skin.inverseBind.size());
    static thread_local std::vector<glm::mat3> palette;
    palette.resize(bones);
    for (size_t b = 0; b < bones; ++b)
        palette[b] = glm::mat3(boneMatrices[b] * skin.inverseBind[b]);
    for (const uint32_t v : touched) {
        const redline::SkinWeights& sw = skin.weights[v];
        glm::mat3 m(0.0f);
        for (int k = 0; k < 4; ++k) {
            const float bw = sw.weight[size_t(k)];
            const size_t b = sw.bone[size_t(k)];
            if (bw > 0.0f && b < bones)
                m += palette[b] * bw;
        }
        skinned[v].position += m * push[v];
        push[v] = glm::vec3(0.0f);
    }
}

void applyGaze(GazeState& g, FaceState& face, const redline::SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices,
               bool still, float dt, std::vector<redline::Vertex>& skinned)
{
    if (!g.started) {
        g.started = true;
        const auto& bind = skin.bindPose.vertices;
        for (uint32_t i = 0; i < bind.size(); ++i)
            if (int(bind[i].material + 0.5f) == int(redline::Material::Eye))
                g.ball[bind[i].position.x > 0.0f ? 0 : 1].push_back(i);
        for (size_t e = 0; e < 2; ++e) {
            if (g.ball[e].empty())
                continue;
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const uint32_t i : g.ball[e]) {
                lo = glm::min(lo, bind[i].position);
                hi = glm::max(hi, bind[i].position);
            }
            const float r = 0.25f * (hi.x - lo.x + hi.y - lo.y);
            g.centre[e] = {0.5f * (lo.x + hi.x), 0.5f * (lo.y + hi.y), lo.z + r}; // (the cornea stands proud in front)
            if (hi.z - lo.z < 1.7f * r)                                           // only the front of a ball: measured from there
                g.centre[e].z = hi.z - 1.08f * r;
        }
    }
    if (g.ball[0].empty() || g.ball[1].empty())
        return;
    const size_t bone = skin.weights[g.ball[0][0]].bone[0];
    if (bone >= boneMatrices.size() || bone >= skin.inverseBind.size())
        return;
    dt = std::clamp(dt, 0.0f, 0.1f);
    const glm::mat4 m = boneMatrices[bone] * skin.inverseBind[bone];
    glm::mat3 turn(m);
    for (int k = 0; k < 3; ++k)
        turn[k] = glm::normalize(turn[k]);
    const glm::vec3 forward = turn[2];
    if (dt > 0.0f) {
        const glm::vec3 rate = (forward - g.lastForward) / dt;
        g.turning += ((glm::length(rate) < 12.0f ? rate : glm::vec3(0.0f)) - g.turning) * std::min(1.0f, dt * 12.0f);
    }
    g.lastForward = forward;
    // Where the held point is, seen from the head.
    glm::vec3 at = glm::transpose(turn) * g.held;
    float yaw = std::atan2(at.x, at.z), pitch = std::asin(std::clamp(at.y, -1.0f, 1.0f));
    g.next -= dt;
    if (g.next <= 0.0f || std::abs(yaw) > 0.40f || pitch > 0.24f || pitch < -0.34f) {
        const float r1 = hash01(face.seed + 71u, g.glances), r2 = hash01(face.seed + 73u, g.glances), r3 = hash01(face.seed + 79u, g.glances);
        ++g.glances;
        const glm::vec3 ahead = glm::normalize(forward + glm::clamp(g.turning * 0.28f, glm::vec3(-0.35f), glm::vec3(0.35f)));
        const float wide = r3 < 0.25f ? 0.20f : 0.05f; // mostly small shifts, now and then a look aside
        const glm::vec3 there = glm::transpose(turn) * ahead;
        const float y = std::clamp(std::atan2(there.x, there.z) + (r1 - 0.5f) * 2.0f * wide, -0.36f, 0.36f);
        const float p = std::clamp(std::asin(std::clamp(there.y, -1.0f, 1.0f)) + (r2 - 0.5f) * wide, -0.28f, 0.18f);
        g.held = turn * glm::vec3(std::sin(y) * std::cos(p), std::sin(p), std::cos(y) * std::cos(p));
        g.next = 0.5f + 2.4f * hash01(face.seed + 83u, g.glances);
        yaw = y;
        pitch = p;
    }
    const glm::vec2 want = still ? glm::vec2(0.0f) : glm::vec2(yaw, pitch);
    g.eye += (want - g.eye) * std::min(1.0f, dt * 45.0f); // a saccade is over in a few hundredths of a second
    face.lidsDown = std::clamp(-g.eye.y / 0.34f, 0.0f, 1.0f);
    const glm::mat3 in = turn * glm::mat3_cast(glm::angleAxis(g.eye.x, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(-g.eye.y, glm::vec3(1.0f, 0.0f, 0.0f))) * glm::transpose(turn);
    for (size_t e = 0; e < 2; ++e) {
        const glm::vec3 c = glm::vec3(m * glm::vec4(g.centre[e], 1.0f));
        for (const uint32_t i : g.ball[e]) {
            if (i >= skinned.size())
                continue;
            skinned[i].position = c + in * (skinned[i].position - c);
            skinned[i].normal = in * skinned[i].normal;
        }
    }
}

} // namespace sandbox
