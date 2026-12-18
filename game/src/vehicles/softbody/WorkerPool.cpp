#include "WorkerPool.h"

#include <algorithm>
#include <atomic>

namespace sandbox::softbody {

WorkerPool::WorkerPool(int threads)
{
    for (int i = 0; i < threads; ++i)
        m_threads.emplace_back([this] { loop(); });
}

WorkerPool::~WorkerPool()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    for (std::thread& t : m_threads)
        t.join();
}

WorkerPool& WorkerPool::shared()
{
    static WorkerPool pool(std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 4));
    return pool;
}

void WorkerPool::submit(std::function<void()> job)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_queue.push_back(std::move(job));
    }
    m_wake.notify_one();
}

bool WorkerPool::runOne(std::unique_lock<std::mutex>& lock)
{
    if (m_queue.empty())
        return false;
    std::function<void()> job = std::move(m_queue.front());
    m_queue.pop_front();
    ++m_running;
    lock.unlock();
    job();
    lock.lock();
    --m_running;
    if (m_queue.empty() && m_running == 0)
        m_done.notify_all();
    return true;
}

void WorkerPool::loop()
{
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;) {
        m_wake.wait(lock, [this] { return m_stop || !m_queue.empty(); });
        if (m_stop && m_queue.empty())
            return;
        runOne(lock);
    }
}

void WorkerPool::wait()
{
    std::unique_lock<std::mutex> lock(m_mutex);
    while (runOne(lock)) {
    }
    m_done.wait(lock, [this] { return m_queue.empty() && m_running == 0; });
}

void WorkerPool::parallelFor(size_t count, size_t chunk, const std::function<void(size_t, size_t)>& fn)
{
    if (count == 0)
        return;
    chunk = std::max<size_t>(chunk, 1);
    const size_t jobs = (count + chunk - 1) / chunk;
    if (jobs == 1 || m_threads.empty()) {
        fn(0, count);
        return;
    }
    std::atomic<size_t> next{0};
    std::mutex doneMutex;
    std::condition_variable doneCv;
    size_t exited = 0; // helpers that have left the loop (guarded by doneMutex)
    auto work = [&] {
        for (;;) {
            const size_t j = next.fetch_add(1);
            if (j >= jobs)
                break;
            fn(j * chunk, std::min(count, (j + 1) * chunk));
        }
    };
    const size_t helpers = std::min(jobs - 1, m_threads.size());
    for (size_t i = 0; i < helpers; ++i)
        submit([&] {
            work();
            std::lock_guard<std::mutex> lock(doneMutex);
            ++exited;
            doneCv.notify_all();
        });
    work();
    // Every helper must be out of `work` before the locals it uses go away.
    std::unique_lock<std::mutex> lock(doneMutex);
    doneCv.wait(lock, [&] { return exited == helpers; });
}

} // namespace sandbox::softbody
