#include "TrafficLaw.h"

#include "../Streets.h"
#include "../World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::law {

namespace {
constexpr float kMph = 2.23694f; // m/s -> mph

const std::array<OffenceInfo, kOffences> kInfo = {{
    {"Speeding", "a speeder", 120, false, false, 0},
    {"Disobeyed a red light", "a vehicle that ran a red light", 120, false, false, 0},
    {"Drove on the wrong side of the road", "a vehicle on the wrong side of the road", 150, false, false, 0},
    {"Drove on the sidewalk", "a vehicle driving on the sidewalk", 150, false, false, 0},
    {"Collision with a vehicle", "a vehicle involved in a collision", 250, false, false, 0},
    {"Reckless driving", "a reckless driver", 750, false, false, 0},
    {"No headlights after dark", "a vehicle with no lights", 75, false, true, 0},
    {"Unsafe vehicle", "a badly damaged vehicle", 75, false, true, 0},
    {"Possession of a stolen vehicle", "a stolen vehicle", 0, true, false, 0},
    {"Outstanding warrant", "a driver with a warrant", 0, true, false, 0},
    {"Driving under the influence", "an impaired driver", 1000, true, false, 0},
    {"Possession of a controlled substance", "narcotics", 750, true, false, 0},
    {"Weapon displayed at a traffic stop", "a driver with a gun", 0, true, false, 2},
    {"Fleeing and eluding a peace officer", "a vehicle failing to yield", 0, true, false, 1},
    {"Aggravated battery to a peace officer (vehicle)", "a vehicle that rammed a patrol car", 0, true, false, 3},
    {"Handheld phone while driving", "a driver on a cell phone", 75, false, false, 0},
}};

float decay(float age) { return age < 0.0f ? 1.0f : std::exp(-age * 0.6931f / Record::kGameDay); }

} // namespace

const OffenceInfo& info(Offence o) { return kInfo[size_t(std::clamp(int(o), 0, kOffences - 1))]; }

int fineFor(Offence o, int mphOver)
{
    if (o != Offence::Speeding)
        return info(o).fine;
    if (mphOver >= 35) return 1000; // Class A misdemeanour
    if (mphOver >= 26) return 500;  // Class B misdemeanour
    if (mphOver >= 21) return 140;
    return 120;
}

bool moving(Offence o)
{
    switch (o) {
    case Offence::Speeding:
    case Offence::RedLight:
    case Offence::WrongSide:
    case Offence::Sidewalk:
    case Offence::HitCar:
    case Offence::Reckless:
    case Offence::NoHeadlights:
    case Offence::Unsafe:
    case Offence::PhoneDriving:
        return true;
    default:
        return false;
    }
}

// ---- Where you are on the grid ---------------------------------------------------

RoadSpot roadSpot(const World& w, glm::vec2 p)
{
    RoadSpot s;
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = p - w.origin();
    const int cx = int(std::floor(rel.x / pitch)), cz = int(std::floor(rel.y / pitch));
    const float fx = rel.x - float(cx) * pitch, fz = rel.y - float(cz) * pitch;
    const glm::vec2 corner = w.origin() + glm::vec2(float(cx), float(cz)) * pitch;
    s.bx = cx;
    s.bz = cz;
    s.lx = cx;
    s.lz = cz;
    if (fx < rw && fz < rw) {
        s.kind = RoadSpot::Kind::Junction;
        s.road = uint8_t(w.intersectionKind(cx, cz));
        s.centre = corner + glm::vec2(rw * 0.5f);
    } else if (fz < rw) {
        s.kind = RoadSpot::Kind::Road;
        s.alongX = true;
        s.road = uint8_t(w.roadX(cx, cz));
        s.centre = {p.x, corner.y + rw * 0.5f};
    } else if (fx < rw) {
        s.kind = RoadSpot::Kind::Road;
        s.alongX = false;
        s.road = uint8_t(w.roadZ(cx, cz));
        s.centre = {corner.x + rw * 0.5f, p.y};
    }
    if (s.kind != RoadSpot::Kind::Block && RoadKind(s.road) == RoadKind::None)
        s.kind = RoadSpot::Kind::Block; // a grid line with no road on it (fields, the lake...)
    return s;
}

float limitAt(const World& w, glm::vec2 p)
{
    const RoadSpot s = roadSpot(w, p);
    if (s.kind == RoadSpot::Kind::Block)
        return 0.0f;
    return streets::speedLimit(RoadKind(s.road));
}

