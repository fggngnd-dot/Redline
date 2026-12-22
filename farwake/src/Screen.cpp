// What is drawn and heard: the camera, the worlds, ships, people and smoke.
#include "Game.h"

#include <redline/MeshBuilder.h>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

using glm::dvec3;
using glm::vec3;

namespace {
redline::MeshInstance placed(const redline::Mesh* mesh, const vec3& at, const glm::mat3& turn = glm::mat3(1.0f), const glm::vec4& params = glm::vec4(0.0f))
{
    redline::MeshInstance i;
    i.mesh = mesh;
    i.position = at;
    i.rotation = turn;
    i.params = params;
    return i;
}
glm::mat3 along(const vec3& z) // axes with +Z this way
{
    const vec3 d = glm::normalize(z), x = glm::normalize(glm::cross(std::abs(d.y) > 0.95f ? vec3(1, 0, 0) : vec3(0, 1, 0), d));
    return {x, glm::cross(d, x), d};
}
} // namespace

void Game::light(const vec3& at, const vec3& color, float radius)
{
    redline::LocalLight l;
    l.position = at;
    l.color = color;
    l.radius = radius;
    m_renderer.localLights.push_back(l);
}

void Game::drawShip(const ShipType& t, const dvec3& at, const glm::dmat3& axes, const vec3& paint, float thrust, bool gear, bool inside)
{
    const vec3 o = m_frame.toLocal(at);
    if (glm::length(o - m_camera.position) > t.length * 900.0f)
        return;
    const glm::mat3 turn = m_frame.rotToLocal(axes);
    const glm::vec4 p(toLinear(paint), 0.0f);
    m_instances.push_back(placed(t.hullMesh.get(), o, turn, p));
    if (gear)
        m_instances.push_back(placed(t.gearMesh.get(), o, turn, p));
    if (inside) {
        // Power flickers when the engines are hurt; fires light the rooms.
        const float dim = m_ship.engineHurt > 0.6f && std::fmod(m_time * 1.7, 1.0) < 0.12 ? 0.25f : 1.0f;
        m_instances.push_back(placed(t.inside.mesh.get(), o, turn, {0.9f * dim, 0.88f * dim, 0.84f * dim, 0.0f}));
    }
    if (thrust > 0.03f)
        for (const glm::vec4& e : t.engines) {
            const float r = e.w * 0.85f, l = r * (1.5f + 6.5f * thrust) * (0.9f + 0.1f * std::sin(float(m_wall) * 61.0f + e.x * 9.0f));
            // The mesh is a unit jet: scaled along its length.
            glm::mat3 s(1.0f);
            s[0] *= r;
            s[1] *= r;
            s[2] *= l;
            m_instances.push_back(placed(t.flameMesh.get(), o + turn * vec3(e), turn * s, {0.55f, 1.0f, 2.0f + 4.0f * thrust, 32.0f + 512.0f}));
            light(o + turn * (vec3(e) + vec3(0, 0, r * 2)), vec3(0.35f, 0.6f, 1.0f) * (3.0f + 9.0f * thrust) * r, 10.0f + r * 14.0f);
        }
}

