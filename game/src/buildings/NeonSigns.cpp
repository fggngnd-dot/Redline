// Turns the neon plan's spots into real signs for the engine (redline/Neon.h):
// single-stroke letters bent from tube, a smaller second line, the extras
// benders love (borders, arrows, cocktail glasses, stars), marquee bulbs that
// chase round the crown and soffit, and the odd dying tube.
#include "buildings/NeonPlan.h"

#include "Random.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::buildings {

namespace neon = redline::neon;

namespace {

using Lines = std::vector<std::vector<glm::vec3>>;

// Sign space -> world: x reads left to right for someone facing the face, y up, z towards them.
glm::mat4 faceFrame(const glm::vec3& centre, const glm::vec3& normal)
{
    const glm::vec3 up{0.0f, 1.0f, 0.0f};
    const glm::vec3 x = glm::normalize(glm::cross(up, normal));
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x, 0.0f);
    m[1] = glm::vec4(up, 0.0f);
    m[2] = glm::vec4(normal, 0.0f);
    m[3] = glm::vec4(centre, 1.0f);
    return m;
}

glm::mat4 moveTo(float x, float y)
{
    return glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f));
}

// One line of words, centred on (0, y) and fitted to `maxWidth` (the cap height shrinks to fit).
Lines line(const std::string& text, neon::Lettering style, float cap, float maxWidth, float y, float* widthOut)
{
    float width = 0.0f;
    Lines l = neon::strokeText(text, style, cap, &width);
    float scale = 1.0f;
    if (width > maxWidth && width > 0.0f)
        scale = maxWidth / width;
    for (auto& pl : l)
        for (glm::vec3& p : pl)
            p = glm::vec3((p.x - width * 0.5f) * scale, (p.y - cap * 0.5f) * scale + y, 0.0f);
    if (widthOut)
        *widthOut = width * scale;
    return l;
}

// Letters stacked top to bottom (vertical blades), each centred.
Lines stacked(const std::string& text, neon::Lettering style, float cap, float height)
{
    Lines out;
    const int n = int(text.size());
    if (n == 0)
        return out;
    const float pitch = std::min(cap * 1.35f, height / float(n));
    const float c = std::min(cap, pitch / 1.35f);
    for (int i = 0; i < n; ++i) {
        if (text[size_t(i)] == ' ')
            continue;
        const float y = height * 0.5f - pitch * (float(i) + 0.5f);
        Lines l = line(std::string(1, text[size_t(i)]), style, c, c * 1.2f, y, nullptr);
        out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}

// A row of bulbs from a to b, one every `pitch` metres.
std::vector<glm::vec3> bulbLine(glm::vec3 a, glm::vec3 b, float pitch)
{
    std::vector<glm::vec3> p;
    const int n = std::max(2, int(glm::length(b - a) / pitch) + 1);
    for (int i = 0; i < n; ++i)
        p.push_back(glm::mix(a, b, float(i) / float(n - 1)));
    return p;
}

neon::BulbRow chaser(std::vector<glm::vec3> points, int phases)
{
    neon::BulbRow r;
    r.points = std::move(points);
    r.chase = phases;
    r.chaseOn = 1;
    r.step = 0.16f;
    return r;
}

// One face of a sign: the main words, the second line and the extras, in sign space.
void dress(neon::Sign& sign, const NeonSpot& s, float faceW, float faceH, Random& rng)
{
    float w = 0.0f;
    // (A marquee's bill goes on its letter boards; the crown carries the name alone.)
    const bool twoLines = !s.sub.empty() && s.mount != NeonMount::Window && s.mount != NeonMount::Marquee;
    const float mainY = twoLines ? faceH * 0.18f : 0.0f;
    if (s.vertical) {
        neon::addTubes(sign, stacked(s.text, s.lettering, s.capHeight, faceH - 0.3f), s.gas, 0);
        w = faceW;
    } else {
        neon::addTubes(sign, line(s.text, s.lettering, s.capHeight, faceW * 0.9f, mainY, &w), s.gas, 0);
    }
    if (twoLines && !s.vertical) {
        float sw = 0.0f;
        const uint32_t group = s.blinks ? 1u : 0u; // VACANCY, OPEN: the line that blinks
        neon::addTubes(sign, line(s.sub, neon::Lettering::Block, s.capHeight * 0.45f, faceW * 0.85f, mainY - s.capHeight * 0.95f, &sw),
                       s.accent, group);
    }
    if (s.border)
        neon::addTubes(sign, neon::border({std::min(faceW, w + 0.4f * s.capHeight + 0.2f), faceH}, 0.08f), s.accent, 0);
    if (s.arrow) {
        Lines a = neon::arrow(s.capHeight * 1.6f);
        neon::addTubes(sign, a, s.accent, 2, moveTo(0.0f, -faceH * 0.5f + s.capHeight * 0.5f));
    }
    if (s.martini)
        neon::addTubes(sign, neon::martiniGlass(s.capHeight * 1.4f), s.accent, 0,
                       moveTo(-(w * 0.5f + s.capHeight * 0.9f), mainY));
    if (s.star)
        neon::addTubes(sign, neon::star(s.capHeight * 0.9f), s.accent, 3, moveTo(w * 0.5f + s.capHeight * 0.8f, mainY));
    if (s.blinks && !twoLines)
        for (neon::Tube& t : sign.tubes)
            t.group = 1;

    // Its condition: a dying sign is one bad letter, not the whole thing.
    for (neon::Tube& t : sign.tubes)
        t.seed = uint32_t(rng.next());
    if (s.state != neon::State::On && !sign.tubes.empty()) {
        if (s.state == neon::State::Buzz) {
            for (neon::Tube& t : sign.tubes)
                t.state = neon::State::Buzz;
        } else {
            const size_t bad = size_t(rng.range(0, int(sign.tubes.size()) - 1));
            sign.tubes[bad].state = s.state;
            if (s.state == neon::State::Dead && sign.tubes.size() > 3 && rng.chance(0.5f))
                sign.tubes[(bad + 1) % sign.tubes.size()].state = neon::State::Failing;
        }
    }
    sign.onHour = s.onHour;
    sign.offHour = s.offHour;
    if (s.blinks)
        sign.blink.push_back({1, 1.4f, 0.62f, 0.0f});
    if (s.arrow)
        sign.blink.push_back({2, 0.9f, 0.5f, 0.0f}); // the motel arrow flashing at the road
}

} // namespace

