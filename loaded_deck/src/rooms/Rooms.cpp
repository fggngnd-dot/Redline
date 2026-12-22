#include "Rooms.h"

#include "Parlour.h"

#include "../Geo.h"
#include "../tokyo/Wall.h"

#include <redline/Log.h>

#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>
#include <cstdio>

namespace deck::rooms {
using redline::Key;
using redline::Material;

namespace {
int g_rush = -1;
constexpr float kApart = 40.0f;                 // the rooms, side by side in one physics world
constexpr glm::vec3 kSky{0.0f, 300.0f, 0.0f};   // how far over its own door a room really stands, out of the city's way
constexpr glm::vec2 kUnderTheArches{-302.0f, -227.0f}; // "den" in the timetable
constexpr float kDenOpens = 21.0f, kDenShuts = 27.0f, kParlourShuts = 23.0f;

glm::vec3 facing(float yaw, float pitch) { return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }
glm::vec3 apart(int room) { return {kApart * float(room), 0.0f, 0.0f}; }

bool standingAt(const glm::vec3& feet, const glm::vec3& door, const glm::vec3& out)
{
    const glm::vec3 d = feet - door, right = glm::cross(glm::vec3(0, 1, 0), out);
    return std::abs(glm::dot(d, right)) < 1.1f && glm::dot(d, out) > -0.5f && glm::dot(d, out) < 1.7f && std::abs(d.y) < 1.5f;
}
} // namespace

std::string yenText(int amount)
{
    std::string s = std::to_string(std::abs(amount));
    for (int i = int(s.size()) - 3; i > 0; i -= 3)
        s.insert(size_t(i), ",");
    return (amount < 0 ? "-" : "") + s + " yen";
}

void markers(const Stage& s, const Kit& kit, const glm::vec3& p, float yaw, int amount)
{
    const glm::mat3 r = yawed(yaw);
    int column = 0;
    for (int d = 3; d >= 0; --d) {
        int n = amount / kMarker[d];
        amount %= kMarker[d];
        const auto& pieces = kit.whole("den_tally_" + std::to_string(kMarker[d]));
        for (; n > 0 && column < 5 && !pieces.empty(); ++column) {
            const int here = std::min(n, 12);
            n -= here;
            const float side = (column % 2 ? 1.0f : -1.0f) * float((column + 1) / 2) * 0.039f;
            for (int k = 0; k < here; ++k) // no two lie quite square
                s.put(pieces.front().mesh, p + r * glm::vec3(side, 0, 0) + glm::vec3(0, 0.0065f * float(k), 0), yawed(yaw + 0.07f * std::sin(float(k * 7 + column * 3) + p.x * 40.0f)));
        }
    }
}

void chooseMarker(const Hands& h, int& marker, bool numbers)
{
    if (h.scroll != 0.0f)
        marker = std::clamp(marker + (h.scroll > 0.0f ? 1 : -1), 0, 3);
    for (int i = 0; i < 4 && numbers; ++i)
        if (h.key[i])
            marker = i;
}

void markerHud(Hud& h, int chosen, int most)
{
    static const char* label[] = {"100", "500", "1,000", "10,000"};
    for (int i = 0; i < 4; ++i) {
        const glm::vec2 at{h.width() - 150.0f, 690.0f + 50.0f * float(i)};
        const float a = kMarker[i] <= most ? 1.0f : 0.3f;
        if (i == chosen)
            h.rect(at - glm::vec2(4.0f), {98.0f, 42.0f}, Hud::kGold.withAlpha(a));
        h.rect(at, {90.0f, 34.0f}, {0.66f, 0.48f, 0.29f, a});
        h.rect(at + glm::vec2(0, 30.0f), {90.0f, 4.0f}, {0.38f, 0.25f, 0.14f, a});
        h.text(label[i], at + glm::vec2(45.0f, 25.0f), 22.0f, {0.10f, 0.06f, 0.04f, a}, redline::TextAlign::Center);
    }
}

// --- What the rooms are made of ---

void Rooms::registerTextures(redline::TextureLibrary& lib)
{
    // Rush: long pale-green rows, a hand's width faded to straw here and there. Rows run along u.
    constexpr int N = 1024, rows = 64;
    auto weave = [](int x, int y) {
        const float row = float(y) / N * rows, in = row - std::floor(row);
        const float tuck = std::sin((float(x) / N * 40.0f + (int(row) % 2 ? 0.5f : 0.0f)) * kTau);
        return std::sin(in * kPi) * (0.85f + 0.15f * tuck);
    };
    Canvas c(N, N, rgb(0xa09a78));
    c.each([&](int x, int y, glm::vec3& p) {
        const float stalk = tileNoise(float(x) / 128.0f, float(y) / 4.0f, 256, 131), worn = tileNoise(float(x) / 128.0f, float(y) / 128.0f, 8, 132);
        p = glm::mix(rgb(0x8a8b69), rgb(0xb3a582), std::clamp(0.35f + 0.9f * (worn - 0.35f) + 0.5f * (stalk - 0.5f), 0.0f, 1.0f)) * (0.62f + 0.42f * weave(x, y));
    });
    Finish f;
    f.roughness = 0.72f;
    f.relief = 1.6f;
    f.height = weave;
    g_rush = addPainted(lib, "deck_rush", c, 0.40f, f);
    registerParlour(lib);
}

void mats(Geo& g, glm::vec2 lo, glm::vec2 hi, float y)
{
    // Mats of about 1.8 by 0.9 m, laid in twos so that no four corners meet.
    const glm::vec2 size = hi - lo;
    const int across = std::max(1, int(std::round(size.x / 1.8f))), down = std::max(1, int(std::round(size.y / 0.9f)));
    const glm::vec2 one{size.x / float(across), size.y / float(down)};
    const Skin edge = cloth(look().wool, {0.035f, 0.05f, 0.045f});
    for (int j = 0; j < down; ++j)
        for (int i = 0; i < across + (j % 2); ++i) {
            const float shift = j % 2 ? -one.x * 0.5f : 0.0f;
            const glm::vec2 a{std::max(lo.x, lo.x + one.x * float(i) + shift), lo.y + one.y * float(j)}, b{std::min(hi.x, lo.x + one.x * float(i + 1) + shift), a.y + one.y};
            const Skin rush = cloth(g_rush, glm::vec3(0.86f + 0.10f * std::sin(float(i * 5 + j * 3) * 1.9f)));
            constexpr float gap = 0.002f, tape = 0.030f;
            g.block({a.x + gap, y - 0.03f, a.y + gap}, {b.x - gap, y, b.y - gap}, 0.003f, rush);
            for (float z : {a.y + gap, b.y - gap - tape})
                g.block({a.x + gap, y - 0.02f, z}, {b.x - gap, y + 0.0015f, z + tape}, 0.0012f, edge);
        }
}

void Swing::step(float dt, const glm::vec3& shake, float length)
{
    const glm::vec2 push{shake.x, shake.z};
    for (int k = 0; k < 2; ++k) {
        rate[k] += (-kG * std::sin(a[k]) - push[k]) / length * dt - rate[k] * 0.35f * dt;
        a[k] = std::clamp(a[k] + rate[k] * dt, -0.6f, 0.6f);
    }
}

glm::mat3 Swing::turn() const
{
    return glm::mat3(glm::rotate(glm::mat4(1.0f), a.x, glm::vec3(0, 0, 1)) * glm::rotate(glm::mat4(1.0f), -a.y, glm::vec3(1, 0, 0)));
}

// --- Doors ---

Rooms::Rooms(const Kit& kit, const People& people, const tokyo::City& city, const glm::vec3& lenderDoor, const glm::vec3& lenderOut, const glm::vec3& parlourDoor, const glm::vec3& parlourOut, uint64_t seed) : m_kit(kit), m_people(people)
{
    m_doors[Cards] = {lenderDoor, lenderOut};
    m_doors[Parlour] = {parlourDoor, parlourOut};
    // The den: whichever face of a railway pier near the arches has pavement in front of it.
    float best = 1e9f;
    for (size_t i = 0; i < city.raised.size(); ++i) {
        const tokyo::Raised& r = city.raised[i];
        if (r.kind != 1)
            continue;
        for (size_t s = 0; s + 1 < r.points.size(); ++s) {
            if (glm::distance((r.points[s] + r.points[s + 1]) * 0.5f, kUnderTheArches) > 200.0f + glm::distance(r.points[s], r.points[s + 1]))
                continue;
            for (const tokyo::City::Pier& p : city.piers(int(i), int(s)))
                for (const glm::vec2 reach : {p.x, -p.x, p.z, -p.z}) {
                    const glm::vec2 at = p.at + reach, n2 = glm::normalize(reach);
                    const float d = glm::distance(at, kUnderTheArches);
                    if (d < best && city.pavement(at + n2 * 0.6f) && city.pavement(at + n2 * 1.4f)) {
                        best = d;
                        m_doors[Den] = {{at.x, tokyo::kPave, at.y}, {n2.x, 0.0f, n2.y}};
                    }
                }
        }
    }
    if (best > 1e8f)
        redline::log::error("The dice den has no pier to be in");

    restart(seed);
    for (int i = 0; i < kRooms; ++i) {
        redline::MeshBuilder b;
        m_rooms[i]->solid(b);
        JPH::TriangleList tris;
        const redline::MeshData& d = b.data();
        for (size_t k = 0; k + 2 < d.indices.size(); k += 3) {
            JPH::Float3 v[3];
            for (size_t c = 0; c < 3; ++c) {
                const glm::vec3 p = d.vertices[d.indices[k + c]].position + d.origin + apart(i);
                v[c] = JPH::Float3(p.x, p.y, p.z);
            }
            tris.push_back(JPH::Triangle(v[0], v[1], v[2]));
        }
        m_physics.addStatic(JPH::MeshShapeSettings(tris).Create().Get(), glm::vec3(0.0f));
    }
    m_feet = std::make_unique<redline::physics::CharacterController>(m_physics, redline::physics::CharacterSettings{.height = 1.72f}, glm::vec3(0, 0.02f, 1.6f));
    buildFront();
}

void Rooms::buildFront()
{
    using namespace finish;
    const Look& l = look();
    const auto& f = tokyo::finishes();
    const Skin plank = cloth(f.boards, {1.3f, 1.05f, 0.85f}), post = cloth(l.darkWood, {0.40f, 0.30f, 0.22f}), stone = cloth(f.granite, {0.55f, 0.53f, 0.50f}),
               black{{0.02f, 0.02f, 0.02f}, Material::Plain, -1};
    Geo g, lit;
    // x along the wall, z out of it.
    g.block({-0.62f, 0, -0.02f}, {0.62f, 0.10f, 0.22f}, 0.012f, stone);
    for (float x : {-0.60f, 0.48f})
        g.block({x, 0.10f, -0.02f}, {x + 0.12f, 2.12f, 0.09f}, 0.007f, post);
    g.block({-0.66f, 2.02f, -0.02f}, {0.66f, 2.18f, 0.11f}, 0.007f, post);
    for (int i = 0; i < 6; ++i)
        g.block({-0.48f + 0.16f * float(i), 0.10f, 0.0f}, {-0.48f + 0.16f * float(i) + 0.155f, 2.02f, 0.045f}, 0.005f, plank);
    for (float y : {0.42f, 1.62f}) // strap hinges
        g.block({-0.47f, y, 0.045f}, {0.14f, y + 0.045f, 0.054f}, 0.003f, gunmetal());
    g.block({-0.10f, 1.45f, 0.045f}, {0.10f, 1.53f, 0.058f}, 0.003f, gunmetal()); // the slot he looks through
    lit.face({-0.075f, 1.465f, 0.0595f}, {0.075f, 1.465f, 0.0595f}, {0.075f, 1.475f, 0.0595f}, {-0.075f, 1.475f, 0.0595f}, glow({1.6f, 0.9f, 0.4f}));
    g.bar({{0.36f, 0.98f, 0.045f}, {0.36f, 0.99f, 0.085f}, {0.36f, 1.12f, 0.085f}, {0.36f, 1.13f, 0.045f}}, 0.008f, gunmetal(), 8);
    // A tin-shaded bulb over it on a bent pipe.
    g.bar({{0.0f, 2.52f, 0.0f}, {0.0f, 2.62f, 0.18f}, {0.0f, 2.60f, 0.36f}, {0.0f, 2.50f, 0.40f}}, 0.011f, gunmetal(), 10);
    g.turned({0.0f, 2.40f, 0.40f}, {{0.15f, 0.0f}, {0.155f, 0.004f}, {0.05f, 0.08f}, {0.025f, 0.11f}, {0.0f, 0.11f}}, cloth(l.lacquer, {0.08f, 0.14f, 0.11f}), 28);
    lit.ellipsoid({0.0f, 2.39f, 0.40f}, {0.030f, 0.042f, 0.030f}, {2.6f, 1.7f, 0.8f}, Material::Emissive, 16, 10);
    // Sake crates and a pail by the wall, so it looks like somebody's back door.
    for (int k = 0; k < 2; ++k)
        for (int i = 0; i < 4; ++i)
            g.block({0.80f + 0.02f * float(k), 0.02f + 0.30f * float(k) + 0.068f * float(i), 0.04f}, {1.32f + 0.02f * float(k), 0.075f + 0.30f * float(k) + 0.068f * float(i), 0.40f}, 0.004f, cloth(l.darkWood, {0.80f, 0.60f, 0.40f}));
    g.turned({-0.92f, 0, 0.26f}, {{0.0f, 0.0f}, {0.12f, 0.0f}, {0.155f, 0.27f}, {0.16f, 0.275f}, {0.145f, 0.27f}, {0.115f, 0.03f}, {0.0f, 0.03f}}, cloth(f.tin, {0.8f, 0.8f, 0.8f}), 28);
    m_front = std::make_unique<redline::Mesh>(g.data());
    m_frontLit = std::make_unique<redline::Mesh>(lit.data());
}

std::pair<std::string, std::string> Rooms::hint(const glm::vec3& feet, float hour) const
{
    if (standingAt(feet, m_doors[Den].at, m_doors[Den].out))
        return hour < kDenOpens ? std::pair<std::string, std::string>{"E", "Knock. Nobody answers before nine"} : hour > kDenShuts ? std::pair<std::string, std::string>{"E", "Knock. They've gone home"} : std::pair<std::string, std::string>{"E", "Knock twice, then once"};
    if (standingAt(feet, m_doors[Cards].at, m_doors[Cards].out))
        return {"F", "Upstairs, to the card room"};
    if (standingAt(feet, m_doors[Parlour].at, m_doors[Parlour].out))
        return {"E", hour < kParlourShuts ? "Into the pachinko parlour" : "Shut. They stop at eleven"};
    return {};
}

bool Rooms::use(const glm::vec3& feet, const redline::Window& w, Night& night)
{
    if (m_in >= 0)
        return false;
    if (w.wasKeyPressed(Key::E) && standingAt(feet, m_doors[Den].at, m_doors[Den].out)) {
        if (night.hour < kDenOpens || night.hour > kDenShuts) {
            night.say(night.hour < kDenOpens ? "No answer. Somebody said nine o'clock." : "No answer. The lamp's out.");
            return false;
        }
        enter(Den);
        m_dark = 1.0f;
        night.say("A slot opens, an eye looks at you, and the bar comes up.", 5.0f);
        return true;
    }
    if (w.wasKeyPressed(Key::E) && night.hour < kParlourShuts && standingAt(feet, m_doors[Parlour].at, m_doors[Parlour].out)) {
        enter(Parlour);
        m_dark = 1.0f;
        night.say("Light, smoke, and ten thousand steel balls. Fifteen come back for every one that drops.", 6.0f);
        return true;
    }
    if (w.wasKeyPressed(Key::F) && standingAt(feet, m_doors[Cards].at, m_doors[Cards].out)) {
        enter(Cards);
        m_dark = 1.0f;
        night.say("Up a ladder of a stair. His men have a game going, and he likes you to lose at it.", 6.0f);
        return true;
    }
    return false;
}

// --- Inside ---

void Rooms::restart(uint64_t seed)
{
    m_rooms[Den] = makeDiceDen(m_kit, seed);
    m_rooms[Cards] = makeCardRoom(m_kit, seed);
    m_rooms[Parlour] = makeParlour(m_kit, seed);
    m_purse = {};
    m_in = -1;
    m_sitting = m_leaving = false;
    m_dark = 0.0f;
}

void Rooms::enter(Which w)
{
    m_in = w;
    m_sitting = m_leaving = false;
    const Way in = m_rooms[w]->in();
    stand(in.feet, in.yaw, 0.0f);
}

void Rooms::stand(const glm::vec3& feet, float yaw, float pitch)
{
    m_feet->teleport(feet + apart(m_in));
    m_yaw = yaw;
    m_pitch = pitch;
    m_fall = 0.0f;
    m_sitting = false;
}

void Rooms::show(float seconds, Night& night)
{
    m_rooms[m_in]->show(seconds, night, m_purse);
    m_sitting = true;
    m_lean = 1.0f;
}

glm::vec3 Rooms::feet() const { return m_feet->position() - apart(m_in); }

bool Rooms::atWayOut() const
{
    const Way in = m_rooms[m_in]->in();
    const glm::vec3 d = feet() - in.feet;
    return glm::length(glm::vec2(d.x, d.z)) < 0.9f && glm::dot(facing(m_yaw, 0.0f), facing(in.yaw, 0.0f)) < 0.1f; // turned back to the door
}

Stage Rooms::stage() const
{
    Stage s;
    s.at = m_doors[m_in].at + kSky;
    return s;
}

bool Rooms::update(float dt, const redline::Window& w, const Stage& ship, Night& night)
{
    if (m_in < 0)
        return true;
    Room& room = *m_rooms[m_in];
    m_window = glm::vec2(w.framebufferSize());
    if (m_leaving) {
        if ((m_dark += dt * 2.2f) >= 1.0f) {
            room.leave(night, m_purse);
            const Door& d = m_doors[m_in];
            m_back = {d.at + d.out * 1.2f + glm::vec3(0, 0.02f, 0), std::atan2(d.out.x, -d.out.z)};
            m_in = -1;
            m_leaving = false;
            m_dark = 0.0f;
            return false;
        }
    } else
        m_dark = std::max(0.0f, m_dark - dt * 1.6f);

    if (m_in == Den && !m_leaving && night.hour > kDenShuts && (!m_sitting || room.mayLeave())) {
        m_sitting = false;
        m_leaving = true;
        night.say("\"That's the night. Out by ones and twos, and nobody runs.\"", 6.0f);
    }
    if (m_in == Parlour && !m_leaving && night.hour > kParlourShuts) {
        m_sitting = false;
        m_leaving = true;
        night.say("The lights blink twice. Eleven o'clock, and everybody out.", 6.0f);
    }
    const size_t heard = night.cues.size();
    if (m_sitting) {
        m_lean = std::min(1.0f, m_lean + dt * 1.8f);
        const Table::Seat seat = room.seat();
        Hands h;
        h.eye = seat.eye;
        const glm::vec3 f = glm::normalize(seat.look - seat.eye), r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0))), u = glm::cross(r, f);
        h.pointer = w.cursorPosition() / glm::max(m_window, glm::vec2(1.0f)) * 2.0f - 1.0f;
        const float tall = std::tan(radians(seat.fov) * 0.5f);
        h.ray = glm::normalize(f + r * (h.pointer.x * tall * m_window.x / std::max(m_window.y, 1.0f)) - u * (h.pointer.y * tall));
        h.click = w.wasMousePressed(redline::MouseButton::Left);
        h.rightClick = w.wasMousePressed(redline::MouseButton::Right);
        h.act = w.wasKeyPressed(Key::Space);
        h.actHeld = w.isKeyDown(Key::Space) || w.isMouseDown(redline::MouseButton::Left);
        constexpr Key num[] = {Key::Num1, Key::Num2, Key::Num3, Key::Num4};
        for (int i = 0; i < 4; ++i)
            h.key[i] = w.wasKeyPressed(num[i]);
        h.scroll = w.scrollDelta();
        room.play(h, night, m_purse);
        if (w.wasKeyPressed(Key::E)) {
            if (room.mayLeave())
                m_sitting = false;
            else
                night.say("Your money's down. See it out.");
        }
    } else if (!m_leaving) {
        if (w.isCursorCaptured()) {
            m_yaw += w.mouseDelta().x * 0.0022f;
            m_pitch = std::clamp(m_pitch - w.mouseDelta().y * 0.0022f, -1.4f, 1.4f);
        }
        const glm::vec3 ahead = facing(m_yaw, 0.0f), side{-ahead.z, 0, ahead.x};
        glm::vec3 go = ahead * float(int(w.isKeyDown(Key::W)) - int(w.isKeyDown(Key::S))) + side * float(int(w.isKeyDown(Key::D)) - int(w.isKeyDown(Key::A)));
        if (glm::length(go) > 0.01f)
            go = glm::normalize(go) * 1.5f;
        m_fall = m_feet->onGround() ? -0.5f : m_fall - kG * dt;
        m_feet->update(dt, go + glm::vec3(0, m_fall, 0));
        m_bob += glm::length(glm::vec2(go.x, go.z)) * dt;
        m_lean = 0.0f;
        if (w.wasKeyPressed(Key::E)) {
            if (atWayOut())
                m_leaving = true;
            else if (room.atMat(feet()))
                m_sitting = true;
        }
    }
    room.step(dt, night, m_purse, m_sitting);
    m_physics.step(dt);
    // Cues are placed in the ship's frame, wherever you are (Soundscape::hear).
    const Stage s = stage();
    for (size_t i = heard; i < night.cues.size(); ++i)
        night.cues[i].at = glm::transpose(ship.turn) * (s.world(night.cues[i].at) - ship.at);
    return true;
}