void Game::drawPerson(const redline::Mesh& mesh, const vec3& at, const glm::mat3& turn, float stride, float pace, float dead, bool aiming)
{
    const auto& j = m_figureJoints;
    static const int parent[] = {-1, 0, 1, 1, 3, 1, 5, 0, 7, 0, 9};
    float angle[11] = {}, out[11] = {};
    const float w = stride * 6.2831853f, go = std::min(1.0f, pace / 1.4f), run = clamp01((pace - 2.0f) / 3.0f), idle = float(m_wall);
    angle[1] = -0.05f - 0.16f * run + std::sin(idle * 1.4f + at.x) * 0.012f;
    angle[2] = 0.05f;
    for (int s = 0; s < 2; ++s) {
        const float k = w + (s ? 3.14159f : 0.0f);
        angle[7 + s * 2] = std::sin(k) * (0.45f + 0.35f * run) * go;
        angle[8 + s * 2] = -(0.08f + std::max(0.0f, std::cos(k)) * (0.8f + 0.6f * run)) * go;
        angle[3 + s * 2] = -std::sin(k) * (0.4f + 0.4f * run) * go;
        angle[4 + s * 2] = (0.18f + 0.9f * run) + 0.05f * std::sin(idle + float(s));
        out[3 + s * 2] = (s ? 1.0f : -1.0f) * 0.09f;
        if (aiming) {
            angle[3 + s * 2] = 1.25f;
            angle[4 + s * 2] = 0.35f;
            out[3 + s * 2] = (s ? -0.1f : 0.35f);
        }
    }
    const float fall = dead >= 0 ? smooth(0.0f, 0.7f, dead) : 0.0f;
    std::array<glm::mat4, 11> pose;
    for (int b = 0; b < 11; ++b) {
        glm::mat4 m = parent[b] < 0 ? glm::mat4(1.0f) : pose[size_t(parent[b])];
        if (b == 0)
            m = glm::translate(m, vec3(0, std::abs(std::sin(w)) * 0.03f * go - fall * 0.8f, 0));
        m = glm::translate(m, j[size_t(b)]);
        if (b == 0)
            m = glm::rotate(m, -fall * 1.5f, vec3(1, 0, 0));
        m = glm::rotate(m, out[b], vec3(0, 0, 1));
        m = glm::rotate(m, angle[b], vec3(1, 0, 0));
        pose[size_t(b)] = glm::translate(m, -j[size_t(b)]);
    }
    redline::MeshInstance i;
    i.mesh = &mesh;
    i.position = at;
    auto& bones = m_renderer.bonePalette;
    i.bones = int32_t(bones.size() / 3);
    for (const glm::mat4& m : pose) {
        const glm::mat3 r = turn * glm::mat3(m);
        const vec3 t = turn * vec3(m[3]);
        for (int row = 0; row < 3; ++row)
            bones.push_back({r[0][row], r[1][row], r[2][row], t[row]});
    }
    i.bounds.include(at - vec3(2.1f));
    i.bounds.include(at + vec3(2.1f));
    m_instances.push_back(i);
}

void Game::drawPeople()
{
    if (m_near >= 0)
        for (const Person& p : m_people) {
            if (p.dead > 60 || p.health < -1e5f)
                continue;
            const vec3 at = m_frame.toLocal(world().center + p.at);
            if (glm::distance(at, m_camera.position) > 450)
                continue;
            const bool bad = p.role == Person::Raider;
            drawPerson(bad ? *m_raider : *m_figure, at, m_frame.rotToLocal(axesFor(glm::normalize(p.at), p.ahead)), p.stride, p.pace, p.dead, (bad || p.angry) && glm::distance(at, m_camera.position) < 60 && p.dead < 0);
        }
    if (m_mode == Mode::Aboard || (m_mode == Mode::Flying && !m_outside)) {
        const glm::mat3 ship = m_frame.rotToLocal(m_shipAxes);
        for (const Person& c : m_crew)
            drawPerson(*m_figure, m_frame.toLocal(m_shipAt) + ship * vec3(c.at), ship * glm::mat3(axesFor(dvec3(0, 1, 0), c.ahead)), c.stride, c.pace, -1, false);
    }
    if (m_mode == Mode::Station) { // the station's own people, going about their day
        Rng r(hashOf(m_system.at.key(), 77));
        const vec3 o = m_frame.toLocal(m_system.station);
        const glm::mat3 t = m_frame.rotToLocal(glm::dmat3(1.0));
        static const vec3 keep[] = {{14, 0, -13.0f}, {-14, 0, -13.0f}};
        for (int i = 0; i < 9; ++i) {
            vec3 at(r.range(-2.6f, 2.6f), 0, r.range(-13, 13));
            float yaw = r.range(0, 6.28f), stride = 0, pace = 0;
            if (i < 2)
                at = keep[i] + vec3(0, 0, 0.3f), yaw = 3.14159f;
            else if (i % 2) { // walking up and down
                const float z = float(std::fmod(m_time * 1.1 + double(i) * 11.0, 52.0));
                at.z = z < 26 ? z - 13 : 39 - z;
                yaw = z < 26 ? 3.14159f : 0.0f;
                pace = 1.1f;
                stride = z * 0.68f;
            }
            drawPerson(*m_figure, o + t * at, t * glm::mat3(glm::rotate(glm::mat4(1.0f), yaw, vec3(0, 1, 0))), stride, pace, -1, false);
        }
    }
}

