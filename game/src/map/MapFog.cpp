#include "map/MapFog.h"

#include <algorithm>
#include <cmath>
#include <ostream>
#include <sstream>

namespace sandbox::map {

MapFog::MapFog(glm::vec2 worldMin, glm::vec2 worldMax) : m_min(worldMin)
{
    m_w = std::max(1, int(std::ceil((worldMax.x - worldMin.x) / kCell)));
    m_h = std::max(1, int(std::ceil((worldMax.y - worldMin.y) / kCell)));
    m_cells.assign(size_t(m_w) * size_t(m_h), 0);
}

void MapFog::reveal(glm::vec2 at, float radius)
{
    m_started = true;
    const glm::vec2 g = (at - m_min) / kCell;
    const float r = radius / kCell;
    const int x0 = std::max(0, int(std::floor(g.x - r))), x1 = std::min(m_w - 1, int(std::ceil(g.x + r)));
    const int y0 = std::max(0, int(std::floor(g.y - r))), y1 = std::min(m_h - 1, int(std::ceil(g.y + r)));
    bool changed = false;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - g.x, dy = float(y) + 0.5f - g.y;
            if (dx * dx + dy * dy > r * r)
                continue;
            uint8_t& c = m_cells[size_t(y) * size_t(m_w) + size_t(x)];
            if (!c) {
                c = 1;
                changed = true;
            }
        }
    if (changed)
        m_dirty = true;
}

void MapFog::revealAll()
{
    std::fill(m_cells.begin(), m_cells.end(), uint8_t(1));
    m_started = true;
    m_dirty = true;
}

void MapFog::clear()
{
    std::fill(m_cells.begin(), m_cells.end(), uint8_t(0));
    m_started = false;
    m_dirty = true;
}

bool MapFog::explored(glm::vec2 at) const
{
    const int x = int(std::floor((at.x - m_min.x) / kCell)), y = int(std::floor((at.y - m_min.y) / kCell));
    if (x < 0 || y < 0 || x >= m_w || y >= m_h)
        return false;
    return m_cells[size_t(y) * size_t(m_w) + size_t(x)] != 0;
}

void MapFog::rebuild() const
{
    m_dirty = false;
    m_mips.clear();
    Mip base;
    base.w = m_w;
    base.h = m_h;
    base.v.resize(m_cells.size());
    for (size_t i = 0; i < m_cells.size(); ++i)
        base.v[i] = m_cells[i] ? 255 : 0;
    m_mips.push_back(std::move(base));
    while (m_mips.back().w > 1 || m_mips.back().h > 1) {
        const Mip& a = m_mips.back();
        Mip b;
        b.w = (a.w + 1) / 2;
        b.h = (a.h + 1) / 2;
        b.v.resize(size_t(b.w) * size_t(b.h));
        for (int y = 0; y < b.h; ++y)
            for (int x = 0; x < b.w; ++x) {
                int sum = 0, n = 0;
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        const int sx = x * 2 + i, sy = y * 2 + j;
                        if (sx < a.w && sy < a.h) {
                            sum += a.v[size_t(sy) * size_t(a.w) + size_t(sx)];
                            ++n;
                        }
                    }
                b.v[size_t(y) * size_t(b.w) + size_t(x)] = uint8_t(sum / std::max(n, 1));
            }
        m_mips.push_back(std::move(b));
        if (m_mips.size() > 12)
            break;
    }
}

float MapFog::coverage(glm::vec2 at, int level) const
{
    if (m_dirty || m_mips.empty())
        rebuild();
    level = std::clamp(level, 0, int(m_mips.size()) - 1);
    const Mip& m = m_mips[size_t(level)];
    const float c = cellSize(level);
    const int x = int(std::floor((at.x - m_min.x) / c)), y = int(std::floor((at.y - m_min.y) / c));
    if (x < 0 || y < 0 || x >= m.w || y >= m.h)
        return 0.0f;
    return float(m.v[size_t(y) * size_t(m.w) + size_t(x)]) / 255.0f;
}

float MapFog::fraction() const
{
    size_t n = 0;
    for (uint8_t c : m_cells)
        n += c;
    return m_cells.empty() ? 0.0f : float(n) / float(m_cells.size());
}

// "mapfog W H v0 n0 n1 n2 ...": the first run's value, then run lengths alternating 0 / 1.
void MapFog::save(std::ostream& f, const std::string& state) const
{
    f << "mapfog " << (state.empty() ? "" : state + " ") << m_w << ' ' << m_h << ' ' << int(m_cells.empty() ? 0 : m_cells[0]);
    size_t i = 0;
    while (i < m_cells.size()) {
        size_t j = i;
        while (j < m_cells.size() && m_cells[j] == m_cells[i])
            ++j;
        f << ' ' << (j - i);
        i = j;
    }
    f << '\n';
}

bool MapFog::loadLine(const std::string& line)
{
    std::string key;
    if (!lineKey(line, key))
        return false;
    std::istringstream in(line.substr(7 + (key.empty() ? 0 : key.size() + 1)));
    int w = 0, h = 0, v = 0;
    if (!(in >> w >> h >> v))
        return true;
    if (w != m_w || h != m_h)
        return true; // the island changed size: start the fog again (a new game would)
    size_t at = 0, run = 0;
    uint8_t value = uint8_t(v ? 1 : 0);
    while (in >> run && at < m_cells.size()) {
        const size_t end = std::min(m_cells.size(), at + run);
        std::fill(m_cells.begin() + long(at), m_cells.begin() + long(end), value);
        at = end;
        value = uint8_t(1 - value);
    }
    m_started = true;
    m_dirty = true;
    return true;
}

bool MapFog::lineKey(const std::string& line, std::string& key)
{
    if (line.rfind("mapfog ", 0) != 0)
        return false;
    key.clear();
    const size_t at = 7;
    if (at < line.size() && ((line[at] >= 'a' && line[at] <= 'z') || (line[at] >= 'A' && line[at] <= 'Z')))
        key = line.substr(at, line.find(' ', at) == std::string::npos ? std::string::npos : line.find(' ', at) - at);
    return true;
}

} // namespace sandbox::map