// ---- Watching the driving ------------------------------------------------------------

std::vector<Happened> DrivingWatch::step(const World& w, const DrivingSample& s)
{
    std::vector<Happened> out;
    const glm::vec2 p{s.position.x, s.position.z};
    const glm::vec2 v{s.velocity.x, s.velocity.z};
    const float speed = glm::length(v);
    const RoadSpot spot = roadSpot(w, p);
    auto episode = [&](Offence o, int over = 0, int limit = 0) {
        out.push_back({o, over, limit});
        m_recent.push_back(s.time);
    };

    // The limit: the road you're on (in a junction, the one you came off).
    float limit = m_lastLimit;
    if (spot.kind != RoadSpot::Kind::Block)
        limit = streets::speedLimit(RoadKind(spot.road));
    m_lastLimit = limit;
    m_limitMph = int(std::lround(limit * kMph));
    m_mphOver = int(std::floor((speed - limit) * kMph));

    // Speeding: over the cushion for a second; said again every couple of seconds
    // while it goes on (a patrol car that only now sees it can still clock you).
    if (spot.kind != RoadSpot::Kind::Block && float(m_mphOver) > cushionMph) {
        m_speedingFor += s.dt;
        if (m_speedingFor > 1.0f && s.time >= m_nextSpeeding) {
            const bool fresh = m_nextSpeeding < s.time - 4.0f;
            out.push_back({Offence::Speeding, m_mphOver, m_limitMph});
            if (fresh)
                m_recent.push_back(s.time);
            if (m_mphOver >= 35 && fresh)
                out.push_back({Offence::Reckless, m_mphOver, m_limitMph});
            m_nextSpeeding = s.time + 2.0f;
        }
    } else {
        m_speedingFor = 0.0f;
    }

    // Red light: rolling over a live signal's stop line on red.
    if (m_haveLast && spot.kind == RoadSpot::Kind::Junction && m_last.kind == RoadSpot::Kind::Road && speed > 2.5f &&
        s.time >= m_nextLights) {
        const glm::vec2 axis = m_last.alongX ? glm::vec2(1.0f, 0.0f) : glm::vec2(0.0f, 1.0f);
        if (std::abs(glm::dot(v, axis)) > 0.7f * speed &&
            streets::signalFor(w, spot.lx, spot.lz, m_last.alongX, s.time) == Signal::Red) {
            episode(Offence::RedLight);
            m_nextLights = s.time + 3.0f;
        }
    }

    // Wrong side of the road (we drive on the right). Overtaking for a moment is fine.
    bool wrong = false;
    if (spot.kind == RoadSpot::Kind::Road && speed > 3.0f) {
        const glm::vec2 axis = spot.alongX ? glm::vec2(1.0f, 0.0f) : glm::vec2(0.0f, 1.0f);
        const float along = glm::dot(v, axis);
        if (std::abs(along) > 0.75f * speed) {
            const glm::vec2 d = axis * (along > 0.0f ? 1.0f : -1.0f);
            const float lateral = glm::dot(p - spot.centre, rightOf(d));
            wrong = lateral < -1.2f;
        }
    }
    m_wrongFor = wrong ? m_wrongFor + s.dt : 0.0f;
    if (m_wrongFor > 1.5f && s.time >= m_nextWrong) {
        if (m_nextWrong < s.time - 6.0f)
            m_recent.push_back(s.time);
        out.push_back({Offence::WrongSide, 0, m_limitMph});
        m_nextWrong = s.time + 3.0f;
    }

    // The sidewalk (or through a park, a lot) in town.
    const bool onSidewalk = spot.kind == RoadSpot::Kind::Block && speed > 4.0f && w.isUrban(spot.bx, spot.bz) &&
                            streets::hasSidewalk(w, spot.bx, spot.bz);
    m_sidewalkFor = onSidewalk ? m_sidewalkFor + s.dt : 0.0f;
    if (m_sidewalkFor > 1.2f && s.time >= m_nextSidewalk) {
        if (m_nextSidewalk < s.time - 6.0f)
            m_recent.push_back(s.time);
        out.push_back({Offence::Sidewalk, 0, m_limitMph});
        m_nextSidewalk = s.time + 3.0f;
    }

    // Crashes into other cars.
    for (int i = 0; i < s.carHits; ++i)
        episode(Offence::HitCar);

    // Equipment: lights off after dark, a car held together with tape.
    if (speed > 3.0f && s.time >= m_nextUnsafe) {
        if (s.night && !s.headlights) {
            out.push_back({Offence::NoHeadlights, 0, m_limitMph});
            m_nextUnsafe = s.time + 4.0f;
        } else if (s.damage > 0.6f) {
            out.push_back({Offence::Unsafe, 0, m_limitMph});
            m_nextUnsafe = s.time + 6.0f;
        }
    }

    // A phone in the hand at the wheel, for more than a glance.
    m_phoneFor = s.onPhone && speed > 3.0f ? m_phoneFor + s.dt : 0.0f;
    if (m_phoneFor > 3.0f && s.time >= m_nextPhone) {
        out.push_back({Offence::PhoneDriving, 0, m_limitMph});
        m_nextPhone = s.time + 20.0f;
    }

    // Reckless: three separate offences inside twenty seconds.
    m_recent.erase(std::remove_if(m_recent.begin(), m_recent.end(), [&](float t) { return s.time - t > 20.0f; }), m_recent.end());
    if (m_recent.size() >= 3) {
        out.push_back({Offence::Reckless, std::max(0, m_mphOver), m_limitMph});
        m_recent.clear();
    }

    m_last = spot;
    m_haveLast = true;
    return out;
}

