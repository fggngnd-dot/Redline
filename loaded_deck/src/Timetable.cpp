#include "Timetable.h"

#include "Night.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <locale>
#include <sstream>

namespace deck {

namespace {
constexpr float kMinute = 1.0f / 60.0f;

uint64_t streamFor(uint64_t seed, const std::string& id) // FNV-1a over the id, stirred with the seed
{
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : id)
        h = (h ^ c) * 1099511628211ULL;
    h ^= seed * 0x9E3779B97F4A7C15ULL;
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ULL;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBULL;
    return h ^ (h >> 31);
}

bool number(const std::string& s, float& out)
{
    std::istringstream in(s);
    in.imbue(std::locale::classic());
    return bool(in >> out) && in.peek() == std::char_traits<char>::eof();
}
// "21:30", "1:15" (after midnight), "6:00" (the end)
bool clock(const std::string& s, float& out)
{
    const size_t colon = s.find(':');
    float h = 0.0f, m = 0.0f;
    if (colon == std::string::npos || !number(s.substr(0, colon), h) || !number(s.substr(colon + 1), m) || h < 0.0f || h > 24.0f || m < 0.0f || m >= 60.0f)
        return false;
    out = h + m * kMinute + (h < 12.0f ? 24.0f : 0.0f);
    return out >= kNightFrom && out <= kNightTo;
}
// "20m", "2.5h"
bool length(const std::string& s, float& out)
{
    if (s.size() < 2 || !number(s.substr(0, s.size() - 1), out) || out < 0.0f)
        return false;
    if (s.back() == 'm')
        out *= kMinute;
    return s.back() == 'm' || s.back() == 'h';
}
template <class F> bool span(const std::string& s, Span& out, F one)
{
    const size_t dots = s.find("..");
    if (dots == std::string::npos) {
        const bool ok = one(s, out.lo);
        out.hi = out.lo;
        return ok;
    }
    return one(s.substr(0, dots), out.lo) && one(s.substr(dots + 2), out.hi) && out.lo <= out.hi;
}
// Words; "quoted text" is one word; # starts a remark.
std::vector<std::string> words(const std::string& line)
{
    std::vector<std::string> out;
    for (size_t i = 0; i < line.size();) {
        if (line[i] == ' ' || line[i] == '\t' || line[i] == '\r') {
            ++i;
        } else if (line[i] == '#') {
            break;
        } else if (line[i] == '"') {
            const size_t end = std::min(line.find('"', i + 1), line.size());
            out.push_back(line.substr(i + 1, end - i - 1));
            i = end + 1;
        } else {
            const size_t end = std::min(line.find_first_of(" \t\r", i), line.size());
            out.push_back(line.substr(i, end - i));
            i = end;
        }
    }
    return out;
}
template <class T> int indexOf(const std::vector<T>& v, const std::string& id)
{
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].id == id)
            return int(i);
    return -1;
}
} // namespace

Storm typhoon()
{
    return [](float hour) { return weatherAt(hour, 0.0f).wind; };
}

std::string clockText(float hour)
{
    const int minutes = int(std::floor(hour * 60.0f + 0.5f)), h = minutes / 60 % 24;
    char b[32];
    std::snprintf(b, sizeof b, "%d:%02d %s", h % 12 ? h % 12 : 12, minutes % 60, h >= 12 ? "pm" : "am");
    return b;
}

int Timetable::place(const std::string& id) const { return indexOf(m_places, id); }
int Timetable::event(const std::string& id) const { return indexOf(m_events, id); }

bool Timetable::load(const std::string& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        m_error = "can't open " + file;
        return false;
    }
    std::ostringstream all;
    all << in.rdbuf();
    return parse(all.str());
}

