#include "motion/Matching.h"

#include "motion/Motion.h"

#include <redline/Log.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>

namespace sandbox::motion {

namespace {

bool g_enabled = [] {
    const char* e = std::getenv("REDLINE_MOTION_MATCHING");
    return !(e && std::strcmp(e, "0") == 0);
}();

} // namespace

const redline::anim::MotionDatabase* matchingDatabase()
{
    static std::unique_ptr<redline::anim::MotionDatabase> db;
    static std::once_flag once;
    std::call_once(once, [] {
        if (!available())
            return;
        const auto start = std::chrono::steady_clock::now();
        auto d = std::make_unique<redline::anim::MotionDatabase>();
        int takes = 0;
        for (const auto& c : library().clips())
            if (c->name.rfind("mm_", 0) == 0) {
                d->add(*c);
                ++takes;
            }
        if (takes == 0) {
            redline::log::warn("Motion matching: no mm_* takes in assets/motion; movement uses the cycles");
            return;
        }
        // The cycles cover every pace up to a sprint; the idles give a stop somewhere to settle.
        for (const char* name : {"walk_slow", "walk", "walk_b", "walk_brisk", "jog", "jog_b", "run", "sprint", "idle_still",
                                 "idle", "idle_b", "idle_shift"})
            if (const auto* c = clip(name))
                d->add(*c);
        d->build(redline::physics::HumanoidRig{});
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        redline::log::info("Motion matching: " + std::to_string(d->size()) + " frames from " +
                           std::to_string(d->clipCount()) + " clips (" + std::to_string(int(ms)) + " ms)");
        db = std::move(d);
    });
    return db.get();
}

bool matchingEnabled() { return g_enabled && matchingDatabase() != nullptr; }
void setMatchingEnabled(bool on) { g_enabled = on; }

} // namespace sandbox::motion
