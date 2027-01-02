#pragma once
// Portals P2: deep inside a building the outside world streams down. When no way
// out can be seen, even by turning round (no window or street door in this room
// or the next, PortalView::hopsOut >= 2), and none is close, for kSettle seconds,
// the world's detailed level is capped to kDeepReach metres: everything past it
// drops to the mid (low-poly) level nobody can see from here. The detailed meshes
// go to the streamer's video memory cache, the first thing the memory budget
// gives back, and come straight back from it when the cap lifts.
//
// The cap lifts at once, with no wait, as soon as a way out is one room away or
// nearer than kExitMetres, or the camera is no longer in a room. So the street
// is back at full detail a room before it can be seen.
//
// Pure logic; the game feeds it InteriorSystem's view each frame.

namespace sandbox::interiors {

struct IndoorStreaming {
    static constexpr float kSettle = 3.0f;      // seconds deep inside before the outside goes down
    static constexpr float kDeepReach = 40.0f;  // metres of detailed world kept (the building itself, the chunk round it)
    static constexpr float kExitMetres = 5.0f;  // a way out this close (even through a wall): full detail

    float settle = kSettle; // (REDLINE_INDOOR_SETTLE=S in the game, for short test runs)
    float deepFor = 0.0f; // seconds the view has been deep inside
    bool down = false;    // the outside is streamed down now

    // inside: the camera is in one of a building's rooms. hopsOut / exitMetres: PortalView's.
    // outsideSeen: the outside shows through somewhere on screen.
    void step(float dt, bool inside, int hopsOut, float exitMetres, bool outsideSeen)
    {
        const bool deep = inside && !outsideSeen && (hopsOut < 0 || hopsOut >= 2) && exitMetres > kExitMetres;
        if (!deep) {
            deepFor = 0.0f;
            down = false;
            return;
        }
        deepFor += dt;
        down = deepFor >= settle;
    }
    // For WorldStreamer::setDetailCap (0 = no cap).
    float detailCap() const { return down ? kDeepReach : 0.0f; }
};

} // namespace sandbox::interiors
