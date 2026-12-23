#include "showroom/NeonRoom.h"

#include "redline/Mesh.h"
#include "redline/MeshBuilder.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sandbox::showroom {

namespace {
using namespace redline;

constexpr float kPi = 3.14159265f;
// The vehicle's nose points toward the camera's left, about 38 degrees off the tunnel (the picture).
constexpr float kHeading = -0.67f;
// The camera's own resting place: a touch right of the tunnel's axis, low, looking a little down.
constexpr float kRestYaw = 0.05f;
constexpr float kRestPitch = 0.085f;

uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
float rand01(uint32_t& seed)
{
    seed = hash(seed + 0x9e3779b9U);
    return float(seed & 0xffffff) / float(0xffffff);
}

// One run of a frame (a leg or the top), bent by hand: a few millimetres to a
// couple of centimetres off true along its length, smooth, never kinked.
void wobblyRun(std::vector<glm::vec3>& pts, const glm::vec3& a, const glm::vec3& b, float amount, uint32_t& seed,
               bool skipFirst)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    const int n = std::max(2, int(len / 0.45f));
    // Two gentle bows across the run, each its own size and phase (in the sign's plane: x/y).
    const glm::vec3 across = std::abs(d.x) > std::abs(d.y) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const float a1 = (rand01(seed) - 0.5f) * 2.0f * amount, a2 = (rand01(seed) - 0.5f) * amount;
    const float p2 = rand01(seed) * kPi;
    const float depth = (rand01(seed) - 0.5f) * amount * 2.0f;
    for (int i = skipFirst ? 1 : 0; i <= n; ++i) {
        const float t = float(i) / float(n);
        const float env = std::sin(t * kPi); // the corners stay put
        glm::vec3 p = a + d * t;
        p += across * (a1 * env + a2 * std::sin(t * 2.0f * kPi + p2) * env);
        p.z += depth * env;
        pts.push_back(p);
    }
}

// A quad facing the inside of the room (normal `n`), split into a grid so a colour
// ramp across it reads smoothly. `shade(u, v)` gives each corner's colour (sRGB).
template <class Shade>
void gridQuad(MeshBuilder& b, const glm::vec3& origin, const glm::vec3& du, const glm::vec3& dv, const glm::vec3& n,
              int cells, Material material, Shade shade, float uvx = 0.0f)
{
    const uint32_t first = uint32_t(b.vertexCount());
    for (int j = 0; j <= cells; ++j)
        for (int i = 0; i <= cells; ++i) {
            const float u = float(i) / float(cells), v = float(j) / float(cells);
            Vertex vx{};
            vx.position = origin + du * u + dv * v;
            vx.normal = n;
            vx.color = shade(u, v);
            vx.material = float(material);
            vx.uv = glm::vec2(uvx, 0.0f);
            vx.layer = -1.0f;
            b.vertex(vx);
        }
    const bool flip = glm::dot(glm::cross(du, dv), n) < 0.0f;
    for (int j = 0; j < cells; ++j)
        for (int i = 0; i < cells; ++i) {
            const uint32_t a = first + uint32_t(j * (cells + 1) + i), bb = a + 1, c = a + uint32_t(cells + 1), d = c + 1;
            if (flip) {
                b.addTriangle(a, c, bb);
                b.addTriangle(bb, c, d);
            } else {
                b.addTriangle(a, bb, c);
                b.addTriangle(bb, d, c);
            }
        }
}
} // namespace

glm::vec3 mintColor() { return {0.42f, 1.0f, 0.78f}; }
glm::vec3 pinkColor() { return {0.86f, 0.42f, 1.0f}; }

NeonRoom::NeonRoom() : m_signs(std::make_unique<neon::SignSet>())
{
    frameWhole();
    snap();
}
NeonRoom::~NeonRoom() = default;

glm::quat NeonRoom::heading() const { return glm::angleAxis(kHeading, glm::vec3(0, 1, 0)); }

