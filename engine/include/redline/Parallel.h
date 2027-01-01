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

// The same loop without the piece index (strand hair, motion tracking and
// vertex packing use this shape).
inline void parallelRanges(size_t count, size_t grain, const std::function<void(size_t begin, size_t end)>& work)
{
    parallelFor(count, grain, [&](size_t begin, size_t end, size_t) { work(begin, end); });
}

// Worker threads in the pool (0 until first use, or when parallel work is off).
int parallelWorkers();

// Independent tasks started now and joined later, while the caller does its
// own work in between (the renderer records the shadow cascades' command
// lists on workers while the main thread records the scene):
//
//     redline::TaskGroup group;
//     group.run([&] { ... });
//     ...the caller's own work...
//     group.wait(); // runs any task no worker has picked up yet, then waits
//
// Tasks run on their own small set of threads (not parallelFor's pool, so a
// task may call parallelFor). An exception thrown by a task is rethrown by
// wait(). With REDLINE_NO_PARALLEL=1 every task runs inline in run() (a
// failure still comes back from wait()).
class TaskGroup {
public:
    TaskGroup();
    ~TaskGroup(); // waits (dropping any exception)
    TaskGroup(const TaskGroup&) = delete;
    TaskGroup& operator=(const TaskGroup&) = delete;

    void run(std::function<void()> task);
    void wait();

    struct State; // (shared with the task threads)

private:
    State* m_state;
};

} // namespace redline
