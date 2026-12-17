#pragma once
#include "World.h"
#include <redline/Mesh.h>

namespace sandbox {

// Streaming layers for each chunk of the world.
enum ChunkLayer : int {
    LayerDetailed = 0,  // close up: everything (road markings, lamps, shop fronts)
    LayerFar = 1,       // far away: just the big shapes
    LayerInteriors = 2, // shop furniture and fittings, only when you're near
};

// Builds one layer of one chunk. Safe to call from several threads at once.
redline::MeshData buildChunk(const World& world, int chunkX, int chunkZ, int layer);

// The solid parts of one chunk (ground, kerbs, walls, shop fittings) for
// physics, positioned relative to the chunk's corner. Leaves out things you
// can't bump into: tree canopies above head height and light glows.
// The far-off skyline of the blocks bx0..bx1, bz0..bz1 (inclusive): every
// town and city building as a simple shape, plus the landmarks, drawn
// beyond the streamed chunks so Shy Town's towers show from anywhere on
// the island. Built once per world, in tiles; safe to call from several threads.
redline::MeshData buildSkylineTile(const World& world, int bx0, int bz0, int bx1, int bz1);

redline::MeshData buildChunkCollision(const World& world, int chunkX, int chunkZ);

} // namespace sandbox
