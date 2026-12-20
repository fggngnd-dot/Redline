#include "redline/Parallel.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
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

} // namespace redline
