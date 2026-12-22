#include "Lost.h"

#include "../Geo.h"
#include "../Hud.h"
#include "../Look.h"
#include "../ship/Games.h"
#include "Furniture.h"

#include <redline/Renderer.h>

#include <algorithm>

namespace deck::tokyo {

// The sums are ours, a quarter or so of a new one's price: what a pawnbroker of
// the day is said to have lent on a new suit.
const std::vector<Lost::Kind>& Lost::kinds()
{
    static const std::vector<Kind> all{
        {"a trumpet in its case", "trumpet", 32, false, "A trumpet, and nobody running after it. Some band is a man short tonight.", "He works the valves and doesn't blow it."},
        {"a kimono in its paper", "kimono", 24, false, "Silk, folded in a paper wrapper, and only the corner wet.", "He opens one fold of the paper and closes it again."},
        {"a portable typewriter", "typewriter", 18, false, "A portable typewriter. Roman letters: a foreigner's, or a student's.", "He types one line, reads it, and tears it off."},
        {"a suitcase", "suitcase", 11, false, "Shirts and a timetable. He'll have caught his train without it.", "He keeps the suitcase and gives you back the timetable."},
        {"a transistor radio", "radio", 9, false, "A transistor radio in a leather case, still talking about the typhoon.", "He turns it on, listens to the forecast, and turns it off."},
        {"a pair of good shoes", "shoes", 4, false, "Somebody took these off to run.", "He looks at the soles, then at yours."},
        {"an umbrella", "umbrella", 1, false, "It has been inside out once already.", "\"Tonight, everybody brings me umbrellas.\""},
        {"a camera", "camera", 14, true, "A good camera. There's a name and an address inside the case.", "The owner is at the desk already, dripping. He bows until you leave."},
        {"a wristwatch", "watch", 8, true, "The strap has gone. On the back: \"To Haruo, from his father\".", "The constable reads the back of it and picks up his telephone. The reward comes out of the drawer."},
        {"a briefcase", "briefcase", 20, true, "A company's papers, and a card in the lid with a name on it.", "They have had three calls about it. The company has sent a boy with an envelope."},
    };
    return all;
}

Lost::Lost(const City& city, uint64_t seed) : m_boxes(policeBoxes(city))
{
    Rng rng(seed * 977 + 5);
    auto clear = [&](glm::vec2 p) {
        for (glm::vec2 d : {glm::vec2(0), glm::vec2(0.5f, 0), glm::vec2(-0.5f, 0), glm::vec2(0, 0.5f), glm::vec2(0, -0.5f)}) {
            if (!city.pavement(p + d))
                return false;
            if (const City::Cell* c = city.cellFor(p + d)) {
                for (const City::Block& b : c->blocks)
                    if (glm::distance(b.at, p) < glm::length(b.half) + 0.35f)
                        return false;
                for (const City::Set& s : c->sets)
                    if (s.at.y < 1.0f && glm::distance(glm::vec2(s.at.x, s.at.z), p) < 0.8f)
                        return false;
            }
        }
        return true;
    };
    // By the lamps, where you'd see it, in the streets you're likely to walk.
    std::vector<size_t> posts;
    for (size_t i = 0; i < city.posts.size(); ++i) {
        const District d = city.districtAt(city.posts[i].at);
        if (city.posts[i].kind == 0 && (d == District::Ginza || d == District::Shimbashi || d == District::Tsukiji) && glm::length(city.posts[i].at) < 1100.0f)
            posts.push_back(i);
    }
    for (size_t i = posts.size(); i > 1; --i)
        std::swap(posts[i - 1], posts[rng.below(uint32_t(i))]);
    std::vector<int> order;
    for (int k = 0; k < int(kinds().size()); ++k)
        order.push_back(k);
    order.insert(order.end(), {4, 6, 3, 5}); // radios, umbrellas, suitcases and shoes twice
    for (size_t i = order.size(); i > 1; --i)
        std::swap(order[i - 1], order[rng.below(uint32_t(i))]);
    for (size_t i : posts) {
        if (m_things.size() == order.size())
            break;
        const Post& post = city.posts[i];
        const glm::vec2 p = post.at - post.toRoad * 0.45f + post.along * (rng.unit() < 0.5f ? 0.9f : -0.9f);
        if (!clear(p) || std::any_of(m_things.begin(), m_things.end(), [&](const Thing& t) { return glm::distance(t.at, p) < 140.0f; }))
            continue;
        Thing t;
        t.kind = order[m_things.size()];
        t.at = p;
        t.yaw = rng.range(0.0f, 6.28f);
        t.from = m_things.size() < 6 ? 18.0f : 19.0f + float(m_things.size() - 6); // more as it blows harder
        m_things.push_back(t);
    }
}

void Lost::build()
{
    const Look& l = look();
    const Skin black = cloth(l.leather, {0.10f, 0.09f, 0.09f}), hide = cloth(l.leather, {0.44f, 0.25f, 0.13f}), tan = cloth(l.leather, {0.60f, 0.42f, 0.25f}), brass = finish::brass(),
               chrome = finish::chrome(), dark = cloth(-1, {0.04f, 0.04f, 0.045f}), cream = cloth(-1, {0.82f, 0.78f, 0.66f}), paper = cloth(l.wool, {0.88f, 0.84f, 0.74f}),
               plush = cloth(l.wool, {0.30f, 0.03f, 0.06f});
    // A case lying flat, with a seam, catches at the front and a handle.
    auto box = [&](Geo& g, glm::vec3 half, const Skin& s, float seam) {
        g.block({-half.x, 0.004f, -half.z}, {half.x, half.y * 2.0f, half.z}, 0.012f, s);
        g.block({-half.x - 0.002f, seam - 0.003f, -half.z - 0.002f}, {half.x + 0.002f, seam + 0.003f, half.z + 0.002f}, 0.001f, dark);
        for (float x : {-half.x * 0.6f, half.x * 0.6f}) {
            g.block({x - 0.018f, seam - 0.020f, half.z}, {x + 0.018f, seam + 0.018f, half.z + 0.006f}, 0.002f, brass);
            g.block({x - 0.008f, seam - 0.006f, half.z + 0.005f}, {x + 0.008f, seam + 0.006f, half.z + 0.010f}, 0.002f, chrome);
        }
        g.bar({{-0.065f, seam - 0.02f, half.z}, {-0.060f, seam - 0.02f, half.z + 0.035f}, {0.060f, seam - 0.02f, half.z + 0.035f}, {0.065f, seam - 0.02f, half.z}}, 0.008f, s, 8);
    };
    auto corners = [&](Geo& g, glm::vec3 h, const Skin& s) {
        for (float x : {-1.0f, 1.0f})
            for (float z : {-1.0f, 1.0f})
                for (float y : {0.022f, h.y * 2.0f - 0.018f})
                    g.ellipsoid({x * (h.x - 0.016f), y, z * (h.z - 0.016f)}, {0.022f, 0.021f, 0.022f}, s.color * 0.45f, s.material, 12, 8);
    };
    m_meshes.resize(kinds().size());
    auto keep = [&](size_t k, Geo& g) { m_meshes[k] = std::make_unique<redline::Mesh>(g.data()); };
    { // The trumpet, its case burst open
        Geo g;
        g.block({-0.27f, 0.004f, -0.11f}, {0.27f, 0.075f, 0.11f}, 0.012f, black);
        g.block({-0.255f, 0.060f, -0.095f}, {0.255f, 0.079f, 0.095f}, 0.004f, plush);
        g.block({-0.27f, 0.075f, -0.150f}, {0.27f, 0.285f, -0.108f}, 0.012f, black);
        g.block({-0.255f, 0.090f, -0.110f}, {0.255f, 0.270f, -0.104f}, 0.004f, plush);
        const float y = 0.098f;
        g.bar({{-0.235f, y, 0.030f}, {0.105f, y, 0.030f}}, 0.0058f, brass, 12);
        g.bar({{0.105f, y, 0.030f}, {0.140f, y, 0.020f}, {0.150f, y, -0.012f}, {0.140f, y, -0.042f}, {0.105f, y, -0.052f}, {-0.090f, y, -0.052f}, {-0.125f, y, -0.042f}, {-0.135f, y, -0.012f}, {-0.125f, y, 0.018f}}, 0.0058f, brass, 12);
        // the bell, opening toward +x
        std::vector<glm::vec2> flare{{0.0f, 0.007f}, {0.06f, 0.011f}, {0.10f, 0.018f}, {0.125f, 0.030f}, {0.138f, 0.046f}, {0.143f, 0.058f}};
        for (size_t i = 0; i + 1 < flare.size(); ++i)
            for (int k = 0; k < 24; ++k) {
                auto at = [&](size_t j, int m) { const float a = float(m) * 6.2831853f / 24.0f; return glm::vec3(0.105f + flare[j].x, y + 0.012f + flare[j].y * std::cos(a), -0.012f + flare[j].y * std::sin(a)); };
                g.face(at(i, k), at(i, k + 1), at(i + 1, k + 1), at(i + 1, k), brass);
                g.face(at(i, k + 1), at(i, k), at(i + 1, k), at(i + 1, k + 1), brass);
            }
        for (int v = 0; v < 3; ++v) {
            const float x = -0.045f + 0.028f * float(v);
            g.bar({{x, y, -0.060f}, {x, y, 0.045f}}, 0.0105f, brass, 14);
            g.bar({{x, y, 0.045f}, {x, y, 0.066f}}, 0.0032f, chrome, 8);
            g.ellipsoid({x, y, 0.067f}, {0.008f, 0.008f, 0.003f}, cream.color, redline::Material::Plain, 12, 6);
        }
        g.bar({{-0.262f, y, 0.030f}, {-0.232f, y, 0.030f}}, 0.0095f, chrome, 12);
        keep(0, g);
    }
    { // A kimono in its wrapper, tied, one corner open on the silk
        Geo g;
        g.block({-0.42f, 0.004f, -0.18f}, {0.42f, 0.040f, 0.18f}, 0.010f, paper);
        g.block({-0.421f, 0.012f, 0.05f}, {-0.27f, 0.044f, 0.186f}, 0.008f, cloth(l.wool, {0.55f, 0.06f, 0.16f}));
        for (float x : {-0.14f, 0.02f, 0.18f}) {
            g.bar({{x, 0.042f, -0.05f}, {x + 0.01f, 0.046f, 0.05f}}, 0.0025f, cream, 6);
            g.ellipsoid({x + 0.005f, 0.046f, 0.0f}, {0.012f, 0.005f, 0.008f}, cream.color, redline::Material::Plain, 10, 6);
        }
        g.block({-0.10f, 0.041f, -0.17f}, {0.36f, 0.043f, -0.165f}, 0.001f, cloth(-1, {0.60f, 0.55f, 0.45f}));
        keep(1, g);
    }
    { // The typewriter
        Geo g;
        const Skin body = cloth(-1, {0.27f, 0.42f, 0.40f});
        g.block({-0.15f, 0.010f, -0.14f}, {0.15f, 0.050f, 0.16f}, 0.012f, body);
        g.block({-0.15f, 0.045f, -0.14f}, {0.15f, 0.095f, 0.02f}, 0.014f, body);
        g.bar({{-0.17f, 0.108f, -0.09f}, {0.17f, 0.108f, -0.09f}}, 0.017f, dark, 16);
        for (float x : {-0.18f, 0.18f})
            g.bar({{x - 0.010f, 0.108f, -0.09f}, {x + 0.010f, 0.108f, -0.09f}}, 0.020f, dark, 16);
        g.bar({{-0.165f, 0.118f, -0.065f}, {-0.215f, 0.128f, -0.035f}}, 0.003f, chrome, 6);
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 10; ++k) {
                const glm::vec3 c{-0.117f + 0.0245f * float(k) + 0.006f * float(row), 0.058f + 0.008f * float(3 - row), 0.050f + 0.026f * float(row)};
                g.ellipsoid(c, {0.0095f, 0.004f, 0.0095f}, dark.color, redline::Material::Plain, 10, 6);
                g.ellipsoid(c + glm::vec3(0, 0.0015f, 0), {0.0065f, 0.0035f, 0.0065f}, cream.color, redline::Material::Plain, 8, 5);
            }
        g.block({-0.075f, 0.052f, 0.150f}, {0.085f, 0.058f, 0.160f}, 0.002f, dark);
        for (float x : {-0.045f, 0.045f})
            g.ellipsoid({x, 0.096f, -0.035f}, {0.022f, 0.006f, 0.022f}, chrome.color, redline::Material::Metal, 16, 6);
        keep(2, g);
    }
    { // The suitcase
        Geo g;
        const glm::vec3 h{0.31f, 0.085f, 0.21f};
        box(g, h, hide, 0.100f);
        corners(g, h, tan);
        for (float x : {-0.17f, 0.17f})
            g.block({x - 0.017f, 0.166f, -0.213f}, {x + 0.017f, 0.174f, 0.213f}, 0.003f, tan);
        g.block({0.02f, 0.169f, -0.08f}, {0.11f, 0.1715f, -0.02f}, 0.001f, cream); // a hotel's label
        keep(3, g);
    }
    { // The radio, on its back in a stitched case
        Geo g;
        g.block({-0.060f, 0.003f, -0.038f}, {0.060f, 0.034f, 0.038f}, 0.006f, tan);
        for (int i = 0; i < 7; ++i)
            for (int k = 0; k < 6; ++k)
                g.ellipsoid({-0.046f + 0.0085f * float(i), 0.034f, -0.022f + 0.0085f * float(k)}, {0.0022f, 0.0012f, 0.0022f}, dark.color, redline::Material::Plain, 6, 4);
        g.ellipsoid({0.034f, 0.035f, -0.012f}, {0.015f, 0.003f, 0.015f}, chrome.color, redline::Material::Metal, 18, 6);
        g.ellipsoid({0.034f, 0.037f, -0.012f}, {0.011f, 0.003f, 0.011f}, cream.color, redline::Material::Plain, 16, 6);
        g.bar({{0.055f, 0.020f, -0.036f}, {0.085f, 0.006f, -0.070f}, {0.040f, 0.005f, -0.110f}, {-0.030f, 0.005f, -0.095f}, {-0.055f, 0.018f, -0.036f}}, 0.0035f, tan, 6);
        g.bar({{-0.050f, 0.030f, -0.040f}, {-0.130f, 0.014f, -0.190f}}, 0.0018f, chrome, 6);
        keep(4, g);
    }
    { // The shoes, one on its side
        Geo g;
        auto shoe = [&](const glm::vec3& at, float turn, bool over) {
            const float c = std::cos(turn), s = std::sin(turn);
            auto p = [&](float x, float y, float z) { if (over) { const float t = x; x = y - 0.03f; y = 0.045f - t; } return at + glm::vec3(c * x + s * z, y, -s * x + c * z); };
            for (int i = 0; i <= 44; ++i) { // a last, drawn as overlapping rounds from heel to toe
                const float t = float(i) / 44.0f, z = -0.115f + 0.235f * t, w = 0.031f + 0.013f * std::sin(t * 2.6f), h = t < 0.45f ? 0.040f : 0.040f - 0.032f * (t - 0.45f);
                g.ellipsoid(p(0, h * 0.9f, z), {over ? h : w, over ? w : h, 0.030f}, black.color, redline::Material::Plain, 14, 10);
            }
            if (!over) // where the foot goes in
                g.ellipsoid(p(0, 0.066f, -0.060f), {0.020f, 0.012f, 0.040f}, {0.30f, 0.20f, 0.12f}, redline::Material::Plain, 16, 8);
            for (int k = 0; k < 4; ++k)
                g.bar({p(-0.014f, 0.077f - 0.004f * float(k), -0.005f + 0.017f * float(k)), p(0.014f, 0.077f - 0.004f * float(k), 0.001f + 0.017f * float(k))}, 0.0018f, dark, 5);
        };
        shoe({-0.07f, 0.0f, 0.0f}, 0.2f, false);
        shoe({0.09f, 0.0f, 0.05f}, -0.7f, true);
        keep(5, g);
    }
    { // A man's umbrella, furled and dropped
        Geo g;
        g.bar({{-0.44f, 0.030f, 0}, {0.42f, 0.012f, 0}}, 0.0045f, chrome, 8);
        for (int i = 0; i < 56; ++i) {
            const float t = float(i) / 55.0f, r = 0.028f * std::sqrt(1.0f - t * 0.93f) * (t < 0.08f ? 0.8f : 1.0f);
            g.ellipsoid({-0.24f + 0.60f * t, std::max(r, 0.013f), 0.004f * std::sin(t * 9.0f)}, {0.034f, r, r * 1.15f}, dark.color, redline::Material::Plain, 12, 8);
        }
        std::vector<glm::vec3> crook{{-0.40f, 0.030f, 0.0f}, {-0.48f, 0.030f, 0.0f}, {-0.515f, 0.027f, 0.018f}, {-0.525f, 0.022f, 0.045f}, {-0.510f, 0.018f, 0.070f}, {-0.480f, 0.016f, 0.082f}};
        g.bar(crook, 0.011f, cloth(l.darkWood, {0.55f, 0.36f, 0.22f}), 12);
        keep(6, g);
    }
    { // The camera, half out of its case
        Geo g;
        g.block({-0.070f, 0.003f, -0.024f}, {0.070f, 0.074f, 0.020f}, 0.010f, black);
        g.block({-0.070f, 0.066f, -0.022f}, {0.070f, 0.086f, 0.018f}, 0.006f, chrome);
        g.block({-0.018f, 0.084f, -0.016f}, {0.020f, 0.096f, 0.012f}, 0.004f, chrome);
        g.bar({{0, 0.043f, 0.018f}, {0, 0.043f, 0.050f}}, 0.026f, chrome, 24);
        g.bar({{0, 0.043f, 0.050f}, {0, 0.043f, 0.054f}}, 0.022f, dark, 24);
        g.ellipsoid({0, 0.043f, 0.053f}, {0.015f, 0.015f, 0.004f}, {0.10f, 0.08f, 0.22f}, redline::Material::Plain, 16, 8);
        for (float x : {-0.050f, 0.046f})
            g.ellipsoid({x, 0.088f, -0.002f}, {0.010f, 0.005f, 0.010f}, chrome.color, redline::Material::Metal, 14, 6);
        g.block({-0.078f, 0.002f, -0.030f}, {0.078f, 0.030f, 0.026f}, 0.010f, hide);
        g.bar({{-0.074f, 0.060f, -0.004f}, {-0.120f, 0.006f, 0.030f}, {-0.080f, 0.004f, 0.110f}, {0.030f, 0.004f, 0.125f}, {0.110f, 0.005f, 0.070f}, {0.074f, 0.060f, -0.004f}}, 0.0035f, hide, 6);
        keep(7, g);
    }
    { // The watch, face up, the strap torn
        Geo g;
        g.rod({0, 0.003f, 0}, 0.018f, 0.008f, chrome, 28);
        g.disc({0, 0.0114f, 0}, 0.0155f, cream, 28);
        for (int k = 0; k < 12; ++k) {
            const float a = 0.5235988f * float(k);
            g.bar({{0.0125f * std::sin(a), 0.0118f, 0.0125f * std::cos(a)}, {0.0145f * std::sin(a), 0.0118f, 0.0145f * std::cos(a)}}, 0.0005f, dark, 4);
        }
        g.bar({{0, 0.0122f, 0}, {0.006f, 0.0122f, -0.005f}}, 0.0006f, dark, 4);
        g.bar({{0, 0.0124f, 0}, {-0.004f, 0.0124f, -0.011f}}, 0.0005f, dark, 4);
        g.rod({0.0195f, 0.005f, 0}, 0.0022f, 0.004f, chrome, 8);
        g.block({-0.009f, 0.002f, 0.017f}, {0.009f, 0.005f, 0.085f}, 0.001f, hide);
        g.block({-0.009f, 0.002f, -0.036f}, {0.009f, 0.005f, -0.017f}, 0.001f, hide);
        keep(8, g);
    }
    { // The briefcase, on its side, papers out of the mouth
        Geo g;
        const glm::vec3 h{0.21f, 0.045f, 0.15f};
        box(g, h, black, 0.050f);
        g.block({-0.212f, 0.086f, 0.0f}, {0.212f, 0.094f, 0.153f}, 0.004f, hide);
        g.block({-0.13f, 0.040f, 0.12f}, {0.05f, 0.043f, 0.235f}, 0.0008f, cream);
        g.block({-0.05f, 0.044f, 0.10f}, {0.12f, 0.047f, 0.205f}, 0.0008f, paper);
        keep(9, g);
    }
}

