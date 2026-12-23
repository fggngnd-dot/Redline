#include "ui/TitleScene.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::ui {

namespace {
bool findLandmark(const World& w, LandmarkId id, glm::vec2& out)
{
    for (const LandmarkPlacement& l : w.landmarks())
        if (l.id == id) {
            out = l.centre;
            return true;
        }
    return false;
}
glm::vec2 landmark(const World& w, LandmarkId id, glm::vec2 fallback)
{
    glm::vec2 p;
    return findLandmark(w, id, p) ? p : fallback;
}
float smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
// Lens focal length (Super 35, 14 mm tall at 16:9) -> vertical field of view.
float fovForMm(float mm)
{
    return glm::degrees(2.0f * std::atan(7.0f / std::max(mm, 1.0f)));
}
} // namespace

void TitleScene::addCard(const std::string& name, float seconds)
{
    Shot card;
    card.name = name;
    card.card = true;
    card.seconds = seconds;
    m_shots.push_back(card);
}

TitleScene::TitleScene(const World& w, bool bench) : m_world(&w), m_bench(bench)
{
    // Shy Town sits on the west shore of Lake Kaskaw: the lake is to the east (+X).
    glm::vec3 spawn, spawnLook;
    w.findSpawn(spawn, spawnLook);
    const glm::vec2 loop = landmark(w, LandmarkId::WheeliesTower, {spawn.x, spawn.z});
    const glm::vec2 pier = landmark(w, LandmarkId::NavelPier, loop + glm::vec2(1300.0f, -250.0f));
    const glm::vec2 legume = landmark(w, LandmarkId::TheLegume, loop + glm::vec2(900.0f, -150.0f));
    const glm::vec2 handcuff = landmark(w, LandmarkId::HandcuffTower, loop + glm::vec2(400.0f, -1500.0f));
    auto at = [](glm::vec2 p, float y) { return glm::vec3(p.x, y, p.y); };
    auto ground = [&](glm::vec2 p) { return std::max(0.0f, w.groundHeight(p)); };

    const Shot lake{"Shy Town from Lake Kaskaw", at(loop + glm::vec2(2300.0f, 500.0f), 70.0f), at(loop + glm::vec2(2000.0f, 380.0f), 85.0f),
                    at(loop + glm::vec2(0.0f, 80.0f), 170.0f), at(loop + glm::vec2(-60.0f, -40.0f), 180.0f), 16.0f};
    const Shot navel{"Navel Pier", at(pier + glm::vec2(420.0f, 260.0f), 95.0f), at(pier + glm::vec2(230.0f, 330.0f), 75.0f),
                     at(legume, 120.0f), at(loop, 150.0f), 14.0f};
    const Shot loopHigh{"The Loop", at(loop + glm::vec2(-520.0f, 520.0f), 420.0f), at(loop + glm::vec2(-720.0f, -120.0f), 400.0f),
                        at(loop, 120.0f), at(loop + glm::vec2(100.0f, 0.0f), 110.0f), 15.0f};
    Shot downtown;
    {
        const glm::vec3 d = glm::normalize(spawnLook - spawn);
        const glm::vec3 side{-d.z, 0.0f, d.x};
        downtown = {"Downtown", spawn + side * 4.0f + glm::vec3(0.0f, 24.0f, 0.0f) - d * 60.0f,
                    spawn + side * 4.0f + glm::vec3(0.0f, 30.0f, 0.0f) + d * 40.0f, spawn + d * 260.0f + glm::vec3(0.0f, 40.0f, 0.0f),
                    spawn + d * 360.0f + glm::vec3(0.0f, 55.0f, 0.0f), 13.0f};
    }
    const Shot cuffs{"Streeter Tower", at(handcuff + glm::vec2(900.0f, 900.0f), 160.0f), at(handcuff + glm::vec2(700.0f, 1000.0f), 150.0f),
                     at(handcuff, 200.0f), at(handcuff + glm::vec2(-150.0f, 0.0f), 180.0f), 14.0f};

    if (bench) {
        // The fly-through benchmark's path: the same five slow shots as always, fading through black.
        m_shots = {lake, navel, loopHigh, downtown, cuffs};
        for (Shot& s : m_shots)
            s.mm = 0.0f; // the game camera's own lens
        finishList();
        restart();
        return;
    }

    // ---- The montage: runs of straight cuts, black cards between ----
    auto shot = [](Shot s, float seconds, float mm) {
        s.seconds = seconds;
        s.mm = mm;
        return s;
    };
    // An orbit-ish drift round a point: from `dist` metres out at `height`
    // over the ground, starting on `angle` (radians, 0 = +X) and turning `turn`.
    auto around = [&](const std::string& name, glm::vec2 c, float dist, float height, float angle, float turn, float lookUp,
                      float seconds, float mm) {
        const float g = ground(c);
        Shot s;
        s.name = name;
        const glm::vec2 a{std::cos(angle), std::sin(angle)}, b{std::cos(angle + turn), std::sin(angle + turn)};
        s.from = at(c + a * dist, std::max(g, ground(c + a * dist)) + height);
        s.to = at(c + b * dist * 0.92f, std::max(g, ground(c + b * dist * 0.92f)) + height * 0.95f);
        s.lookFrom = at(c, g + lookUp);
        s.lookTo = at(c, g + lookUp * 1.05f);
        s.seconds = seconds;
        s.mm = mm;
        return s;
    };

    // 1. Shy Town: the skyline from the lake, straight to the pier, straight up over the Loop.
    addCard("Shy Town");
    m_shots.push_back(shot(lake, 9.0f, 32.0f));
    m_shots.push_back(shot(navel, 6.0f, 28.0f));
    m_shots.push_back(shot(loopHigh, 7.0f, 24.0f));

    // 2. Down in the streets, then the ballpark and the Corncobs, a cut each.
    addCard("Downtown");
    m_shots.push_back(shot(downtown, 6.0f, 22.0f));
    glm::vec2 p;
    if (findLandmark(w, LandmarkId::WrigglyField, p))
        m_shots.push_back(around("Lakeview Field", p, 260.0f, 70.0f, 2.3f, 0.35f, 10.0f, 5.0f, 24.0f));
    if (findLandmark(w, LandmarkId::MarinaPity, p))
        m_shots.push_back(around("Marina Towers", p, 210.0f, 45.0f, -0.6f, -0.3f, 40.0f, 5.0f, 30.0f));

    // 3. North: Streeter Tower, then the cooling towers of Kaskaw Point.
    addCard("Up north");
    m_shots.push_back(shot(cuffs, 7.0f, 40.0f));
    if (findLandmark(w, LandmarkId::KaskawPoint, p))
        m_shots.push_back(around("Kaskaw Point", p, 900.0f, 60.0f, 0.2f, 0.12f, 60.0f, 6.0f, 55.0f));

    // 4. Out of the city: the two towns farthest apart, a straight cut between them.
    std::vector<const Settlement*> towns;
    for (const Settlement& s : w.settlements())
        if (!s.isCity)
            towns.push_back(&s);
    if (towns.size() >= 2) {
        const Settlement* far1 = nullptr;
        float best = -1.0f;
        for (const Settlement* s : towns)
            if (const float d = glm::length(s->centre - loop); d > best)
                best = d, far1 = s;
        const Settlement* far2 = nullptr;
        best = -1.0f;
        for (const Settlement* s : towns)
            if (const float d = glm::length(s->centre - far1->centre); s != far1 && d > best)
                best = d, far2 = s;
        addCard(far1->name);
        m_shots.push_back(around(far1->name, far1->centre, std::max(160.0f, far1->radius * 0.9f), 55.0f, 0.9f, 0.3f, 4.0f, 6.0f, 24.0f));
        m_shots.push_back(around(far2->name, far2->centre, std::max(160.0f, far2->radius * 0.9f), 60.0f, 3.6f, -0.3f, 4.0f, 6.0f, 24.0f));
    }

    // 5. The high country: the highest ground on the island, looking out over
    //    the valleys, then straight to the whole skyline from far out on the lake.
    {
        const float size = w.sizeMetres();
        const glm::vec2 o = w.origin();
        glm::vec2 peak = loop;
        float top = -1e9f;
        const int steps = 64;
        for (int z = 0; z < steps; ++z)
            for (int x = 0; x < steps; ++x) {
                const glm::vec2 q = o + (glm::vec2(float(x), float(z)) + 0.5f) * (size / float(steps));
                if (const float h = w.groundHeight(q); h > top)
                    top = h, peak = q;
            }
        if (top > 150.0f) {
            // Stand a little down the slope toward Shy Town, looking out past the peak's shoulder.
            const glm::vec2 toCity = glm::normalize(loop - peak + glm::vec2(1e-3f));
            const glm::vec2 side{-toCity.y, toCity.x};
            const glm::vec2 stand = peak + toCity * 120.0f;
            const float g = ground(stand);
            Shot s;
            s.name = "The Ironback Mountains";
            s.from = at(stand - side * 60.0f, g + 45.0f);
            s.to = at(stand + side * 60.0f, g + 55.0f);
            s.lookFrom = at(stand + toCity * 2500.0f + side * 600.0f, g - 300.0f);
            s.lookTo = at(stand + toCity * 2500.0f - side * 300.0f, g - 320.0f);
            s.seconds = 8.0f;
            s.mm = 26.0f;
            addCard("Kaskaw");
            m_shots.push_back(s);
        } else {
            addCard("Kaskaw");
        }
        // The whole skyline, 7 km out on the lake at water level: the far detail and nothing else.
        Shot vista;
        vista.name = "Lake Kaskaw";
        vista.from = at(loop + glm::vec2(7000.0f, 900.0f), 28.0f);
        vista.to = at(loop + glm::vec2(6600.0f, 700.0f), 32.0f);
        vista.lookFrom = at(loop + glm::vec2(0.0f, 200.0f), 160.0f);
        vista.lookTo = at(loop + glm::vec2(0.0f, -200.0f), 170.0f);
        vista.seconds = 10.0f;
        vista.mm = 70.0f;
        m_shots.push_back(vista);
    }
    finishList();
    restart();
}