Eye Rooms::draw(std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones, float seconds) const
{
    Stage s = stage();
    s.out = &out;
    s.lights = &lights;
    s.bones = &bones;
    const Room& room = *m_rooms[m_in];
    Eye e;
    glm::vec3 at = feet() + glm::vec3(0, 1.60f + 0.016f * std::sin(m_bob * 4.4f), 0), f = facing(m_yaw, m_pitch);
    if (m_sitting) {
        const Table::Seat seat = room.seat();
        const float k = glm::smoothstep(0.0f, 1.0f, m_lean);
        at = glm::mix(at, seat.eye, k);
        f = glm::normalize(glm::mix(f, glm::normalize(seat.look - seat.eye), k));
        e.fov = glm::mix(e.fov, seat.fov, k);
    }
    e.at = s.world(at + room.shake());
    e.forward = f;
    room.draw(s, m_people, e.at, seconds);
    return e;
}

void Rooms::hud(Hud& h, const Night& night) const
{
    const Room& room = *m_rooms[m_in];
    if (m_sitting) {
        room.hud(h, night, m_purse);
        return;
    }
    h.disc({h.width() * 0.5f, 540.0f}, 2.5f, Hud::kCream.withAlpha(0.6f));
    if (atWayOut())
        h.keys({{"E", "Out to the street"}});
    else if (room.atMat(feet()))
        h.keys({{"E", room.game()}});
}

void Rooms::drawDoors(const glm::vec3& eye, float hour, float seconds, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    const Door& d = m_doors[Den];
    if (glm::distance(eye, d.at) > 120.0f)
        return;
    Stage s;
    s.turn = glm::mat3(glm::cross(glm::vec3(0, 1, 0), d.out), glm::vec3(0, 1, 0), d.out);
    s.at = d.at;
    s.out = &out;
    s.lights = &lights;
    s.bones = &bones;
    s.put(m_front.get(), glm::vec3(0.0f));
    if (hour < kDenOpens || hour > kDenShuts)
        return;
    s.put(m_frontLit.get(), glm::vec3(0.0f));
    s.lamp({0.0f, 2.30f, 0.45f}, glm::vec3(1.0f, 0.66f, 0.32f) * 2.6f, 5.0f);
    Person lookout;
    lookout.dress = Dress::Labourer;
    lookout.at = {-1.45f, 0, 0.55f};
    lookout.yaw = 0.5f;
    lookout.seed = 4127;
    m_people.draw(s, lookout, eye, seconds);
}

} // namespace deck::rooms
