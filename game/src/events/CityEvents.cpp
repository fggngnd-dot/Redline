#include "events/CityEvents.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::events {

namespace {

const char* const kNames[] = {"shooting", "gunpoint", "fight",    "carjacking", "hitandrun", "crash",
                              "robbery",  "manhunt",  "shootout", "arrest",     "escape",    "killed",
                              "explosion", "army",    "sighting", "fire"};
static_assert(sizeof(kNames) / sizeof(kNames[0]) == size_t(Kind::Count), "a name for every kind");

// Save lines are space separated, text fields '|' separated: keep both out of text.
std::string clean(const std::string& s) {
    std::string out = s;
    for (char& c : out)
        if (c == '|' || c == '\n' || c == '\r')
            c = '/';
    return out;
}

} // namespace

const char* kindName(Kind k) { return k < Kind::Count ? kNames[size_t(k)] : "?"; }

Kind kindFromName(const std::string& s) {
    for (size_t i = 0; i < size_t(Kind::Count); ++i)
        if (s == kNames[i])
            return Kind(i);
    return Kind::Count;
}

bool isCrime(Kind k) {
    switch (k) {
    case Kind::Shooting:
    case Kind::Gunpoint:
    case Kind::Fight:
    case Kind::Carjacking:
    case Kind::HitAndRun:
    case Kind::Robbery:
    case Kind::Shootout:
    case Kind::Explosion:
        return true;
    default:
        return false;
    }
}

uint32_t CityEventLog::record(CityEvent e) {
    // Calls about one incident fold into the event they're about (same kind,
    // still fresh: a gunfight that goes on for ten minutes is one story).
    if (e.incident != 0)
        for (auto it = m_events.rbegin(); it != m_events.rend(); ++it) {
            CityEvent& old = *it;
            if (old.incident != e.incident || old.kind != e.kind || old.closed)
                continue;
            if (e.time - old.updated > 600.0f)
                break;
            old.callers += std::max(1, e.callers);
            old.severity = std::max(old.severity, e.severity);
            old.stars = std::max(old.stars, e.stars);
            old.updated = e.time;
            old.player = old.player || e.player;
            if (old.suspect.empty() || (!e.suspect.empty() && e.suspect.size() > old.suspect.size()))
                old.suspect = e.suspect;
            if (old.look.empty())
                old.look = e.look;
            if (!old.outfitHash)
                old.outfitHash = e.outfitHash;
            if (old.place.empty())
                old.place = e.place;
            ++m_version;
            return old.id;
        }
    e.id = m_nextId++;
    e.updated = e.time;
    e.callers = std::max(1, e.callers);
    e.severity = std::clamp(e.severity, 1, 5);
    m_events.push_back(std::move(e));
    if (m_events.size() > kEventsKept)
        m_events.erase(m_events.begin(), m_events.begin() + (m_events.size() - kEventsKept));
    ++m_version;
    return m_events.back().id;
}

CityEvent* CityEventLog::find(uint32_t id) {
    for (CityEvent& e : m_events)
        if (e.id == id)
            return &e;
    return nullptr;
}

const CityEvent* CityEventLog::find(uint32_t id) const {
    for (const CityEvent& e : m_events)
        if (e.id == id)
            return &e;
    return nullptr;
}

CityEvent* CityEventLog::openManhunt() {
    for (auto it = m_events.rbegin(); it != m_events.rend(); ++it)
        if (it->kind == Kind::Manhunt && !it->closed)
            return &*it;
    return nullptr;
}

std::vector<const CityEvent*> CityEventLog::since(float time) const {
    std::vector<const CityEvent*> out;
    for (const CityEvent& e : m_events)
        if (e.updated > time)
            out.push_back(&e);
    return out;
}

const CityEvent* CityEventLog::playerCrimeNear(const glm::vec3& at, float radius, float now, float seconds) const {
    for (auto it = m_events.rbegin(); it != m_events.rend(); ++it) {
        const CityEvent& e = *it;
        if (now - e.time > seconds)
            break;
        if (!e.player || !isCrime(e.kind) || e.time > now)
            continue;
        const glm::vec2 d(e.position.x - at.x, e.position.z - at.z);
        if (glm::dot(d, d) <= radius * radius)
            return &e;
    }
    return nullptr;
}

void CityEventLog::clear() {
    m_events.clear();
    ++m_version;
}

void CityEventLog::save(std::ostream& out) const {
    out << "cityevents next " << m_nextId << '\n';
    for (const CityEvent& e : m_events)
        out << "cityevent " << e.id << ' ' << e.incident << ' ' << kindName(e.kind) << ' ' << e.position.x << ' '
            << e.position.y << ' ' << e.position.z << ' ' << e.time << ' ' << e.updated << ' ' << e.day << ' ' << e.hour
            << ' ' << e.outfitHash << ' ' << e.severity << ' ' << e.stars << ' ' << e.callers << ' ' << int(e.player)
            << ' ' << int(e.closed) << ' ' << clean(e.place) << '|' << clean(e.what) << '|' << clean(e.suspect) << '|' << clean(e.look) << '\n';
}

bool CityEventLog::loadLine(const std::string& line) {
    if (line.rfind("cityevents next ", 0) == 0) {
        std::istringstream in(line.substr(16));
        uint32_t next = 1;
        // The start of a saved log: it replaces whatever this session had.
        m_events.clear();
        if (in >> next)
            m_nextId = std::max<uint32_t>(1, next);
        ++m_version;
        return true;
    }
    if (line.rfind("cityevent ", 0) != 0)
        return false;
    std::istringstream in(line.substr(10));
    CityEvent e;
    std::string kind;
    int player = 0, closed = 0;
    if (!(in >> e.id >> e.incident >> kind >> e.position.x >> e.position.y >> e.position.z >> e.time >> e.updated >>
          e.day >> e.hour >> e.outfitHash >> e.severity >> e.stars >> e.callers >> player >> closed))
        return true; // ours, but broken: skip it
    e.kind = kindFromName(kind);
    if (e.kind == Kind::Count)
        return true;
    e.player = player != 0;
    e.closed = closed != 0;
    std::string rest;
    std::getline(in, rest);
    if (!rest.empty() && rest[0] == ' ')
        rest.erase(0, 1);
    const size_t a = rest.find('|');
    const size_t b = a == std::string::npos ? std::string::npos : rest.find('|', a + 1);
    e.place = rest.substr(0, a);
    if (a != std::string::npos)
        e.what = rest.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
    const size_t c = b == std::string::npos ? std::string::npos : rest.find('|', b + 1);
    if (b != std::string::npos)
        e.suspect = rest.substr(b + 1, c == std::string::npos ? std::string::npos : c - b - 1);
    if (c != std::string::npos)
        e.look = rest.substr(c + 1);
    m_nextId = std::max(m_nextId, e.id + 1);
    m_events.push_back(std::move(e));
    if (m_events.size() > kEventsKept)
        m_events.erase(m_events.begin());
    ++m_version;
    return true;
}

} // namespace sandbox::events