bool Timetable::parse(const std::string& text)
{
    m_places.clear();
    m_events.clear();
    m_error.clear();
    std::istringstream in(text);
    std::string raw;
    int row = 0;
    auto bad = [&](const std::string& why) {
        m_error = "line " + std::to_string(row) + ": " + why;
        return false;
    };
    // The event above is complete: is it sound?
    auto finished = [&] {
        if (m_events.empty())
            return true;
        const Event& e = m_events.back();
        if (e.route.empty())
            return bad(e.id + " has no place");
        const bool ship = m_places[size_t(e.route[0])].where == Place::Where::Ship;
        for (int p : e.route)
            if ((m_places[size_t(p)].where == Place::Where::Ship) != ship)
                return bad(e.id + " is both ashore and aboard");
        if (e.after >= 0 && (e.every > 0.0f || e.needs > 0.0f))
            return bad(e.id + ": 'after' doesn't go with 'every' or 'needs'");
        return true;
    };
    while (std::getline(in, raw)) {
        ++row;
        const std::vector<std::string> w = words(raw);
        if (w.empty())
            continue;
        const std::string& key = w[0];
        const size_t n = w.size() - 1;
        if (key == "place") {
            static const char* const kWhere[] = {"street", "expressway", "water", "ship"};
            Place p;
            const auto kind = n >= 5 ? std::find(std::begin(kWhere), std::end(kWhere), w[2]) : std::end(kWhere);
            if (kind == std::end(kWhere) || !number(w[3], p.at.x) || !number(w[4], p.at.y) || n > 6 || (n == 6 && w[6] != "room"))
                return bad("place id street|expressway|water|ship x z \"name\" [room]");
            p.id = w[1];
            p.where = Place::Where(kind - std::begin(kWhere));
            p.name = w[5];
            p.room = n == 6;
            if (place(p.id) >= 0)
                return bad("place " + p.id + " is there twice");
            m_places.push_back(p);
            continue;
        }
        if (key == "event") {
            if (!finished())
                return false;
            if (n != 1 || event(w[1]) >= 0)
                return bad("event needs an id of its own");
            m_events.emplace_back();
            m_events.back().id = m_events.back().title = w[1];
            continue;
        }
        if (m_events.empty())
            return bad("'" + key + "' before any event");
        Event& e = m_events.back();
        bool ok = n >= 1;
        if (!ok) {
        } else if (key == "title") {
            e.title = w[1];
        } else if (key == "at" || key == "along") {
            e.route.clear();
            for (size_t i = 1; i <= n; ++i) {
                e.route.push_back(place(w[i]));
                if (e.route.back() < 0)
                    return bad("no place " + w[i]);
            }
            ok = key == "at" ? n == 1 : n >= 2;
        } else if (key == "start") {
            ok = span(w[1], e.start, clock);
        } else if (key == "lasts") {
            ok = span(w[1], e.lasts, length) && e.lasts.lo > 0.0f;
        } else if (key == "chance") {
            ok = number(w[1], e.chance) && e.chance > 0.0f && e.chance <= 1.0f;
        } else if (key == "every") { // every 30m until 5:30
            ok = length(w[1], e.every) && e.every > 0.0f && (n == 1 || (n == 3 && w[2] == "until" && clock(w[3], e.until)));
        } else if (key == "after") { // after id start|end 5m..20m
            ok = n == 3 && (w[2] == "start" || w[2] == "end") && span(w[3], e.gap, length);
            e.after = event(w[1]);
            ok = ok && e.after >= 0 && e.after + 1 < int(m_events.size());
            e.afterEnd = ok && w[2] == "end";
        } else if (key == "ends") {
            e.ends = event(w[1]);
            ok = e.ends >= 0 && e.ends + 1 < int(m_events.size());
        } else if (key == "stops" || key == "grounded") {
            ok = span(w[1], e.stops, number) && e.stops.lo > 0.0f;
            e.finishes = key == "grounded";
        } else if (key == "needs") {
            ok = number(w[1], e.needs) && e.needs > 0.0f;
        } else if (key == "crowd") {
            float c = 0.0f;
            ok = number(w[1], c) && c >= 0.0f;
            e.crowd = int(c);
        } else if (key == "heard") {
            ok = number(w[1], e.heard) && e.heard >= 0.0f;
        } else if (key == "known") { // known 1h barman driver
            ok = length(w[1], e.lead) && n >= 2;
            e.tellers.assign(w.begin() + 2, w.end());
        } else if (key == "clears") {
            ok = length(w[1], e.aftermath);
        } else if (key == "effect") {
            ok = n <= 2;
            e.effects.push_back({w[1], n > 1 ? w[2] : ""});
        } else if (key == "outcome") {
            Event::Outcome o{};
            ok = n == 2 && number(w[1], o.weight) && o.weight > 0.0f;
            o.id = n == 2 ? w[2] : "";
            e.outcomes.push_back(o);
        } else {
            return bad("no such thing as '" + key + "'");
        }
        if (!ok)
            return bad("can't read '" + key + "'");
    }
    return finished();
}

