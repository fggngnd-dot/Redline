#include "activities/Sites.h"

#include "activities/BarCornhole.h"
#include "activities/BarDarts.h"
#include "activities/BarDice.h"
#include "activities/BarShuffle.h"
#include "activities/ParkChess.h"
#include "activities/Pool.h"
#include "places/PlaceSystem.h"

#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
bool near(const glm::vec3& a, const glm::vec3& b, float r) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)) < r; }
} // namespace

std::vector<Site> sites(const PlaceSystem& places, const BarPool* pool, const BarDarts* darts, const BarShuffle* shuffle,
                        const BarDice* dice, const BarCornhole* bags, const ParkChess* chess)
{
    std::vector<Site> out;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    for (const PlaceState& p : places.places())
        for (const Spot& s : p.design.spots) {
            const glm::vec3 f(std::sin(s.yaw), 0.0f, std::cos(s.yaw)), r = glm::cross(f, up);
            Site site;
            site.position = s.position;
            site.yaw = s.yaw;
            switch (s.kind) {
            case SpotKind::PoolTable:
                site.kind = Site::Kind::Pool;
                // Shooters work all round a 7 ft table; the one waiting leans by the cue rack side.
                site.players = {s.position + r * 1.05f, s.position - r * 1.05f};
                site.watchers = {s.position + f * 2.0f + r * 0.6f, s.position - f * 2.0f - r * 0.6f};
                site.teoPlaying = pool && pool->playing() && near(pool->toWorld({0.0f, 0.0f}), s.position, 1.0f);
                break;
            case SpotKind::Dartboard:
                site.kind = Site::Kind::Darts;
                site.players = {s.position, s.position - f * 0.7f + r * 0.6f};
                site.watchers = {s.position - f * 1.4f - r * 0.8f, s.position - f * 1.6f + r * 0.9f};
                site.teoPlaying = darts && darts->playing() && near(darts->oche(), s.position, 0.5f);
                break;
            case SpotKind::Shuffleboard:
                site.kind = Site::Kind::Shuffleboard;
                // Both ends: the shooters stand beside the end they shoot from, the other two at the scoring end.
                site.players = {s.position - f * 3.8f - r * 0.6f, s.position + f * 3.8f - r * 0.6f};
                site.watchers = {s.position - r * 1.1f, s.position - r * 1.1f + f * 1.5f};
                site.teoPlaying = shuffle && shuffle->playing() && near(shuffle->centre(), s.position, 0.5f);
                break;
            case SpotKind::BarDice:
                site.kind = Site::Kind::BarDice;
                site.players = {s.position};
                site.watchers = {s.position + r * 0.75f, s.position - r * 0.75f};
                site.teoPlaying = dice && dice->playing() && near(dice->counterAt() + dice->counterOut() * 0.65f, s.position, 0.5f);
                break;
            case SpotKind::Cornhole:
                site.kind = Site::Kind::Cornhole;
                // The pitcher's boxes either side of each board; onlookers off to the side, mid-lane.
                site.players = {s.position - f * 4.4f + r * 0.6f, s.position - f * 4.4f - r * 0.6f, s.position + f * 4.4f + r * 0.6f,
                                s.position + f * 4.4f - r * 0.6f};
                site.watchers = {s.position + r * 1.6f, s.position + r * 1.6f + f * 2.0f};
                site.teoPlaying = bags && bags->playing() && near(bags->centre(), s.position, 0.5f);
                break;
            case SpotKind::ChessTable:
                site.kind = Site::Kind::Chess;
                // The challenger's stool (the hustler's is taken by the regular); kibitzers stand at the board's sides.
                site.players = {s.position - f * 0.55f};
                site.watchers = {s.position + r * 0.9f, s.position - r * 0.9f - f * 0.3f, s.position + r * 0.8f + f * 0.4f};
                site.teoPlaying = chess && chess->atTable() && near(chess->boardCentre(), s.position, 0.5f);
                break;
            default: continue;
            }
            out.push_back(std::move(site));
        }
    return out;
}

} // namespace sandbox::activities
