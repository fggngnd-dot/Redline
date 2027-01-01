#include "weather/SnowTracks.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace sandbox::weather {

// ---- The marks ----------------------------------------------------------------

namespace {

constexpr float kRibbonStep = 0.9f; // a tyre mark card every ~0.9 m
constexpr float kStripStep = 1.6f;  // a plow or salt card every ~1.6 m
constexpr float kPi = 3.14159265f;

float yawOf(const glm::vec3& d) { return std::atan2(d.x, d.z); }

} // namespace

void SnowTracks::add(const TrackMark& m)
{
    if (m_marks.size() >= kMaxMarks)
        m_marks.erase(m_marks.begin(), m_marks.begin() + ptrdiff_t(kMaxMarks / 10));
    m_marks.push_back(m);
    ++m_version;
}

void SnowTracks::tyre(uint32_t key, const glm::vec3& contact, const glm::vec3& normal, const glm::vec3& forward, float width,
                      const TrackGround& ground, float time)
{
    if (!ground.snow && !ground.slush) {
        m_ribbons.erase(key);
        return;
    }
    auto it = m_ribbons.find(key);
    if (it == m_ribbons.end()) {
        m_ribbons.emplace(key, Ribbon{contact, normal});
        return;
    }
    Ribbon& r = it->second;
    glm::vec3 d = contact - r.last;
    const float len = glm::length(d);
    if (len > 4.0f) { // jumped (airborne, a teleport): start again here
        r.last = contact;
        r.normal = normal;
        return;
    }
    if (len < kRibbonStep)
        return;
    d /= len;
    // Heading along the ribbon (the way the wheel actually went: a slide
    // leaves a smeared, sideways track, so the card follows the path, and a
    // wheel sliding across its own heading leaves a wider smear).
    const glm::vec3 fwd = glm::length(glm::vec3(forward.x, 0.0f, forward.z)) > 0.1f ? glm::normalize(glm::vec3(forward.x, 0.0f, forward.z))
                                                                                    : d;
    const float sideways = std::sqrt(std::max(0.0f, 1.0f - glm::dot(fwd, glm::normalize(glm::vec3(d.x, 0.0f, d.z) + 1e-6f)) *
                                                             glm::dot(fwd, glm::normalize(glm::vec3(d.x, 0.0f, d.z) + 1e-6f))));
    TrackMark m;
    m.position = (r.last + contact) * 0.5f;
    m.normal = glm::normalize(r.normal + normal);
    m.yaw = yawOf(d);
    m.made = time;
    // A slide leaves a smear as wide as the tyre's sweep.
    const float w = width * (1.0f + 0.8f * sideways);
    if (ground.slush) {
        m.kind = TrackKind::Slush;
        m.size = {w * 1.25f, len + 0.08f};
        m.capacity = 0.0f; // slush flows back in on its own (step)
    } else if (ground.packed) {
        m.kind = TrackKind::Packed;
        m.size = {w * 1.15f, len + 0.08f};
        m.capacity = 1.0f;
        m.tint = glm::mix(glm::vec3(0.93f, 0.94f, 0.96f), glm::vec3(1.0f), ground.fresh);
    } else {
        m.kind = sideways > 0.35f ? TrackKind::Scuff : TrackKind::Tread;
        // The ridges either side: snow pushed out of the rut.
        m.size = {w * 1.4f, len + 0.08f};
        // Deeper snow, a deeper rut: takes more new snow to fill.
        m.capacity = 1.5f + 30.0f * std::min(ground.depth, 0.3f);
        m.tint = glm::mix(glm::vec3(0.9f, 0.92f, 0.95f), glm::vec3(1.0f), ground.fresh);
    }
    m.maker = key;
    add(m);
    r.last = contact;
    r.normal = normal;
}

