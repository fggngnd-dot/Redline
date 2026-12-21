#include "ui/TitleScene.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::ui {

namespace {
glm::vec2 landmark(const World& w, LandmarkId id, glm::vec2 fallback)
{
    for (const LandmarkPlacement& l : w.landmarks())
        if (l.id == id)
            return l.centre;
    return fallback;
}
float smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
} // namespace

TitleScene::TitleScene(const World& w)
{
    // Shy Town sits on the west shore of Lake Kaskaw: the lake is to the east (+X).
    glm::vec3 spawn, spawnLook;
    w.findSpawn(spawn, spawnLook);
    const glm::vec2 loop = landmark(w, LandmarkId::WheeliesTower, {spawn.x, spawn.z});
    const glm::vec2 pier = landmark(w, LandmarkId::NavelPier, loop + glm::vec2(1300.0f, -250.0f));
    const glm::vec2 legume = landmark(w, LandmarkId::TheLegume, loop + glm::vec2(900.0f, -150.0f));
    const glm::vec2 handcuff = landmark(w, LandmarkId::HandcuffTower, loop + glm::vec2(400.0f, -1500.0f));
    auto at = [](glm::vec2 p, float y) { return glm::vec3(p.x, y, p.y); };

    // 1. From the lake at dusk: the whole skyline, drifting slowly toward it.
    m_shots.push_back({"Shy Town from Lake Kaskaw", at(loop + glm::vec2(2300.0f, 500.0f), 70.0f),
                       at(loop + glm::vec2(2000.0f, 380.0f), 85.0f), at(loop + glm::vec2(0.0f, 80.0f), 170.0f),
                       at(loop + glm::vec2(-60.0f, -40.0f), 180.0f), 16.0f});
    // 2. Over the pier, looking back into downtown.
    m_shots.push_back({"Navel Pier", at(pier + glm::vec2(420.0f, 260.0f), 95.0f), at(pier + glm::vec2(230.0f, 330.0f), 75.0f),
                       at(legume, 120.0f), at(loop, 150.0f), 14.0f});
    // 3. High above the Loop, circling.
    m_shots.push_back({"The Loop", at(loop + glm::vec2(-520.0f, 520.0f), 420.0f), at(loop + glm::vec2(-720.0f, -120.0f), 400.0f),
                       at(loop, 120.0f), at(loop + glm::vec2(100.0f, 0.0f), 110.0f), 15.0f});
    // 4. Down among the towers, along a street (traffic below).
    {
        const glm::vec3 d = glm::normalize(spawnLook - spawn);
        const glm::vec3 side{-d.z, 0.0f, d.x};
        m_shots.push_back({"Downtown", spawn + side * 4.0f + glm::vec3(0.0f, 24.0f, 0.0f) - d * 60.0f,
                           spawn + side * 4.0f + glm::vec3(0.0f, 30.0f, 0.0f) + d * 40.0f,
                           spawn + d * 260.0f + glm::vec3(0.0f, 40.0f, 0.0f), spawn + d * 360.0f + glm::vec3(0.0f, 55.0f, 0.0f),
                           13.0f});
    }
    // 5. The far towers to the north from over the river mouth.
    m_shots.push_back({"Streeter Tower", at(handcuff + glm::vec2(900.0f, 900.0f), 160.0f),
                       at(handcuff + glm::vec2(700.0f, 1000.0f), 150.0f), at(handcuff, 200.0f), at(handcuff + glm::vec2(-150.0f, 0.0f), 180.0f),
                       14.0f});
    restart();
}

void TitleScene::restart()
{
    m_shot = 0;
    m_time = 0.0f;
    m_cut = true;
    update(0.0f, false);
    m_cut = true;
}

void TitleScene::update(float dt, bool still)
{
    if (m_shots.empty())
        return;
    m_cut = false;
    m_time += dt;
    if (m_time >= m_shots[m_shot].seconds) {
        m_time = 0.0f;
        m_shot = (m_shot + 1) % m_shots.size();
        m_cut = true;
    }
    const Shot& s = m_shots[m_shot];
    const float k = still ? 0.25f : smooth(m_time / s.seconds) * 0.6f + (m_time / s.seconds) * 0.4f;
    m_position = glm::mix(s.from, s.to, k);
    m_target = glm::mix(s.lookFrom, s.lookTo, k);
    const float fadeIn = 1.0f - std::clamp(m_time / 0.9f, 0.0f, 1.0f);
    const float fadeOut = std::clamp((m_time - (s.seconds - 0.9f)) / 0.9f, 0.0f, 1.0f);
    m_fade = std::max(fadeIn, fadeOut);
}

} // namespace sandbox::ui
