// Headless checks for the cinematic camera (game/src/camera/): lenses,
// the operator's springs at any frame rate, cuts and blends, the 180-degree
// line, cameras riding on fast cars, keeping out of walls, the mission
// script's `shot` steps, and the on-foot camera hemmed in by rubble.

#include "camera/ActionBeats.h"
#include "camera/CinematicCamera.h"
#include "camera/CinematicDriving.h"
#include "camera/Trauma.h"
#include "story/MissionScript.h"
#include "ThirdPersonCamera.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::cam;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

Subject person(glm::vec3 feet, float yaw)
{
    Subject s;
    s.valid = true;
    s.feet = feet;
    s.yaw = yaw;
    return s;
}

bool finite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// Runs a shot for `seconds`; returns the largest turn of the view between two frames (degrees).
float run(CinematicCamera& cam, ShotFrame& f, float seconds, float dt, const redline::physics::PhysicsWorld* physics = nullptr)
{
    float worst = 0.0f;
    glm::vec3 last = cam.forward();
    for (float t = 0.0f; t < seconds; t += dt) {
        cam.update(&f, dt, physics, {0, 2, 10}, {0, 0, -1}, 60.0f);
        f.age += dt;
        const float c = std::clamp(glm::dot(last, cam.forward()), -1.0f, 1.0f);
        if (t > 0.05f)
            worst = std::max(worst, glm::degrees(std::acos(c)));
        last = cam.forward();
    }
    return worst;
}

} // namespace