void SnowTracks::strip(uint32_t key, const glm::vec3& at, const glm::vec3& normal, const glm::vec3& forward, float width,
                       TrackKind kind, const TrackGround& ground, float time)
{
    auto it = m_ribbons.find(key);
    if (it == m_ribbons.end()) {
        m_ribbons.emplace(key, Ribbon{at, normal});
        return;
    }
    Ribbon& r = it->second;
    glm::vec3 d = at - r.last;
    const float len = glm::length(d);
    if (len > 6.0f) {
        r.last = at;
        r.normal = normal;
        return;
    }
    if (len < kStripStep)
        return;
    d /= len;
    TrackMark m;
    m.position = (r.last + at) * 0.5f;
    m.normal = glm::normalize(r.normal + normal);
    // The band follows the truck's path; `forward` only breaks a tie when it's barely moved.
    m.yaw = len > 0.2f ? yawOf(d) : yawOf(forward);
    m.size = {width, len + 0.12f};
    m.kind = kind;
    m.made = time;
    m.maker = key;
    if (kind == TrackKind::Plowed) {
        // The blade takes everything off down to the asphalt (a little packed film
        // stays in the streaks): new snow on top needs ~2 mm of water to whiten it again.
        m.capacity = 2.2f;
        m.tint = glm::vec3(1.0f);
        // Scraped away: prints, ruts and old slush tracks under the blade.
        const glm::vec3 along(std::sin(m.yaw), 0.0f, std::cos(m.yaw));
        const glm::vec3 across(along.z, 0.0f, -along.x);
        const float halfW = width * 0.5f, halfL = (len + 0.12f) * 0.5f;
        const size_t n = m_marks.size();
        m_marks.erase(std::remove_if(m_marks.begin(), m_marks.end(),
                                     [&](const TrackMark& o) {
                                         if (o.kind == TrackKind::Plowed || o.kind == TrackKind::Salt)
                                             return false;
                                         const glm::vec3 rel = o.position - m.position;
                                         return std::abs(glm::dot(rel, across)) < halfW && std::abs(glm::dot(rel, along)) < halfL &&
                                                std::abs(rel.y) < 1.0f;
                                     }),
                      m_marks.end());
        if (m_marks.size() != n)
            ++m_version;
    } else {
        // Salt: grains bouncing on the road; snow falling covers them, slush and
        // wet roads dissolve them (step), so they don't last long in a storm.
        m.capacity = 3.0f;
        m.tint = ground.slush ? glm::vec3(0.9f) : glm::vec3(1.0f);
    }
    add(m);
    r.last = at;
    r.normal = normal;
}

void SnowTracks::foot(const glm::vec3& at, const glm::vec3& normal, float yaw, TrackKind kind, float scale, const TrackGround& ground,
                      float time, uint32_t maker)
{
    if (!ground.snow && !ground.slush)
        return;
    TrackMark m;
    m.position = at;
    m.normal = normal;
    m.yaw = yaw;
    m.kind = kind;
    m.made = time;
    m.maker = maker;
    switch (kind) {
    case TrackKind::BootLeft:
    case TrackKind::BootRight: m.size = glm::vec2(0.16f, 0.34f) * scale; break;
    case TrackKind::Hoof: m.size = glm::vec2(0.10f, 0.12f) * scale; break;
    case TrackKind::Paw: m.size = glm::vec2(0.10f, 0.12f) * scale; break;
    case TrackKind::CatPaw: m.size = glm::vec2(0.11f, 0.11f) * scale; break;
    case TrackKind::Bird: m.size = glm::vec2(0.09f, 0.09f) * scale; break;
    case TrackKind::Body: m.size = glm::vec2(1.0f, 1.95f) * scale; break;
    case TrackKind::Scuff: m.size = glm::vec2(0.2f, 0.6f) * scale; break;
    default: m.size = glm::vec2(0.3f) * scale; break;
    }
    if (ground.slush) {
        // A wet print in slush: dark where the foot pushed it aside, closing up fast.
        m.tint = glm::vec3(0.45f, 0.45f, 0.46f);
        m.capacity = 0.0f;
    } else {
        m.tint = glm::mix(glm::vec3(0.9f, 0.92f, 0.95f), glm::vec3(1.0f), ground.fresh);
        m.capacity = ground.packed ? 0.8f : 1.0f + 25.0f * std::min(ground.depth, 0.3f);
    }
    add(m);
}

void SnowTracks::step(float dt, float snowfallMMh, float wind)
{
    if (dt <= 0.0f || m_marks.empty())
        return;
    // New snow fills prints in; a wind drifts loose snow into them several
    // times faster (and a blizzard wipes a trail out in minutes).
    const float fall = std::max(snowfallMMh, 0.0f) / 3600.0f * dt * (1.0f + std::max(wind - 4.0f, 0.0f) * 0.25f);
    // Drifting with no new snow falling: loose snow blown along the ground.
    const float drift = std::max(wind - 9.0f, 0.0f) * 0.00004f * dt;
    bool changed = false;
    for (TrackMark& m : m_marks) {
        const float before = m.fill;
        if (m.capacity <= 0.0f)
            m.fill += dt / 150.0f; // slush oozes back in over a couple of minutes
        else if (m.kind == TrackKind::Salt)
            m.fill += dt / 1500.0f + fall / m.capacity; // dissolving into brine over ~25 minutes, or buried
        else
            m.fill += (fall + drift * (m.kind == TrackKind::Packed || m.kind == TrackKind::Slush ? 0.2f : 1.0f)) / m.capacity;
        m.fill = std::min(m.fill, 1.0f);
        // The drawing steps in sixteenths: only those changes need a rebuild.
        if (int(before * 16.0f) != int(m.fill * 16.0f))
            changed = true;
    }
    const size_t n = m_marks.size();
    m_marks.erase(std::remove_if(m_marks.begin(), m_marks.end(), [](const TrackMark& m) { return m.fill >= 1.0f; }), m_marks.end());
    if (changed || m_marks.size() != n)
        ++m_version;
}

