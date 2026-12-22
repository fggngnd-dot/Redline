#include "Company.h"

#include "../Core.h"

namespace deck {
using hall::Thing;

namespace {
// Where the strollers go, and which places lead to which: the aisles.
struct Place { glm::vec2 at; std::initializer_list<int> next; };
const std::vector<Place>& places()
{
    static const std::vector<Place> p = {
        {{-8.9f, 8.0f}, {1, 6}}, {{-8.9f, 0.0f}, {0, 2}},   {{-8.9f, -8.0f}, {1, 3, 9}}, {{-5.5f, -14.6f}, {2, 4}}, {{5.5f, -14.6f}, {3, 5}},
        {{8.9f, -8.0f}, {4, 7, 9}}, {{-5.8f, 9.6f}, {0, 8}}, {{8.9f, 0.0f}, {5, 11}},      {{0.0f, 9.6f}, {6, 10, 12}}, {{0.0f, -8.0f}, {2, 5}},
        {{5.8f, 9.6f}, {8, 11}},   {{8.9f, 9.0f}, {7, 10}},  {{0.0f, 17.6f}, {8}},
    };
    return p;
}
} // namespace

Company::Company(uint64_t seed) : m_rng(seed)
{
    uint32_t n = 1;
    int slots = 0, tables = 0, bars = 0;
    // Somebody at a table or machine, given in its own frame.
    auto post = [&](const hall::Spot& s, glm::vec2 p, float yaw, Dress d, Stance how, float seat = 0.76f) {
        Person w;
        w.at = s.at + yawed(s.yaw) * glm::vec3(p.x, 0, p.y);
        w.yaw = s.yaw + yaw;
        w.dress = d;
        w.stance = how;
        w.seat = seat;
        w.seed = 7919u * n++;
        m_posts.push_back(w);
    };
    for (const hall::Spot& s : hall::spots())
        switch (s.thing) {
        case Thing::Roulette:
            post(s, {0.25f, -0.92f}, 0.0f, Dress::CroupierLady, Stance::Deal);
            post(s, {1.62f, 0.10f}, -kPi * 0.5f, Dress::SuitNavy, Stance::Move);
            post(s, {1.10f, 1.02f}, kPi - 0.3f, Dress::LadyWine, Stance::Move);
            post(s, {-0.95f, 0.98f}, kPi + 0.2f, Dress::DinnerJacket, Stance::Talk);
            break;
        case Thing::Craps:
            post(s, {0.0f, -1.08f}, 0.0f, Dress::Croupier, Stance::Deal);
            post(s, {0.75f, -1.08f}, 0.0f, Dress::Croupier, Stance::Move);
            post(s, {1.15f, 1.08f}, kPi, Dress::SuitBrown, Stance::Move);
            post(s, {1.75f, 0.98f}, kPi + 0.6f, Dress::SuitOld, Stance::Talk);
            post(s, {-1.35f, 1.10f}, kPi - 0.2f, Dress::LadyTeal, Stance::Move);
            break;
        case Thing::Blackjack:
            post(s, {0.0f, -0.88f}, 0.0f, tables ? Dress::CroupierLady : Dress::Croupier, Stance::Deal);
            if (tables++) {
                post(s, {-0.80f, 0.72f}, kPi - 0.6f, Dress::SuitGrey, Stance::Sit);
                post(s, {0.80f, 0.72f}, kPi + 0.6f, Dress::LadyIvory, Stance::Sit);
            } else
                post(s, {-0.80f, 0.72f}, kPi - 0.6f, Dress::SuitOld, Stance::Sit);
            break;
        case Thing::Slot:
            if (const int k = slots++; k % 6 == 2)
                post(s, {0.0f, 0.62f}, kPi, k % 4 ? Dress::LadyTeal : Dress::SuitBrown, Stance::Move);
            break;
        case Thing::Bar: { // stools stand 1.2 m apart from -1.8
            if (!bars++) {
                post(s, {0.9f, -0.75f}, 0.2f, Dress::Barman, Stance::Serve);
                post(s, {-0.6f, 0.85f}, kPi, Dress::SuitNavy, Stance::Sit);
                post(s, {0.6f, 0.85f}, kPi + 0.4f, Dress::LadyWine, Stance::Sit);
            } else
                post(s, {1.8f, 0.85f}, kPi, Dress::SuitGrey, Stance::Sit);
            break;
        }
        case Thing::Cashier: post(s, {0.0f, -0.55f}, 0.0f, Dress::Croupier, Stance::Serve); break;
        case Thing::CrewDoor: post(s, {-1.0f, 0.45f}, 0.0f, Dress::Guard, Stance::Move); break;
        default: break;
        }
    const Dress out[] = {Dress::SuitGrey, Dress::LadyIvory, Dress::DinnerJacket, Dress::SuitNavy, Dress::LadyTeal, Dress::Guard};
    for (size_t i = 0; i < std::size(out); ++i) {
        Stroller s;
        s.who.dress = out[i];
        s.who.seed = uint32_t(104729u * (i + 1));
        s.from = i * 2 % places().size();
        s.to = size_t(*places()[s.from].next.begin());
        s.who.at = {places()[s.from].at.x, 0, places()[s.from].at.y};
        s.rest = float(i) * 2.0f;
        m_strollers.push_back(s);
    }
}

void Company::step(float dt, const glm::vec3& player)
{
    for (Stroller& s : m_strollers) {
        Person& w = s.who;
        const glm::vec2 a = places()[s.from].at, b = places()[s.to].at, way = glm::normalize(b - a);
        const glm::vec2 lane = a + glm::vec2(-way.y, way.x) * 0.35f; // keep left, as at home
        glm::vec2 toYou = glm::vec2(player.x, player.z) - glm::vec2(w.at.x, w.at.z);
        const bool blocked = glm::length(toYou) < 0.9f && glm::dot(toYou, way) > 0.0f;
        if (s.rest > 0.0f || blocked) { // look about; wait for you to move
            s.rest -= dt;
            w.speed = std::max(0.0f, w.speed - dt * 3.0f);
            continue;
        }
        const float pace = std::min(1.15f, w.speed + dt * 1.6f);
        s.along += pace * dt;
        w.walk(pace * dt, pace);
        const float want = std::atan2(way.x, way.y);
        w.yaw += std::clamp(std::remainder(want - w.yaw, kTau), -dt * 3.0f, dt * 3.0f);
        const glm::vec2 on = lane + way * s.along;
        const glm::vec2 now = glm::mix(glm::vec2(w.at.x, w.at.z), on, 1.0f - std::exp(-dt * 5.0f)); // round the corners
        w.at = {now.x, 0, now.y};
        if (s.along < glm::length(b - a))
            continue;
        const auto& next = places()[s.to].next;
        size_t go = size_t(*(next.begin() + m_rng.below(uint32_t(next.size()))));
        if (go == s.from && next.size() > 1)
            go = size_t(*(next.begin() + (*next.begin() == int(go) ? 1 : 0)));
        s.from = s.to;
        s.to = go;
        s.along = 0.0f;
        if (m_rng.unit() < 0.35f)
            s.rest = m_rng.range(3.0f, 14.0f);
    }
}

void Company::draw(const Stage& s, const People& people, const glm::vec3& eye, float seconds, const glm::vec3& down) const
{
    const glm::vec3 you = glm::transpose(s.turn) * (eye - s.at);
    for (const Person& p : m_posts)
        if (glm::distance(glm::vec2(p.at.x, p.at.z), glm::vec2(you.x, you.z)) > 0.85f) // you've taken their place
            people.draw(s, p, eye, seconds, down);
    for (const Stroller& p : m_strollers)
        people.draw(s, p.who, eye, seconds, down);
}

} // namespace deck
