#include "interiors/PieceUse.h"

#include "Random.h"
#include "furniture/FurnitureCatalog.h"
#include "furniture/FurnitureStock.h"
#include "furniture/FurnitureStream.h"
#include "interiors/InteriorSystem.h"

#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <algorithm>
#include <cmath>

namespace sandbox::interiors {

namespace {

// A part someone dressing or tidying would open: a door or a drawer, not a lamp, a tap or a cushion.
bool everydayPart(const furniture::MovingPart& m)
{
    if (m.lumens > 0.0f || m.seat >= 0 || m.tips >= 0 || m.with >= 0 || m.parent >= 0 || m.swivels() || !m.action(false))
        return false;
    return m.node.find("door") != std::string::npos || m.node.find("drawer") != std::string::npos ||
           m.node.find("lid") != std::string::npos;
}

// The hours people are at their wardrobes and drawers: getting dressed, home from work, getting ready for bed.
float habit(double hour)
{
    const double h = std::fmod(hour, 24.0);
    if (h >= 6.5 && h < 9.0)
        return 1.0f;
    if (h >= 17.5 && h < 19.0)
        return 0.6f;
    if (h >= 21.5 && h < 23.5)
        return 0.8f;
    return 0.15f;
}

} // namespace

void PieceUse::update(InteriorSystem& sys, const std::vector<furniture::Piece>& pieces, const PieceUseInput& in,
                      const std::vector<PieceUser>& people)
{
    m_prompt.clear();
    m_used = false;
    m_moving = 0;
    const auto& furniture = sys.furniture();
    const auto& bases = sys.furnitureBasis();
    glm::vec3 look{in.viewDir.x, 0.0f, in.viewDir.z};
    look = glm::length(look) > 1e-3f ? glm::normalize(look) : glm::vec3(0.0f, 0.0f, -1.0f);
    // The pieces he's at and looking towards, nearest first: the first whose door or drawer he's looking at.
    struct Near { float away; int i; furniture::Placed at; };
    std::vector<Near> around;
    for (size_t i = 0; i < furniture.size(); ++i) {
        // Near the player (he may be about to look at it, or left it open), or someone at home is at it.
        auto within = [&](const glm::vec3& p, float r) {
            const glm::vec3 d = furniture[i].position - p;
            return d.x * d.x + d.z * d.z < r * r && std::abs(d.y) < 4.0f;
        };
        bool wanted = within(in.feet, 14.0f);
        for (size_t u = 0; u < people.size() && !wanted; ++u)
            wanted = within(people[u].feet, 3.0f);
        if (!wanted && !m_states.count(sys.furnitureKey(i)))
            continue;
        furniture::Placed at;
        if (!furniture::placeStock(pieces, furniture[i].model, furniture[i].position, bases[i], at))
            continue;
        const furniture::Piece& piece = pieces[size_t(at.piece)];
        if (piece.moving.empty())
            continue;
        const uint64_t key = sys.furnitureKey(i);
        auto found = m_states.find(key);
        State* st = found != m_states.end() ? &found->second : nullptr;
        const glm::mat3 back = glm::transpose(bases[i]);
        // The people: someone up and stood at it opens a door or a drawer for a while, then shuts it.
        for (const PieceUser& u : people) {
            const glm::vec3 local = back * (u.feet - at.position);
            glm::vec3 lo, hi;
            piece.extent(lo, hi);
            const glm::vec3 closest = glm::clamp(local, lo, hi);
            if (glm::length(glm::vec2(local.x - closest.x, local.z - closest.z)) > 0.9f || std::abs(local.y) > 0.6f)
                continue;
            // Facing it.
            const glm::vec3 facing{std::sin(u.yaw), 0.0f, std::cos(u.yaw)};
            const glm::vec3 to = at.position + bases[i] * ((lo + hi) * 0.5f) - u.feet;
            if (glm::length(glm::vec2(to.x, to.z)) > 0.1f && glm::dot(glm::normalize(glm::vec3(to.x, 0.0f, to.z)), facing) < 0.2f)
                continue;
            // Every few minutes of game time a roll, weighted by the hour.
            const double slot = std::floor(in.hour * 20.0); // three game minutes
            const uint64_t h = hashOf(0x0DE55E5ull, key, u.id, uint64_t(slot));
            if (float(h % 1000u) / 1000.0f > 0.25f * habit(in.hour))
                continue;
            std::vector<int> parts;
            for (size_t k = 0; k < piece.moving.size(); ++k)
                if (everydayPart(piece.moving[k]))
                    parts.push_back(int(k));
            if (parts.empty())
                break;
            if (!st) {
                st = &m_states[key];
                st->open = *sys.pieceOpen(i, piece.rest);
                st->goal.assign(st->open.size(), false);
                for (size_t k = 0; k < st->open.size(); ++k)
                    st->goal[k] = st->open[k] > 0.5f;
            }
            if (st->personUntil > in.hour || in.hour < st->restUntil)
                break; // at it already, or only just shut it
            const int k = parts[size_t((h >> 12) % parts.size())];
            piece.work(size_t(k), true, st->goal);
            st->personUntil = in.hour + (40.0 + double((h >> 20) % 60u)) / 3600.0; // 40 s to 100 s of game time
            st->person = u.id;
            ++m_byPeople;
            break;
        }
        if (st && st->personUntil >= 0.0 && in.hour > st->personUntil) {
            // Done: shut what they opened (what the player opened stays).
            for (size_t k = 0; k < st->goal.size(); ++k)
                if (everydayPart(piece.moving[k]) && st->goal[k])
                    piece.work(k, false, st->goal);
            st->personUntil = -1.0;
            st->restUntil = in.hour + 0.15; // not again for nine game minutes
        }
        if (st) {
            // Starting quick and easing to its stop, as in an owned home.
            bool still = true;
            for (size_t k = 0; k < st->open.size() && k < piece.moving.size(); ++k) {
                const furniture::MovingPart& part = piece.moving[k];
                if (part.seat >= 0 || part.tips >= 0 || part.swivels())
                    continue;
                if (piece.waits(k, st->goal, st->open))
                    continue;
                const float target = st->goal[k] ? 1.0f : 0.0f;
                st->open[k] += (target - st->open[k]) * (1.0f - std::exp((part.lumens > 0.0f ? -25.0f : -5.0f) * in.dt));
                if (std::abs(st->open[k] - target) < 0.002f)
                    st->open[k] = target;
                still = still && st->open[k] == target;
            }
            m_moving += !still || std::any_of(st->goal.begin(), st->goal.end(), [](bool b) { return b; });
            sys.setPieceOpen(i, st->open);
        }
        // The player: the piece he's at and looking towards.
        if (!in.canUse || at.position.y < in.feet.y - 1.2f || at.position.y > in.feet.y + 1.2f)
            continue;
        glm::vec3 lo, hi;
        piece.extent(lo, hi);
        const glm::vec3 local = back * (in.feet - at.position);
        const glm::vec3 closest = glm::clamp(local, lo, hi);
        const float away = glm::length(glm::vec2(local.x - closest.x, local.z - closest.z));
        const glm::vec3 to = at.position + bases[i] * ((lo + hi) * 0.5f) - in.feet;
        const glm::vec3 flat{to.x, 0.0f, to.z};
        if (away < 1.3f && (glm::length(flat) < 0.1f || glm::dot(glm::normalize(flat), look) > 0.3f))
            around.push_back({away, int(i), at});
    }
    std::sort(around.begin(), around.end(), [](const Near& a, const Near& b) { return a.away < b.away; });
    const glm::vec3 eye = glm::distance(in.viewPos, in.feet) < 8.0f ? in.viewPos : in.feet + glm::vec3(0.0f, 1.6f, 0.0f);
    int best = -1, part = -1;
    furniture::Placed bestAt;
    for (const Near& n : around) {
        if (n.away > around.front().away + 0.6f)
            break; // (not one a step further off behind the one he's at)
        const furniture::Piece& piece = pieces[size_t(n.at.piece)];
        const glm::mat3 back = glm::transpose(bases[size_t(n.i)]);
        part = piece.partAt(back * (eye - n.at.position), back * in.viewDir, *sys.pieceOpen(size_t(n.i), piece.rest), piece.seats.empty());
        if (part >= 0) {
            best = n.i;
            bestAt = n.at;
            break;
        }
    }
    if (best < 0)
        return;
    const furniture::Piece& piece = pieces[size_t(bestAt.piece)];
    const uint64_t key = sys.furnitureKey(size_t(best));
    const std::vector<float>& open = *sys.pieceOpen(size_t(best), piece.rest);
    State& st = m_states[key];
    if (st.open.size() != piece.moving.size()) {
        st.open = open;
        st.goal.assign(st.open.size(), false);
        for (size_t k = 0; k < st.open.size(); ++k)
            st.goal[k] = st.open[k] > 0.5f;
    }
    const char* words = piece.moving[size_t(part)].action(st.goal[size_t(part)]);
    if (!words)
        return;
    m_prompt = std::string("E: ") + words;
    if (in.interact) {
        piece.work(size_t(part), !st.goal[size_t(part)], st.goal);
        st.personUntil = -1.0; // his now
        m_used = true;
    }
}

} // namespace sandbox::interiors
