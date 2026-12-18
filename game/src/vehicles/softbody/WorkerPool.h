#pragma once
// A few worker threads for the crash simulation and for re-shaping crashed
// cars' meshes. Work is handed out as independent jobs (one car each), so the
// results never depend on which thread ran what.

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace sandbox::softbody {

class WorkerPool {
public:
    explicit WorkerPool(int threads);
    ~WorkerPool();
    WorkerPool(const WorkerPool&) = delete;
    WorkerPool& operator=(const WorkerPool&) = delete;

    // The pool shared by the crash system and the damage view: about half the
    // cores (Jolt's own job system has the rest), 1 to 4 threads.
    static WorkerPool& shared();

    // Queues a job; it runs on a worker as soon as one is free.
    void submit(std::function<void()> job);
    // Blocks until every job queued so far has finished (the caller helps out).
    void wait();
    // Runs fn(begin, end) over [0, count) in chunks, on the workers and the caller; returns when done.
    void parallelFor(size_t count, size_t chunk, const std::function<void(size_t, size_t)>& fn);
    int threads() const { return int(m_threads.size()); }

private:
    bool runOne(std::unique_lock<std::mutex>& lock);
    void loop();

    std::vector<std::thread> m_threads;
    std::deque<std::function<void()>> m_queue;
    std::mutex m_mutex;
    std::condition_variable m_wake, m_done;
    int m_running = 0;
    bool m_stop = false;
};

} // namespace sandbox::softbody
