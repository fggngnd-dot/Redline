#pragma once
// A small fork-join helper for the main thread's per-vertex work (Teo's
// skinning, grime, packing vertices for the GPU): splits [0, count) into
// pieces and runs them on a shared pool of worker threads plus the calling
// thread, then returns once every piece is done.
//
//     redline::parallelFor(vertices.size(), 4096, [&](size_t begin, size_t end, size_t piece) {
//         for (size_t i = begin; i < end; ++i) ...
//     });
//
// Pieces are the same every call for the same count and grain (piece k is
// [k * size, (k + 1) * size)), so per-piece results merged in piece order
// are deterministic. Small jobs (one piece) and calls made while another
// parallelFor is running (from a worker, or another thread) run inline on
// the caller, so it can't deadlock. REDLINE_NO_PARALLEL=1 runs everything
// inline (to compare).
#include <cstddef>
#include <functional>

namespace redline {

using ParallelBody = std::function<void(size_t begin, size_t end, size_t piece)>;

// Number of pieces parallelFor will cut `count` into with this grain
// (for sizing per-piece result arrays).
size_t parallelPieces(size_t count, size_t grain);

void parallelFor(size_t count, size_t grain, const ParallelBody& body);

// Worker threads in the pool (0 until first use, or when parallel work is off).
int parallelWorkers();

} // namespace redline