const Lost::Thing* Lost::nearest(const glm::vec3& feet, float hour, float within) const
{
    const Thing* best = nullptr;
    for (const Thing& t : m_things)
        if (const float d = glm::distance(t.at, {feet.x, feet.z}); !t.gone && hour >= t.from && d < within) {
            within = d;
            best = &t;
        }
    return best;
}

bool Lost::use(const glm::vec3& feet, float hour, bool go, Night& night, std::string& hint)
{
    if (const Thing* t = nearest(feet, hour, 1.5f)) {
        const Kind& k = kinds()[size_t(t->kind)];
        const bool full = m_carried.size() >= kHands;
        hint = full ? "Your hands are full. Pawn something first" : std::string("Pick up ") + k.name;
        if (go && !full) {
            const_cast<Thing*>(t)->gone = true;
            m_carried.push_back(t->kind);
            night.say(k.found, 7.0f);
        }
        return true;
    }
    for (glm::vec2 b : m_boxes) {
        if (glm::distance(b, {feet.x, feet.z}) > 3.2f)
            continue;
        const auto it = std::find_if(m_carried.begin(), m_carried.end(), [](int k) { return kinds()[size_t(k)].named; });
        if (it == m_carried.end())
            return false;
        const Kind k = kinds()[size_t(*it)];
        hint = std::string("Hand in the ") + k.shortly;
        if (go) {
            m_carried.erase(it);
            night.cash += k.worth;
            night.say(std::string(k.said) + " " + dollars(k.worth) + ".", 7.0f);
        }
        return true;
    }
    return false;
}