void TitleScene::finishList()
{
    // A card's camera is the next shot's (it waits there while the place loads).
    for (size_t i = 0; i < m_shots.size(); ++i)
        if (m_shots[i].card) {
            const Shot& next = m_shots[(i + 1) % m_shots.size()];
            m_shots[i].from = m_shots[i].to = next.from;
            m_shots[i].lookFrom = m_shots[i].lookTo = next.lookFrom;
            m_shots[i].mm = next.mm;
        }
    m_starts.clear();
    float t = 0.0f;
    for (const Shot& s : m_shots) {
        m_starts.push_back(t);
        t += s.seconds;
    }
    m_length = t;
}

const std::string& TitleScene::shotName() const
{
    if (m_shots.empty())
        return m_none;
    if (m_shots[m_shot].card) // the place coming
        return m_shots[(m_shot + 1) % m_shots.size()].name;
    return m_shots[m_shot].name;
}

TitleScene::Pose TitleScene::poseAt(size_t index, float time, bool still) const
{
    const Shot& s = m_shots[index];
    const float k = s.card ? 0.0f : still ? 0.25f : smooth(time / s.seconds) * 0.6f + (time / s.seconds) * 0.4f;
    Pose p;
    p.position = glm::mix(s.from, s.to, k);
    p.target = glm::mix(s.lookFrom, s.lookTo, k);
    p.fovY = s.mm > 0.0f ? fovForMm(s.mm) : 0.0f;
    p.ground = m_world ? std::max(0.0f, m_world->groundHeight({p.position.x, p.position.z})) : 0.0f;
    return p;
}

