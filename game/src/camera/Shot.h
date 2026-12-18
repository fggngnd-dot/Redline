#pragma once
// A cinematic shot, as a mission script asks for it (`shot ...`, see
// story/MissionScript.h) and as the mission system resolves it each frame:
// where the people and cars in it stand right now. The camera director
// (CinematicCamera) turns it into a camera that an operator moves.

#include <glm/vec3.hpp>

#include <cstdint>

namespace sandbox::cam {

// What the camera is carried on. Each moves its own way (CinematicCamera.cpp: kRigs).
enum class Rig { Handheld, Steadicam, Dolly, Crane, Mount, Tripod };

enum class ShotKind {
    Wide,   // from a fixed spot (a marker), looking at someone; may rise, push in or pull out
    Single, // one person, close, over another's shoulder
    Two,    // two people in frame
    Follow, // walks behind someone (Steadicam) or drives beside a car (`side`)
    Mount,  // locked to a car: hood, door or bumper
    Long,   // a long lens from far away (a spy's or a news camera's view)
    Pov,    // through someone's eyes
    Play,   // back to the playable camera
};

enum class MountPoint { Hood, Door, Bumper };

// Something in the shot, where it is this frame.
struct Subject {
    bool valid = false;
    glm::vec3 feet{0.0f}; // feet, or the middle of a car on the ground
    float yaw = 0.0f;     // facing: (sin yaw, 0, cos yaw)
    float eye = 1.62f;    // eye height above `feet` (a person standing; a car's driver ~1.1)
    bool car = false;
    glm::vec3 velocity{0.0f};
    glm::vec3 head() const { return feet + glm::vec3(0.0f, eye, 0.0f); }
};

struct ShotSpec {
    ShotKind kind = ShotKind::Play;
    Rig rig = Rig::Handheld;
    float mm = 35.0f;      // focal length on a Super 35 sensor (14 mm tall at 16:9)
    float fstop = 0.0f;    // 0: the rig's usual (wide open on close lenses)
    float rise = 0.0f;     // metres up over the shot (crane)
    float push = 0.0f;     // metres toward the subject over the shot (negative: pull out)
    float side = 0.0f;     // Follow on a car: -1 left, +1 right, 0 behind
    float blend = 0.0f;    // seconds to glide from the last shot (0 = a cut)
    float length = 6.0f;   // seconds the move (rise/push) takes
    bool late = false;     // the operator finds the subject a beat late
    MountPoint mount = MountPoint::Hood;
};

// One frame of a shot: the spec plus where everything is.
struct ShotFrame {
    ShotSpec spec;
    uint32_t serial = 0;  // changes on every new shot (a cut or a blend starts)
    uint32_t scene = 0;   // changes on every new cutscene (the 180-degree line is picked again)
    float age = 0.0f;     // seconds since the shot started
    Subject a, b;         // who it's on (b: over whose shoulder / the second of a two-shot)
    Subject look;         // where a Wide/Long/Pov looks (defaults to a)
    Subject focus;        // who is sharp (defaults to a)
    glm::vec3 from{0.0f}; // Wide/Long: where the camera stands (a marker)
    bool hasFrom = false;
    bool cutscene = false; // inside `cutscene` ... `cutscene end` (bars, grain, depth of field)
};

} // namespace sandbox::cam
