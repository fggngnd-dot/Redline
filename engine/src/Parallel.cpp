#include "redline/Parallel.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>

namespace redline {

namespace {

// Pieces per worker, so a slow core doesn't hold everyone up.
constexpr size_t kPiecesPerThread = 3;

class Pool {
public:
    Pool()
    {
        const char* off = std::getenv("REDLINE_NO_PARALLEL");
        if (off && *off && *off != '0')
            return;
        // Half the cores: the world streamer's builders, Jolt's physics jobs
        // and the graphics driver have threads of their own.
        const int cores = int(std::thread::hardware_concurrency());
        const int n = std::clamp(cores / 2, 1, 6);
        for (int i = 0; i < n; ++i)
            m_threads.emplace_back([this] { workerLoop(); });
    }
    ~Pool()
    {
        {
            std::lock_guard lock(m_mutex);
            m_stopping = true;
        }
        m_wake.notify_all();
        for (std::thread& t : m_threads)
            t.join();
    }

    int workers() const { return int(m_threads.size()); }

    // False if another job is running (the caller then runs it inline).
    bool run(size_t count, size_t pieceSize, size_t pieces, const ParallelBody& body)
    {
        std::unique_lock busy(m_busy, std::try_to_lock);
        if (!busy.owns_lock() || m_threads.empty())
            return false;
        {
            std::lock_guard lock(m_mutex);
            m_body = &body;
            m_count = count;
            m_pieceSize = pieceSize;
            m_pieces = pieces;
            m_next.store(0);
            m_left.store(pieces);
            ++m_job;
        }
        m_wake.notify_all();
        work(); // the caller takes pieces too
        std::unique_lock lock(m_mutex);
        m_finished.wait(lock, [this] { return m_left.load() == 0 && m_inside == 0; });
        m_body = nullptr;
        return true;
    }

private:
    void work()
    {
        for (;;) {
            const size_t k = m_next.fetch_add(1);
            if (k >= m_pieces)
                return;
            const size_t begin = k * m_pieceSize;
            const size_t end = std::min(m_count, begin + m_pieceSize);
            (*m_body)(begin, end, k);
            if (m_left.fetch_sub(1) == 1) {
                std::lock_guard lock(m_mutex);
                m_finished.notify_all();
            }
        }
    }

    void workerLoop()
    {
        uint64_t seen = 0;
        for (;;) {
            {
                std::unique_lock lock(m_mutex);
                m_wake.wait(lock, [&] { return m_stopping || (m_job != seen && m_body); });
                if (m_stopping)
                    return;
                seen = m_job;
                ++m_inside;
            }
            work();
            {
                std::lock_guard lock(m_mutex);
                --m_inside;
            }
            m_finished.notify_all();
        }
    }

    std::vector<std::thread> m_threads;
    std::mutex m_busy;  // one job at a time
    std::mutex m_mutex;
    std::condition_variable m_wake, m_finished;
    const ParallelBody* m_body = nullptr;
    size_t m_count = 0, m_pieceSize = 0, m_pieces = 0;
    std::atomic<size_t> m_next{0}, m_left{0};
    int m_inside = 0; // workers inside work() for the current job
    uint64_t m_job = 0;
    bool m_stopping = false;
};

Pool& pool()
{
    static Pool p;
    return p;
}

size_t pieceSize(size_t count, size_t grain)
{
    grain = std::max<size_t>(grain, 1);
    const size_t threads = size_t(pool().workers()) + 1;
    // As many pieces as keeps every thread busy, none smaller than the grain.
    const size_t wanted = std::max<size_t>(1, threads * kPiecesPerThread);
    return std::max(grain, (count + wanted - 1) / wanted);
}

} // namespace

size_t parallelPieces(size_t count, size_t grain)
{
    if (count == 0)
        return 0;
    const size_t size = pieceSize(count, grain);
    return (count + size - 1) / size;
}

void parallelFor(size_t count, size_t grain, const ParallelBody& body)
{
    if (count == 0)
        return;
    const size_t size = pieceSize(count, grain);
    const size_t pieces = (count + size - 1) / size;
    if (pieces > 1 && pool().run(count, size, pieces, body))
        return;
    // Inline, the same pieces in order.
    for (size_t k = 0; k < pieces; ++k)
        body(k * size, std::min(count, (k + 1) * size), k);
}

int parallelWorkers()
{
    return pool().workers();
}

// ---- TaskGroup -------------------------------------------------------------

struct TaskGroup::State {
    std::mutex mutex;
    std::condition_variable done;
    std::deque<std::function<void()>> queue; // not yet picked up
    int running = 0;                         // picked up, not finished
    std::exception_ptr error;