void Game::drawTool()
{
    if (m_mode != Mode::OnFoot && m_mode != Mode::Eva)
        return;
    const glm::mat3 cam = glm::transpose(glm::mat3(m_camera.view)); // columns: right, up, back
    const float sway = std::sin(m_bob * 2.1f) * 0.012f;
    const vec3 at = m_camera.position + cam * vec3(0.25f + sway * 0.5f, -0.2f - std::abs(sway) * 0.8f, -0.56f + m_kick * 0.06f);
    if (m_beaming) {
        const vec3 to = m_frame.toLocal(m_beamTo), from = at + cam * vec3(0, 0.01f, -0.32f), d = to - from;
        const float l = glm::length(d);
        glm::mat3 t = along(d);
        const float r = 0.014f + 0.005f * std::sin(float(m_wall) * 70.0f);
        t[0] *= r;
        t[1] *= r;
        t[2] *= l;
        m_instances.push_back(placed(m_types[0].flameMesh.get(), from, t, {0.95f, 1, 7, 32.0f + 512.0f}));
        light(to - glm::normalize(d) * 0.3f, vec3(0.4f, 0.75f, 1.0f) * 4.0f, 7);
    }
    if (m_buildMode)
        return;
    m_instances.push_back(placed(m_toolMesh[int(m_tool)].get(), at, cam * glm::mat3(glm::rotate(glm::mat4(1.0f), 0.04f + m_kick * 0.09f, vec3(1, 0, 0))) * glm::mat3(0.72f)));
}