void SnowTracks::prune(const std::function<bool(const TrackMark&)>& gone)
{
    const size_t n = m_marks.size();
    m_marks.erase(std::remove_if(m_marks.begin(), m_marks.end(), gone), m_marks.end());
    if (m_marks.size() != n)
        ++m_version;
}

void SnowTracks::clear()
{
    m_marks.clear();
    m_ribbons.clear();
    ++m_version;
}

// ---- The atlas ------------------------------------------------------------------

namespace {

constexpr int kAtlas = 1024;
constexpr int kCells = 4;
constexpr int kCell = kAtlas / kCells;

float hash2(int x, int y, uint32_t seed)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

float valueNoise(float x, float y, uint32_t seed)
{
    const int xi = int(std::floor(x)), yi = int(std::floor(y));
    const float fx = x - float(xi), fy = y - float(yi);
    const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hash2(xi, yi, seed), b = hash2(xi + 1, yi, seed);
    const float c = hash2(xi, yi + 1, seed), d = hash2(xi + 1, yi + 1, seed);
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy;
}

float fbm(float x, float y, uint32_t seed)
{
    float s = 0.0f, amp = 0.5f;
    for (int o = 0; o < 4; ++o) {
        s += valueNoise(x, y, seed + uint32_t(o) * 101u) * amp;
        x *= 2.03f;
        y *= 2.03f;
        amp *= 0.5f;
    }
    return s;
}

float smoothstep(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// A soft ellipse: 1 inside, 0 outside, `soft` (in units of the radius) of edge.
float ellipse(float x, float y, float cx, float cy, float rx, float ry, float soft = 0.15f)
{
    const float dx = (x - cx) / rx, dy = (y - cy) / ry;
    return 1.0f - smoothstep(1.0f - soft, 1.0f + soft, std::sqrt(dx * dx + dy * dy));
}

// A soft line segment of half-width w.
float segment(float x, float y, float ax, float ay, float bx, float by, float w)
{
    const float px = x - ax, py = y - ay, dx = bx - ax, dy = by - ay;
    const float t = std::clamp((px * dx + py * dy) / std::max(dx * dx + dy * dy, 1e-9f), 0.0f, 1.0f);
    const float ex = px - dx * t, ey = py - dy * t;
    return 1.0f - smoothstep(w * 0.7f, w * 1.3f, std::sqrt(ex * ex + ey * ey));
}

// One print: how deep the snow is pressed (0..1) at a point of the card, in
// metres from the card's centre (x across, y along, + toward the toe/front),
// the card being `w` x `l` metres. `relief` adds the sole's own pattern (lugs,
// tread blocks) as a height inside the print.
struct Print {
    float press = 0.0f;  // 0..1: how far down
    float relief = 0.0f; // pattern inside it (raised snow in the sole's grooves)
};

Print printAt(TrackKind kind, float x, float y)
{
    Print p;
    switch (kind) {
    case TrackKind::Tread:
    case TrackKind::Packed: {
        // Card: tyre width x 1.4 across (normalised -0.5..0.5 by the caller as x), 1 m along.
        const float half = 0.5f / 1.4f; // the tyre's own half width in card units
        p.press = 1.0f - smoothstep(half * 0.9f, half * 1.05f, std::abs(x));
        // Tread blocks: shoulder blocks, a centre rib and chevron sipes.
        const float u = x / half; // -1..1 across the tyre
        const float a = std::abs(u);
        const float chevron = std::fmod(std::fabs(y * 13.0f + a * 1.6f) + 10.0f, 1.0f);
        float groove = chevron < 0.28f ? 1.0f : 0.0f;
        if (a < 0.12f)
            groove = 0.0f;                      // centre rib, solid
        if (a > 0.38f && a < 0.46f)
            groove = 1.0f;                      // circumferential grooves
        if (a > 0.75f)
            groove = std::fmod(std::fabs(y * 9.0f) + 10.0f, 1.0f) < 0.35f ? 1.0f : 0.0f; // shoulder blocks
        p.relief = groove * p.press;
        break;
    }
    case TrackKind::Slush: {
        const float half = 0.5f / 1.25f;
        p.press = 1.0f - smoothstep(half * 0.75f, half * 1.1f, std::abs(x));
        break;
    }
    case TrackKind::BootLeft:
    case TrackKind::BootRight: {
        // Metres on a 0.16 x 0.34 card; the toe at +y.
        float mx = x * 0.16f, my = y * 0.34f;
        if (kind == TrackKind::BootRight)
            mx = -mx;
        // One sole outline: a rounded toe, the ball of the foot widest, a narrow
        // waist, the heel block. Left boot: the toe bends a little toward the big
        // toe's side (+x seen from above, walking toward +y).
        auto halfWidth = [](float yy) {
            if (yy > 0.155f || yy < -0.152f)
                return 0.0f;
            if (yy > 0.095f) {
                const float t = (yy - 0.095f) / 0.06f;
                return 0.050f * std::sqrt(std::max(0.0f, 1.0f - t * t));
            }
            if (yy > 0.02f)
                return 0.050f;
            if (yy > -0.06f)
                return 0.050f + (0.036f - 0.050f) * (0.02f - yy) / 0.08f; // into the waist
            if (yy > -0.105f)
                return 0.036f + (0.041f - 0.036f) * (-0.06f - yy) / 0.045f;
            const float t = (yy + 0.105f) / 0.047f;
            return 0.041f * std::sqrt(std::max(0.0f, 1.0f - t * t));
        };
        const float cx = 0.008f * std::max(my, 0.0f) / 0.155f;
        const float hwid = halfWidth(my);
        p.press = hwid > 0.0f ? 1.0f - smoothstep(hwid - 0.006f, hwid + 0.004f, std::fabs(mx - cx)) : 0.0f;
        // Lugs: chunky chevrons on the forefoot, a block pattern on the heel.
        const float lug = (my > -0.06f) ? (std::fmod(std::fabs(my * 55.0f + std::fabs(mx) * 40.0f) + 10.0f, 1.0f) < 0.45f ? 1.0f : 0.0f)
                                        : ((std::fmod(std::fabs(mx * 60.0f) + 10.0f, 1.0f) < 0.5f) !=
                                                   (std::fmod(std::fabs(my * 60.0f) + 10.0f, 1.0f) < 0.5f)
                                               ? 1.0f
                                               : 0.0f);
        // The heel's breast: a step between heel and waist, pressed less deep.
        const float breast = (my < -0.055f && my > -0.065f) ? 0.5f : 0.0f;
        p.relief = (lug * 0.8f + breast) * p.press;
        break;
    }
    case TrackKind::Hoof: {
        // Two toes, each a half heart, pointed at the front; dew claws behind.
        const float mx = x * 0.10f, my = y * 0.12f;
        for (int s = -1; s <= 1; s += 2) {
            const float cx = float(s) * 0.017f;
            const float toe = ellipse(mx, my, cx, 0.0f, 0.016f, 0.038f) * (1.0f - smoothstep(0.02f, 0.042f, my + std::fabs(mx - cx) * 0.6f));
            p.press = std::max(p.press, std::max(toe, ellipse(mx, my, cx, -0.01f, 0.015f, 0.03f)));
            p.press = std::max(p.press, 0.7f * ellipse(mx, my, float(s) * 0.03f, -0.05f, 0.008f, 0.01f));
        }
        break;
    }
    case TrackKind::Paw:
    case TrackKind::CatPaw: {
        const bool cat = kind == TrackKind::CatPaw;
        const float mx = x * (cat ? 0.11f : 0.10f), my = y * (cat ? 0.11f : 0.12f);
        // The heel pad: a dog's is a rounded triangle, a cat's three-lobed and bigger.
        const float pad = cat ? std::max(ellipse(mx, my, 0.0f, -0.02f, 0.028f, 0.022f), ellipse(mx, my, 0.0f, -0.032f, 0.032f, 0.014f))
                              : ellipse(mx, my, 0.0f, -0.022f, 0.022f, 0.02f) * (1.0f - smoothstep(0.0f, 0.03f, my + 0.022f - 0.6f * (0.022f - std::fabs(mx))));
        p.press = pad;
        // Four toes in an arc.
        const float tx[4] = {-0.026f, -0.009f, 0.009f, 0.026f};
        const float ty[4] = {0.012f, 0.032f, 0.032f, 0.012f};
        for (int i = 0; i < 4; ++i) {
            p.press = std::max(p.press, ellipse(mx, my, tx[i], ty[i] + (cat ? -0.004f : 0.0f), cat ? 0.011f : 0.009f, cat ? 0.011f : 0.012f));
            if (!cat) // claws: little dots ahead of each toe (dogs can't pull theirs in)
                p.press = std::max(p.press, 0.8f * ellipse(mx, my, tx[i] * 1.15f, ty[i] + 0.022f, 0.003f, 0.004f));
        }
        break;
    }
    case TrackKind::Bird: {
        const float mx = x * 0.09f, my = y * 0.09f;
        const float w = 0.0035f;
        p.press = std::max({segment(mx, my, 0.0f, -0.005f, 0.0f, 0.035f, w), segment(mx, my, 0.0f, -0.005f, -0.022f, 0.026f, w),
                            segment(mx, my, 0.0f, -0.005f, 0.022f, 0.026f, w), segment(mx, my, 0.0f, -0.005f, 0.0f, -0.03f, w)});
        break;
    }
    case TrackKind::Body: {
        // Someone flat on their back, arms out a little: the head toward +y.
        const float mx = x * 1.0f, my = y * 1.95f;
        p.press = std::max({ellipse(mx, my, 0.0f, 0.78f, 0.11f, 0.13f),                // head
                            ellipse(mx, my, 0.0f, 0.32f, 0.21f, 0.33f),                // torso
                            ellipse(mx, my, 0.0f, -0.05f, 0.18f, 0.16f),               // hips
                            segment(mx, my, -0.2f, 0.52f, -0.42f, 0.05f, 0.055f),      // arms
                            segment(mx, my, 0.2f, 0.52f, 0.43f, 0.1f, 0.055f),
                            segment(mx, my, -0.08f, -0.12f, -0.17f, -0.88f, 0.075f),   // legs
                            segment(mx, my, 0.08f, -0.12f, 0.2f, -0.86f, 0.075f)});
        // A rumpled shape, not a cut-out: the fall smeared it.
        p.press *= 0.75f + 0.25f * fbm(mx * 6.0f, my * 6.0f, 77u);
        break;
    }
    case TrackKind::Scuff: {
        // A long smear, deepest where the foot dug in at the end.
        const float mx = x * 0.2f, my = y * 0.6f;
        const float streak = 0.6f + 0.4f * fbm(mx * 120.0f, my * 6.0f, 19u);
        p.press = ellipse(mx, my, 0.0f, 0.0f, 0.07f, 0.28f, 0.4f) * streak * (0.6f + 0.4f * smoothstep(-0.3f, 0.3f, my));
        break;
    }
    default: break;
    }
    return p;
}

struct Canvas {
    std::vector<float> r, g, b, cover, rough, height;
    Canvas()
        : r(size_t(kAtlas) * kAtlas, 0.9f), g(r.size(), 0.92f), b(r.size(), 0.95f), cover(r.size(), 0.0f),
          rough(r.size(), 0.85f), height(r.size(), 0.0f)
    {
    }
};

// A plow's pass: the blade scrapes the lane down to the asphalt. What's left
// is dark and wet (salt brine), with thin streaks of packed snow the blade rode
// over where the road dips, and a low lip of loose snow along the side it throws
// to (the card's right, +x: the kerb). The edges are ragged chunks, not a line.
void paintPlowed(Canvas& cv, int x0, int y0)
{
    for (int py = 2; py < kCell - 2; ++py)
        for (int px = 2; px < kCell - 2; ++px) {
            const float x = (float(px) + 0.5f) / kCell - 0.5f;
            const float y = 0.5f - (float(py) + 0.5f) / kCell;
            const size_t i = size_t(y0 + py) * kAtlas + size_t(x0 + px);
            // Streaks run along the lane: noise stretched 30:1 (tileable along y so
            // the cards butt together without a seam: sample on a circle in y).
            const float ang = (y + 0.5f) * 2.0f * kPi;
            const float sy = std::cos(ang) * 0.35f, sz = std::sin(ang) * 0.35f;
            const float streak = fbm(x * 70.0f + sy, sz * 2.0f + 9.0f, 41u);
            const float fine = fbm(x * 260.0f + sy * 3.0f, sz * 6.0f + 3.0f, 43u);
            const float edgeNoise = fbm(float(x0 + px) * 0.05f, float(y0 + py) * 0.2f, 47u) - 0.5f;
            // The scraped band, edges chewed by chunks of crust.
            const float band = 1.0f - smoothstep(0.43f, 0.48f, std::abs(x) + edgeNoise * 0.05f);
            // The throw-side lip: loose snow rolled off the blade's end.
            const float lip = std::exp(-std::pow((x - 0.47f - edgeNoise * 0.03f) / 0.03f, 2.0f));
            const float film = smoothstep(0.55f, 0.75f, streak * 0.8f + fine * 0.2f); // packed snow left in streaks
            const glm::vec3 asphalt(0.055f, 0.058f, 0.062f), packed(0.62f, 0.64f, 0.68f), loose(0.9f, 0.91f, 0.94f);
            glm::vec3 c = glm::mix(asphalt, packed, film * 0.85f);
            c *= 0.9f + 0.2f * fine;
            c = glm::mix(c, loose, lip * (1.0f - band * 0.5f));
            cv.r[i] = c.r;
            cv.g[i] = c.g;
            cv.b[i] = c.b;
            // Wet asphalt is glossy, the film satin, the loose lip matt.
            cv.rough[i] = glm::mix(glm::mix(0.16f, 0.5f, film), 0.85f, lip);
            cv.height[i] = film * 0.25f + lip * 0.6f + (fine - 0.5f) * 0.04f;
            cv.cover[i] = std::max(smoothstep(0.1f, 0.6f, band), smoothstep(0.3f, 0.7f, lip + edgeNoise * 0.4f));
        }
}

// A spreader's throw: the spinner fans rock salt across the lane, thickest in
// the middle. Most grains are greyish white, some brown from the beet-juice
// brine they're treated with; where they've landed in wet they're melting into
// dark wet rings.
void paintSalt(Canvas& cv, int x0, int y0)
{
    for (int py = 2; py < kCell - 2; ++py)
        for (int px = 2; px < kCell - 2; ++px) {
            const float x = (float(px) + 0.5f) / kCell - 0.5f;
            const float y = 0.5f - (float(py) + 0.5f) / kCell;
            const size_t i = size_t(y0 + py) * kAtlas + size_t(x0 + px);
            const float density = std::exp(-x * x / (2.0f * 0.2f * 0.2f)); // the fan
            // Grains: one maybe-grain per 3 px cell, jittered inside it.
            const int gx = (px) / 3, gy = (py) / 3;
            const float hx = hash2(gx, gy, 71u), hy = hash2(gx, gy, 73u), hk = hash2(gx, gy, 79u);
            const float cx = (float(gx) + 0.2f + 0.6f * hx) * 3.0f, cy = (float(gy) + 0.2f + 0.6f * hy) * 3.0f;
            const float d = std::hypot(float(px) + 0.5f - cx, float(py) + 0.5f - cy);
            const bool grain = hk < density * 0.32f && d < 0.6f + 0.9f * hash2(gx, gy, 83u);
            // Melting rings: bigger, sparse, soft.
            const int rx = px / 14, ry = py / 14;
            const float rcx = (float(rx) + 0.3f + 0.4f * hash2(rx, ry, 89u)) * 14.0f;
            const float rcy = (float(ry) + 0.3f + 0.4f * hash2(rx, ry, 97u)) * 14.0f;
            const float rr = std::hypot(float(px) + 0.5f - rcx, float(py) + 0.5f - rcy) / (3.0f + 4.0f * hash2(rx, ry, 101u));
            const float wetSpot = hash2(rx, ry, 103u) < density * 0.7f ? (1.0f - smoothstep(0.6f, 1.0f, rr)) : 0.0f;
            const bool beet = hash2(gx, gy, 107u) < 0.3f;
            glm::vec3 c = glm::vec3(0.07f, 0.07f, 0.075f); // brine-dark asphalt
            float rough = 0.2f;
            float h = 0.0f;
            if (grain) {
                c = beet ? glm::vec3(0.42f, 0.3f, 0.22f) : glm::vec3(0.82f, 0.81f, 0.79f) * (0.85f + 0.2f * hash2(gx, gy, 109u));
                rough = 0.55f;
                h = 0.6f;
            }
            cv.r[i] = c.r;
            cv.g[i] = c.g;
            cv.b[i] = c.b;
            cv.rough[i] = rough;
            cv.height[i] = h;
            cv.cover[i] = grain ? 1.0f : wetSpot * 0.75f;
        }
}

void paintCell(Canvas& cv, TrackKind kind, const TrackPalette* palette = nullptr)
{
    const int cell = int(kind);
    const int x0 = (cell % kCells) * kCell, y0 = (cell / kCells) * kCell;
    if (kind == TrackKind::Plowed) {
        paintPlowed(cv, x0, y0);
        return;
    }
    if (kind == TrackKind::Salt) {
        paintSalt(cv, x0, y0);
        return;
    }
    const bool slush = kind == TrackKind::Slush;
    const bool packed = kind == TrackKind::Packed;
    const bool ribbon = kind == TrackKind::Tread || packed || slush;
    // How far the rim of pushed-up snow reaches beyond the print (card units): a thin lip.
    const float rimReach = ribbon ? 0.07f : 0.045f;
    // Ribbons (tyre cards laid end to end) run right to the cell's ends, so no seam shows between cards.
    const int pyFrom = ribbon && palette ? 0 : 2, pyTo = ribbon && palette ? kCell : kCell - 2;
    for (int py = pyFrom; py < pyTo; ++py)
        for (int px = 2; px < kCell - 2; ++px) {
            // Card coordinates: x -0.5..0.5 across, y -0.5..0.5 along with +y the front (v = 0 is the front).
            const float x = (float(px) + 0.5f) / kCell - 0.5f;
            const float y = 0.5f - (float(py) + 0.5f) / kCell;
            const Print pr = printAt(kind, x, y);
            // The rim: snow squeezed up round the print, highest right at its edge and
            // tapering off (three rings of samples, nearer ones count more).
            float near = 0.0f;
            const float ringW[3] = {1.0f, 0.55f, 0.22f};
            for (int r = 0; r < 3; ++r)
                for (int k = 0; k < 8; ++k) {
                    const float a = float(k) * kPi / 4.0f + float(r) * 0.39f;
                    const float d = rimReach * float(r + 1) / 3.0f;
                    const float ox = std::cos(a) * d, oy = ribbon ? 0.0f : std::sin(a) * d;
                    near = std::max(near, printAt(kind, x + ox, y + oy).press * ringW[r]);
                }
            const float rim = std::max(0.0f, near - pr.press) * (packed ? 0.25f : slush ? 0.8f : 1.0f);
            // Soft grain so it's snow, not plastic.
            const float grain = fbm(float(x0 + px) * 0.09f, float(y0 + py) * 0.09f, 5u);
            const size_t i = size_t(y0 + py) * kAtlas + size_t(x0 + px);
            const float press = pr.press;
            float h = -press * (packed ? 0.35f : 1.0f) + pr.relief * (packed ? 0.12f : 0.4f) + rim * 0.45f + (grain - 0.45f) * 0.08f;
            glm::vec3 c;
            float rough = 0.85f;
            if (slush) {
                // Dark wet asphalt in the middle, streaked grey slush thrown up the sides.
                const float streak = fbm(x * 40.0f, y * 4.0f + float(px) * 0.0f, 33u);
                const glm::vec3 wetRoad(0.06f, 0.065f, 0.07f), slushGrey(0.42f, 0.43f, 0.45f);
                c = glm::mix(slushGrey, wetRoad, press * (0.75f + 0.25f * streak));
                c = glm::mix(c, glm::vec3(0.55f, 0.56f, 0.58f), rim * 0.6f);
                rough = glm::mix(0.6f, 0.12f, press);
                h = -press * 0.5f + rim * 0.5f;
            } else if (palette) {
                // Mud, sand (trees T13): darker and wetter the deeper, the squeezed-up lip lighter.
                c = glm::mix(palette->ground, palette->pressed, press * palette->pressedShare);
                c *= 1.0f - 0.12f * pr.relief;
                c = glm::mix(c, palette->rim, rim * 0.7f);
                c *= 0.94f + 0.12f * grain;
                rough = glm::mix(palette->roughGround, palette->roughPressed, press);
            } else {
                // Pressed snow is denser and sits in its own shadow: bluer and greyer the deeper.
                const glm::vec3 snow(0.88f, 0.9f, 0.94f), pressed(0.40f, 0.48f, 0.66f), polished(0.66f, 0.70f, 0.78f);
                c = glm::mix(snow, packed ? polished : pressed, press * (packed ? 0.8f : 0.7f));
                c *= 1.0f - 0.1f * pr.relief;     // the sole's grooves throw tiny shadows
                c = glm::mix(c, glm::vec3(0.96f, 0.97f, 0.99f), rim * 0.7f); // fresh-broken rim, bright
                c *= 0.96f + 0.08f * grain;
                rough = packed ? glm::mix(0.85f, 0.35f, press) : glm::mix(0.85f, 0.6f, press); // squashed snow glazes
            }
            cv.r[i] = c.r;
            cv.g[i] = c.g;
            cv.b[i] = c.b;
            cv.rough[i] = rough;
            cv.height[i] = h;
            // How much shows: the print and its lip, with a ragged, crumbly edge
            // (broken snow, not a stencil).
            const float crumble = fbm(float(x0 + px) * 0.21f, float(y0 + py) * 0.21f, 91u);
            const float raw = press * 1.25f + rim * 0.9f;
            cv.cover[i] = smoothstep(0.18f, 0.7f, raw + (crumble - 0.47f) * 0.45f);
            if (palette)
                cv.cover[i] *= 1.0f - (1.0f - palette->coverInside) * smoothstep(0.3f, 0.9f, press) * (1.0f - std::min(rim * 2.0f, 1.0f));
        }
}

std::shared_ptr<std::vector<uint8_t>> toBytes(const Canvas& cv, int which)
{
    auto out = std::make_shared<std::vector<uint8_t>>(size_t(kAtlas) * kAtlas * 4);
    auto srgb = [](float l) { return uint8_t(std::lround(std::pow(std::clamp(l, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f)); };
    auto unorm = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    for (int y = 0; y < kAtlas; ++y)
        for (int x = 0; x < kAtlas; ++x) {
            const size_t i = size_t(y) * kAtlas + size_t(x);
            uint8_t* p = &(*out)[i * 4];
            if (which == 0) {
                p[0] = srgb(cv.r[i]);
                p[1] = srgb(cv.g[i]);
                p[2] = srgb(cv.b[i]);
            } else if (which == 1) {
                auto h = [&](int xx, int yy) {
                    xx = std::clamp(xx, (x / kCell) * kCell, (x / kCell) * kCell + kCell - 1);
                    yy = std::clamp(yy, (y / kCell) * kCell, (y / kCell) * kCell + kCell - 1);
                    return cv.height[size_t(yy) * kAtlas + size_t(xx)];
                };
                glm::vec3 n(-(h(x + 1, y) - h(x - 1, y)) * 3.0f, (h(x, y + 1) - h(x, y - 1)) * 3.0f, 1.0f);
                n = glm::normalize(n);
                p[0] = unorm(n.x * 0.5f + 0.5f);
                p[1] = unorm(n.y * 0.5f + 0.5f);
                p[2] = unorm(n.z * 0.5f + 0.5f);
            } else {
                p[0] = unorm(cv.cover[i]);
                p[1] = unorm(cv.rough[i]);
                p[2] = 0;
            }
            p[3] = 255;
        }
    return out;
}

} // namespace

redline::TextureLayerDesc trackAtlas(const TrackPalette& palette)
{
    Canvas cv;
    // Only the prints themselves (not the road cards: plow, salt, slush).
    for (TrackKind k : {TrackKind::Tread, TrackKind::BootLeft, TrackKind::BootRight, TrackKind::Hoof, TrackKind::Paw, TrackKind::CatPaw,
                        TrackKind::Bird, TrackKind::Body, TrackKind::Scuff})
        paintCell(cv, k, &palette);
    redline::TextureLayerDesc d;
    d.name = palette.name;
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = toBytes(cv, 0);
    d.normalPixels = toBytes(cv, 1);
    d.armPixels = toBytes(cv, 2);
    d.tileMetres = 1.0f;
    d.normalStrength = palette.normalStrength;
    return d;
}

redline::TextureLayerDesc snowTrackAtlas()
{
    Canvas cv;
    for (int k = 0; k < int(TrackKind::Count); ++k)
        paintCell(cv, TrackKind(k));
    redline::TextureLayerDesc d;
    d.name = "snow_tracks";
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = toBytes(cv, 0);
    d.normalPixels = toBytes(cv, 1);
    d.armPixels = toBytes(cv, 2);
    d.tileMetres = 1.0f; // cards use the atlas's own UVs
    d.normalStrength = 1.6f; // deep prints: let the relief catch the light
    return d;
}

size_t buildTrackQuads(const SnowTracks& tracks, const glm::vec3& viewPos, float range, int layer,
                       std::vector<redline::Vertex>& verts, size_t maxQuads, redline::Bounds& bounds)
{
    verts.resize(maxQuads * 4);
    size_t q = 0;
    const float r2 = range * range;
    const float inset = 2.0f / kAtlas;
    // Newest first: if there are more than fit, the old ones drop out.
    const auto& marks = tracks.marks();
    for (size_t k = marks.size(); k-- > 0 && q < maxQuads;) {
        const TrackMark& m = marks[k];
        const glm::vec3 rel = m.position - viewPos;
        if (rel.x * rel.x + rel.z * rel.z > r2)
            continue;
        const int cell = int(m.kind);
        // How filled in it is goes to the shader in the whole part of u (it
        // wraps the atlas, so the picture is the same): 0 sharp .. 15 nearly gone.
        const float fillStep = std::floor(std::clamp(m.fill, 0.0f, 0.999f) * 16.0f);
        const float u0 = float(cell % kCells) / kCells + inset + fillStep, u1 = float(cell % kCells + 1) / kCells - inset + fillStep;
        const float v0 = float(cell / kCells) / kCells + inset, v1 = float(cell / kCells + 1) / kCells - inset;
        const glm::vec3 n = glm::normalize(m.normal);
        glm::vec3 along(std::sin(m.yaw), 0.0f, std::cos(m.yaw));
        along = glm::normalize(along - n * glm::dot(along, n));
        const glm::vec3 across = glm::normalize(glm::cross(n, along)); // to the left of `along`, seen from above
        // Layered: a plowed lane lowest, salt on it, prints and tyre marks on top.
        const float lift = m.kind == TrackKind::Plowed ? 0.010f : m.kind == TrackKind::Salt ? 0.014f : 0.018f;
        const glm::vec3 c = rel + n * lift;
        const glm::vec3 a = -across * (m.size.x * 0.5f), b = along * (m.size.y * 0.5f);
        // Corners: back left, back right, front right, front left (x across to the right, v = 0 at the front).
        const glm::vec3 corners[4] = {c - a - b, c + a - b, c + a + b, c - a + b};
        const glm::vec2 uvs[4] = {{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}};
        for (int i = 0; i < 4; ++i) {
            redline::Vertex& v = verts[q * 4 + size_t(i)];
            v.position = corners[i];
            v.normal = n;
            v.color = m.tint;
            v.material = float(redline::Material::Decal);
            v.uv = uvs[i];
            v.layer = float(layer);
            bounds.include(corners[i]);
        }
        ++q;
    }
    for (size_t i = q * 4; i < verts.size(); ++i) {
        verts[i] = redline::Vertex{};
        verts[i].position = glm::vec3(0.0f);
        verts[i].material = float(redline::Material::Decal);
        verts[i].layer = float(layer);
    }
    return q;
}

} // namespace sandbox::weather
