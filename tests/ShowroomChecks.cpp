// The neon room and the customization menu (game/src/showroom/): sizing for every
// vehicle, the camera's framing and moves, and the menu's preview / keep / back.
// CPU only (the room's meshes need a renderer; these checks don't draw).
#include "CarModels.h"
#include "Cars.h"
#include "showroom/CustomizeMenu.h"
#include "showroom/NeonRoom.h"

#include <glm/glm.hpp>

#include <cmath>
#include <cstdio>

using namespace sandbox;
using namespace sandbox::showroom;

namespace {
int failures = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++failures;
}
// Where a world point lands on screen (-1..1), or a big number if behind the camera.
glm::vec2 project(const redline::CameraView& v, const glm::vec3& p)
{
    const glm::vec4 c = v.projection * v.view * glm::vec4(p, 1.0f);
    if (c.w <= 0.0f)
        return glm::vec2(1e9f);
    return glm::vec2(c) / c.w;
}
} // namespace

int main()
{
    // --- The room sizes itself to the vehicle.
    NeonRoom room;
    room.setSubject({0.95f, 0.72f, 2.45f}, {0.0f, 0.75f, 0.0f}); // a big sedan
    check(room.scale() == 1.0f, "a car gets the room at its normal size");
    room.setSubject({1.3f, 1.9f, 3.6f}, {0.0f, 2.0f, 0.0f}); // a semi tractor
    const float semi = room.scale();
    check(semi > 1.0f && semi < 2.5f, "a semi tractor gets a bigger room");
    room.setSubject({0.4f, 0.6f, 1.1f}, {0.0f, 0.6f, 0.0f}); // a motorbike
    check(room.scale() == 1.0f, "a motorbike gets the normal room (never smaller)");
    room.setSubject({18.0f, 6.0f, 19.0f}, {0.0f, 5.0f, 0.0f}); // an airliner-sized craft
    check(room.scale() >= 6.0f, "something plane-sized gets a hall to match");
    // Cars of about one size share the room (flicking through them in the dev menu rebuilds nothing).
    room.setSubject({0.95f, 0.72f, 2.45f}, {0.0f, 0.75f, 0.0f});
    const float a = room.scale();
    room.setSubject({0.92f, 0.70f, 2.30f}, {0.0f, 0.72f, 0.0f});
    check(room.scale() == a, "two cars of about one size share one room");

    // --- The camera: the whole vehicle in view, above the floor, framed beside the menu.
    room.setSubject({1.3f, 1.9f, 3.6f}, {0.0f, 2.0f, 0.0f});
    room.frameWhole();
    room.snap();
    const glm::quat h = room.heading();
    const glm::vec3 corners[] = {{1.3f, 0.0f, 3.6f}, {-1.3f, 0.0f, 3.6f}, {1.3f, 3.9f, -3.6f}, {-1.3f, 3.9f, -3.6f},
                                 {1.3f, 3.9f, 3.6f}, {-1.3f, 0.0f, -3.6f}};
    for (MenuSide side : {MenuSide::None, MenuSide::Left, MenuSide::Right}) {
        room.setMenuSide(side);
        const redline::CameraView v = room.view(16.0f / 9.0f);
        bool inView = true;
        float minX = 1e9f, maxX = -1e9f;
        for (const glm::vec3& c : corners) {
            const glm::vec2 p = project(v, room.spot() + h * c);
            inView = inView && std::abs(p.x) < 1.0f && std::abs(p.y) < 1.0f;
            minX = std::min(minX, p.x);
            maxX = std::max(maxX, p.x);
        }
        const char* name = side == MenuSide::None ? "no menu" : side == MenuSide::Left ? "menu on the left" : "menu on the right";
        char what[160];
        std::snprintf(what, sizeof what, "the whole semi is on screen (%s)", name);
        check(inView, what);
        if (side == MenuSide::Left) {
            std::snprintf(what, sizeof what, "with the menu on the left the vehicle sits right of centre (%.2f)", double(0.5f * (minX + maxX)));
            check(0.5f * (minX + maxX) > 0.15f, what);
        }
        if (side == MenuSide::Right) {
            std::snprintf(what, sizeof what, "with the menu on the right the vehicle sits left of centre (%.2f)", double(0.5f * (minX + maxX)));
            check(0.5f * (minX + maxX) < -0.15f, what);
        }
    }
    // Orbit right round and look from low: the camera never goes under the floor.
    bool above = true;
    for (int i = 0; i < 40; ++i) {
        room.orbit(0.3f, -0.2f);
        for (int k = 0; k < 10; ++k)
            room.update(1.0f / 60.0f);
        above = above && room.cameraPosition().y > room.spot().y + 0.2f;
    }
    check(above, "orbiting all the way round, the camera stays above the floor");
    // Moving in on a part eases there (no jump) and arrives.
    room.focus({0.0f, 1.0f, 3.6f}, 3.0f, 0.3f, 0.1f);
    const glm::vec3 before = room.cameraPosition();
    room.update(1.0f / 60.0f);
    const float firstStep = glm::length(room.cameraPosition() - before);
    for (int k = 0; k < 120; ++k)
        room.update(1.0f / 60.0f);
    const glm::vec3 nose = room.spot() + h * glm::vec3(0.0f, 1.0f, 3.6f);
    check(firstStep > 0.0f && firstStep < 2.0f, "moving in on a part eases there, not in one jump");
    check(std::abs(glm::length(room.cameraPosition() - nose) - 3.0f) < 0.1f, "... and ends 3 m from it");

    // --- The menu: highlighting previews, Enter keeps, Back puts the page back.
    Car car;
    car.id = 7;
    car.paint.linear = glm::vec3(0.5f, 0.5f, 0.5f);
    car.paint.metallic = false;
    car.age = 1;
    car.dirt = 0.35f;
    CarModelData model;
    model.halfExtents = {0.95f, 0.72f, 2.45f};
    model.center = {0.0f, 0.75f, 0.0f};
    CustomizeMenu menu;
    menu.open(car, room);
    check(menu.isOpen() && menu.page() == -1, "the menu opens on its list of pages");
    CustomizeMenu::Input in;
    in.confirm = true;
    menu.handle(in, car, model, room); // into PAINT
    in = {};
    in.down = true;
    menu.handle(in, car, model, room);
    menu.handle(in, car, model, room);
    const glm::vec3 shown = CustomizeMenu::paintChart()[size_t(menu.row())].linear;
    check(menu.page() == 0 && glm::length(car.paint.linear - shown) < 1e-5f, "highlighting a colour paints the car with it (a preview)");
    in = {};
    in.back = true;
    menu.handle(in, car, model, room);
    check(menu.page() == -1 && glm::length(car.paint.linear - glm::vec3(0.5f)) < 1e-5f, "Back on a page puts the old paint back");
    // Wear: pick "Rusting" and keep it.
    for (int k = 0; k < 2; ++k) {
        in = {};
        in.down = true;
        menu.handle(in, car, model, room); // the top list: down to WEAR (row 2)
    }
    in = {};
    in.confirm = true;
    menu.handle(in, car, model, room);
    check(menu.page() == 2 && menu.row() == 1, "a page opens on what the car has now (a few years old)");
    for (int k = 0; k < 2; ++k) {
        in = {};
        in.down = true;
        menu.handle(in, car, model, room);
    }
    in = {};
    in.confirm = true;
    menu.handle(in, car, model, room);
    check(car.age == 3 && menu.page() == -1, "Enter keeps it: the car is rusting");
    in = {};
    in.back = true;
    check(menu.handle(in, car, model, room) == CustomizeMenu::Result::Closed && !menu.isOpen(), "Back on the list closes the menu");
    check(car.age == 3 && glm::length(car.paint.linear - glm::vec3(0.5f)) < 1e-5f, "what was kept stays, what was only looked at doesn't");
    // Every page has rows, and go() lands on them.
    menu.open(car, room);
    bool pages = true;
    for (int p = 0; p < 5; ++p) {
        menu.go(p, 99, car, model, room);
        pages = pages && menu.page() == p && menu.row() >= 1;
    }
    check(pages, "every page has rows to pick (go() clamps to the last)");

    std::printf("%s\n", failures ? "SOME CHECKS FAILED" : "all showroom checks passed");
    return failures ? 1 : 0;
}
