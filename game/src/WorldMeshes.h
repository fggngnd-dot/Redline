#pragma once
#include "World.h"
#include <redline/Mesh.h>

namespace sandbox {

// Streaming layers for each chunk of the world.
enum ChunkLayer : int {
    LayerDetailed = 0,  // close up: everything (road markings, cars, lamps, shop fronts)
    LayerFar = 1,       // far away: just the big shapes
    LayerInteriors = 2, // shop furniture and fittings, only when you're near
};

// Builds one layer of one chunk. Safe to call from several threads at once.
redline::MeshData buildChunk(const World& world, int chunkX, int chunkZ, int layer);

// The solid parts of one chunk (ground, kerbs, walls, shop fittings) for
// physics, positioned relative to the chunk's corner. Leaves out things you
// can't bump into: tree canopies above head height and light glows.
redline::MeshData buildChunkCollision(const World& world, int chunkX, int chunkZ);

// Flat land all around the edge of the map, out to the horizon.
redline::MeshData buildOuterGround(const World& world);

} // namespace sandbox
