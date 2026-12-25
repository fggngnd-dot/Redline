#include "save/SaveRegistry.h"

#include <redline/Log.h>

#include <algorithm>
#include <sstream>

namespace sandbox::save {

std::string LoadReport::summary() const
{
    std::string s = std::string(legacy ? "old-format save, " : "") + std::to_string(linesRead) + " lines read";
    if (linesIgnored)
        s += ", " + std::to_string(linesIgnored) + " not understood";
    auto list = [&](const char* what, const std::vector<std::string>& v) {
        if (v.empty())
            return;
        s += std::string("; ") + what + ":";
        for (const std::string& k : v)
            s += " " + k;
    };
    list("new-game state for", missing);
    list("too old", tooOld);
    list("from a newer build (kept)", tooNew);
    list("unknown (kept)", unknown);
    return s;
}

void SaveRegistry::add(SectionHooks hooks)
{
    remove(hooks.key);
    const int ord = hooks.order;
    auto at = std::upper_bound(m_sections.begin(), m_sections.end(), ord,
                               [](int o, const SectionHooks& s) { return o < s.order; });
    m_sections.insert(at, std::move(hooks));
}

void SaveRegistry::addLines(const std::string& key, int version, int minVersion, std::function<void(std::ostream&)> write,
                            std::function<bool(const std::string&, int)> read, std::function<void()> reset, int ord)
{
    SectionHooks h;
    h.key = key;
    h.version = version;
    h.minVersion = minVersion;
    h.order = ord;
    h.write = std::move(write);
    h.read = std::move(read);
    h.reset = std::move(reset);
    add(std::move(h));
}

void SaveRegistry::remove(const std::string& key)
{
    m_sections.erase(std::remove_if(m_sections.begin(), m_sections.end(), [&](const SectionHooks& s) { return s.key == key; }),
                     m_sections.end());
}

bool SaveRegistry::has(const std::string& key) const
{
    return std::any_of(m_sections.begin(), m_sections.end(), [&](const SectionHooks& s) { return s.key == key; });
}

Archive SaveRegistry::capture(const std::vector<std::pair<std::string, std::string>>& meta, const std::string& build) const
{
    Archive a;
    a.build = build;
    Section& m = a.put("meta", 1);
    for (const auto& [k, v] : meta)
        m.lines.push_back(v.empty() ? k : k + " " + v);
    for (const SectionHooks& s : m_sections) {
        // A block a newer build wrote for this key: keep theirs (this build
        // couldn't read it, so what it has is only a new game's state).
        if (std::any_of(m_carried.begin(), m_carried.end(), [&](const Section& c) { return c.key == s.key; }))
            continue;
        if (!s.write || s.key == "meta")
            continue;
        std::ostringstream out;
        s.write(out);
        Section& sec = a.put(s.key, s.version);
        std::istringstream in(out.str());
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (!line.empty())
                sec.lines.push_back(line);
        }
    }
    for (const Section& c : m_carried)
        if (!a.find(c.key))
            a.sections.push_back(c);
    return a;
}

void SaveRegistry::resetAll()
{
    m_carried.clear();
    for (SectionHooks& s : m_sections)
        if (s.reset)
            s.reset();
}

LoadReport SaveRegistry::apply(const Archive& a)
{
    LoadReport r;
    resetAll();
    if (a.isLegacy()) {
        r.legacy = true;
        for (const std::string& line : a.legacy) {
            if (line.empty() || line == "end")
                continue;
            const bool meta = line.rfind("meta ", 0) == 0; // only the clock wants one (play time)
            bool claimed = false;
            for (SectionHooks& s : m_sections)
                if (s.readsLegacy && s.read && s.read(line, 0)) {
                    claimed = true;
                    break;
                }
            if (claimed)
                ++r.linesRead;
            else if (!meta)
                ++r.linesIgnored;
        }
    } else {
        for (SectionHooks& s : m_sections) {
            if (s.key == "meta")
                continue;
            const Section* sec = a.find(s.key);
            if (!sec) {
                r.missing.push_back(s.key);
                continue;
            }
            if (sec->version > s.version) {
                r.tooNew.push_back(s.key + " v" + std::to_string(sec->version));
                m_carried.push_back(*sec);
                continue;
            }
            if (sec->version < s.minVersion) {
                r.tooOld.push_back(s.key + " v" + std::to_string(sec->version));
                continue;
            }
            if (!s.read)
                continue;
            for (const std::string& line : sec->lines)
                ++(s.read(line, sec->version) ? r.linesRead : r.linesIgnored);
        }
        for (const Section& sec : a.sections)
            if (sec.key != "meta" && !has(sec.key)) {
                r.unknown.push_back(sec.key);
                m_carried.push_back(sec);
            }
    }
    for (SectionHooks& s : m_sections)
        if (s.finish)
            s.finish();
    redline::log::info("Save: " + r.summary());
    return r;
}

} // namespace sandbox::save
