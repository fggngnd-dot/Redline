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
#include "PowerLines.h"
#include "TrafficLights.h"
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
    check(textures.size() <= 48, "their images are shared: " + std::to_string(textures.size()) + " texture sets for every piece in both states",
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
    int fetchedProps = 0; // (signals and poles stand elsewhere: checked below)
    for (int i = 0; i < streetkit::pieceCount(); ++i)
        fetchedProps += streetkit::available(i) && streetkit::pieceKind(i) != StreetPropKind::Count;
    check(kindsWithPiece >= fetchedProps - 2, "nearly every piece stands somewhere on the streets", kindsWithPiece);
    check(worn > 0 && worn < props, "some are worn, most aren't", double(worn));
    check(lamps > 100 && lampsLit == lamps, "every lamp's light comes from its own head", double(lampsLit));
    check(lampsOut == lamps, "cobra heads light from out over the road, 7+ m up; acorn posts from the globe", double(lampsOut));
    check(solidKit > 100 && solidKitBoxed == solidKit, "the solid ones have a box on the ground that cars hit", double(solidKitBoxed));
    check(dumpstersOff == 0, "dumpsters stay on their sidewalk", double(dumpstersOff));

    // Traffic signals: every pole of a lit junction gets a mast arm, the same at all four corners, its glow
    // from a head out over the lanes.
    {
        std::vector<TrafficLightPlacement> poles;
        const glm::vec2 c = world.origin() + glm::vec2(float(mid) * world.pitch());
        trafficLightsNear(world, {c.x, 0.0f, c.y}, 1500.0f, 0.0f, poles);
        int arms = 0, heritage = 0, sameAtJunction = 0, glowOut = 0;
        std::map<std::pair<int, int>, int> junction;
        for (const TrafficLightPlacement& t : poles) {
            const streetkit::PieceLook arm = streetkit::signalAt(world, t.lx, t.lz, t.corner);
            if (arm.piece < 0)
                continue;
            ++arms;
            if (near && std::hypot(t.position.x - nearX, t.position.z - nearZ) < 80.0f)
                std::printf("      signal %s at %.1f %.1f, yaw %.2f\n", streetkit::pieceName(arm.piece), t.position.x, t.position.z, t.yaw);
            heritage += std::string(streetkit::pieceName(arm.piece)) == "signal_mast_arm_heritage";
            auto [it, fresh] = junction.try_emplace({t.lx, t.lz}, arm.piece);
            sameAtJunction += it->second == arm.piece;
            for (int k = streetkit::LensRed; k <= streetkit::LensGreen; ++k) {
                const glm::vec3 g = streetkit::signalGlowPoint(arm.piece, streetkit::SignalLens(k));
                glowOut += g.x < -3.0f && g.y > 5.0f; // the arm reaches -X from the pole, heads ~6 m up
            }
        }
        std::printf("    %zu signal poles, %d with vvslov's mast arm (%d heritage) at %zu junctions\n", poles.size(), arms, heritage,
                    junction.size());
        check(!poles.empty() && arms == int(poles.size()), "every signal pole gets a mast arm", double(arms));
        check(sameAtJunction == arms, "a junction's four arms are the same kind", double(sameAtJunction));
        check(glowOut == arms * 3, "each colour glows from a head out over the road", double(glowOut));
        // Their lenses are drawn by themselves (lit or dark), not in the body.
        bool darkBody = true;
        for (const char* name : {"signal_mast_arm_9m", "signal_mast_arm_heritage"})
            for (int i = 0; i < streetkit::pieceCount(); ++i)
                if (std::string(streetkit::pieceName(i)) == name && streetkit::available(i)) {
                    redline::TextureLibrary lib;
                    std::array<redline::MeshData, 3> lod;
                    if (streetkit::readLevels(i, 0, 0, lib, lod))
                        for (const redline::Vertex& v : lod[0].vertices)
                            darkBody = darkBody && v.material != float(redline::Material::Emissive);
                }
        check(darkBody, "a signal's body has no lit lens of its own");
    }

    // Power poles: vvslov's wooden pole wherever PowerLines puts one, its wires hung from the model's own points.
    if (streetkit::polesReady()) {
        int sites = 0, withPole = 0, transformers = 0, worn = 0, hangOk = 0;
        std::vector<PoleSite> poles;
        for (int bz = mid - 40; bz < mid + 40; bz += near ? 1 : 2)
            for (int bx = mid - 40; bx < mid + 40; bx += near ? 1 : 2) {
                poles.clear();
                polesForBlock(world, bx, bz, poles);
                for (const PoleSite& site : poles) {
                    ++sites;
                    const streetkit::PieceLook look = streetkit::poleAt(site.id, site.transformer);
                    withPole += look.piece >= 0;
                    transformers += std::string(streetkit::pieceName(look.piece)) == "power_pole_transformer";
                    worn += look.state == 1;
                    if (near && std::hypot(site.base.x - nearX, site.base.z - nearZ) < 60.0f)
                        std::printf("      pole %s at %.1f %.1f, along %s\n", streetkit::pieceName(look.piece), site.base.x, site.base.z,
                                    site.along.x > 0.5f ? "x" : "z");
                    // The crossarm's wires are ~1.1 m either side of the pole, up near its top; the pin on top.
                    glm::vec3 hang[4];
                    poleAttachPoints(site.base, site.along, hang);
                    const float across = glm::length(glm::vec2(hang[0].x - hang[1].x, hang[0].z - hang[1].z));
                    hangOk += across > 2.0f && across < 2.6f && hang[2].y - site.base.y > 12.0f &&
                              std::abs(hang[2].y - site.top.y) < 0.2f && hang[3].y < hang[0].y;
                }
            }
        std::printf("    %d pole sites: %d transformer poles, %d worn\n", sites, transformers, worn);
        check(sites > 20 && withPole == sites, "every power pole is vvslov's", double(withPole));
        check(transformers > 0 && transformers < sites / 2, "some carry a transformer", double(transformers));
        check(hangOk == sites, "the wires hang from the model's crossarm, pin and neutral", double(hangOk));
        check(std::abs(poleHeight() - streetkit::kKitPoleHeight) < 1e-3f, "poles are the model's height for crews and storms");
    }

    std::printf(g_failures ? "%d check(s) FAILED\n" : "All street prop checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
