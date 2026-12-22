// Barbers (looks LB2): the haircut at run time. Teo's groom is cut region by
// region (looks/GroomCut.h): a fade takes the sides off and leaves the top,
// clippers show the scalp shaded by the stubble left, a shaved head is bare
// skin, and the hair grows back to exactly the groom as built.

#include "HumanBody.h"
#include "HumanDetail.h"
#include "body/Style.h"
#include "looks/GroomCut.h"

#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <redline/physics/Humanoid.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

int g_failed = 0;

void check(bool ok, const char* what, double value)
{
    std::printf("[%s] %s (%.4g)\n", ok ? " ok " : "FAIL", what, value);
    if (!ok)
        ++g_failed;
}

using namespace sandbox;

GroomRegions metresOf(const std::array<float, body::kHairRegions>& cm)
{
    GroomRegions r{};
    for (int i = 0; i < kGroomRegions; ++i)
        r[size_t(i)] = cm[size_t(i)] * 0.01f;
    return r;
}

// How much hair shows in a region: the mean length (model units) of cards mostly in it.
float shown(const redline::SkinnedMeshData& sk, const GroomCut& gc, int region)
{
    double sum = 0.0;
    int n = 0;
    for (const GroomCut::Card& c : gc.cards) {
        if (c.beard >= 0 || c.region[size_t(region)] < 0.5f)
            continue;
        const glm::vec3 root = sk.bindPose.vertices[c.first].position;
        float far = 0.0f;
        for (uint32_t i = 0; i < c.count; ++i)
            far = std::max(far, glm::length(sk.bindPose.vertices[c.first + i].position - root));
        sum += far / gc.unit;
        ++n;
    }
    return n ? float(sum / n) : -1.0f;
}

// The same for the beard: the mean reach of its cards in a beard region (metres).
float beardShown(const redline::SkinnedMeshData& sk, const GroomCut& gc, int region)
{
    double sum = 0.0;
    int n = 0;
    for (const GroomCut::Card& c : gc.cards) {
        if (c.beard != region)
            continue;
        const glm::vec3 root = sk.bindPose.vertices[c.first].position;
        float far = 0.0f;
        for (uint32_t i = 0; i < c.count; ++i)
            far = std::max(far, glm::length(sk.bindPose.vertices[c.first + i].position - root));
        sum += far / gc.unit;
        ++n;
    }
    return n ? float(sum / n) : -1.0f;
}

float scalpDark(const redline::SkinnedMeshData& sk, const GroomCut& gc, int region)
{
    double sum = 0.0;
    int n = 0;
    for (const GroomCut::Scalp& s : gc.scalp)
        if (s.region[size_t(region)] > 0.5f && s.field > 0.5f) {
            const glm::vec3 c = sk.bindPose.vertices[s.vertex].color;
            sum += 1.0 - (c.r + c.g + c.b) / std::max(1e-3f, s.bare.r + s.bare.g + s.bare.b);
            ++n;
        }
    return n ? float(sum / n) : -1.0f;
}

} // namespace