void NeonRoom::setSubject(const glm::vec3& halfExtents, const glm::vec3& center)
{
    const bool same = glm::length(halfExtents - m_half) < 0.01f && glm::length(center - m_center) < 0.01f;
    m_half = glm::max(halfExtents, glm::vec3(0.2f));
    m_center = center;
    // The room is laid out for a big car (about 5.2 m long, 2 m wide); a semi or a
    // plane gets a bigger one, in steps, so flicking through cars rebuilds nothing.
    const float size = std::max({m_half.z * 2.0f / 5.2f, m_half.x * 2.0f / 2.2f, m_half.y * 2.0f / 2.4f});
    m_scale = std::max(1.0f, std::ceil(size * 4.0f - 0.25f) / 4.0f);
    // The frames are sized to the vehicle as in the picture (a semi: frames about 1.5 times its
    // height and twice its length), never smaller than a car's, in 25 cm steps so cars of about
    // one size share one tunnel (flicking through them rebuilds nothing).
    auto step = [](float v) { return std::round(v * 4.0f) / 4.0f; };
    const float len = 2.0f * m_half.z, tall = m_center.y + m_half.y;
    const float w = step(std::max(2.35f * len, 9.5f)), h = step(std::max(1.8f * tall, 3.6f));
    // The tunnel starts just behind the vehicle (seen at about 38 degrees, its corner reaches back
    // this far), the frames about a fifth of their width apart.
    const float back = step(m_half.z * 0.80f + m_half.x * 0.65f + 0.6f);
    m_tunnel = glm::vec4(w, h, step(0.19f * w), back);
    if (!same)
        frameWhole();
}

void NeonRoom::frameWhole()
{
    // From low at the front three-quarter, far enough that the whole vehicle fits with room round it.
    const float radius = std::sqrt(m_half.x * m_half.x + m_half.z * m_half.z + 0.25f * m_half.y * m_half.y);
    // A long truck is shot closer and lower, the way a truck is photographed: it fills the frame
    // and towers over the lens (its rear axles may run near the edge; the cab is what's on show).
    const float longness = glm::smoothstep(3.2f, 5.5f, m_half.z); // 0 for a car, 1 for a tractor unit and up
    m_want.target = glm::vec3(0.0f, std::max(m_center.y * glm::mix(0.82f, 0.62f, longness), 0.45f), m_center.z);
    m_want.distance = std::max(radius / std::tan(m_fovY * 0.5f) * glm::mix(1.05f, 0.80f, longness), 4.2f);
    m_want.yaw = kRestYaw;
    m_want.pitch = glm::mix(kRestPitch, 0.03f, longness);
}

void NeonRoom::orbit(float yaw, float pitch)
{
    m_want.yaw += yaw;
    m_want.pitch = std::clamp(m_want.pitch + pitch, -0.02f, 1.2f);
}

void NeonRoom::zoom(float factor)
{
    const float radius = std::sqrt(m_half.x * m_half.x + m_half.z * m_half.z);
    m_want.distance = std::clamp(m_want.distance * factor, 0.9f, std::max(radius * 6.0f, 8.0f));
}

void NeonRoom::focus(const glm::vec3& point, float distance, float yaw, float pitch)
{
    m_want.target = point;
    m_want.distance = distance;
    m_want.yaw = kHeading + yaw;
    m_want.pitch = pitch;
}

void NeonRoom::snap() { m_now = m_want; }

void NeonRoom::update(float dt)
{
    // Ease in like a dolly on a track: fast at first, settling softly (about 0.35 s).
    const float k = 1.0f - std::exp(-std::max(dt, 0.0f) * 7.5f);
    m_now.target += (m_want.target - m_now.target) * k;
    m_now.distance += (m_want.distance - m_now.distance) * k;
    float dy = m_want.yaw - m_now.yaw;
    while (dy > kPi) dy -= 2.0f * kPi;
    while (dy < -kPi) dy += 2.0f * kPi;
    m_now.yaw += dy * k;
    m_now.pitch += (m_want.pitch - m_now.pitch) * k;
}

glm::vec3 NeonRoom::eyeFor(const Orbit& o) const
{
    const glm::vec3 t = spot() + heading() * o.target;
    const glm::vec3 dir(std::cos(o.pitch) * std::sin(o.yaw), std::sin(o.pitch), std::cos(o.pitch) * std::cos(o.yaw));
    glm::vec3 eye = t + dir * o.distance;
    eye.y = std::max(eye.y, spot().y + 0.25f); // never under the floor
    return eye;
}