void TitleScene::restart()
{
    m_shot = 0;
    m_time = 0.0f;
    m_clock = 0.0f;
    m_cut = true;
    m_hold = false;
    update(0.0f, false);
    m_cut = true;
}

void TitleScene::seek(float seconds)
{
    restart();
    if (m_length > 0.0f)
        update(std::fmod(std::max(0.0f, seconds), m_length), false);
}

void TitleScene::update(float dt, bool still)
{
    if (m_shots.empty())
        return;
    m_cut = false;
    m_wrapped = false;
    // A card waiting for its place to load: the clock stops at its end.
    const bool holding = m_hold && m_shots[m_shot].card && m_time + dt >= m_shots[m_shot].seconds;
    if (!holding) {
        m_time += dt;
        m_clock += dt;
    }
    while (m_time >= m_shots[m_shot].seconds) {
        m_time -= m_shots[m_shot].seconds;
        m_shot = (m_shot + 1) % m_shots.size();
        m_cut = true;
        if (m_shot == 0) {
            m_clock = m_time;
            m_wrapped = true;
        }
    }
    const Shot& s = m_shots[m_shot];
    const Pose pose = poseAt(m_shot, m_time, still);
    m_position = pose.position;
    m_target = pose.target;
    m_ground = pose.ground;
    m_fovY = pose.fovY;
    if (m_bench) {
        const float fadeIn = 1.0f - std::clamp(m_time / 0.9f, 0.0f, 1.0f);
        const float fadeOut = std::clamp((m_time - (s.seconds - 0.9f)) / 0.9f, 0.0f, 1.0f);
        m_fade = std::max(fadeIn, fadeOut);
        return;
    }
    if (s.card) {
        m_fade = 1.0f;
        return;
    }
    // Out of a card: a quick fade up. Into one: a quick fade down. Straight cuts: none.
    const bool afterCard = m_shots[(m_shot + m_shots.size() - 1) % m_shots.size()].card;
    const bool beforeCard = m_shots[(m_shot + 1) % m_shots.size()].card;
    const float fadeIn = afterCard ? 1.0f - std::clamp(m_time / 0.6f, 0.0f, 1.0f) : 0.0f;
    const float fadeOut = beforeCard ? std::clamp((m_time - (s.seconds - 0.5f)) / 0.5f, 0.0f, 1.0f) : 0.0f;
    m_fade = std::max(fadeIn, fadeOut);
}

redline::srl::Sequence TitleScene::sequence() const
{
    redline::srl::Sequence seq;
    seq.name = m_bench ? "title (benchmark path)" : "title montage";
    for (size_t i = 0; i < m_shots.size(); ++i) {
        redline::srl::Shot s;
        s.name = m_shots[i].card ? "card: " + m_shots[i].name : m_shots[i].name;
        s.card = m_shots[i].card;
        s.start = m_starts[i];
        s.end = m_starts[i] + m_shots[i].seconds;
        for (float t = 0.0f; t < m_shots[i].seconds; t += 0.25f) {
            const Pose p = poseAt(i, t, false);
            redline::srl::CameraSample c;
            c.t = s.start + t;
            c.position = p.position;
            c.forward = glm::normalize(p.target - p.position);
            c.fovY = p.fovY > 0.0f ? p.fovY : 70.0f;
            c.groundLevel = p.ground;
            s.cameras.push_back(c);
        }
        seq.shots.push_back(std::move(s));
    }
    return seq;
}

} // namespace sandbox::ui
