// Every handed-over car's doors, hood and trunk come away clean (vvslov 12-26: "doors on a lot of vehicles need to
// open a lot cleaner too, some take other chunks of the car with them, and some just tweak out").
//
// Past 9 m, and on a dented or crashed car, a door is cut out of the light body (DoorCuts.h, softbody/DamageView).
// For each model with a full pack this matches the light body to it, as the game does, and fails when:
//   - a door, the hood or the trunk the pack has gets no triangles of the light body (it would be drawn shut,
//     or cut as a generic box again);
//   - a panel's triangles reach past its own piece in the full pack (its box, with whatever rides on it, a door's
//     window and glass, grown 3 cm): a chunk of fender, sill, pillar or seat carried with it;
//   - the panel's hinge sits off the panel: its pivot further than 15 cm from every one of its corners, so the
//     door turns about a point in its middle and sweeps through the body.
#include "../game/src/CarModels.h"
#include "../game/src/OneOffCars.h"
#include "../game/src/vehicles/DoorCuts.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace sandbox;

int main(int argc, char** argv)
{
    addTimeCarToCatalogue();
    const std::vector<CarDesign>& cat = carCatalogue();
    const std::string only = argc > 1 ? argv[1] : "";
    int failures = 0, models = 0, panels = 0;
    static const char* const kPanel[6] = {"hood", "trunk", "front left door", "front right door", "rear left door", "rear right door"};
    for (size_t i = 0; i < cat.size(); ++i) {
        const CarDesign& d = cat[i];
        if (d.slug == "reserved" || d.hidden || (!only.empty() && d.slug != only))
            continue;
        CarModelData md = buildCarModel(d);
        if (md.parts.empty() || md.nearPack.empty() || md.body.indices.empty())
            continue; // (not a handed-over car, or its packs aren't here)
        const auto full = readOneOffPack(md.nearPack);
        if (full.empty())
            continue;
        ++models;
        makeDoorCut(doorCutSource(int(i), md), full);
        const auto cut = doorCut(int(i));
        const bool hasPanel = std::any_of(md.parts.begin(), md.parts.end(), [](const PiecePart& q) {
            return q.driver == PieceDriver::Door || q.driver == PieceDriver::Hood || q.driver == PieceDriver::Trunk;
        });
        if (!cut) {
            if (hasPanel) {
                std::printf("FAIL %s: no door cut made\n", d.slug.c_str());
                ++failures;
            }
            continue; // (a trailer or a quad: nothing that opens)
        }
        // Each panel's own pieces in the full pack: what it carries by design (its window, glass, hinges).
        auto panelOfPart = [&](int p) {
            for (int guard = 0; p >= 0 && size_t(p) < md.parts.size() && guard < 8; ++guard) {
                const PiecePart& q = md.parts[size_t(p)];
                if (q.driver == PieceDriver::Door && q.which >= 0 && q.which < 4)
                    return 2 + q.which;
                if (q.driver == PieceDriver::Hood)
                    return 0;
                if (q.driver == PieceDriver::Trunk)
                    return 1;
                p = q.parent;
            }
            return -1;
        };
        glm::vec3 lo[6], hi[6];
        std::vector<glm::vec3> corners[6];
        for (int k = 0; k < 6; ++k)
            lo[k] = glm::vec3(1e9f), hi[k] = glm::vec3(-1e9f);
        for (const auto& [name, m] : full) {
            const std::string part = name.rfind("glass_", 0) == 0 ? name.substr(6) : name;
            int panel = -1;
            for (size_t p = 0; p < md.parts.size(); ++p)
                if (md.parts[p].name == part)
                    panel = panelOfPart(int(p));
            if (panel < 0)
                continue;
            for (size_t v = 0; v < m.vertices.size(); ++v) {
                const glm::vec3 q = m.vertices[v].position + m.origin;
                lo[panel] = glm::min(lo[panel], q);
                hi[panel] = glm::max(hi[panel], q);
                if (v % 7 == 0)
                    corners[panel].push_back(q);
            }
        }
        std::vector<glm::vec3> P;
        for (uint32_t ix : md.body.indices)
            P.push_back(md.body.vertices[ix].position + md.body.origin);
        const std::vector<int8_t>& label = cut->panel[0];
        for (int k = 0; k < 6; ++k) {
            const int part = cut->part[size_t(k)];
            if (part < 0)
                continue;
            ++panels;
            size_t tris = 0, outside = 0;
            float worst = 0.0f;
            for (size_t t = 0; t < label.size(); ++t) {
                if (label[t] != k)
                    continue;
                ++tris;
                for (int c = 0; c < 3; ++c) {
                    const glm::vec3 q = P[t * 3 + size_t(c)];
                    const glm::vec3 over = glm::max(lo[k] - q, q - hi[k]);
                    const float o = std::max({over.x, over.y, over.z});
                    if (o > 0.03f) {
                        ++outside;
                        worst = std::max(worst, o);
                        break;
                    }
                }
            }
            const PiecePart& h = md.parts[size_t(part)];
            float pivotGap = 1e9f;
            for (const glm::vec3& q : corners[k]) {
                const glm::vec3 off = q - h.pivot;
                const glm::vec3 ax = glm::normalize(h.axis);
                pivotGap = std::min(pivotGap, glm::length(off - ax * glm::dot(off, ax)));
            }
            const bool side = k >= 2;
            std::string why;
            // A heavy truck's work pieces are cut out of its light body already, and drawn on their own
            // (CarModelData::lightPieces): a hood or tailgate among them has nothing left in the body.
            const bool ownPiece = std::any_of(md.lightPieces.begin(), md.lightPieces.end(), [&](const CarModelData::LightPiece& lp) {
                int p = lp.part;
                for (int guard = 0; p >= 0 && size_t(p) < md.parts.size() && guard < 8; ++guard, p = md.parts[size_t(p)].parent)
                    if (p == part)
                        return true;
                return false;
            });
            if (tris < 20 && ownPiece)
                continue;
            if (tris < 20)
                why = "gets " + std::to_string(tris) + " triangles of the light body (drawn shut past 9 m)";
            else if (outside > 0)
                why = std::to_string(outside) + " of its " + std::to_string(tris) + " light triangles reach " +
                      std::to_string(int(worst * 1000.0f)) + " mm past its own piece (a chunk of the car carried with it)";
            else if (side && h.degrees > 0.0f && pivotGap > 0.15f)
                why = "its hinge is " + std::to_string(int(pivotGap * 100.0f)) + " cm off the door (it turns through the body)";
            if (!why.empty()) {
                std::printf("FAIL %s %s: %s\n", d.slug.c_str(), kPanel[k], why.c_str());
                ++failures;
            }
        }
    }
    std::printf("%d models, %d panels, %d failed\n", models, panels, failures);
    if (models == 0)
        std::printf("(no handed-over car packs found: nothing checked)\n");
    std::printf(failures ? "FAILED\n" : "PASSED\n");
    return failures ? 1 : 0;
}
