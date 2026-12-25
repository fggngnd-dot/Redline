#pragma once
// How the game's world streamer is set up (chunks, detail ranges, extra
// layers): one place, so the game and the checks that record or replay
// streaming request lists (redline/StreamRequests.h) agree.

#include "World.h"
#include "redline/WorldStreamer.h"

namespace sandbox {

// Simple shapes reach this far; the horizon mesh and the skyline beyond.
constexpr float kFarDetailRange = 2000.0f;

inline redline::StreamerSettings worldStreamerSettings(const World& w)
{
    redline::StreamerSettings s;
    s.chunkSize = w.chunkSize();
    s.origin = w.origin();
    s.minChunk = {0, 0};
    s.maxChunk = {w.settings().chunksPerSide - 1, w.settings().chunksPerSide - 1};
    // Full detail up close (World detail setting, 110-260 m), then the streets with simple
    // buildings, then simple shapes; the horizon mesh beyond.
    s.lodRanges = {200.0f, 450.0f, kFarDetailRange};
    s.extraLayerRanges = {150.0f};   // shop interiors
    // Close up, each chunk in 4 x 4 pieces (39 m, half a block) and 2 x 2 a few blocks
    // off, so what's off screen or behind buildings is skipped in smaller bits.
    s.layerSplit = {4, 2, 1, 4};
    s.lodFadeBand = 30.0f; // cross-fade over the last 30 m of each level's range
    s.unloadMargin = 80.0f;
    s.uploadBudgetMs = 2.0f;
    return s;
}

} // namespace sandbox