glm::vec3 NeonRoom::cameraPosition() const { return eyeFor(m_now); }

CameraView NeonRoom::view(float aspect) const
{
    const glm::vec3 eye = eyeFor(m_now);
    const glm::vec3 t = spot() + heading() * m_now.target;
    CameraView v;
    v.position = eye;
    v.view = glm::lookAt(eye, t, glm::vec3(0, 1, 0));
    v.projection = glm::perspective(m_fovY, aspect, 0.08f, 400.0f * m_scale);
    // A shifted lens (not a turned camera): the vehicle sits in the half of the
    // screen the menu leaves free, with its lines still upright and true.
    const float shift = m_side == MenuSide::Right ? 0.30f : m_side == MenuSide::Left ? -0.30f : 0.0f;
    v.projection[2][0] += shift;
    return v;
}

void NeonRoom::build()
{
    const float s = m_scale;
    m_signs->clear();
    // --- The frames: a tunnel of equal rectangles, evenly spaced, starting just behind the
    // vehicle and running back along the camera's view (the picture's frames are all one
    // size: perspective does the shrinking), mint and pink-purple in turn.
    const glm::mat4 room = glm::translate(glm::mat4(1.0f), spot());
    const float w = m_tunnel.x, h = m_tunnel.y, spacing = m_tunnel.z;
    const float zStart = -m_tunnel.w;
    uint32_t seed = 0x5eed1e55u;
    for (size_t i = 0; i < m_frames; ++i) {
        const float z = zStart - spacing * float(i);
        const float x = 0.0f; // the tunnel runs a touch right of the vehicle, as the camera looks down it
        neon::Sign sign;
        sign.transform = glm::translate(room, glm::vec3(x, 0.0f, z));
        sign.onHour = sign.offHour = 0.0f; // always on
        sign.onTheGrid = false;
        const bool mint = (i % 2) == 0;
        const float wob = 0.03f * s;
        // Three runs, each its own group so each throws its own line light (legs light the
        // floor in long streaks, the top lights the roof of the vehicle).
        const glm::vec3 bl(-w * 0.5f, 0.0f, 0.0f), tl(-w * 0.5f, h, 0.0f), tr(w * 0.5f, h, 0.0f), br(w * 0.5f, 0.0f, 0.0f);
        const glm::vec3 runs[3][2] = {{bl, tl}, {tl, tr}, {tr, br}};
        for (int r = 0; r < 3; ++r) {
            neon::Tube tube;
            wobblyRun(tube.points, runs[r][0], runs[r][1], wob, seed, false);
            // Thick studio tube (about 5 cm across): one even, solid line even on the far frames,
            // never thinner than a pixel (thin glass broke up into beads and gaps there).
            tube.radius = 0.026f * std::sqrt(s);
            tube.gas = mint ? neon::Gas::Turquoise : neon::Gas::Pink;
            tube.colorOverride = mint ? mintColor() : pinkColor();
            tube.brightness = 0.4f;
            tube.group = uint32_t(r);
            tube.seed = hash(uint32_t(i * 3 + r));
            sign.tubes.push_back(std::move(tube));
        }
        m_signs->add(sign);
    }

    if (m_shell && m_builtScale == s) {
        m_builtTunnel = m_tunnel; // only the frames changed
        return;
    }
    // --- The shell: walls and ceiling far out in the dark, a deep navy that's a shade
    // lighter low down behind the tunnel (where the frames' light would pool) and falls
    // off to near black above and at the sides.
    {
        MeshBuilder b;
        const glm::vec3 o = spot();
        const float X = 70.0f * s, Zb = -55.0f * s, Zf = 45.0f * s, H = 38.0f * s;
        const glm::vec3 navy(0.0150f, 0.0200f, 0.0420f), deep(0.0085f, 0.0110f, 0.0240f);
        // Each wall a touch lighter right at its foot, the tone of the dark far floor there, so
        // floor and wall meet without a line (a photo stage's curved backdrop, seen from afar).
        auto foot = [](float v) { return glm::vec3(1.0f) + glm::vec3(1.6f, 0.8f, 0.0f) * std::exp(-v * 16.0f); };
        auto wallShade = [&](float u, float v) {
            const float c = 1.0f - std::abs(u - 0.55f) * 1.6f;
            const float low = 1.0f - v;
            return glm::mix(deep, navy, std::clamp(c * (0.35f + 0.65f * low), 0.0f, 1.0f)) * foot(v);
        };
        const int cells = 24;
        // Back wall (facing +Z), sides, front wall behind the camera, ceiling.
        gridQuad(b, o + glm::vec3(-X, 0.0f, Zb), {2.0f * X, 0, 0}, {0, H, 0}, {0, 0, 1}, cells, Material::Emissive, wallShade);
        gridQuad(b, o + glm::vec3(-X, 0.0f, Zf), {0, 0, Zb - Zf}, {0, H, 0}, {1, 0, 0}, cells, Material::Emissive,
                 [&](float, float v) { return glm::mix(deep, navy, 0.45f * (1.0f - v)) * foot(v); });
        gridQuad(b, o + glm::vec3(X, 0.0f, Zb), {0, 0, Zf - Zb}, {0, H, 0}, {-1, 0, 0}, cells, Material::Emissive,
                 [&](float, float v) { return glm::mix(deep, navy, 0.45f * (1.0f - v)) * foot(v); });
        gridQuad(b, o + glm::vec3(X, 0.0f, Zf), {-2.0f * X, 0, 0}, {0, H, 0}, {0, 0, -1}, cells, Material::Emissive,
                 [&](float, float) { return deep; });
        gridQuad(b, o + glm::vec3(-X, H, Zb), {2.0f * X, 0, 0}, {0, 0, Zf - Zb}, {0, -1, 0}, cells, Material::Emissive,
                 [&](float, float) { return deep * 0.7f; });
        m_shell = std::make_unique<Mesh>(b.data());
    }
    // --- The floor: dark grey polished resin under a clear coat,
    // so the tubes and the vehicle mirror in it, softened and stretched toward the camera.
    {
        MeshBuilder b;
        const glm::vec3 o = spot();
        const float X = 70.0f * s, Zb = -55.0f * s, Zf = 45.0f * s;
        // (Material::Paint with uv.x = 2: its own colour under a deep clear coat, no flake.)
        // Lit grey round the vehicle, fading into the room's navy dark well before the walls, so
        // there's no line where the floor meets them.
        auto floorShade = [&](float u, float v) {
            const glm::vec2 at(-X + 2.0f * X * u, Zf + (Zb - Zf) * v);
            // Behind the vehicle it darkens sooner (toward the tunnel's far end), so the floor reads
            // as a pool of light round the vehicle rather than a flat grey sheet.
            const float r = glm::length(at * glm::vec2(1.0f, at.y < 0.0f ? 3.0f : 0.8f)) / s;
            return glm::mix(glm::vec3(0.21f, 0.235f, 0.31f), glm::vec3(0.010f, 0.012f, 0.026f), glm::smoothstep(2.5f, 14.0f, r));
        };
        gridQuad(b, o + glm::vec3(-X, 0.0f, Zf), {2.0f * X, 0, 0}, {0, 0, Zb - Zf}, {0, 1, 0}, 48, Material::Paint, floorShade, 2.0f);
        m_floor = std::make_unique<Mesh>(b.data());
        // What the reflection probe sees of it: the same floor, matte. (A mirror floor seen in the
        // probe would mirror the probe itself, frame after frame: a feedback that floods it white.)
        MeshBuilder m;
        gridQuad(m, o + glm::vec3(-X, 0.0f, Zf), {2.0f * X, 0, 0}, {0, 0, Zb - Zf}, {0, 1, 0}, 16, Material::Plain,
                 [&](float, float) { return glm::vec3(0.035f, 0.036f, 0.042f); });
        m_floorProbe = std::make_unique<Mesh>(m.data());
        // The walls and ceiling cast no shadow (they'd shade the whole stage from the key light).
        MeshBuilder z;
        gridQuad(z, o + glm::vec3(0.0f, -40.0f * s, 0.0f), {0.001f, 0, 0}, {0, 0, 0.001f}, {0, 1, 0}, 1, Material::Plain,
                 [&](float, float) { return glm::vec3(0.0f); });
        m_noShadow = std::make_unique<Mesh>(z.data());
    }
    m_builtScale = s;
    m_builtTunnel = m_tunnel;
}