// ---- The record ----------------------------------------------------------------------

void Record::crime(int stars, float time)
{
    // The same spree (a burst of shots, a crime seen twice): one entry, as bad as the worst of it.
    if (!m_crimes.empty() && time - m_crimes.back().time < 1.5f && time >= m_crimes.back().time) {
        m_crimes.back().stars = std::max(m_crimes.back().stars, std::clamp(stars, 0, 5));
        return;
    }
    m_crimes.push_back({std::clamp(stars, 0, 5), time});
    // Forget what's three game days old.
    m_crimes.erase(std::remove_if(m_crimes.begin(), m_crimes.end(), [&](const Entry& e) { return time - e.time > 3.0f * kGameDay; }),
                   m_crimes.end());
    if (m_crimes.size() > 200)
        m_crimes.erase(m_crimes.begin(), m_crimes.begin() + 50);
}

float Record::priors(float time) const
{
    float sum = 0.0f;
    for (const Entry& e : m_crimes)
        if (e.stars >= 1 && time - e.time < 3.0f * kGameDay)
            sum += (e.stars >= 2 ? 1.0f : 0.5f) * decay(time - e.time);
    return sum + 0.5f * float(m_fled);
}

float Record::notoriety(float time) const
{
    // A spree (several crimes this minute) counts as one: the heat already covers it.
    float sum = 0.0f;
    float lastAt = -1e9f;
    for (const Entry& e : m_crimes) {
        if (e.stars < 1 || time - e.time > 3.0f * kGameDay || time - e.time < 60.0f)
            continue;
        if (e.time - lastAt < 60.0f)
            continue;
        lastAt = e.time;
        sum += (e.stars >= 2 ? 1.0f : 0.5f) * decay(time - e.time);
    }
    sum += 0.5f * float(m_fled);
    return std::clamp(sum * 0.25f, 0.0f, 1.0f);
}

int Record::recentTickets(float time) const
{
    int n = 0;
    for (float t : m_tickets)
        n += time - t < kGameDay ? 1 : 0;
    return n;
}

void Record::ticket(int fine, float time)
{
    m_tickets.push_back(time);
    if (fine > 0) {
        m_owed += fine;
        ++m_unpaid;
    }
}

void Record::paid(int dollars)
{
    if (dollars <= 0)
        return;
    m_owed = std::max(0, m_owed - dollars);
    if (m_owed == 0)
        m_unpaid = 0;
}

std::string Record::warrantFor() const
{
    if (!m_warrant.empty())
        return m_warrant;
    if (m_owed > 1500 || m_unpaid >= 3)
        return "unpaid traffic fines";
    return {};
}

void Record::addWarrant(const std::string& why)
{
    if (m_warrant.empty())
        m_warrant = why;
}

void Record::reportStolen(uint32_t carId, float from)
{
    auto it = m_stolen.find(carId);
    if (it == m_stolen.end() || from < it->second)
        m_stolen[carId] = from;
}

