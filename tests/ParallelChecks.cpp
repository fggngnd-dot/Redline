// Checks for redline/Parallel.h: parallelFor's pieces and determinism, and
// TaskGroup (the renderer records command lists with it): every task runs
// exactly once, wait() really waits, exceptions come back, nesting works,
// and many short-lived groups don't trip over each other.
//
// Run RedlineParallelChecks; non-zero exit on any failure.

#include <redline/Parallel.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <numeric>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

int g_failures = 0, g_passes = 0;

void expect(bool ok, const std::string& what)
{
    std::printf("[%s] %s\n", ok ? " ok " : "FAIL", what.c_str());
    (ok ? g_passes : g_failures)++;
}

} // namespace

int main()
{
    std::printf("parallel workers: %d\n", redline::parallelWorkers());

    // parallelFor: covers [0, count) once, pieces fixed by count and grain.
    {
        std::vector<int> hits(100000, 0);
        redline::parallelFor(hits.size(), 1000, [&](size_t b, size_t e, size_t) {
            for (size_t i = b; i < e; ++i)
                ++hits[i];
        });
        bool once = true;
        for (int h : hits)
            once = once && h == 1;
        expect(once, "parallelFor touches every index exactly once");
        const size_t pieces = redline::parallelPieces(hits.size(), 1000);
        std::vector<double> sums(pieces, 0.0);
        auto run = [&] {
            std::fill(sums.begin(), sums.end(), 0.0);
            redline::parallelFor(hits.size(), 1000, [&](size_t b, size_t e, size_t p) {
                for (size_t i = b; i < e; ++i)
                    sums[p] += 1.0 / double(i + 1);
            });
            return std::accumulate(sums.begin(), sums.end(), 0.0);
        };
        const double a = run(), b = run();
        expect(a == b, "per-piece sums merged in order are the same every run");
    }

    // TaskGroup: every task once, and wait() waits for slow ones.
    {
        std::atomic<int> ran{0};
        redline::TaskGroup group;
        for (int i = 0; i < 64; ++i)
            group.run([&ran, i] {
                if (i % 8 == 0)
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                ran.fetch_add(1);
            });
        group.wait();
        expect(ran.load() == 64, "TaskGroup runs every task once and wait() waits for all (" + std::to_string(ran.load()) + ")");
        group.run([&ran] { ran.fetch_add(1); });
        group.wait();
        expect(ran.load() == 65, "a TaskGroup can be used again after wait()");
    }

    // Tasks really overlap the caller (when there are worker threads).
    if (redline::parallelWorkers() > 0) {
        std::atomic<bool> started{false}, release{false};
        redline::TaskGroup group;
        group.run([&] {
            started = true;
            while (!release)
                std::this_thread::yield();
        });
        const auto t0 = std::chrono::steady_clock::now();
        while (!started && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(5))
            std::this_thread::yield();
        expect(started.load(), "a task starts on a worker while the caller keeps going");
        release = true;
        group.wait();
    }

    // Exceptions come back from wait(), once; the other tasks still run.
    {
        std::atomic<int> ran{0};
        redline::TaskGroup group;
        group.run([] { throw std::runtime_error("boom"); });
        for (int i = 0; i < 8; ++i)
            group.run([&ran] { ran.fetch_add(1); });
        std::string caught;
        try {
            group.wait();
        } catch (const std::exception& e) {
            caught = e.what();
        }
        expect(caught == "boom", "a task's exception is rethrown by wait()");
        expect(ran.load() == 8, "the other tasks still ran");
        bool again = false;
        try {
            group.wait();
        } catch (...) {
            again = true;
        }
        expect(!again, "the exception is rethrown only once");
    }

    // A task may use parallelFor (they don't share threads, so no deadlock).
    {
        std::atomic<long long> total{0};
        redline::TaskGroup group;
        for (int t = 0; t < 4; ++t)
            group.run([&total] {
                redline::parallelFor(20000, 500, [&total](size_t b, size_t e, size_t) {
                    long long s = 0;
                    for (size_t i = b; i < e; ++i)
                        s += static_cast<long long>(i);
                    total.fetch_add(s);
                });
            });
        group.wait();
        expect(total.load() == 4LL * (20000LL * 19999LL / 2), "tasks can run parallelFor inside");
    }

    // Many short-lived groups (one per frame in the renderer), some left to the destructor.
    {
        std::atomic<int> ran{0};
        for (int frame = 0; frame < 2000; ++frame) {
            redline::TaskGroup group;
            for (int i = 0; i < 6; ++i)
                group.run([&ran] { ran.fetch_add(1); });
            if (frame % 2 == 0)
                group.wait();
            // else: ~TaskGroup waits
        }
        expect(ran.load() == 2000 * 6, "2000 short-lived groups: every task ran (" + std::to_string(ran.load()) + ")");
    }

    std::printf("\n%d passed, %d failed\n", g_passes, g_failures);
    return g_failures ? 1 : 0;
}