void NeonRoom::draw(float time, std::vector<MeshInstance>& instances, std::vector<LocalLight>& lights)
{
    if (!m_shell || m_builtScale != m_scale || m_builtTunnel != m_tunnel)
        build();
    const size_t firstLight = lights.size();
    instances.push_back({m_shell.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
    instances.back().shadowMesh = m_noShadow.get();
    instances.back().shadowMeshEverywhere = true;
    instances.push_back({m_floor.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
    instances.back().shadowMesh = m_floorProbe.get();
    instances.back().shadowMeshEverywhere = true;
    neon::DrawContext ctx;
    ctx.viewPos = cameraPosition();
    ctx.time = time;
    ctx.hour = 22.0f;
    ctx.darkness = 1.0f;
    ctx.meshDistance = 1000.0f * m_scale;
    ctx.lightDistance = 1000.0f * m_scale;
    m_signs->draw(ctx, instances, lights);
    // The tubes' line lights. The legs' reach far along the floor, so their streaks fade out
    // slowly toward the camera instead of stopping short with a hard end.
    for (size_t k = firstLight; k < lights.size(); ++k) {
        lights[k].radius *= 2.4f * std::sqrt(m_scale);
        // The tops throw no light of their own: in the picture only the legs streak the floor,
        // and the tops' glints (even dimmed) stacked up into bright bars across the near floor.
        // The studio lights do the vehicle's roof.
        const bool top = std::abs(lights[k].lineHalf.y) < std::abs(lights[k].lineHalf.x);
        lights[k].color *= top ? 0.0f : 0.55f;
        // A leg's light starts a little up the tube: right by its foot the floor sees the tube's
        // bottom edge-on (lit at a grazing angle: nothing), which left a dark gap between each
        // tube and its streak; lit from a touch higher, the streak runs right up to the tube.
        if (!top) {
            const glm::vec3 a = lights[k].position - lights[k].lineHalf, b = lights[k].position + lights[k].lineHalf;
            glm::vec3 lo = a.y < b.y ? a : b;
            const glm::vec3 hi = a.y < b.y ? b : a;
            lo.y = std::max(lo.y, spot().y + 0.35f * std::sqrt(m_scale));
            lights[k].position = 0.5f * (lo + hi);
            lights[k].lineHalf = 0.5f * (hi - lo);
        }
    }
    // A photo stage's soft boxes, sized to the vehicle: one high in front of the nose, one off
    // the side the camera sees, one overhead, all white, so the paint shows its true colour,
    // the front is lit edge to edge and the chrome catches them. The key "sun" (environment())
    // adds the crisp shadow under it. Plus a cool and a warm fill low on either side, the
    // colours of the tubes, for the rims.
    const glm::vec3 o = spot();
    const float s = m_scale;
    const glm::quat q = heading();
    const glm::vec3 nose = q * glm::vec3(0, 0, 1), side = q * glm::vec3(1, 0, 0);
    const float len = std::max(m_half.z, 2.2f), wide = std::max(m_half.x, 0.9f), tall = std::max(m_center.y + m_half.y, 1.3f);
    const glm::vec3 aim = o + glm::vec3(0.0f, tall * 0.5f, 0.0f);
    auto softBox = [&](const glm::vec3& at, float strength) {
        LocalLight l;
        l.position = at;
        l.direction = glm::normalize(aim - at);
        l.cosOuter = 0.45f; // a wide, soft-edged cone (a big diffuser)
        l.cosInner = 0.88f;
        const float d = glm::length(aim - at);
        l.radius = d * 1.7f; // dies away past the vehicle: the floor behind stays dark
        l.color = glm::vec3(1.0f, 0.98f, 0.96f) * strength * d * d;
        lights.push_back(l);
    };
    softBox(o + nose * (len + 3.2f * s) + glm::vec3(0.0f, tall + 1.2f * s, 0.0f) - side * (0.8f * s), 3.6f);
    softBox(o + side * (wide + 3.6f * s) + nose * (0.4f * len) + glm::vec3(0.0f, tall * 0.8f + 0.6f * s, 0.0f), 1.5f);
    softBox(o + glm::vec3(0.0f, tall + 3.5f * s, 0.0f) + nose * 0.6f, 1.2f);
    // A strip light (a long, narrow soft box) high behind the vehicle as the camera sees it, across
    // the view: the bonnet, roof and boot mirror it as one long soft highlight from end to end,
    // which is what gives dark paint its shape. Its reach stops short of the floor in front of the
    // vehicle (where the floor would mirror it), so it leaves no bar of light there.
    {
        const glm::vec3 bonnet = o + nose * (0.7f * len) + glm::vec3(0.0f, 0.6f * tall, 0.0f);
        for (int k = 0; k < 2; ++k) {
            LocalLight l;
            l.position = o + glm::vec3(0.0f, (k == 0 ? 2.0f : 3.2f) * s + 0.4f * tall, -(len + 4.5f * s));
            l.lineHalf = glm::vec3(len + 3.0f * s, 0.0f, 0.0f);
            // Just reaches the bonnet: not the floor in front of the vehicle, which would mirror it.
            l.radius = glm::length(bonnet - l.position) + 0.4f * s;
            l.color = glm::vec3(1.0f, 0.99f, 0.98f) * 7.0f * s; // the paint's colour still shows through
            lights.push_back(l);
        }
    }
    // The tubes' colours pooled low under the vehicle: mint at the nose, pink along the side.
    LocalLight under;
    under.position = o + nose * (len + 0.6f) + glm::vec3(0.0f, 0.3f, 0.0f);
    under.radius = 5.5f * s; // wide and faint: a wash under it, not a spot
    under.color = mintColor() * 0.8f * s;
    lights.push_back(under);
    under.position = o + side * (wide + 0.7f) - nose * (0.3f * len) + glm::vec3(0.0f, 0.3f, 0.0f);
    under.color = pinkColor() * 0.8f * s;
    lights.push_back(under);
    LocalLight cool;
    cool.position = o + glm::vec3(-4.5f, 1.0f, 2.5f) * s;
    cool.radius = 7.5f * s;
    cool.color = mintColor() * 3.5f * s;
    lights.push_back(cool);
    LocalLight warm;
    warm.position = o + glm::vec3(4.0f, 0.8f, -0.5f) * s;
    warm.radius = 7.5f * s;
    warm.color = pinkColor() * 2.5f * s;
    lights.push_back(warm);
    m_lastLights = lights.size() - firstLight;
}

Environment NeonRoom::environment(const Environment& base) const
{
    // A clean environment (no weather, snow, leaves, water or street grid), on the game's clock.
    Environment e;
    e.time = base.time;
    e.grade = base.grade;
    // The key: from high in front of the nose, as a photo stage's main light, for a crisp shadow
    // under the vehicle and an even light over its front and top.
    const glm::vec3 nose = heading() * glm::vec3(0, 0, 1);
    e.sunDirection = glm::normalize(nose * 0.55f + glm::vec3(0.25f, 0.85f, 0.35f));
    e.sunColor = glm::vec3(1.0f, 0.98f, 0.96f);
    e.sunIntensity = 0.15f;
    // What the paint and chrome reflect (no probe in here): the stage's lit ceiling of soft boxes
    // overhead, falling to the room's navy dark at the horizon. The floor, seen low, mirrors the
    // dark, so it fades away from the camera.
    e.skyZenith = glm::vec3(0.06f, 0.062f, 0.072f);
    e.skyHorizon = glm::vec3(0.002f, 0.003f, 0.008f);
    e.groundBounce = glm::vec3(0.03f, 0.03f, 0.04f);
    e.ambientIntensity = 0.5f;
    e.fogDensity = 0.0f;
    e.fogEnd = 0.0f;
    e.exposure = 1.5f;
    e.exposureKey = 0.16f;
    e.nightLights = 1.0f;
    e.cloudCover = 0.0f;
    e.cloudDensity = 0.0f;
    return e;
}

} // namespace sandbox::showroom