Tonight::Tonight(const Timetable& table, uint64_t seed, const Storm& storm) : m_table(&table), m_seed(seed), m_hour(kNightFrom)
{
    // The mean wind by the minute, and when it first reaches v from an hour on.
    std::vector<float> wind;
    for (int i = 0; i <= int((kNightTo - kNightFrom) * 60.0f); ++i)
        wind.push_back(storm(kNightFrom + float(i) * kMinute));
    auto windFrom = [&](float from, float v) {
        if (wind[size_t(std::clamp(int((from - kNightFrom) * 60.0f), 0, int(wind.size()) - 1))] >= v)
            return from;
        for (size_t i = size_t(std::max(0.0f, (from - kNightFrom) * 60.0f)); i < wind.size(); ++i)
            if (wind[i] >= v)
                return kNightFrom + float(i) * kMinute;
        return std::numeric_limits<float>::max();
    };
    const auto& events = table.events();
    for (size_t k = 0; k < events.size(); ++k) {
        const Event& e = events[k];
        Rng rng(streamFor(seed, e.id));
        // Drawn whether used or not, so changing one setting leaves the rest of its luck.
        const float luck = rng.unit(), at = rng.unit(), limit = glm::mix(e.stops.lo, e.stops.hi, rng.unit());
        if (luck >= e.chance)
            continue;
        float first = glm::mix(e.start.lo, e.start.hi, at);
        if (e.after >= 0) {
            const int lead = find(events[size_t(e.after)].id);
            if (lead < 0)
                continue;
            const Entry& l = m_entries[size_t(lead)];
            first = (e.afterEnd ? l.end : l.start) + glm::mix(e.gap.lo, e.gap.hi, at);
        }
        if (e.needs > 0.0f) {
            const float blown = windFrom(e.start.lo, e.needs);
            if (blown > e.start.hi)
                continue;
            first = std::max(first, blown);
        }
        for (int turn = 0;; ++turn) {
            Entry x;
            x.event = int(k);
            x.turn = turn;
            x.start = first + float(turn) * e.every;
            const float lasts = glm::mix(e.lasts.lo, e.lasts.hi, rng.unit());
            float pick = rng.unit();
            // Past the night, past the last repeat, or already blowing too hard.
            if (x.start >= kNightTo || (turn > 0 && x.start > e.until + 0.5f * kMinute))
                break;
            const float blown = windFrom(x.start, limit);
            if (blown <= x.start)
                break;
            x.end = std::min({x.start + lasts, e.finishes ? kNightTo : blown, kNightTo});
            float total = 0.0f;
            for (const auto& o : e.outcomes)
                total += o.weight;
            pick *= total;
            for (size_t i = 0; i < e.outcomes.size() && x.outcome < 0; ++i)
                if ((pick -= e.outcomes[i].weight) < 0.0f || i + 1 == e.outcomes.size())
                    x.outcome = int(i);
            m_entries.push_back(x);
            if (e.every <= 0.0f)
                break;
        }
    }
    // What cuts what short: settled last, when every start is known.
    for (size_t i = 0; i < m_entries.size(); ++i) {
        const Entry x = m_entries[i];
        const int cut = eventOf(x).ends;
        for (size_t j = 0; cut >= 0 && j < m_entries.size(); ++j) {
            Entry& y = m_entries[j];
            if (y.event != cut || y.start >= x.start || y.end <= x.start)
                continue;
            const float by = x.start - y.end;
            y.end = x.start;
            shiftFollowers(int(j), true, by);
        }
    }
}

void Tonight::shiftFollowers(int entry, bool fromEnd, float by)
{
    const Entry lead = m_entries[size_t(entry)];
    if (lead.turn != 0)
        return; // followers hang on the first turn
    for (size_t i = 0; i < m_entries.size(); ++i) {
        Entry& x = m_entries[i];
        const Event& e = eventOf(x);
        if (e.after != lead.event || e.afterEnd != fromEnd || x.stage > Stage::Known)
            continue;
        const float start = std::clamp(x.start + by, m_hour, kNightTo), end = std::min(x.end + start - x.start, kNightTo);
        const float byStart = start - x.start, byEnd = end - x.end;
        x.start = start;
        x.end = end;
        shiftFollowers(int(i), false, byStart);
        shiftFollowers(int(i), true, byEnd);
    }
}