void Game::draw(float dt)
{
    m_renderer.beginFrame();
    spent("wait for card");
    m_instances.clear();
    m_renderer.localLights.clear();
    // ---- The camera ----
    vec3 eye(0), ahead(0, 0, -1), up(0, 1, 0);
    float fov = 1.18f;
    const float cy = std::cos(m_yaw), sy = std::sin(m_yaw), cp = std::cos(m_pitch), sp = std::sin(m_pitch);
    const vec3 turned(sy * cp, sp, -cy * cp);
    const glm::mat3 ship = m_frame.rotToLocal(m_shipAxes);
    const vec3 shipAt = m_frame.toLocal(m_shipAt);
    const bool inShip = m_mode == Mode::Aboard || (m_mode == Mode::Flying && !m_outside);
    switch (m_mode) {
    case Mode::Dead:
    case Mode::OnFoot:
    case Mode::Eva: {
        up = m_mode == Mode::Eva || m_near < 0 ? vec3(0, 1, 0) : m_frame.dirToLocal(world().up(m_at));
        vec3 h = m_frame.dirToLocal(m_headAhead);
        h = glm::normalize(h - up * glm::dot(h, up) + vec3(1e-6f, 0, 0));
        const vec3 fwd = glm::mat3(glm::rotate(glm::mat4(1.0f), -m_yaw, up)) * h;
        ahead = glm::normalize(fwd * cp + up * sp);
        eye = m_frame.toLocal(m_at);
        if (m_mode != Mode::Eva)
            eye += up * ((m_mode == Mode::Dead ? 0.3f + 1.3f * std::max(0.0f, 1.0f - m_deadFor * 1.5f) : 1.66f) + std::abs(std::sin(m_bob * 2.1f)) * 0.035f - 0.0175f);
        break;
    }
    case Mode::Aboard:
        eye = shipAt + ship * (m_inside + vec3(0, 1.62f + std::abs(std::sin(m_bob * 2.1f)) * 0.03f, 0));
        ahead = ship * turned;
        up = ship[1];
        break;
    case Mode::Flying:
        if (m_outside) {
            const float l = type().length;
            up = ship[1];
            eye = shipAt + ship * vec3(0, l * 0.32f + 2.0f, l * 1.35f + 4.0f);
            ahead = glm::normalize(shipAt + ship * vec3(0, l * 0.1f, -l * 0.9f) - eye);
            if (m_near >= 0) { // not under the ground
                const dvec3 w = m_frame.toWorld(eye);
                const double over = world().altitude(w) - std::max(double(m_globes[size_t(m_near)]->heightAt(w)), world().sea ? 0.0 : -1e9);
                if (over < 1.5)
                    eye += m_frame.dirToLocal(world().up(w)) * float(1.5 - over);
            }
        } else {
            eye = shipAt + ship * type().inside.seat;
            const vec3 lean(m_stick.x * 0.05f, -m_stick.y * 0.03f, 0);
            ahead = ship * glm::normalize(turned + lean);
            up = ship[1];
        }
        fov += 0.12f * m_boosting + (m_pulse ? 0.22f : 0.0f) + (m_warp >= 0 ? std::min(1.0f, m_warp * 0.4f) : 0.0f);
        break;
    case Mode::Station: {
        const glm::mat3 t = m_frame.rotToLocal(glm::dmat3(1.0));
        eye = m_frame.toLocal(m_system.station) + t * (m_inside + vec3(0, 1.62f + std::abs(std::sin(m_bob * 2.1f)) * 0.03f, 0));
        ahead = t * turned;
        up = t[1];
        break;
    }
    }
    if (m_shake > 0.001f) {
        const float s = m_shake * m_shake * 0.09f, t = float(m_wall);
        ahead = glm::normalize(ahead + vec3(std::sin(t * 47), std::sin(t * 53 + 1), std::sin(t * 43 + 2)) * s);
    }
    m_ahead = ahead;
    m_camera.position = eye;
    m_eye = m_frame.toWorld(eye);
    m_camera.view = glm::lookAt(eye, eye + ahead, std::abs(glm::dot(ahead, up)) > 0.9995f ? vec3(0, 0, 1) : up);
    m_camera.projection = glm::perspective(fov, m_screen.x / std::max(1.0f, m_screen.y), inShip || m_mode == Mode::Station ? 0.06f : 0.08f, 1.0e9f);

    // ---- Light and air ----
    double alt = 1e18;
    int near = m_system.nearest(m_eye, &alt);
    m_sky.underwater = near >= 0 && m_near == near && world().sea == 1 && m_mode == Mode::OnFoot && glm::length(fromCentre(m_eye)) < world().radius ? 1.0f : 0.0f;
    m_env = lightAt(m_system, m_universe, m_galaxy, near, m_eye, m_frame, m_time, m_sky, m_look);
    if (inShip || m_mode == Mode::Station)
        m_env.rain = 0;
    m_renderer.motionBlur = m_mode == Mode::OnFoot;
    m_renderer.bounceLight = inShip || m_mode == Mode::Station ? 0.0f : 1.0f; // these rooms have their own light
    m_renderer.reflectionStrength = inShip || m_mode == Mode::Station ? 0.0f : 1.0f; // lamps this close only speckle the walls
    // The rooms light themselves; people and hands in them need lamps.
    if (inShip || m_mode == Mode::Station) {
        const Interior& in = m_mode == Mode::Station ? m_hall : type().inside;
        const glm::mat3 t = m_mode == Mode::Station ? m_frame.rotToLocal(glm::dmat3(1.0)) : ship;
        const vec3 o = m_mode == Mode::Station ? m_frame.toLocal(m_system.station) : shipAt;
        for (const Room& r : in.rooms) {
            const vec3 s = r.hi - r.lo;
            const int n = std::max(1, int(s.z / 9.0f + 0.5f));
            for (int i = 0; i < n; ++i)
                light(o + t * vec3((r.lo.x + r.hi.x) * 0.5f, r.hi.y - 0.45f, r.lo.z + s.z * (float(i) + 0.5f) / float(n)), vec3(1.0f, 0.95f, 0.87f) * std::clamp(s.y * 0.9f, 1.5f, 6.0f), std::clamp(std::max(s.x, s.y * 2.0f), 4.0f, 16.0f));
        }
    }

    // ---- Worlds and everything on them ----
    for (auto& g : m_globes)
        g->draw(m_eye, m_frame, m_instances);
    spent("draw globes");
    for (size_t i = 0; i < m_system.planets.size(); ++i) {
        const Planet& p = m_system.planets[i];
        if (p.ring <= 0)
            continue;
        auto& mesh = m_ringMeshes[int(i)];
        if (!mesh) {
            redline::MeshBuilder b;
            const int n = 160, bands = 26;
            const float r0 = float(p.ring), r1 = r0 * 1.75f;
            for (int k = 0; k < bands; ++k) {
                const float f = float(k) / bands, a = r0 + (r1 - r0) * f, c = r0 + (r1 - r0) * (float(k) + 1) / bands;
                const float v = 0.5f + 0.5f * noise3(uint32_t(p.seed), k * 0.37, 2.0, 5.0);
                if (v < 0.3f)
                    continue; // gaps
                const vec3 color = glm::mix(p.rock, p.high, v) * (0.5f + 0.7f * v);
                for (int s = 0; s < n; ++s) {
                    const float t0 = float(s) / n * 6.2831853f, t1 = float(s + 1) / n * 6.2831853f;
                    const vec3 q[4] = {{std::cos(t0) * a, 0, std::sin(t0) * a}, {std::cos(t1) * a, 0, std::sin(t1) * a}, {std::cos(t1) * c, 0, std::sin(t1) * c}, {std::cos(t0) * c, 0, std::sin(t0) * c}};
                    b.quad(q[0], q[1], q[2], q[3], color, redline::Material::Plain);
                    b.quad(q[3], q[2], q[1], q[0], color, redline::Material::Plain);
                }
            }
            mesh = std::make_shared<redline::Mesh>(b.data());
        }
        const dvec3 tilt = glm::normalize(dvec3(double(p.seed % 97) / 97.0 - 0.5, 1.3, double(p.seed % 53) / 53.0 - 0.5));
        m_instances.push_back(placed(mesh.get(), m_frame.toLocal(p.center), m_frame.rotToLocal(axesFor(tilt, dvec3(0, 0, 1))), {0.55f, 0, 0, 32.0f + 256.0f}));
    }
    if (m_near >= 0 && m_flora) {
        const PlanetRecord& r = record(m_near);
        m_flora->draw(m_eye, m_frame, ahead, std::cos(std::atan(std::tan(fov * 0.5f) * std::sqrt(1.0f + m_screen.x * m_screen.x / (m_screen.y * m_screen.y)))) - 0.03f, m_env.wind, r.gone, m_instances);
        spent("draw flora");
        m_fauna->draw(m_eye, m_frame, m_instances, m_renderer.bonePalette);
        m_solids->draw(eye, m_instances);
        const Globe& g = *m_globes[size_t(m_near)];
        for (const Site& s : m_sites) {
            const vec3 at = m_frame.toLocal(world().center + s.at);
            const float d = glm::distance(at, eye);
            if (s.kind == SiteKind::Wreck && d < 3000) {
                const ShipType& t = m_types[size_t(s.ship)];
                const glm::mat3 turn = m_frame.rotToLocal(s.axes) * s.lie;
                m_instances.push_back(placed(t.wreckMesh.get(), at + m_frame.rotToLocal(s.axes) * s.sunk, turn));
                if (d < 700 && m_rng.chance(dt * 1.6f))
                    addPuffs(Puff::Smoke, world().center + s.at + s.axes[1] * 1.5, 1, 1.0f, 0.8f, 6, 0.4f);
            }
            if (d > 160)
                continue;
            for (const SiteThing& t : s.things) {
                if (r.looted.count(t.id) && t.kind != SiteThing::Stone && t.kind != SiteThing::Log)
                    continue;
                const redline::Mesh* m = t.kind == SiteThing::Log ? m_logMesh.get() : (t.kind == SiteThing::Crate ? m_crateMesh.get() : (t.kind == SiteThing::Relic ? m_relicMesh.get() : nullptr));
                if (!m)
                    continue;
                const vec3 q = m_frame.toLocal(g.onGround(world().center + s.at + s.axes * dvec3(t.at)));
                m_instances.push_back(placed(m, q, m_frame.rotToLocal(s.axes) * glm::mat3(glm::rotate(glm::mat4(1.0f), t.yaw, vec3(0, 1, 0)))));
                if (t.kind == SiteThing::Relic)
                    light(q + m_frame.dirToLocal(s.axes[1]) * 1.3f, vec3(0.6f, 0.3f, 1.0f) * 5.0f, 9);
                else if (t.kind == SiteThing::Log && std::fmod(m_time, 1.6) < 0.2)
                    light(q + m_frame.dirToLocal(s.axes[1]) * 1.3f, vec3(1.0f, 0.15f, 0.08f) * 3.0f, 6);
            }
        }
        for (const BaseRecord& b : r.bases) {
            const glm::mat3 turn = m_frame.rotToLocal(b.axes);
            const vec3 o = m_frame.toLocal(world().center + b.at);
            const float d = glm::distance(o, eye);
            for (const PlacedPiece& p : b.pieces) {
                const Piece k = Piece(p.piece);
                if (pieceInfo(k).structure || (d > 1200 && k != Piece::Beacon))
                    continue;
                const vec3 at = o + turn * p.at;
                m_instances.push_back(placed(m_pieceMeshes[size_t(p.piece)].get(), at, turn * glm::mat3(glm::rotate(glm::mat4(1.0f), float(p.turns) * 1.5707963f, vec3(0, 1, 0)))));
                if (k == Piece::Lamp)
                    light(at + turn[1] * 2.3f, vec3(1.0f, 0.78f, 0.5f) * 9.0f, 16);
                else if (k == Piece::Beacon)
                    light(at + turn[1] * 5.2f, vec3(0.3f, 0.9f, 1.0f) * 9.0f, 22);
                else if (k == Piece::Pad)
                    light(at + turn[1] * 1.5f, vec3(0.5f, 0.7f, 1.0f) * 4.0f, 14);
            }
        }
        for (const auto& [at, n] : m_fallen)
            m_instances.push_back(placed(m_rockMeshes[3].get(), m_frame.toLocal(world().center + at), glm::mat3(0.35f)));
        for (const Meteor& m : m_meteors) {
            const vec3 at = m_frame.toLocal(m.at);
            m_instances.push_back(placed(m_puffMesh[Puff::Fire].get(), at, glm::mat3(m.size * 1.8f), {0.95f, 1, 9, 32.0f + 512.0f}));
            light(at, vec3(1.0f, 0.6f, 0.25f) * 200.0f, 150);
        }
    }
    for (const Charge& c : m_charges)
        m_instances.push_back(placed(m_chargeMesh.get(), m_frame.toLocal(c.at)));
    // ---- Space ----
    if (glm::distance(m_eye, m_system.station) < 150000) {
        const double spin = m_mode == Mode::Station ? 0.0 : m_time * 0.03;
        m_instances.push_back(placed(m_stationMesh.get(), m_frame.toLocal(m_system.station), m_frame.rotToLocal(glm::dmat3(glm::rotate(glm::dmat4(1.0), spin, dvec3(0, 0, 1))))));
        if (m_mode == Mode::Station)
            m_instances.push_back(placed(m_hall.mesh.get(), m_frame.toLocal(m_system.station), m_frame.rotToLocal(glm::dmat3(1.0)), {1.0f, 0.96f, 0.9f, 0}));
    }
    for (const Rock& k : m_rocks) {
        const glm::dmat3 spin(glm::rotate(glm::dmat4(1.0), m_time * 0.6 / std::sqrt(double(k.radius)) + double(k.id % 7), k.axis));
        m_instances.push_back(placed(m_rockMeshes[size_t(k.mesh)].get(), m_frame.toLocal(k.at), m_frame.rotToLocal(spin) * k.radius));
    }
    for (const Craft& c : m_crafts) {
        const ShipType& t = m_types[size_t(c.type)];
        const vec3 paint = c.side == Faction::Pirates ? vec3(0.32f, 0.05f, 0.04f) : hsv(float(c.id % 100) / 100.0f, 0.35f, 0.7f);
        drawShip(t, c.at, c.axes, paint, c.landed >= 0 ? 0.0f : 0.8f, c.landed >= 0, false);
        light(m_frame.toLocal(c.at + c.axes[1] * double(t.height)), (c.hostile ? vec3(1.0f, 0.1f, 0.05f) : vec3(0.4f, 1.0f, 0.5f)) * 20.0f, t.length * 1.5f);
    }
    // ---- Your ship ----
    if (m_mode != Mode::Station) {
        const vec3 paint = m_ship.paint == vec3(0) ? type().paint : m_ship.paint;
        drawShip(type(), m_shipAt, m_shipAxes, paint, m_thrust, m_landing == Landing::Landed || (m_landing == Landing::Descending && m_landT > 0.45f) || (m_landing == Landing::Rising && m_landT < 0.5f), inShip);
        const float dark = m_near >= 0 ? 1.0f - smooth(0.0f, 0.25f, float(glm::dot(m_system.toStar(m_time), world().up(m_shipAt)))) : 0.0f;
        if (dark > 0.1f || m_landing == Landing::Descending)
            for (const glm::vec4& l : type().lamps) {
                redline::LocalLight s;
                s.position = shipAt + ship * vec3(l);
                s.direction = glm::normalize(ship * vec3(0, -0.12f, -1));
                s.color = vec3(1.0f, 0.95f, 0.85f) * 60.0f;
                s.radius = l.w;
                s.cosOuter = 0.86f;
                s.cosInner = 0.95f;
                m_renderer.localLights.push_back(s);
            }
        if (inShip) {
            for (const glm::vec4& f : m_ship.fires) {
                const vec3 at = shipAt + ship * vec3(f);
                for (int k = 0; k < 6; ++k) {
                    const float t = std::fmod(float(m_wall) * 1.3f + float(k) * 0.167f, 1.0f), a = float(k) * 2.4f;
                    glm::mat3 s = ship;
                    s[0] *= 0.34f * f.w * (1 - t * 0.6f);
                    s[1] *= 0.5f * f.w;
                    s[2] *= 0.34f * f.w * (1 - t * 0.6f);
                    m_instances.push_back(placed(m_puffMesh[Puff::Fire].get(), at + ship * vec3(std::cos(a) * 0.22f, 0.2f + t * 1.1f * f.w, std::sin(a) * 0.22f), s, {0.75f * (1 - t), 1 - t * 0.7f, 4, 32.0f + 512.0f}));
                }
            }
            for (const glm::vec4& b : m_ship.breaches) {
                const vec3 at = shipAt + ship * (vec3(b) + vec3(0, 1.1f, 0));
                m_instances.push_back(placed(m_rockMeshes[0].get(), at, ship * glm::mat3(0.16f * b.w + 0.05f)));
                for (int k = 0; k < 4; ++k) {
                    const float t = std::fmod(float(m_wall) * 2.0f + float(k) * 0.25f, 1.0f);
                    m_instances.push_back(placed(m_puffMesh[Puff::Smoke].get(), at + ship * vec3(std::sin(float(k) * 2.0f) * t * 0.4f, t * 0.5f, std::cos(float(k) * 3.0f) * t * 0.4f), ship * glm::mat3(0.1f + t * 0.3f), {0.35f * (1 - t) * b.w, 0, 0, 32.0f + 256.0f}));
                }
            }
        }
    }
    drawPeople();
    // ---- Shots, smoke, the thing in your hand ----
    for (const Bolt& b : m_bolts) {
        const vec3 at = m_frame.toLocal(b.at), v = m_frame.dirToLocal(b.velocity);
        glm::mat3 t = along(glm::length(v) > 0.01f ? -v : vec3(0, 0, 1));
        t[0] *= b.size;
        t[1] *= b.size;
        t[2] *= b.falls ? b.size : std::min(b.size * 26.0f, 14.0f);
        const float heat = b.color.b > b.color.r ? 1.0f : 0.45f;
        m_instances.push_back(placed(m_boltMesh.get(), at, t, {0.95f, heat, 8, 32.0f + 512.0f}));
        light(at, b.color * 5.0f, 8);
    }
    int lit = 0;
    for (const Puff& p : m_puffs) {
        const float t = p.age / p.life, fade = std::min(1.0f, t * 8.0f) * (1.0f - t);
        const vec3 at = m_frame.toLocal(p.at);
        if (p.kind == Puff::Spark || p.kind == Puff::Fire) {
            m_instances.push_back(placed(m_puffMesh[p.kind].get(), at, glm::mat3(p.size), {p.strength * fade, 1.0f - t * 0.8f, p.kind == Puff::Spark ? 10.0f : 5.0f, 32.0f + 512.0f}));
            if (p.kind == Puff::Fire && p.size > 0.5f && lit++ < 6)
                light(at, vec3(1.0f, 0.5f, 0.15f) * 2.5f * fade * std::min(p.size, 3.0f), 6 + p.size * 5);
        } else
            m_instances.push_back(placed(m_puffMesh[p.kind].get(), at, glm::mat3(p.size), {p.strength * fade, 0, 0, 32.0f + 256.0f}));
    }
    if (m_torch && (m_mode == Mode::OnFoot || m_mode == Mode::Eva)) {
        redline::LocalLight s;
        s.position = eye + ahead * 0.2f;
        s.direction = ahead;
        s.color = vec3(1.0f, 0.96f, 0.88f) * 28.0f;
        s.radius = 55;
        s.cosOuter = 0.82f;
        s.cosInner = 0.96f;
        m_renderer.localLights.push_back(s);
    }
    drawTool();
    if (m_ghostOn)
        m_instances.push_back(m_ghost);
    m_ghostOn = false;

    auto& fx = m_renderer.screenEffects;
    fx = {};
    fx.time = float(std::fmod(m_wall, 1000.0));
    fx.pulse = m_mode != Mode::Dead && m_health < 30 ? 0.5f : 0.0f;
    fx.vignette = std::max(m_hurtFlash * 0.8f, m_guard < 15 ? 0.45f : 0.0f);
    fx.tint = m_hurtFlash > 0 ? vec3(1.0f, 0.45f, 0.4f) : vec3(1);
    fx.tintAmount = m_hurtFlash * 0.4f;
    fx.wobble = m_sky.underwater * 0.25f + 0.12f * m_universe.weirdness * (m_mode == Mode::OnFoot ? 1.0f : 0.0f);
    fx.blackout = clamp01(m_fade);
    if (m_warp >= 0 && m_warp < 2.7f) {
        fx.blur = m_warp * 0.8f;
        fx.wobble = m_warp * 0.35f;
    }
}

