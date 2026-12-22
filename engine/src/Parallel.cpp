#include "redline/Parallel.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace redline {
namespace {

class Crew {
public:
    Crew()
    {
        const unsigned cores = std::thread::hardware_concurrency();
        const unsigned helpers = std::clamp(cores / 2, 1u, 8u) - 1;
        for (unsigned i = 0; i < helpers; ++i)
            m_threads.emplace_back([this] { serve(); });
    }

    ~Crew()
    {
        {
            std::lock_guard lock(m_mutex);
            m_quit = true;
        }
        m_wake.notify_all();
        for (std::thread& t : m_threads)
            t.join();
    }

    void run(size_t count, size_t grain, const std::function<void(size_t, size_t)>& work)
    {
        std::unique_lock turn(m_turn, std::try_to_lock);
        if (!turn.owns_lock() || m_threads.empty() || count <= grain) {
            if (count > 0)
                work(0, count);
            return;
        }
        {
            std::lock_guard lock(m_mutex);
            m_work = &work;
            m_count = count;
            m_grain = grain;
            m_next = 0;
            ++m_job;
        }
        m_wake.notify_all();
        take(work, count, grain);
        // Everything is handed out: wait for the helpers still on their last run,
        // and close the job so that one waking late finds nothing to join.
        std::unique_lock lock(m_mutex);
        m_work = nullptr;
        m_done.wait(lock, [this] { return m_busy == 0; });
    }

private:
    void take(const std::function<void(size_t, size_t)>& work, size_t count, size_t grain)
    {
        for (size_t at = m_next.fetch_add(grain); at < count; at = m_next.fetch_add(grain))
            work(at, std::min(at + grain, count));
    }

    void serve()
    {
        size_t seen = 0;
        std::unique_lock lock(m_mutex);
        for (;;) {
            m_wake.wait(lock, [&] { return m_quit || (m_work && m_job != seen); });
            if (m_quit)
                return;
            seen = m_job;
            const auto* work = m_work;
            const size_t count = m_count, grain = m_grain;
            ++m_busy;
            lock.unlock();
            take(*work, count, grain);
            lock.lock();
            if (--m_busy == 0)
                m_done.notify_one();
        }
    }

    std::vector<std::thread> m_threads;
    std::mutex m_turn; // one job at a time
    std::mutex m_mutex;
    std::condition_variable m_wake, m_done;
    const std::function<void(size_t, size_t)>* m_work = nullptr;
    size_t m_count = 0, m_grain = 1, m_job = 0;
    int m_busy = 0;
    bool m_quit = false;
    std::atomic<size_t> m_next{0};
};

} // namespace

void parallelRanges(size_t count, size_t grain, const std::function<void(size_t, size_t)>& work)
{
    grain = std::max<size_t>(grain, 1);
    if (count <= grain) {
        if (count > 0)
            work(0, count);
        return;
    }
    static Crew crew;
    crew.run(count, grain, work);
}

} // namespace redline