void Tonight::dropFollowers(int entry)
{
    const Entry lead = m_entries[size_t(entry)];
    if (lead.turn != 0)
        return;
    for (size_t i = 0; i < m_entries.size(); ++i)
        if (eventOf(m_entries[i]).after == lead.event)
            callOff(int(i));
}

std::vector<Tonight::Change> Tonight::advance(float hour)
{
    hour = std::clamp(hour, m_hour, kNightTo);
    std::vector<Change> out = std::move(m_pending);
    m_pending.clear();
    const auto old = std::ptrdiff_t(out.size());
    for (size_t i = 0; i < m_entries.size(); ++i) {
        Entry& x = m_entries[i];
        const Event& e = eventOf(x);
        while (x.stage < Stage::Cleared) {
            const float due = x.stage == Stage::Unknown ? std::max(x.start - e.lead, kNightFrom)
                : x.stage == Stage::Known               ? x.start
                : x.stage == Stage::On                  ? x.end
                                                        : x.end + e.aftermath;
            if (due > hour)
                break;
            x.stage = Stage(uint8_t(x.stage) + 1);
            out.push_back({std::max(due, m_hour), int(i), x.stage});
        }
    }
    std::stable_sort(out.begin() + old, out.end(), [](const Change& a, const Change& b) { return a.hour < b.hour; });
    m_hour = hour;
    return out;
}

int Tonight::find(const std::string& id, int turn) const
{
    for (size_t i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].turn == turn && eventOf(m_entries[i]).id == id)
            return int(i);
    return -1;
}

int Tonight::last(const std::string& id) const
{
    int best = -1;
    for (size_t i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].stage != Stage::Off && eventOf(m_entries[i]).id == id && (best < 0 || m_entries[i].start > m_entries[size_t(best)].start))
            best = int(i);
    return best;
}

bool Tonight::on(const std::string& id) const
{
    return std::any_of(m_entries.begin(), m_entries.end(), [&](const Entry& x) { return x.stage == Stage::On && eventOf(x).id == id; });
}

std::vector<int> Tonight::onNow() const
{
    std::vector<int> out;
    for (size_t i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].stage == Stage::On)
            out.push_back(int(i));
    return out;
}

std::vector<int> Tonight::onNear(glm::vec2 at, float reach, bool ship) const
{
    std::vector<int> out;
    for (int i : onNow())
        if ((kindOf(i) == Place::Where::Ship) == ship && glm::distance(where(i, m_hour), at) <= reach)
            out.push_back(i);
    return out;
}

std::vector<int> Tonight::talk(const std::string& teller) const
{
    std::vector<int> out;
    for (size_t i = 0; i < m_entries.size(); ++i) {
        const Entry& x = m_entries[i];
        const auto& who = eventOf(x).tellers;
        if ((x.stage == Stage::Known || x.stage == Stage::On) && !who.empty() && (teller.empty() || std::find(who.begin(), who.end(), teller) != who.end()))
            out.push_back(int(i));
    }
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) { return m_entries[size_t(a)].start < m_entries[size_t(b)].start; });
    return out;
}

std::vector<Effect> Tonight::effects() const
{
    std::vector<Effect> out;
    for (int i : onNow())
        for (const Effect& f : eventOf(m_entries[size_t(i)]).effects)
            out.push_back(f);
    return out;
}

Place::Where Tonight::kindOf(int entry) const
{
    return m_table->places()[size_t(eventOf(m_entries[size_t(entry)]).route[0])].where;
}

glm::vec2 Tonight::where(int entry, float hour) const
{
    const Entry& x = m_entries[size_t(entry)];
    const auto& route = eventOf(x).route;
    auto spot = [&](size_t i) { return m_table->places()[size_t(route[i])].at; };
    float total = 0.0f;
    for (size_t i = 0; i + 1 < route.size(); ++i)
        total += glm::distance(spot(i), spot(i + 1));
    float go = x.end > x.start ? glm::clamp((hour - x.start) / (x.end - x.start), 0.0f, 1.0f) * total : 0.0f;
    for (size_t i = 0; i + 1 < route.size(); ++i) {
        const float leg = glm::distance(spot(i), spot(i + 1));
        if (go <= leg)
            return leg > 0.0f ? glm::mix(spot(i), spot(i + 1), go / leg) : spot(i);
        go -= leg;
    }
    return spot(route.size() - 1);
}