    // Runs one queued task if there is one (any thread). False when the queue is empty.
    bool runOne()
    {
        std::function<void()> task;
        {
            std::lock_guard lock(mutex);
            if (queue.empty())
                return false;
            task = std::move(queue.front());
            queue.pop_front();
            ++running;
        }
        std::exception_ptr caught;
        try {
            task();
        } catch (...) {
            caught = std::current_exception();
        }
        {
            std::lock_guard lock(mutex);
            if (caught && !error)
                error = caught;
            --running;
        }
        done.notify_all();
        return true;
    }
};

namespace {

// The threads that pick up TaskGroup tasks: each wakes, takes a group with
// queued work, and runs one of its tasks.
class TaskThreads {
public:
    TaskThreads()
    {
        const char* off = std::getenv("REDLINE_NO_PARALLEL");
        if (off && *off && *off != '0')
            return;
        const int cores = int(std::thread::hardware_concurrency());
        const int n = std::clamp(cores / 2, 1, 6);
        for (int i = 0; i < n; ++i)
            m_threads.emplace_back([this] { loop(); });
    }
    ~TaskThreads()
    {
        {
            std::lock_guard lock(m_mutex);
            m_stopping = true;
        }
        m_wake.notify_all();
        for (std::thread& t : m_threads)
            t.join();
    }
    bool enabled() const { return !m_threads.empty(); }

    void post(TaskGroup::State* group)
    {
        {
            std::lock_guard lock(m_mutex);
            m_ready.push_back(group);
        }
        m_wake.notify_one();
    }
    // A group is going away (after its wait()): drop its leftover entries, so no thread looks at it again.
    // Threads only touch a group without holding m_mutex while one of its tasks is running, and wait() has
    // already seen none running.
    void forget(TaskGroup::State* group)
    {
        std::lock_guard lock(m_mutex);
        m_ready.erase(std::remove(m_ready.begin(), m_ready.end(), group), m_ready.end());
    }

private:
    void loop()
    {
        for (;;) {
            TaskGroup::State* group = nullptr;
            {
                std::unique_lock lock(m_mutex);
                m_wake.wait(lock, [&] { return m_stopping || !m_ready.empty(); });
                if (m_stopping)
                    return;
                group = m_ready.front();
                m_ready.pop_front();
                // Count the task as running before the lock drops, so wait() can't see an empty, idle group in between.
                std::lock_guard g(group->mutex);
                if (group->queue.empty())
                    continue;
                ++group->running;
            }
            // Take the task under the group's own lock, run it, report back.
            std::function<void()> task;
            {
                std::lock_guard g(group->mutex);
                if (!group->queue.empty()) {
                    task = std::move(group->queue.front());
                    group->queue.pop_front();
                }
            }
            std::exception_ptr caught;
            if (task) {
                try {
                    task();
                } catch (...) {
                    caught = std::current_exception();
                }
            }
            {
                std::lock_guard g(group->mutex);
                if (caught && !group->error)
                    group->error = caught;
                --group->running;
                group->done.notify_all(); // (under the lock: wait() may free the group as soon as it sees 0)
            }
        }
    }

    std::vector<std::thread> m_threads;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<TaskGroup::State*> m_ready; // one entry per posted task
    bool m_stopping = false;
};

TaskThreads& taskThreads()
{
    static TaskThreads t;
    return t;
}

} // namespace

TaskGroup::TaskGroup() : m_state(new State) {}

TaskGroup::~TaskGroup()
{
    try {
        wait();
    } catch (...) {
    }
    taskThreads().forget(m_state);
    delete m_state;
}

void TaskGroup::run(std::function<void()> task)
{
    TaskThreads& threads = taskThreads();
    if (!threads.enabled()) { // inline, now; a failure still comes back from wait(), as it would from a worker
        try {
            task();
        } catch (...) {
            std::lock_guard lock(m_state->mutex);
            if (!m_state->error)
                m_state->error = std::current_exception();
        }
        return;
    }
    {
        std::lock_guard lock(m_state->mutex);
        m_state->queue.push_back(std::move(task));
    }
    threads.post(m_state);
}

void TaskGroup::wait()
{
    // Help: run whatever no thread has taken yet.
    while (m_state->runOne()) {
    }
    std::unique_lock lock(m_state->mutex);
    m_state->done.wait(lock, [&] { return m_state->running == 0 && m_state->queue.empty(); });
    if (m_state->error) {
        std::exception_ptr e = m_state->error;
        m_state->error = nullptr;
        lock.unlock();
        std::rethrow_exception(e);
    }
}

} // namespace redline
