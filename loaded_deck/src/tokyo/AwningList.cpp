// Which awnings and door curtains each chunk has, as its builder comes to them.
#include "Awnings.h"

#include <mutex>

namespace deck::tokyo {

namespace {
// The builders run on the streamer's threads. A list, once in, never changes or moves.
std::mutex g_lock;
std::map<std::pair<int, int>, std::vector<Awning>> g_listed;
thread_local std::vector<Awning> t_list;
thread_local bool t_listing = false;
} // namespace

void startList()
{
    t_list.clear();
    t_listing = true;
}
void listAwning(const Awning& a)
{
    if (t_listing)
        t_list.push_back(a);
}
void endList(redline::ChunkCoord c)
{
    if (!t_listing)
        return;
    t_listing = false;
    const std::lock_guard hold(g_lock);
    g_listed.try_emplace({c.x, c.z}, t_list); // the same every time it's built
}
const std::vector<Awning>* awningsListed(redline::ChunkCoord c)
{
    const std::lock_guard hold(g_lock);
    const auto it = g_listed.find({c.x, c.z});
    return it == g_listed.end() ? nullptr : &it->second;
}

} // namespace deck::tokyo
