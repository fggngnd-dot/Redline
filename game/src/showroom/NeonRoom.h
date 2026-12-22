#pragma once
// The neon room: the backdrop of every vehicle menu (customizing a vehicle, the
// dev menu, picking a vehicle to spawn). vvslov's picture, 12-22: a near-black
// navy hall, a tunnel of hand-bent neon frames going back (mint and pink-purple
// in turn, each a little smaller and a little wobbly), a dark glossy floor that
// throws their light back in long soft streaks, and the vehicle parked in the
// middle, lit by the tubes, seen from a low three-quarter front.
//
// It is real 3D: the frames are neon tubes (redline/Neon.h) with their own line
// lights, so the paint, chrome and glass pick them up, and the camera can orbit
// the vehicle and move in on the part being changed. The room is built once and
// shared; it stands far off the map (nothing of the city is drawn while it shows)
// and sizes itself to the vehicle, from a motorbike to a semi, a boat or a plane.
#include "redline/Neon.h"
#include "redline/Renderer.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <memory>
#include <vector>

namespace redline {
class Mesh;
}

namespace sandbox::showroom {

// Where the room stands: high over the middle of the map (above the tallest
// tower). Nothing of the world is drawn while the room shows, so it only has to
// be near the origin: far out (tens of km) the shaders' float maths gets coarse
// enough to break the lights into blocks and dull the tubes' glow.
inline constexpr glm::vec3 kRoomOrigin{0.0f, 2.0f, 0.0f};

// Which side of the screen the menu panel takes (the vehicle is framed in the rest).
enum class MenuSide { None, Left, Right };

// The room's two neon colours (linear rgb, at a tube's full brightness).
glm::vec3 mintColor();
glm::vec3 pinkColor();

class NeonRoom {
public:
    NeonRoom();
    ~NeonRoom();
    NeonRoom(const NeonRoom&) = delete;
    NeonRoom& operator=(const NeonRoom&) = delete;

    // The vehicle on show: its body box (half sizes and centre, in its own frame:
    // +Z forward, +Y up, origin on the ground between the wheels). The room grows
    // for big vehicles (frames, floor, camera distance); flicking between cars of
    // one size moves nothing.
    void setSubject(const glm::vec3& halfExtents, const glm::vec3& center);
    float scale() const { return m_scale; }

    // Where the vehicle stands and which way it faces (its nose toward the camera's left).
    glm::vec3 spot() const { return kRoomOrigin; }
    glm::quat heading() const;

    // --- The camera ---
    void setMenuSide(MenuSide side) { m_side = side; }
    // Turn round the vehicle (radians) and tilt; zoom multiplies the distance.
    void orbit(float yaw, float pitch);
    void zoom(float factor);
    // Move in on a part: `point` in the vehicle's frame, from `distance` metres, at
    // `yaw` round from the nose (0 = straight at the front, +pi/2 = its left side)
    // and `pitch` above level (radians).
    void focus(const glm::vec3& point, float distance, float yaw, float pitch);
    // Back to the three-quarter view of the picture.
    void frameWhole();
    // The camera eases toward where it was sent; snap() puts it there now (on opening).
    void snap();
    void update(float dt);
    redline::CameraView view(float aspect) const;
    glm::vec3 cameraPosition() const;

    // --- Drawing ---
    // Adds the room (backdrop, floor, the frames' glass and their light, the studio
    // lights) to the frame. The first call builds the meshes (main thread, renderer up).
    void draw(float time, std::vector<redline::MeshInstance>& instances, std::vector<redline::LocalLight>& lights);
    // The light in the room: no sky, no sun disc, no fog or weather; a dim navy ambient.
    redline::Environment environment(const redline::Environment& base) const;

    // For tests and the shot list: how many frames (tunnel arches) and lights it drew last time.
    int frameCount() const { return int(m_frames); }
    size_t lastLights() const { return m_lastLights; }

private:
    struct Orbit {
        glm::vec3 target{0.0f}; // vehicle frame
        float distance = 8.0f;
        float yaw = 0.0f, pitch = 0.0f;
    };
    void build();
    glm::vec3 eyeFor(const Orbit& o) const;

    float m_scale = 1.0f;
    float m_builtScale = 0.0f;
    glm::vec4 m_tunnel{9.0f, 3.3f, 1.75f, 3.0f}; // the frames: width, height, spacing, how far behind the vehicle they start
    glm::vec4 m_builtTunnel{0.0f};
    glm::vec3 m_half{1.0f, 0.7f, 2.3f}, m_center{0.0f, 0.75f, 0.0f};
    MenuSide m_side = MenuSide::None;
    Orbit m_want, m_now;
    float m_fovY = 0.62f;
    size_t m_frames = 10;
    size_t m_lastLights = 0;

    std::unique_ptr<redline::Mesh> m_shell;  // backdrop walls and ceiling
    std::unique_ptr<redline::Mesh> m_floor;  // the glossy floor
    std::unique_ptr<redline::Mesh> m_floorProbe; // ... as the reflection probe sees it (matte)
    std::unique_ptr<redline::Mesh> m_noShadow;   // the shell's shadow: nothing (one speck out of sight)
    std::unique_ptr<redline::neon::SignSet> m_signs;
};

} // namespace sandbox::showroom
