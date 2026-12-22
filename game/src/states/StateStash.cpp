#include "states/StateStash.h"

#include <sstream>

namespace sandbox::states {

void StateStash::keep(State s, const std::string& text)
{
    std::vector<std::string>& lines = m_lines[s];
    lines.clear();
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r')
            l.pop_back();
        if (!l.empty() && l.rfind("cash ", 0) != 0)
            lines.push_back(l);
    }
}

std::vector<std::string> StateStash::take(State s)
{
    const auto it = m_lines.find(s);
    if (it == m_lines.end())
        return {};
    std::vector<std::string> out = std::move(it->second);
    m_lines.erase(it);
    return out;
}

size_t StateStash::lineCount(State s) const
{
    const auto it = m_lines.find(s);
    return it == m_lines.end() ? 0 : it->second.size();
}

std::vector<std::string> StateStash::saveLines() const
{
    std::vector<std::string> out;
    for (const auto& [s, lines] : m_lines)
        for (const std::string& l : lines)
            out.push_back(std::string(info(s).key) + " " + l);
    return out;
}

void StateStash::readSaveLines(const std::vector<std::string>& lines, State current)
{
    m_lines.clear();
    for (const std::string& l : lines) {
        const size_t sp = l.find(' ');
        if (sp == std::string::npos)
            continue;
        const auto s = fromKey(std::string_view(l).substr(0, sp));
        if (s && *s != current)
            m_lines[*s].push_back(l.substr(sp + 1));
    }
}

} // namespace sandbox::states