std::vector<neon::Sign> neonSigns(const NeonSpot& s, float baseY)
{
    std::vector<neon::Sign> out;
    Random rng(hashOf(uint64_t(s.lot + 7), uint64_t(s.mount), uint64_t(s.text.size())));
    const glm::vec3 lift{0.0f, baseY, 0.0f};
    switch (s.mount) {
    case NeonMount::Marquee: {
        neon::Sign sign;
        sign.transform = faceFrame(neonFaceCentre(s) + lift, s.out);
        const float w = s.maxWidth + 0.6f, h = NeonBuild::crownH;
        dress(sign, s, w, h, rng);
        // Bulbs: round the crown's edge, and three rows under the canopy that chase towards the doors.
        const float bx = w * 0.5f - 0.05f, by = h * 0.5f - 0.06f;
        std::vector<glm::vec3> ring;
        for (const glm::vec3& p : bulbLine({-bx, by, 0.0f}, {bx, by, 0.0f}, 0.22f)) ring.push_back(p);
        for (const glm::vec3& p : bulbLine({bx, -by, 0.0f}, {-bx, -by, 0.0f}, 0.22f)) ring.push_back(p);
        sign.bulbs.push_back(chaser(ring, 3));
        const float under = NeonBuild::marqueeY0 - (NeonBuild::marqueeY1 + h * 0.5f) - 0.04f;
        const float sw = s.maxWidth * 0.5f + 0.4f;
        for (int r = 0; r < 3; ++r) {
            const float z = -0.35f - float(r) * (NeonBuild::marqueeDepth - 0.7f) * 0.5f;
            sign.bulbs.push_back(chaser(bulbLine({-sw, under, z}, {sw, under, z}, 0.3f), 4));
        }
        out.push_back(std::move(sign));
        break;
    }
    case NeonMount::Blade: {
        // Both faces, each read by people coming up or down the street.
        const float reach = s.vertical ? 1.3f : s.maxWidth;
        const float h = s.vertical ? s.maxWidth : std::max(0.9f, s.capHeight * (s.sub.empty() ? 2.0f : 3.0f));
        for (int side = -1; side <= 1; side += 2) {
            neon::Sign sign;
            sign.transform = faceFrame(neonFaceCentre(s, side) + lift, s.along * float(side));
            dress(sign, s, reach - 0.15f, h - 0.1f, rng);
            if (s.chaser) {
                const float bx = reach * 0.5f - 0.08f, by = h * 0.5f - 0.08f;
                std::vector<glm::vec3> ring;
                for (const glm::vec3& p : bulbLine({-bx, by, 0.0f}, {bx, by, 0.0f}, 0.25f)) ring.push_back(p);
                for (const glm::vec3& p : bulbLine({bx, by, 0.0f}, {bx, -by, 0.0f}, 0.25f)) ring.push_back(p);
                for (const glm::vec3& p : bulbLine({bx, -by, 0.0f}, {-bx, -by, 0.0f}, 0.25f)) ring.push_back(p);
                for (const glm::vec3& p : bulbLine({-bx, -by, 0.0f}, {-bx, by, 0.0f}, 0.25f)) ring.push_back(p);
                sign.bulbs.push_back(chaser(ring, 3));
            }
            out.push_back(std::move(sign));
        }
        break;
    }
    case NeonMount::Rooftop: {
        neon::Sign sign;
        sign.transform = faceFrame(neonFaceCentre(s) + lift, s.out);
        dress(sign, s, s.maxWidth, s.capHeight * 1.2f, rng);
        for (neon::Tube& t : sign.tubes)
            t.radius = 0.008f; // big letters, fatter tube (seen from blocks away)
        out.push_back(std::move(sign));
        break;
    }
    default: { // across the fascia, or hung inside the window
        neon::Sign sign;
        sign.transform = faceFrame(neonFaceCentre(s) + lift, s.out);
        sign.backing = s.backing;
        sign.backingColor = s.backing == neon::Backing::Raceway ? glm::vec3(0.03f) : s.cabinet;
        dress(sign, s, s.maxWidth, s.mount == NeonMount::Window ? s.capHeight * 2.0f : s.capHeight * (s.sub.empty() ? 1.8f : 2.8f),
              rng);
        if (s.mount == NeonMount::Window)
            for (neon::Tube& t : sign.tubes)
                t.radius = 0.005f;
        out.push_back(std::move(sign));
        break;
    }
    }
    return out;
}

} // namespace sandbox::buildings