bool Record::stolen(uint32_t carId, float time) const
{
    auto it = m_stolen.find(carId);
    return it != m_stolen.end() && time >= it->second;
}

void Record::fled(float time)
{
    ++m_fled;
    crime(1, time);
}

int Record::booked(int charges, int base)
{
    const int bail = base + std::max(0, charges) + m_owed;
    m_owed = 0;
    m_unpaid = 0;
    m_warrant.clear();
    m_wantedCars.clear();
    return bail;
}

void Record::save(std::ostream& out) const
{
    std::string w = m_warrant;
    std::replace(w.begin(), w.end(), ' ', '_');
    out << "record " << m_owed << ' ' << m_unpaid << ' ' << m_fled << ' ' << (w.empty() ? "-" : w) << '\n';
}

bool Record::loadLine(const std::string& line)
{
    if (line.rfind("record ", 0) != 0)
        return false;
    std::istringstream in(line.substr(7));
    std::string w;
    in >> m_owed >> m_unpaid >> m_fled >> w;
    if (w == "-")
        w.clear();
    std::replace(w.begin(), w.end(), '_', ' ');
    m_warrant = w;
    return true;
}

// ---- What happens at the window ------------------------------------------------------

Verdict decide(const std::vector<Seen>& seen, const std::vector<Offence>& found, const Record& record, float time)
{
    Verdict v;
    char buf[200];
    // The worst of each kind (the fastest speeding, one of everything else).
    std::array<int, kOffences> worst;
    worst.fill(-1);
    int limitMph = 28;
    for (const Seen& s : seen) {
        worst[size_t(s.what)] = std::max(worst[size_t(s.what)], s.mphOver);
        if (s.what == Offence::Speeding && s.mphOver >= worst[size_t(s.what)])
            limitMph = s.limitMph > 0 ? s.limitMph : limitMph;
    }
    for (Offence f : found)
        worst[size_t(f)] = std::max(worst[size_t(f)], 0);
    // Reckless driving takes in the speeding and the rest.
    if (worst[size_t(Offence::Reckless)] >= 0 && worst[size_t(Offence::Speeding)] < 35)
        worst[size_t(Offence::Speeding)] = -1;

    bool arrest = false;
    int moves = 0, equipment = 0, total = 0;
    for (int i = 0; i < kOffences; ++i) {
        if (worst[size_t(i)] < 0)
            continue;
        const Offence o = Offence(i);
        const OffenceInfo& in = info(o);
        const int fine = fineFor(o, worst[size_t(i)]);
        if (o == Offence::Speeding)
            std::snprintf(buf, sizeof buf, "%s, %d mph over a %d mph limit", in.name, worst[size_t(i)], limitMph);
        else
            std::snprintf(buf, sizeof buf, "%s", in.name);
        std::string line = buf;
        if (in.arrest) {
            if (!arrest)
                v.reason = in.name;
            arrest = true;
        } else {
            if (in.equipment)
                ++equipment;
            else
                ++moves;
            total += fine;
        }
        if (fine > 0) {
            std::snprintf(buf, sizeof buf, "  $%d", fine);
            line += buf;
        }
        v.lines.push_back(line);
    }
    const int tickets = record.recentTickets(time);
    if (arrest) {
        v.kind = Verdict::Kind::Arrest;
        v.fine = total;
        return v;
    }
    if (moves > 0 && tickets >= 2) {
        // A third ticket in a day: the licence is gone, and so is he.
        v.kind = Verdict::Kind::Arrest;
        v.reason = "Driving while licence suspended";
        v.lines.push_back("Driving while licence suspended (3 citations in one day)");
        v.fine = total;
        return v;
    }
    // A warning: only lights or a broken car, or a little over the limit on a clean record.
    const bool clean = tickets == 0 && record.owed() == 0 && record.notoriety(time) <= 0.0f && record.fledStops() == 0;
    const bool small = moves == 1 && worst[size_t(Offence::Speeding)] >= 0 && worst[size_t(Offence::Speeding)] < 15;
    if ((moves == 0 && tickets == 0) || (clean && small)) {
        v.kind = Verdict::Kind::Warning;
        v.fine = 0;
        return v;
    }
    v.kind = Verdict::Kind::Ticket;
    v.fine = tickets == 1 ? total * 3 / 2 : total; // a second one today costs more
    if (tickets == 1)
        v.lines.push_back("Second citation today: fines x1.5");
    return v;
}

} // namespace sandbox::law