// ---- Sound ----

void Game::sound(const char* name, const dvec3& at, float gain, float pitch)
{
    const vec3 l = m_frame.toLocal(at);
    float air = 1.0f;
    if (m_near < 0 || m_mode == Mode::Eva)
        air = 0.0f;
    else if (world().airless())
        air = glm::distance(l, m_camera.position) < 3 ? 0.55f : 0.15f;
    if (m_sky.underwater > 0)
        air = 0.4f;
    m_sounds->play(name, l, gain, pitch, air);
}

void Game::sounds(float dt)
{
    const glm::mat3 cam = glm::transpose(glm::mat3(m_camera.view));
    m_sounds->listen(m_camera.position, m_ahead, cam[1], m_near >= 0 ? world().temperature : 15.0f);
    const bool in = m_mode == Mode::Aboard || (m_mode == Mode::Flying && !m_outside);
    if (m_near >= 0 && (m_mode == Mode::OnFoot || m_mode == Mode::Flying) && !world().airless() && m_panel != Panel::Pause) {
        const Planet& p = world();
        const double alt = std::max(0.0, p.altitude(m_eye));
        const float low = float(std::exp(-alt / 1800.0)) * (in ? 0.25f : 1.0f), s = m_sky.stormAmount, day = smooth(-0.1f, 0.15f, float(glm::dot(m_system.toStar(m_time), p.up(m_eye))));
        const Biome b = Biome(p.biome);
        const float wet = m_sky.underwater;
        m_sounds->loop("amb/wind", (0.2f + 0.25f * (1 - p.life)) * low * (1 - wet), 0.9f);
        if (s > 0.05f)
            m_sounds->loop("weather/wind_storm", 0.6f * s * low * (1 - wet));
        if ((m_sky.storm == Storm::Rain || m_sky.storm == Storm::Acid) && s > 0.05f)
            m_sounds->loop("weather/rain_heavy", 0.5f * s * low * (1 - wet));
        if (p.life > 0.3f && (b == Biome::Lush || b == Biome::Fungal || b == Biome::Toxic || b == Biome::Strange || b == Biome::Ocean)) {
            m_sounds->loop("amb/woods", 0.3f * low * day * p.life * (1 - wet), b == Biome::Lush ? 0.92f : 0.7f);
            m_sounds->loop("amb/night", 0.35f * low * (1 - day) * p.life * (1 - wet), 0.85f);
        }
        if (p.sea == 1 && m_mode == Mode::OnFoot)
            if (const double h = glm::length(fromCentre(m_at)) - p.radius; h < 14)
                m_sounds->loop("amb/lake", 0.4f * float(1.0 - std::max(h, 0.0) / 14.0) * (1 - wet));
        if (wet > 0)
            m_sounds->loop("water/underwater", 0.6f);
        if (m_mode == Mode::OnFoot && p.sea == 1 && wet > 0 && glm::length(m_velocity) > 0.5f)
            m_sounds->loop("water/swim", 0.3f);
    }
    if (m_mode == Mode::Aboard || m_mode == Mode::Flying) {
        m_sounds->loop("power/hum", m_ship.fuel > 0 ? 0.16f : 0.04f, 0.7f, 900);
        const float t = m_thrust * (m_mode == Mode::Aboard ? 0.5f : 1.0f);
        if (t > 0.02f) {
            m_sounds->loop("fire/jet_fire_1", 0.1f + 0.28f * t, 0.55f + 0.35f * t + 0.2f * m_boosting, in ? 1200.0f + 1500.0f * t : 9000.0f);
            m_sounds->loop("engines/electric", 0.05f + 0.1f * t, 0.6f + 0.7f * t + (m_pulse ? 0.6f : 0.0f), 3000);
        }
        if (!m_ship.fires.empty()) {
            m_sounds->loop("fire/smoke_alarm", 0.12f);
            m_sounds->loop("fire/large_fire", m_mode == Mode::Aboard ? 0.4f : 0.12f);
        }
        if (!m_ship.breaches.empty() && m_landing == Landing::Air)
            m_sounds->loop("fire/relief_valve_1", 0.22f, 0.8f, 5000);
    }
    if (m_mode == Mode::Station) {
        m_sounds->loop("amb/ac_units", 0.25f, 0.8f, 1500);
    }
    if (m_warp >= 0)
        m_sounds->loop("fire/jet_fire_2", 0.7f, 0.4f + m_warp * 0.35f);
    m_sounds->update(dt, m_options.mute ? 0.0f : m_volume);
}

} // namespace farwake
