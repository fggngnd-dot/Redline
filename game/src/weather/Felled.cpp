#include "weather/Felled.h"

#include "Random.h"

#include <atomic>
#include <cmath>
#include <mutex>
#include <shared_mutex>
#include <unordered_set>

namespace sandbox {

namespace {

std::shared_mutex g_mutex;
std::unordered_set<uint64_t> g_down;
std::atomic<size_t> g_count{0};

uint64_t fullKey(FelledKind kind, uint64_t key) { return hashOf(uint64_t(kind) * 0x5f3759dfULL, key); }

} // namespace

uint64_t treeKey(const glm::vec3& base)
{
    return hashOf(0x7EE5, int64_t(std::lround(base.x * 10.0f)), int64_t(std::lround(base.z * 10.0f)));
}

void setFelled(FelledKind kind, uint64_t key, bool down)
{
    std::unique_lock lock(g_mutex);
    if (down)
        g_down.insert(fullKey(kind, key));
    else
        g_down.erase(fullKey(kind, key));
    g_count = g_down.size();
}

bool felled(FelledKind kind, uint64_t key)
{
    if (g_count.load(std::memory_order_relaxed) == 0)
        return false;
    std::shared_lock lock(g_mutex);
    return g_down.count(fullKey(kind, key)) != 0;
}

bool anyFelled() { return g_count.load(std::memory_order_relaxed) != 0; }

void clearFelled()
{
    std::unique_lock lock(g_mutex);
    g_down.clear();
    g_count = 0;
}

} // namespace sandbox