bool Tonight::callOff(int entry)
{
    if (entry < 0 || entry >= int(m_entries.size()) || m_entries[size_t(entry)].stage > Stage::Known)
        return false;
    Entry& x = m_entries[size_t(entry)];
    if (x.stage == Stage::Known)
        m_pending.push_back({m_hour, entry, Stage::Off});
    x.stage = Stage::Off;
    dropFollowers(entry);
    return true;
}

bool Tonight::endNow(int entry)
{
    if (entry < 0 || entry >= int(m_entries.size()) || m_entries[size_t(entry)].stage != Stage::On)
        return false;
    Entry& x = m_entries[size_t(entry)];
    const float by = m_hour - x.end;
    x.end = m_hour; // the next advance() reports it
    shiftFollowers(entry, true, by);
    return true;
}

bool Tonight::bring(int entry, float hour)
{
    if (entry < 0 || entry >= int(m_entries.size()) || m_entries[size_t(entry)].stage > Stage::Known || hour < m_hour || hour >= kNightTo)
        return false;
    Entry& x = m_entries[size_t(entry)];
    const float by = hour - x.start, end = std::min(x.end + by, kNightTo), byEnd = end - x.end;
    x.start = hour;
    x.end = end;
    shiftFollowers(entry, false, by);
    shiftFollowers(entry, true, byEnd);
    return true;
}

bool Tonight::settle(int entry, const std::string& outcome)
{
    if (entry < 0 || entry >= int(m_entries.size()) || m_entries[size_t(entry)].stage > Stage::On)
        return false;
    Entry& x = m_entries[size_t(entry)];
    const int to = indexOf(eventOf(x).outcomes, outcome);
    if (to >= 0)
        x.outcome = to;
    return to >= 0;
}

std::string Tonight::save() const
{
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(9);
    out << "tonight 1 " << m_seed << ' ' << m_hour << '\n';
    for (const Entry& x : m_entries) {
        const Event& e = eventOf(x);
        out << e.id << ' ' << x.turn << ' ' << x.start << ' ' << x.end << ' ' << int(x.stage) << ' ' << (x.outcome < 0 ? "-" : e.outcomes[size_t(x.outcome)].id) << '\n';
    }
    return out.str();
}

bool Tonight::restore(const std::string& text)
{
    std::istringstream in(text);
    std::string row, word;
    auto fields = [&](std::istringstream& s) {
        s.imbue(std::locale::classic());
        return bool(std::getline(in, row)) && (s.str(row), true);
    };
    int version = 0;
    uint64_t seed = 0;
    float hour = 0.0f;
    std::istringstream head;
    if (!fields(head) || !(head >> word >> version >> seed >> hour) || word != "tonight" || version != 1 || seed != m_seed || !(hour >= kNightFrom && hour <= kNightTo))
        return false;
    std::vector<Entry> fresh = m_entries;
    std::vector<bool> saved(fresh.size(), false);
    for (;;) {
        std::istringstream line;
        if (!fields(line))
            break;
        std::string id, outcome;
        int turn = 0, stage = 0;
        float start = 0.0f, end = 0.0f;
        if (!(line >> id >> turn >> start >> end >> stage >> outcome) || stage < 0 || stage > int(Stage::Off) || !(start >= kNightFrom && end >= start && end <= kNightTo))
            return false;
        const int i = find(id, turn);
        if (i < 0)
            continue; // gone from the file since
        Entry& x = fresh[size_t(i)];
        x.start = start;
        x.end = end;
        x.stage = Stage(stage);
        if (const int to = indexOf(eventOf(x).outcomes, outcome); to >= 0)
            x.outcome = to;
        saved[size_t(i)] = true;
    }
    // An event the save doesn't know (new since) is taken as having gone to plan.
    for (size_t i = 0; i < fresh.size(); ++i) {
        Entry& x = fresh[i];
        if (saved[i])
            continue;
        const Event& e = eventOf(x);
        x.stage = hour < std::max(x.start - e.lead, kNightFrom) ? Stage::Unknown
            : hour < x.start                                    ? Stage::Known
            : hour < x.end                                      ? Stage::On
            : hour < x.end + e.aftermath                        ? Stage::Over
                                                                : Stage::Cleared;
    }
    m_entries = std::move(fresh);
    m_pending.clear();
    m_hour = hour;
    return true;
}

} // namespace deck
