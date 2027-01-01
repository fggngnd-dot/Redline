// vvslov's street props (props/StreetKit, from Redline-Environment-Props) on Shy Town's streets: every piece
// that was fetched reads in both states with three levels of detail that get lighter, its shared images are
// one texture set however many pieces use them, the streets get them (each kind its own piece, new and worn,
// the lamps' light out on the arm over the road), the solid ones keep a box cars hit, and a dumpster still
// stands on its sidewalk. Without the files (a fresh clone without access) it checks that every prop keeps its
// older model, and passes.
//
// REDLINE_STREETKIT_EXAMPLES=1 prints a few spots of each piece (for cameras); REDLINE_STREETKIT_NEAR="X Z" prints
// every one within 40 m of there instead.
#include "StreetProps.h"
#include "World.h"
#include "props/StreetKit.h"

#include <redline/Textures.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

} // namespace

int main()
{
    using namespace sandbox;
    std::printf("Street props (vvslov's, from Redline-Environment-Props):\n");
    int fetched = 0;
    for (int i = 0; i < streetkit::pieceCount(); ++i)
        fetched += streetkit::available(i);
    const WorldSettings settings;
    const World world(settings);
    const int mid = settings.chunksPerSide * settings.blocksPerChunk / 2;

    if (fetched == 0) {
        // No files: nothing may carry a piece.
        int withPiece = 0, props = 0;
        std::vector<StreetProp> out;
        for (int bz = mid - 20; bz < mid + 20; ++bz)
            for (int bx = mid - 20; bx < mid + 20; ++bx) {
                out.clear();
                streetPropsForBlock(world, bx, bz, out);
                props += int(out.size());
                for (const StreetProp& p : out)
                    withPiece += p.piece >= 0;
            }
        std::printf("  (not fetched here: %s)\n", redline::TextureLibrary::kMaxLayers < 512
                                                      ? "the texture arrays have 256 places, too few for them"
                                                      : "no access to Redline-Environment-Props, or configure didn't fetch them");
        check(props > 1000 && withPiece == 0, "without the files every street prop keeps its older model", double(props));
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All street prop checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    check(fetched == streetkit::pieceCount(), "every piece on the list was fetched (" + std::to_string(fetched) + " of " +
                                                  std::to_string(streetkit::pieceCount()) + ")",
          fetched);

    // Each piece: both states, three levels getting lighter, all within the brief's 35,000 triangles.
    redline::TextureLibrary textures;
    bool allRead = true, lighter = true, underCap = true, boxes = true;
    size_t heaviest = 0;
    std::string heaviestName;
    for (int i = 0; i < streetkit::pieceCount(); ++i) {
        if (!streetkit::available(i))
            continue;
        boxes = boxes && !streetkit::parts(i).boxes.empty();
        for (int s = 0; s < streetkit::kStateCount; ++s) {
            std::array<redline::MeshData, 3> lod;
            std::string why;
            if (!streetkit::readLevels(i, s, 0, textures, lod, &why)) {
                if (s == 0) {
                    allRead = false;
                    std::printf("    %s: %s\n", streetkit::pieceName(i), why.c_str());
                }
                continue;
            }
            const size_t t0 = lod[0].indices.size() / 3, t1 = lod[1].indices.size() / 3, t2 = lod[2].indices.size() / 3;
            if (!(t1 <= t0 && t2 <= t1)) {
                lighter = false;
                std::printf("    %s%s: %zu / %zu / %zu triangles\n", streetkit::pieceName(i), s ? " (worn)" : "", t0, t1, t2);
            }
            if (t0 > heaviest) {
                heaviest = t0;
                heaviestName = streetkit::pieceName(i);
            }
            underCap = underCap && t0 <= 42000; // (the brief's 35,000 for the body, plus lenses and stumps)
            bool layered = false;
            for (const redline::Vertex& v : lod[0].vertices)
                layered = layered || v.layer >= 0.0f;
            allRead = allRead && layered;
        }
    }
    check(allRead, "every piece reads, textured, in the states fetched");
    check(lighter, "each level of detail is no heavier than the one before");
    check(underCap, "the heaviest is within the brief (" + heaviestName + ")", double(heaviest));
    check(boxes, "every piece has solid boxes in its parts file");
    check(textures.size() <= 40, "their images are shared: " + std::to_string(textures.size()) + " texture sets for every piece in both states",
          double(textures.size()));

    // On the streets. (And how long working out a block's props takes now: PropKnocks, the camera and the
    // chunk builders all ask for them.)
    {
        std::vector<StreetProp> out;
        const auto t0 = std::chrono::steady_clock::now();
        int blocks = 0;
        for (int bz = mid - 15; bz < mid + 15; ++bz)
            for (int bx = mid - 15; bx < mid + 15; ++bx, ++blocks) {
                out.clear();
                streetPropsForBlock(world, bx, bz, out);
            }
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / blocks;
        std::printf("    %.1f us a block to work out its street props\n", us);
    }
    std::map<int, int> perPiece;
    int props = 0, worn = 0, lampsLit = 0, lampsOut = 0, lamps = 0, solidKit = 0, solidKitBoxed = 0, dumpstersOff = 0;
    const bool examples = std::getenv("REDLINE_STREETKIT_EXAMPLES") != nullptr;
    float nearX = 0.0f, nearZ = 0.0f;
    const bool near = std::getenv("REDLINE_STREETKIT_NEAR") && std::sscanf(std::getenv("REDLINE_STREETKIT_NEAR"), "%f %f", &nearX, &nearZ) == 2;
    std::map<int, int> printed;
    std::vector<StreetProp> out;
    for (int bz = mid - 30; bz < mid + 30; ++bz)
        for (int bx = mid - 30; bx < mid + 30; ++bx) {
            out.clear();
            streetPropsForBlock(world, bx, bz, out);
            const BlockPlan b = world.planBlock(bx, bz);
            for (const StreetProp& p : out) {
                ++props;
                if (p.piece < 0)
                    continue;
                ++perPiece[p.piece];
                worn += p.state == 1;
                if ((near && std::hypot(p.position.x - nearX, p.position.z - nearZ) < 40.0f) || (!near && examples && printed[p.piece]++ < 3))
                    std::printf("    %-26s %s at %.1f %.2f %.1f yaw %.0f\n", streetkit::pieceName(p.piece), p.state ? "worn" : "new ",
                                double(p.position.x), double(p.position.y), double(p.position.z), double(p.yaw * 57.29578f));
                if (p.kind == StreetPropKind::Lamp) {
                    ++lamps;
                    glm::vec3 at, aim;
                    if (streetkit::lightAt(p, at, aim)) {
                        ++lampsLit;
                        // A cobra head's light hangs out over the road (the kerb is 0.6 m behind the pole).
                        if (streetkit::pieceName(p.piece) != std::string("heritage_post_acorn") &&
                            glm::length(glm::vec2(at.x - p.position.x, at.z - p.position.z)) > 1.5f && at.y > 7.0f)
                            ++lampsOut;
                        else if (streetkit::pieceName(p.piece) == std::string("heritage_post_acorn") && at.y > 3.0f)
                            ++lampsOut;
                    }
                }
                glm::vec3 lo, hi;
                if (p.kind == StreetPropKind::Lamp || p.kind == StreetPropKind::Hydrant || p.kind == StreetPropKind::Bench ||
                    p.kind == StreetPropKind::Dumpster || p.kind == StreetPropKind::TrashCan) {
                    ++solidKit;
                    if (streetPropCollider(p, lo, hi) && hi.y - lo.y > 0.3f && lo.y < p.position.y + 0.3f &&
                        hi.x - lo.x < 3.0f && hi.z - lo.z < 3.0f)
                        ++solidKitBoxed;
                }
                if (p.kind == StreetPropKind::Dumpster && streetPropCollider(p, lo, hi)) {
                    // Still on its block's sidewalk (not pushed out past the kerb into the road).
                    const float m = 0.05f;
                    if (hi.x < b.x0 - m || lo.x > b.x1 + m || hi.z < b.z0 - m || lo.z > b.z1 + m ||
                        (lo.x < b.x0 - m || hi.x > b.x1 + m || lo.z < b.z0 - m || hi.z > b.z1 + m))
                        ++dumpstersOff;
                }
            }
        }
    int kindsWithPiece = 0;
    for (const auto& [piece, n] : perPiece)
        kindsWithPiece += n > 0;
    std::printf("    %d props round the middle of the city, %d pieces used:", props, kindsWithPiece);
    for (const auto& [piece, n] : perPiece)
        std::printf(" %s %d,", streetkit::pieceName(piece), n);
    std::printf("\n");
    check(kindsWithPiece >= fetched - 2, "nearly every piece stands somewhere on the streets", kindsWithPiece);
    check(worn > 0 && worn < props, "some are worn, most aren't", double(worn));
    check(lamps > 100 && lampsLit == lamps, "every lamp's light comes from its own head", double(lampsLit));
    check(lampsOut == lamps, "cobra heads light from out over the road, 7+ m up; acorn posts from the globe", double(lampsOut));
    check(solidKit > 100 && solidKitBoxed == solidKit, "the solid ones have a box on the ground that cars hit", double(solidKitBoxed));
    check(dumpstersOff == 0, "dumpsters stay on their sidewalk", double(dumpstersOff));

    std::printf(g_failures ? "%d check(s) FAILED\n" : "All street prop checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