int main()
{
    redline::TextureLibrary lib;
    registerHumanTextures(lib);
    if (!characterPack("teo")) {
        std::printf("assets/characters/teo missing: nothing to check\n");
        return 1;
    }
    redline::physics::HumanoidRig rig;
    std::string error;
    CharacterLook look;
    look.pack = "teo";
    redline::SkinnedMeshData sk;
    GroomCut gc;
    check(loadHumanBody(rig, look, sk, &error, nullptr, nullptr, nullptr, nullptr, &gc) && gc.valid(),
          "Teo's groom loads with its cards and scalp for the barber", double(gc.cards.size()));
    std::array<int, kGroomRegions> perRegion{};
    for (const GroomCut::Card& c : gc.cards)
        for (int r = 0; r < kGroomRegions; ++r)
            perRegion[size_t(r)] += c.region[size_t(r)] > 0.5f ? 1 : 0;
    std::printf("  cards by region: top %d front %d crown %d side-top %d side-low %d nape %d; %zu scalp vertices\n", perRegion[0],
                perRegion[1], perRegion[2], perRegion[3], perRegion[4], perRegion[5], gc.scalp.size());
    {
        std::array<int, kGroomRegions> sr{};
        int inside = 0;
        for (const GroomCut::Scalp& s : gc.scalp) {
            inside += s.field > 0.7f;
            sr[size_t(std::max_element(s.region.begin(), s.region.end()) - s.region.begin())]++;
        }
        std::printf("  scalp by region: %d %d %d %d %d %d; %d well inside the hairline\n", sr[0], sr[1], sr[2], sr[3], sr[4], sr[5], inside);
    }
    bool everyRegion = true;
    for (int r = 0; r < kGroomRegions; ++r)
        everyRegion = everyRegion && perRegion[size_t(r)] > 20;
    check(everyRegion, "every region of his scalp has its own cards", double(*std::min_element(perRegion.begin(), perRegion.end())));

    const std::vector<redline::Vertex> asBuilt = sk.bindPose.vertices;
    const auto& table = body::hairStyleTable();
    const GroomRegions built = metresOf(table[size_t(body::defaultHairStyle())].cm);
    auto cut = [&](const char* name) {
        const int s = body::findHairStyle(name);
        std::array<float, body::kHairRegions> hair;
        hair.fill(40.0f);
        body::cutTo(hair, table[size_t(s)]);
        GroomCutState st;
        const auto t0 = std::chrono::steady_clock::now();
        cutGroom(sk, gc, built, metresOf(hair), st);
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    };

    const float topBuilt = shown(sk, gc, 0), sideBuilt = shown(sk, gc, 4), frontBuilt = shown(sk, gc, 1);
    std::printf("  as built: top %.3f m, front %.3f m, lower sides %.3f m\n", topBuilt, frontBuilt, sideBuilt);
    check(topBuilt > 0.03f && topBuilt > sideBuilt * 2.0f, "as built: longer on top than down the sides (his crop with a taper)",
          topBuilt);

    const double ms = cut("High fade");
    const float topFade = shown(sk, gc, 0), sideFade = shown(sk, gc, 4), sideTopFade = shown(sk, gc, 3);
    std::printf("  high fade: top %.3f m, upper sides %.3f m, lower sides %.3f m (cut in %.2f ms)\n", topFade, sideTopFade, sideFade, ms);
    check(sideFade < 0.002f, "a high fade takes the cards off the lower sides", sideFade);
    check(topFade > 0.7f * topBuilt, "...and leaves the top long", topFade / topBuilt);
    check(scalpDark(sk, gc, 4) < scalpDark(sk, gc, 0), "...where the clippered sides show more scalp than under the top",
          scalpDark(sk, gc, 4));
    check(ms < 20.0, "a cut is instant: no rebuild (ms)", ms);

    cut("Buzz cut");
    const float buzzDark = scalpDark(sk, gc, 0);
    std::printf("  buzz cut: top %.4f m, scalp shade on top %.2f\n", shown(sk, gc, 0), buzzDark);
    check(shown(sk, gc, 0) < 0.002f && buzzDark > 0.15f, "a buzz cut: no cards, the scalp shaded by stubble", buzzDark);

    cut("Shaved head");
    const float bare = scalpDark(sk, gc, 0);
    check(bare < 0.02f && bare < buzzDark, "a shaved head is bare skin", bare);

    cut("Crew cut");
    const float topCrew = shown(sk, gc, 0);
    std::printf("  crew cut: top %.3f m\n", topCrew);
    check(topCrew > 0.006f && topCrew < 0.6f * topBuilt, "a crew cut: short on top, not gone", topCrew);

    cut("Textured crop");
    size_t moved = 0;
    for (size_t i = 0; i < asBuilt.size(); ++i)
        moved += glm::length(asBuilt[i].position - sk.bindPose.vertices[i].position) > 1e-5f ||
                 glm::length(asBuilt[i].color - sk.bindPose.vertices[i].color) > 0.02f;
    check(moved == 0, "grown back to his own cut, the groom is exactly as built", double(moved));

    {
        // Bleached blond, with 1.5 cm of his own colour grown in at the roots.
        GroomColour colour;
        colour.natural = look.hair;
        colour.dye = {0.62f, 0.5f, 0.3f};
        colour.grown = 0.015f;
        GroomCutState st;
        std::array<float, body::kHairRegions> hair = table[size_t(body::defaultHairStyle())].cm;
        cutGroom(sk, gc, built, metresOf(hair), st, colour);
        double rootLum = 0.0, tipLum = 0.0;
        int nr = 0, nt = 0;
        for (const GroomCut::Card& c : gc.cards) {
            if (c.region[0] < 0.5f || c.length < 0.04f)
                continue;
            for (uint32_t i = 0; i < c.count; ++i) {
                const float a = gc.fullArc[size_t(c.full + i)];
                const glm::vec3 col = sk.bindPose.vertices[c.first + i].color;
                const float lum = 0.3f * col.r + 0.55f * col.g + 0.15f * col.b;
                if (a < 0.008f)
                    rootLum += lum, ++nr;
                else if (a > 0.03f)
                    tipLum += lum, ++nt;
            }
        }
        rootLum /= std::max(nr, 1);
        tipLum /= std::max(nt, 1);
        std::printf("  bleached: roots %.3f, ends %.3f (brightness)\n", rootLum, tipLum);
        check(tipLum > 2.5 * rootLum, "dyed blond ends with his own dark roots", tipLum / std::max(rootLum, 1e-4));
        cutGroom(sk, gc, built, metresOf(hair), st, GroomColour{look.hair, look.hair, 0.0f});
        size_t changed = 0;
        for (size_t i = 0; i < asBuilt.size(); ++i)
            changed += glm::length(asBuilt[i].color - sk.bindPose.vertices[i].color) > 0.02f;
        check(changed == 0, "back to his own colour, the groom is as built", double(changed));
    }

    // Longer than built: a barber can't add hair, and the groom can't draw it longer than it was made.
    cut("Long and loose");
    moved = 0;
    for (size_t i = 0; i < asBuilt.size(); ++i)
        moved += glm::length(asBuilt[i].position - sk.bindPose.vertices[i].position) > 1e-5f;
    check(moved == 0, "hair longer than the groom was built with draws as the groom (until its family's groom is in)", double(moved));

    // Every hair family has its own base groom (tools/characters/build_groom.py --family), and
    // every style on the menu is drawn with one the pack has.
    const CharacterPack* pack = characterPack("teo");
    {
        int missing = 0;
        for (size_t i = 0; i < body::hairStyleTable().size(); ++i) {
            const std::string f = body::groomFamilyFor(int(i));
            if (!f.empty() && !pack->groomFamily(f)) {
                std::printf("  no groom for %s (%s)\n", body::hairStyleTable()[i].name, f.c_str());
                ++missing;
            }
        }
        check(missing == 0, "every style on the barber's menu has its family's groom in Teo's pack", double(missing));
    }
    for (const PackGroom& fam : pack->grooms) {
        if (fam.family == "beard")
            continue;
        CharacterLook fl = look;
        fl.hairGroom = fam.family;
        redline::SkinnedMeshData fs;
        GroomCut fg;
        const auto t0 = std::chrono::steady_clock::now();
        const bool ok = loadHumanBody(rig, fl, fs, &error, nullptr, nullptr, nullptr, nullptr, &fg);
        const double loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        float topBuiltF = 0.0f;
        for (const GroomCut::Card& c : fg.cards)
            if (c.region[0] > 0.5f)
                topBuiltF = std::max(topBuiltF, c.length);
        std::printf("  %-10s %5zu cards (%d across), top built %.0f cm (declared %.0f), body in %.0f ms\n", fam.family.c_str(),
                    fg.cards.size(), fg.cards.empty() ? 0 : fg.cards[0].across, topBuiltF * 100.0f, fg.declared[0] * 100.0f, loadMs);
        const std::string what = "the " + fam.family + " groom loads in place of his own, for the barber to cut";
        check(ok && fg.valid() && fg.family == fam.family && fg.declared[0] > 0.0f, what.c_str(), double(fg.cards.size()));
        // Each of the family's styles on the menu cuts it down without moving the roots.
        GroomCutState fst;
        int badRoots = 0;
        for (size_t i = 0; i < body::hairStyleTable().size(); ++i) {
            if (fam.family != body::groomFamilyFor(int(i)))
                continue;
            cutGroom(fs, fg, fg.declared, metresOf(body::hairStyleTable()[i].cm), fst);
            // (A card cut right off folds onto its root's middle, so check the middle of each root row.)
            for (const GroomCut::Card& c : fg.cards) {
                glm::vec3 now(0.0f), was(0.0f);
                for (int k = 0; k < c.across; ++k) {
                    now += fs.bindPose.vertices[c.first + uint32_t(k)].position;
                    was += fg.full[c.full + uint32_t(k)];
                }
                badRoots += glm::length(now - was) / float(c.across) > 1e-5f;
            }
        }
        const std::string roots = "...its styles cut it from the tips: the roots stay put (" + fam.family + ")";
        check(badRoots == 0, roots.c_str(), double(badRoots));
        if (fam.family == "locs") {
            const float full = shown(fs, fg, 0);
            std::array<float, body::kHairRegions> shorter{};
            shorter.fill(8.0f);
            cutGroom(fs, fg, fg.declared, metresOf(shorter), fst);
            check(fg.cards[0].across > 2 && shown(fs, fg, 0) < 0.6f * full, "locs cut short: the tubes shorten too", shown(fs, fg, 0) / full);
        }
    }

    // The beard: cards on the face, per beard region, trimmed by the barber.
    {
        CharacterLook bl = look;
        bl.beardGroom = "beard";
        redline::SkinnedMeshData bs;
        GroomCut bg;
        redline::physics::HumanoidRig brig;
        FaceRig face;
        check(loadHumanBody(brig, bl, bs, &error, nullptr, nullptr, nullptr, &face, &bg) && bg.beardFamily == "beard",
              "a beard groom loads with his face", double(bg.cards.size()));
        std::array<int, 4> per{};
        for (const GroomCut::Card& c : bg.cards)
            if (c.beard >= 0)
                ++per[size_t(c.beard)];
        std::printf("  beard cards: chops %d chin %d mustache %d neck %d\n", per[0], per[1], per[2], per[3]);
        check(*std::min_element(per.begin(), per.end()) > 20, "...cards in all four beard regions", double(*std::min_element(per.begin(), per.end())));
        // Moves with the face: some expression unit moves beard vertices (the jaw, the lips).
        std::vector<bool> isBeard(bs.bindPose.vertices.size(), false);
        for (const GroomCut::Card& c : bg.cards)
            if (c.beard >= 0)
                for (uint32_t k = 0; k < c.count; ++k)
                    isBeard[c.first + k] = true;
        int moving = 0;
        for (const FaceRig::Unit& u : face.units)
            for (const auto& od : u.offsets)
                moving += od.first < isBeard.size() && isBeard[od.first];
        check(moving > 0, "...and moves with his face's expressions", double(moving));
        {
            // Beard cards sit on the skin: their roots a hair off it, outside, not buried in the face.
            std::vector<glm::vec3> skinP, skinN;
            for (size_t i = 0; i < bs.bindPose.vertices.size(); ++i) {
                const auto& v = bs.bindPose.vertices[i];
                if (v.material == float(redline::Material::Skin) && !isBeard[i])
                    skinP.push_back(v.position), skinN.push_back(v.normal);
            }
            int buried = 0, n = 0;
            double sumOff = 0.0;
            for (size_t ci = 0; ci < bg.cards.size(); ci += 7) {
                const GroomCut::Card& c = bg.cards[ci];
                if (c.beard < 0)
                    continue;
                const glm::vec3 tip = bs.bindPose.vertices[c.first + c.count - 1].position;
                float best = 1e9f;
                size_t bi = 0;
                for (size_t k = 0; k < skinP.size(); ++k) {
                    const float d = glm::length(skinP[k] - tip);
                    if (d < best)
                        best = d, bi = k;
                }
                const float off = glm::dot(tip - skinP[bi], skinN[bi]) / bg.unit;
                sumOff += off;
                buried += off < 0.0f;
                ++n;
            }
            std::printf("  beard tips: %.1f mm off the skin on average, %d of %d inside it\n", 1000.0 * sumOff / std::max(n, 1), buried, n);
            {
                // Seen from the middle of the head: is each root outside the face's outermost skin that way?
                glm::vec3 hc(0.0f);
                int ne = 0;
                for (const auto& v : bs.bindPose.vertices)
                    if (v.material == float(redline::Material::Eye))
                        hc += v.position, ++ne;
                hc /= float(std::max(ne, 1));
                hc.z -= 0.6f; // back into the skull (decimetres)
                int inside = 0, m = 0;
                double depth = 0.0;
                for (size_t ci = 0; ci < bg.cards.size(); ci += 5) {
                    const GroomCut::Card& c = bg.cards[ci];
                    const glm::vec3 r = bs.bindPose.vertices[c.first].position;
                    const glm::vec3 u = glm::normalize(r - hc);
                    float outer = 0.0f;
                    for (const glm::vec3& sp : skinP)
                        if (glm::length(glm::normalize(sp - hc) - u) < 0.03f)
                            outer = std::max(outer, glm::length(sp - hc));
                    if (outer <= 0.0f)
                        continue;
                    ++m;
                    const float d = glm::length(r - hc) - outer;
                    depth += d;
                    inside += d < 0.0f;
                }
                std::printf("  beard roots vs the outer face: %d of %d inside, mean %.1f mm\n", inside, m, 100.0 * depth / std::max(m, 1));
            }
            check(buried * 10 < n, "...its tips stand off the skin, not buried in the face", double(buried) / std::max(n, 1));
        }
        auto trim = [&](const char* style) {
            const int b = body::findBeardStyle(style);
            BeardLengths len{};
            for (int r = 0; r < 4; ++r)
                len[size_t(r)] = body::beardStyleTable()[size_t(b)].mm[size_t(r)] * 0.001f;
            GroomCutState st;
            cutGroom(bs, bg, bg.built, bg.built, st, {}, len);
        };
        trim("Full beard");
        const float fullChin = beardShown(bs, bg, 1), fullChops = beardShown(bs, bg, 0);
        trim("Goatee");
        check(beardShown(bs, bg, 0) < 0.001f && beardShown(bs, bg, 1) > 0.3f * fullChin,
              "a goatee: the cheeks shaved, the chin kept", beardShown(bs, bg, 1) / std::max(fullChin, 1e-6f));
        trim("Clean shaven");
        float any = 0.0f;
        for (int r = 0; r < 4; ++r)
            any = std::max(any, beardShown(bs, bg, r));
        check(any < 0.001f, "clean shaven: no beard cards", any);
        std::printf("  full beard reach: chops %.1f cm, chin %.1f cm\n", fullChops * 100.0f, fullChin * 100.0f);
    }

    std::printf(g_failed ? "%d barber checks FAILED\n" : "All barber checks passed (%d failed)\n", g_failed);
    return g_failed ? 1 : 0;
}
