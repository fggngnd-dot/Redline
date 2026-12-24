#include "redline/VideoMemoryBudget.h"

#include <algorithm>
#include <cstdio>

namespace redline {

int VideoMemoryBudget::add(Category category)
{
    const int id = m_nextId++;
    m_entries.push_back({id, std::move(category)});
    std::stable_sort(m_entries.begin(), m_entries.end(),
                     [](const Entry& a, const Entry& b) { return a.category.order < b.category.order; });
    return id;
}

void VideoMemoryBudget::remove(int id)
{
    std::erase_if(m_entries, [id](const Entry& e) { return e.id == id; });
}

void VideoMemoryBudget::update(double usageMB, double budgetMB)
{
    if (usageMB <= 0.0 || budgetMB <= 0.0) {
        m_usage = m_budget = m_target = 0.0;
        return;
    }
    m_usage = usageMB;
    m_budget = budgetMB;
    m_target = budgetMB - std::max(kReserveMB, kReserveShare * budgetMB);
    double over = m_usage - m_target;
    if (over <= 0.0)
        return;
    ++m_shrinks;
    for (Entry& e : m_entries) {
        if (over <= 0.0)
            break;
        if (!e.category.shrink)
            continue;
        const double freed = std::max(0.0, e.category.shrink(over));
        m_freed += freed;
        over -= freed;
        // (usage itself is measured again next frame: Windows' number lags
        // the frees until the GPU has finished with the memory)
    }
}

std::string VideoMemoryBudget::summary() const
{
    std::string out;
    for (const Entry& e : m_entries) {
        if (!e.category.usedMB)
            continue;
        char part[96];
        std::snprintf(part, sizeof part, "%s%s %.0f MB", out.empty() ? "" : ", ", e.category.name.c_str(),
                      e.category.usedMB());
        out += part;
    }
    return out;
}

} // namespace redline