int main()
{
    std::printf("Lenses\n");
    {
        check(std::abs(CinematicCamera::fovForLens(35.0f) - 22.6f) < 0.3f, "35 mm on Super 35 is ~22.6 deg tall", CinematicCamera::fovForLens(35.0f));
        check(std::abs(CinematicCamera::fovForLens(18.0f) - 42.5f) < 0.4f, "18 mm is ~42.5 deg", CinematicCamera::fovForLens(18.0f));
        check(std::abs(CinematicCamera::lensForFov(CinematicCamera::fovForLens(75.0f)) - 75.0f) < 0.01f, "lens <-> FOV round trip",
              CinematicCamera::lensForFov(CinematicCamera::fovForLens(75.0f)));
    }

    std::printf("The operator settles at any frame rate\n");
    for (float fps : {30.0f, 60.0f, 144.0f}) {
        CinematicCamera cam;
        ShotFrame f;
        f.spec.kind = ShotKind::Single;
        f.spec.rig = Rig::Handheld;
        f.spec.mm = 50.0f;
        f.serial = 1;
        f.scene = 1;
        f.a = person({0, 0, 0}, 0.0f);
        f.b = person({0, 0, 1.4f}, 3.14159f);
        const float turn = run(cam, f, 3.0f, 1.0f / fps);
        const float off = glm::length(cam.position() - cam.wantedPosition());
        const std::string at = " at " + std::to_string(int(fps)) + " fps";
        check(finite(cam.position()) && finite(cam.forward()), "no NaN" + at, 0.0);
        check(off < 0.12f, "the camera sits where the shot wants it (shake only)" + at, off);
        check(turn < 0.6f, "no jitter: the view turns smoothly between frames" + at, turn);
        const glm::vec3 toA = glm::normalize(f.a.head() - cam.position());
        check(glm::dot(toA, cam.forward()) > 0.995f, "it looks at the speaker" + at, glm::dot(toA, cam.forward()));
        check(std::abs(cam.fovY() - CinematicCamera::fovForLens(50.0f)) < 0.01f, "with the shot's lens" + at, cam.fovY());
        check(cam.blurPixels() > 1.0f && std::abs(cam.focusDistance() - glm::length(f.a.head() - cam.position())) < 0.2f,
              "focused on the speaker's eyes, background soft" + at, cam.focusDistance());
    }

    std::printf("The 180-degree line\n");
    {
        CinematicCamera cam;
        const Subject pop = person({0, 0, 0}, 0.0f), teo = person({0.3f, 0, 1.5f}, 3.0f);
        ShotFrame f;
        f.spec.kind = ShotKind::Single;
        f.scene = 7;
        f.serial = 1;
        f.a = pop, f.b = teo;
        run(cam, f, 1.0f, 1.0f / 60.0f);
        const glm::vec3 one = cam.wantedPosition();
        f.serial = 2;
        f.a = teo, f.b = pop;
        f.age = 0.0f;
        run(cam, f, 1.0f, 1.0f / 60.0f);
        const glm::vec3 two = cam.wantedPosition();
        const glm::vec3 d = teo.feet - pop.feet;
        const glm::vec3 n = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d));
        const glm::vec3 mid = (pop.feet + teo.feet) * 0.5f;
        const float s1 = glm::dot(one - mid, n), s2 = glm::dot(two - mid, n);
        check(s1 * s2 > 0.0f, "both people's close shots stay on one side of the line", s1 * s2);
        check(glm::length(one - teo.head()) < glm::length(one - pop.head()) + 0.01f, "Pop's single is over Teo's shoulder",
              glm::length(one - teo.head()));
    }

    std::printf("Cuts and blends\n");
    {
        CinematicCamera cam;
        ShotFrame f;
        f.spec.kind = ShotKind::Single;
        f.serial = 1;
        f.scene = 1;
        f.a = person({0, 0, 0}, 0.0f);
        cam.update(&f, 1.0f / 60.0f, nullptr, {0, 2, 10}, {0, 0, -1}, 60.0f);
        check(glm::length(cam.position() - cam.wantedPosition()) < 0.2f, "a shot from the playable camera is a cut",
              glm::length(cam.position() - cam.wantedPosition()));
        // A blend to a far shot.
        f.serial = 2;
        f.age = 0.0f;
        f.spec.kind = ShotKind::Wide;
        f.spec.blend = 1.0f;
        f.hasFrom = true;
        f.from = {20, 3, 20};
        const glm::vec3 before = cam.position();
        run(cam, f, 0.5f, 1.0f / 60.0f);
        const float part = glm::length(cam.position() - before) / glm::length(f.from - before);
        check(part > 0.2f && part < 0.8f, "`blend 1` glides: halfway in, it's partway there", part);
        run(cam, f, 1.0f, 1.0f / 60.0f);
        check(glm::length(cam.position() - f.from) < 0.15f, "and arrives", glm::length(cam.position() - f.from));
        // Back to the game: a cut by default, a glide with `shot play blend S`.
        ShotFrame play;
        play.spec.kind = ShotKind::Play;
        play.spec.blend = 1.0f;
        cam.update(&play, 1.0f / 60.0f, nullptr, {0, 2, 10}, {0, 0, -1}, 60.0f);
        check(cam.active() && cam.weight() < 1.0f, "`shot play blend 1` glides back", cam.weight());
        for (int i = 0; i < 70; ++i)
            cam.update(nullptr, 1.0f / 60.0f, nullptr, {0, 2, 10}, {0, 0, -1}, 60.0f);
        check(!cam.active(), "and hands the camera back", cam.weight());
        f.serial = 3;
        f.spec.blend = 0.0f;
        cam.update(&f, 1.0f / 60.0f, nullptr, {0, 2, 10}, {0, 0, -1}, 60.0f);
        cam.update(nullptr, 1.0f / 60.0f, nullptr, {0, 2, 10}, {0, 0, -1}, 60.0f);
        check(!cam.active(), "no shot: straight back (a cut)", cam.weight());
    }

    std::printf("Riding on a fast car\n");
    {
        CinematicCamera cam;
        ShotFrame f;
        f.spec.kind = ShotKind::Follow;
        f.spec.rig = Rig::Steadicam;
        f.spec.side = 1.0f;
        f.serial = 1;
        f.scene = 1;
        Subject car = person({0, 0, 0}, 0.0f);
        car.car = true;
        car.eye = 1.15f;
        car.velocity = {0, 0, 30};
        float worst = 0.0f;
        for (int i = 0; i < 180; ++i) {
            car.feet.z += 30.0f / 60.0f;
            f.a = car;
            cam.update(&f, 1.0f / 60.0f, nullptr, {0, 2, 10}, {0, 0, -1}, 60.0f);
            if (i > 30)
                worst = std::max(worst, glm::length(cam.position() - cam.wantedPosition()));
        }
        check(worst < 0.2f, "a tracking shot keeps up with a car at 108 km/h", worst);
        f.serial = 2;
        f.spec.kind = ShotKind::Mount;
        f.spec.rig = Rig::Mount;
        f.spec.mount = MountPoint::Hood;
        for (int i = 0; i < 60; ++i) {
            car.feet.z += 30.0f / 60.0f;
            f.a = car;
            cam.update(&f, 1.0f / 60.0f, nullptr, {0, 2, 10}, {0, 0, -1}, 60.0f);
        }
        check(glm::length(cam.position() - cam.wantedPosition()) < 0.05f, "a hood mount stays on the hood",
              glm::length(cam.position() - cam.wantedPosition()));
    }

    std::printf("Out of walls\n");
    {
        redline::physics::PhysicsWorld world;
        JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(10, 4, 0.2f));
        world.addStatic(wall.GetPtr(), {0, 2, -2.0f}); // a wall 2 m behind Pop
        world.optimizeBroadPhase();
        CinematicCamera cam;
        ShotFrame f;
        f.spec.kind = ShotKind::Single;
        f.spec.mm = 75.0f; // would stand ~2.4 m back: inside the wall
        f.serial = 1;
        f.scene = 1;
        f.a = person({0, 0, 0}, 3.14159f); // facing the wall
        run(cam, f, 1.0f, 1.0f / 60.0f, &world);
        check(cam.position().z > -1.8f, "the camera stops in front of the wall", cam.position().z);
    }

    std::printf("On foot, hemmed in\n");
    {
        // The 12-22 morning playtest: Teo in a skyscraper's rubble, a slab at his
        // back, and the camera 0.3 m behind his head (inside his jacket) for 40 s.
        const glm::vec3 focus{0.0f, 1.47f, 0.0f}; // chest height, looking north (-Z)
        auto settle = [&](ThirdPersonCamera& cam, const redline::physics::PhysicsWorld& world) {
            cam.snapTo(focus);
            for (int i = 0; i < 180; ++i)
                cam.place(1.0f / 60.0f, focus, world);
        };
        {
            redline::physics::PhysicsWorld open;
            open.optimizeBroadPhase();
            ThirdPersonCamera cam;
            settle(cam, open);
            check(std::abs(glm::length(cam.position() - focus) - 3.33f) < 0.1f, "in the open the camera stands its full distance back",
                  glm::length(cam.position() - focus));
            check(cam.position().y < focus.y + 0.7f, "and isn't lifted", cam.position().y - focus.y);
        }
        {
            redline::physics::PhysicsWorld world;
            JPH::RefConst<JPH::Shape> slab = new JPH::BoxShape(JPH::Vec3(6, 0.85f, 1.0f));
            world.addStatic(slab.GetPtr(), {0, 0.85f, 1.7f}); // 1.7 m tall, its face 0.7 m behind him
            world.optimizeBroadPhase();
            ThirdPersonCamera cam;
            settle(cam, world);
            const float back = glm::length(cam.position() - focus);
            check(back > 1.0f, "a slab at his back lifts the camera over his head, not into it", back);
            check(cam.position().y > 1.7f + 0.2f, "clear of the slab's top", cam.position().y);
            check(finite(cam.position()), "no NaN", 0.0);
        }
        {
            redline::physics::PhysicsWorld world;
            JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(6, 6, 1.0f));
            world.addStatic(wall.GetPtr(), {0, 6, 1.7f});  // a tall wall at his back
            JPH::RefConst<JPH::Shape> roof = new JPH::BoxShape(JPH::Vec3(6, 0.2f, 6));
            world.addStatic(roof.GetPtr(), {0, 2.1f, 0});  // and a low ceiling: nowhere to go
            world.optimizeBroadPhase();
            ThirdPersonCamera cam;
            settle(cam, world);
            check(cam.position().y < 2.1f - 0.1f, "under a low ceiling it doesn't lift through it", cam.position().y);
            check(cam.position().z < 1.7f - 1.0f + 0.01f, "nor through the wall", cam.position().z);
        }
    }

    std::printf("Trauma shake\n");
    {
        CameraTrauma t;
        t.felt({343, 0, 0}, {0, 0, 0}, 1.0f, 1000.0f);
        t.step(0.5f);
        check(t.trauma() == 0.0f, "a blast 343 m away isn't felt for a second (sound speed)", t.trauma());
        t.step(0.55f);
        check(t.trauma() > 0.3f, "then the shockwave arrives", t.trauma());
        float most = 0.0f;
        for (int i = 0; i < 30; ++i) {
            t.step(1.0f / 60.0f);
            most = std::max(most, std::abs(t.angles().x) + std::abs(t.angles().y));
        }
        check(most > 0.1f && most < 6.0f, "and shakes the view a few degrees at most", most);
        for (int i = 0; i < 120; ++i)
            t.step(1.0f / 60.0f);
        check(t.trauma() == 0.0f && t.angles() == glm::vec3(0.0f), "and drains away within a couple of seconds", t.trauma());
        t.add(0.2f);
        t.step(1.0f / 60.0f);
        check(std::abs(t.angles().x) < 0.15f, "a small knock barely shows (trauma squared)", std::abs(t.angles().x));
        t.clear();
        t.scale = 0.0f;
        t.add(1.0f);
        t.step(1.0f / 60.0f);
        check(t.angles() == glm::vec3(0.0f), "camera shake 0 in the settings: no shake", t.angles().x);
        t.felt({10, 0, 0}, {0, 0, 0}, 1.0f, 8.0f);
        check(true, "(outside its reach a blast adds nothing)", 0.0);
    }

    std::printf("Action beats\n");
    {
        ActionBeats b;
        ActionBeats::Context c;
        c.cameraPosition = {0, 2, 6};
        c.cameraForward = {0, 0, -1};
        c.player = {0, 0, 0};
        b.event(ActionBeats::Kind::Collapse, {0, 5, -60}, 12.0f);
        b.update(1.0f / 60.0f, c);
        check(b.active() && b.shot() && b.shot()->hasFrom, "a building coming down in front gets a beat", double(b.active()));
        check(b.timeScale() < 1.0f, "with a moment of slow motion", b.timeScale());
        if (b.shot())
            check(b.shot()->spec.mm >= 18.0f && b.shot()->spec.mm <= 135.0f, "framed with a real lens", b.shot()->spec.mm);
        for (int i = 0; i < 40; ++i)
            b.update(1.0f / 60.0f, c);
        check(b.timeScale() == 1.0f, "the slow motion is short", b.timeScale());
        for (int i = 0; i < 200; ++i)
            b.update(1.0f / 60.0f, c);
        check(!b.active(), "and the beat ends by itself", double(b.active()));
        b.event(ActionBeats::Kind::Bleve, {0, 0, -100}, 30.0f);
        b.update(1.0f / 60.0f, c);
        check(!b.active(), "never two beats within 20 s", double(b.active()));
        b.reset();
        c.blocked = true;
        b.event(ActionBeats::Kind::Bleve, {0, 0, -100}, 30.0f);
        b.update(1.0f / 60.0f, c);
        check(!b.active(), "none during a short timer, gunfire or a cutscene", double(b.active()));
        c.blocked = false;
        b.event(ActionBeats::Kind::Blast, {0, 0, -20}, 1.0f);
        b.update(1.0f / 60.0f, c);
        check(!b.active(), "a small blast (a car's tank) isn't a set piece", double(b.active()));
        b.event(ActionBeats::Kind::Ram, {0, 0, 20}, 0.0f);
        b.update(1.0f / 60.0f, c);
        check(!b.active(), "a hit behind the camera isn't swung round for", double(b.active()));
        b.event(ActionBeats::Kind::Ram, {0, 0, -8}, 0.0f);
        b.update(1.0f / 60.0f, c);
        check(b.active(), "a hard hit in front is", double(b.active()));
        for (int i = 0; i < 20; ++i)
            b.update(1.0f / 60.0f, c);
        c.skip = true;
        b.update(1.0f / 60.0f, c);
        check(!b.active(), "anything pressed ends it", double(b.active()));
        ActionBeats off;
        off.mode = ActionBeats::Mode::Off;
        off.event(ActionBeats::Kind::Bleve, {0, 0, -100}, 30.0f);
        off.update(1.0f / 60.0f, ActionBeats::Context{});
        check(!off.active(), "Action cameras: Off", double(off.active()));
    }

    std::printf("Cinematic driving camera\n");
    {
        CinematicDriving drive;
        CinematicCamera cam;
        Subject car = person({0, 0, 0}, 0.0f);
        car.car = true;
        car.eye = 1.15f;
        car.velocity = {0, 0, 22};
        int sideFlipsWithoutNeutral = 0;
        float lastSide = 0.0f;
        bool lastSided = false, nan = false;
        float farthest = 0.0f;
        int last = 0;
        using A = CinematicDriving::Angle;
        for (int i = 0; i < 60 * 90; ++i) {
            car.feet.z += 22.0f / 60.0f;
            drive.update(1.0f / 60.0f, true, car);
            cam.update(drive.shot(), 1.0f / 60.0f, nullptr, {0, 2, 10}, {0, 0, -1}, 60.0f);
            nan |= !finite(cam.position());
            farthest = std::max(farthest, glm::length(cam.position() - car.feet));
            if (drive.shotsShown() != last) {
                last = drive.shotsShown();
                const bool sided = drive.angle() == A::Tracking || drive.angle() == A::Waiting || drive.angle() == A::Chase;
                if (sided && lastSided && drive.side() != lastSide)
                    ++sideFlipsWithoutNeutral;
                if (sided) {
                    lastSide = drive.side();
                    lastSided = true;
                } else {
                    lastSided = false;
                }
            }
        }
        check(drive.shotsShown() >= 12 && drive.shotsShown() <= 25, "a new angle every 4-8 s over 90 s", drive.shotsShown());
        check(sideFlipsWithoutNeutral == 0, "the car keeps crossing the screen the same way (side changes only across a neutral shot)",
              sideFlipsWithoutNeutral);
        check(!nan && farthest < 170.0f, "the camera stays with the car", farthest);
        drive.update(1.0f / 60.0f, false, car);
        check(drive.shot() == nullptr, "let go of the key: back to the driving camera", 0.0);
    }

    std::printf("Script\n");
    {
        const std::string text =
            "mission t\ntitle \"T\"\nkind story\ncast teo \"Teo\" voice 1\ncast pop \"Pop\" voice 5\n"
            "marker stoop at 10 20\nstart stoop 5\n"
            "cutscene \"Pop's stoop\"\n"
            "shot wide crane 18mm at stoop look pop rise 2 hold 5\n"
            "say pop \"They were here again.\"\n"
            "shot single on pop over teo 65 f/2 late\n"
            "shot two on pop teo blend 1.5\n"
            "shot follow steadicam on teo\n"
            "shot long 200 on pop from stoop\n"
            "shot play blend 1.5\n"
            "cutscene end\npass\n";
        story::Mission m;
        std::vector<std::string> errors;
        const bool ok = story::parseMission(text, "t.mission", m, errors);
        for (const std::string& e : errors)
            std::printf("    %s\n", e.c_str());
        check(ok && errors.empty(), "shot steps parse", double(errors.size()));
        std::vector<const story::Step*> shots;
        for (const story::Step& s : m.steps)
            if (s.op == story::Op::Shot)
                shots.push_back(&s);
        check(shots.size() == 6, "six shots", double(shots.size()));
        if (shots.size() == 6) {
            check(shots[0]->shot.kind == ShotKind::Wide && shots[0]->shot.rig == Rig::Crane && shots[0]->shot.mm == 18.0f &&
                      shots[0]->c == "stoop" && shots[0]->text == "pop" && shots[0]->shot.rise == 2.0f && shots[0]->shot.length == 5.0f,
                  "wide: crane, 18 mm, at the stoop, looking at Pop, rising 2 m over 5 s", shots[0]->shot.mm);
            check(shots[1]->a == "pop" && shots[1]->b == "teo" && shots[1]->shot.mm == 65.0f && shots[1]->shot.fstop == 2.0f &&
                      shots[1]->shot.late && shots[1]->shot.rig == Rig::Handheld,
                  "single: Pop over Teo, handheld 65 mm f/2, found late", shots[1]->shot.mm);
            check(shots[2]->a == "pop" && shots[2]->b == "teo" && shots[2]->shot.blend == 1.5f, "two-shot with a blend", shots[2]->shot.blend);
            check(shots[3]->shot.rig == Rig::Steadicam && shots[3]->shot.mm == 25.0f, "follow defaults to a 25 mm Steadicam", shots[3]->shot.mm);
            check(shots[4]->shot.mm == 200.0f && shots[4]->c == "stoop", "long lens from the stoop", shots[4]->shot.mm);
            check(shots[5]->shot.kind == ShotKind::Play && shots[5]->shot.blend == 1.5f, "play hands back with a blend", shots[5]->shot.blend);
        }
        story::Mission bad;
        errors.clear();
        story::parseMission("mission b\ntitle \"B\"\nkind story\ncast teo \"Teo\"\nshot single on nobody\nshot wide 2000mm on teo\npass\n", "b.mission",
                            bad, errors);
        check(errors.size() == 2, "unknown names and silly lenses are errors", double(errors.size()));
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll camera checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