bool Lost::pawn(bool go, Night& night, std::string& hint)
{
    for (size_t i = 0; i < m_carried.size(); ++i) {
        const int kind = m_carried[i];
        const Kind& k = kinds()[size_t(kind)];
        if (k.named && std::find(m_refused.begin(), m_refused.end(), kind) != m_refused.end())
            continue;
        hint = std::string("Pawn the ") + k.shortly + (k.named ? "" : ", " + dollars(k.worth));
        if (go && k.named) {
            m_refused.push_back(kind);
            night.say("\"There's a name in it. I'd have to show the police.\" He pushes it back. \"There's a police box on the corner.\"", 7.0f);
        } else if (go) {
            m_carried.erase(m_carried.begin() + std::ptrdiff_t(i));
            night.cash += k.worth;
            night.say(std::string(k.said) + " " + dollars(k.worth) + ", and he writes your name in the book.", 7.0f);
        }
        return true;
    }
    return false;
}

bool Lost::named() const
{
    return !m_boxes.empty() && std::any_of(m_carried.begin(), m_carried.end(), [](int k) { return kinds()[size_t(k)].named; });
}

glm::vec2 Lost::box(const glm::vec3& feet) const
{
    const glm::vec2 p{feet.x, feet.z};
    const auto it = std::min_element(m_boxes.begin(), m_boxes.end(), [&](glm::vec2 a, glm::vec2 b) { return glm::distance(a, p) < glm::distance(b, p); });
    return it == m_boxes.end() ? p : *it;
}

std::string Lost::line() const
{
    std::string s;
    for (int k : m_carried)
        s += (s.empty() ? "Carrying: " : ", ") + std::string(kinds()[size_t(k)].shortly);
    return s;
}

void Lost::draw(const glm::vec3& eye, float hour, std::vector<redline::MeshInstance>& out) const
{
    for (const Thing& t : m_things) {
        if (t.gone || hour < t.from || size_t(t.kind) >= m_meshes.size() || !m_meshes[size_t(t.kind)] || glm::distance(t.at, {eye.x, eye.z}) > 70.0f)
            continue;
        redline::MeshInstance i;
        i.mesh = m_meshes[size_t(t.kind)].get();
        i.position = {t.at.x, kPave, t.at.y};
        i.rotation = glm::mat3(std::cos(t.yaw), 0, -std::sin(t.yaw), 0, 1, 0, std::sin(t.yaw), 0, std::cos(t.yaw));
        out.push_back(i);
    }
}

} // namespace deck::tokyo
