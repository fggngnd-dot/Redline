#include "redline/StreamRequests.h"
#include "redline/Log.h"

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace redline::srl {

namespace {

uint64_t needKey(ChunkCoord c, int layer)
{
    return (uint64_t(uint32_t(c.x)) << 36) ^ (uint64_t(uint32_t(c.z)) << 8) ^ uint64_t(uint8_t(layer));
}

bool sameFloats(const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::abs(a[i] - b[i]) > 0.01f)
            return false;
    return true;
}

std::string quoted(const std::string& s)
{
    std::string out = "\"";
    for (char c : s)
        out += c == '"' ? '\'' : c;
    return out + "\"";
}

// Reads a "quoted" word or a plain one.
bool word(std::istringstream& in, std::string& out)
{
    in >> std::ws;
    if (in.peek() == '"') {
        in.get();
        std::getline(in, out, '"');
        return bool(in) || in.eof();
    }
    return bool(in >> out);
}

float angleBetween(glm::vec3 a, glm::vec3 b)
{
    if (glm::length(a) < 1e-6f || glm::length(b) < 1e-6f)
        return 0.0f;
    return glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f)));
}

} // namespace

// ---- StreamerShape -----------------------------------------------------------

StreamerShape StreamerShape::of(const StreamerSettings& s)
{
    StreamerShape shape;
    shape.chunkSize = s.chunkSize;
    shape.origin = s.origin;
    shape.lodRanges = s.lodRanges;
    shape.extraRanges = s.extraLayerRanges;
    shape.fadeBand = s.lodFadeBand;
    shape.unloadMargin = s.unloadMargin;
    return shape;
}

bool StreamerShape::matches(const StreamerSettings& s) const
{
    return std::abs(chunkSize - s.chunkSize) < 0.01f && glm::length(origin - s.origin) < 0.01f && sameFloats(lodRanges, s.lodRanges) &&
           sameFloats(extraRanges, s.extraLayerRanges) && std::abs(fadeBand - s.lodFadeBand) < 0.01f &&
           std::abs(unloadMargin - s.unloadMargin) < 0.01f;
}

// ---- Sequence ----------------------------------------------------------------

int Sequence::shotAt(float t) const
{
    for (size_t i = 0; i < shots.size(); ++i)
        if (t >= shots[i].start && t < shots[i].end)
            return int(i);
    return -1;
}

size_t Sequence::distinctLayers() const
{
    std::unordered_set<uint64_t> all;
    for (const auto& list : needs)
        for (const Need& n : list)
            all.insert(needKey(n.chunk, n.layer));
    return all.size();
}

float Sequence::longestCut() const
{
    float longest = 0.0f;
    const CameraSample* last = nullptr;
    for (const Shot& s : shots) {
        if (s.cameras.empty())
            continue;
        if (last)
            longest = std::max(longest, glm::length(s.cameras.front().position - last->position));
        last = &s.cameras.back();
    }
    return longest;
}

// ---- Text form -----------------------------------------------------------------

std::string save(const Sequence& s)
{
    std::ostringstream o;
    o.setf(std::ios::fixed);
    o.precision(2);
    o << "redline-srl 1\n";
    o << "# Streaming request list (engine/include/redline/StreamRequests.h): a sequence's\n";
    o << "# shots, its camera every few frames, and the chunk layers each shot needs.\n";
    o << "name " << quoted(s.name) << "\n";
    o << "streamer " << s.shape.chunkSize << ' ' << s.shape.origin.x << ' ' << s.shape.origin.y << " fade " << s.shape.fadeBand
      << " margin " << s.shape.unloadMargin << " lods";
    for (float r : s.shape.lodRanges)
        o << ' ' << r;
    o << " extra";
    for (float r : s.shape.extraRanges)
        o << ' ' << r;
    o << "\n";
    for (size_t i = 0; i < s.shots.size(); ++i) {
        const Shot& sh = s.shots[i];
        o << "shot " << quoted(sh.name) << ' ' << sh.start << ' ' << sh.end << (sh.card ? " card" : " view") << "\n";
        for (const CameraSample& c : sh.cameras) {
            o.precision(2);
            o << "cam " << c.t << ' ' << c.position.x << ' ' << c.position.y << ' ' << c.position.z << ' ';
            o.precision(4);
            o << c.forward.x << ' ' << c.forward.y << ' ' << c.forward.z << ' ';
            o.precision(2);
            o << c.fovY << ' ' << c.groundLevel << "\n";
        }
        if (i < s.needs.size()) {
            // Grouped: one line per layer and time, chunks as x,z pairs.
            std::map<std::pair<int, float>, std::vector<ChunkCoord>> groups;
            for (const Need& n : s.needs[i])
                groups[{n.layer, n.from}].push_back(n.chunk);
            for (const auto& [lt, chunks] : groups) {
                o << "need " << lt.first << ' ' << lt.second;
                for (const ChunkCoord& c : chunks)
                    o << ' ' << c.x << ',' << c.z;
                o << "\n";
            }
        }
    }
    return o.str();
}

bool load(const std::string& text, Sequence& out, std::string* error)
{
    auto fail = [&](size_t line, const std::string& why) {
        if (error)
            *error = "line " + std::to_string(line) + ": " + why;
        return false;
    };
    out = Sequence{};
    std::istringstream lines(text);
    std::string line;
    size_t n = 0;
    bool header = false;
    while (std::getline(lines, line)) {
        ++n;
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream in(line);
        std::string kind;
        in >> kind;
        if (kind == "redline-srl") {
            int version = 0;
            in >> version;
            if (version != 1)
                return fail(n, "unknown version " + std::to_string(version));
            header = true;
        } else if (!header) {
            return fail(n, "not a streaming request list");
        } else if (kind == "name") {
            word(in, out.name);
        } else if (kind == "streamer") {
            StreamerShape& sh = out.shape;
            in >> sh.chunkSize >> sh.origin.x >> sh.origin.y;
            std::string w;
            std::vector<float>* list = nullptr;
            while (in >> w) {
                if (w == "fade") in >> sh.fadeBand;
                else if (w == "margin") in >> sh.unloadMargin;
                else if (w == "lods") list = &sh.lodRanges;
                else if (w == "extra") list = &sh.extraRanges;
                else if (list) list->push_back(std::stof(w));
            }
        } else if (kind == "shot") {
            Shot sh;
            std::string mode;
            if (!word(in, sh.name) || !(in >> sh.start >> sh.end >> mode))
                return fail(n, "bad shot");
            sh.card = mode == "card";
            out.shots.push_back(std::move(sh));
            out.needs.emplace_back();
        } else if (kind == "cam") {
            if (out.shots.empty())
                return fail(n, "camera before any shot");
            CameraSample c;
            if (!(in >> c.t >> c.position.x >> c.position.y >> c.position.z >> c.forward.x >> c.forward.y >> c.forward.z >> c.fovY))
                return fail(n, "bad camera");
            in >> c.groundLevel;
            out.shots.back().cameras.push_back(c);
        } else if (kind == "need") {
            if (out.shots.empty())
                return fail(n, "need before any shot");
            int layer = 0;
            float from = 0.0f;
            if (!(in >> layer >> from))
                return fail(n, "bad need");
            std::string pair;
            while (in >> pair) {
                const size_t comma = pair.find(',');
                if (comma == std::string::npos)
                    return fail(n, "bad chunk " + pair);
                out.needs.back().push_back({{std::stoi(pair.substr(0, comma)), std::stoi(pair.substr(comma + 1))}, layer, from});
            }
        } else {
            return fail(n, "unknown line '" + kind + "'");
        }
    }
    if (!header)
        return fail(n, "empty");
    for (auto& list : out.needs)
        std::stable_sort(list.begin(), list.end(), [](const Need& a, const Need& b) { return a.from < b.from; });
    return true;
}

bool saveFile(const std::string& path, const Sequence& s)
{
    std::ofstream f(path, std::ios::binary);
    if (!f)
        return false;
    f << save(s);
    return bool(f);
}

bool loadFile(const std::string& path, Sequence& out, std::string* error)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (error)
            *error = "can't open " + path;
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return load(ss.str(), out, error);
}

// ---- Recording -----------------------------------------------------------------

void derive(Sequence& s, const WorldStreamer& streamer)
{
    s.shape = StreamerShape::of(streamer.settings());
    s.needs.assign(s.shots.size(), {});
    std::vector<StreamRequest> wanted;
    for (size_t i = 0; i < s.shots.size(); ++i) {
        const Shot& sh = s.shots[i];
        if (sh.card)
            continue; // nothing shows: its camera waits at the next shot, whose needs are due when the card ends
        std::unordered_map<uint64_t, size_t> at; // need key -> index in the list
        std::vector<Need>& list = s.needs[i];
        for (const CameraSample& c : sh.cameras) {
            StreamView view;
            view.position = c.position;
            view.forward = c.forward;
            view.fovYDegrees = c.fovY;
            view.groundLevel = c.groundLevel;
            wanted.clear();
            streamer.wantedFrom(view, 0.0f, wanted);
            for (const StreamRequest& r : wanted) {
                const uint64_t k = needKey(r.chunk, r.layer);
                if (at.count(k))
                    continue;
                at[k] = list.size();
                // The first sample of a shot is due at the cut itself.
                list.push_back({r.chunk, r.layer, &c == &sh.cameras.front() ? sh.start : c.t});
            }
        }
        std::stable_sort(list.begin(), list.end(), [](const Need& a, const Need& b) { return a.from < b.from; });
    }
}

Recorder::Recorder(std::string name, const WorldStreamer& streamer) : m_streamer(streamer)
{
    m_seq.name = std::move(name);
}

void Recorder::shot(const std::string& name, float t, bool card)
{
    if (!m_seq.shots.empty())
        m_seq.shots.back().end = t;
    Shot s;
    s.name = name;
    s.start = s.end = t;
    s.card = card;
    m_seq.shots.push_back(std::move(s));
}

void Recorder::sample(const CameraSample& cam)
{
    if (m_seq.shots.empty())
        shot("shot 1", cam.t, false);
    m_seq.shots.back().cameras.push_back(cam);
}

Sequence Recorder::finish(float t)
{
    if (!m_seq.shots.empty())
        m_seq.shots.back().end = t;
    derive(m_seq, m_streamer);
    return std::move(m_seq);
}

// ---- Drift ---------------------------------------------------------------------

Drift compare(const Sequence& recorded, const Sequence& now, float metres, float degrees)
{
    Drift d;
    const StreamerShape& a = recorded.shape;
    const StreamerShape& b = now.shape;
    d.shapeChanged = std::abs(a.chunkSize - b.chunkSize) > 0.01f || glm::length(a.origin - b.origin) > 0.01f ||
                     !sameFloats(a.lodRanges, b.lodRanges) || !sameFloats(a.extraRanges, b.extraRanges) ||
                     std::abs(a.fadeBand - b.fadeBand) > 0.01f || std::abs(a.unloadMargin - b.unloadMargin) > 0.01f;
    if (recorded.shots.size() != now.shots.size()) {
        d.shotsChanged = true;
        return d;
    }
    for (size_t i = 0; i < now.shots.size(); ++i) {
        const Shot& r = recorded.shots[i];
        const Shot& n = now.shots[i];
        if (r.name != n.name || r.card != n.card) {
            d.shotsChanged = true;
            continue;
        }
        Drift::ShotDrift sd;
        sd.name = n.name;
        // Each sample against the recorded one nearest in time.
        for (const CameraSample& c : n.cameras) {
            const CameraSample* best = nullptr;
            for (const CameraSample& rc : r.cameras)
                if (!best || std::abs(rc.t - c.t) < std::abs(best->t - c.t))
                    best = &rc;
            if (!best)
                continue;
            sd.metres = std::max(sd.metres, glm::length(best->position - c.position));
            sd.degrees = std::max(sd.degrees, angleBetween(best->forward, c.forward));
        }
        if (!d.shapeChanged && i < recorded.needs.size() && i < now.needs.size()) {
            std::unordered_set<uint64_t> had, has;
            for (const Need& x : recorded.needs[i])
                had.insert(needKey(x.chunk, x.layer));
            for (const Need& x : now.needs[i])
                has.insert(needKey(x.chunk, x.layer));
            for (uint64_t k : has)
                sd.missing += had.count(k) ? 0 : 1;
            for (uint64_t k : had)
                sd.extra += has.count(k) ? 0 : 1;
        }
        if (sd.metres > metres || sd.degrees > degrees || sd.missing > 0)
            d.shots.push_back(sd);
    }
    return d;
}

std::string Drift::report() const
{
    if (!any())
        return "matches";
    std::string r;
    if (shapeChanged)
        r += "the streamer's chunks or detail ranges changed; ";
    if (shotsChanged)
        r += "the shots changed (count, order or names); ";
    char buf[256];
    for (const ShotDrift& s : shots) {
        std::snprintf(buf, sizeof buf, "'%s' off by %.1f m / %.1f deg, %zu layers missing, %zu extra; ", s.name.c_str(), s.metres,
                      s.degrees, s.missing, s.extra);
        r += buf;
    }
    if (r.size() >= 2)
        r.resize(r.size() - 2);
    return r;
}

// ---- Playing -------------------------------------------------------------------

void Player::start(const Sequence* sequence)
{
    m_seq = sequence;
    m_lastShot = -1;
    m_heldCard = -1;
    m_heldFor = 0.0f;
}

void Player::stop(WorldStreamer& streamer)
{
    m_seq = nullptr;
    m_list.clear();
    streamer.setRequests({});
    m_stats.requested = 0;
    m_stats.lookahead = 0.0f;
}

float Player::readiness(const WorldStreamer& streamer, int shot) const
{
    if (!m_seq || shot < 0 || size_t(shot) >= m_seq->needs.size())
        return 1.0f;
    std::vector<StreamRequest> list;
    list.reserve(m_seq->needs[size_t(shot)].size());
    for (const Need& n : m_seq->needs[size_t(shot)])
        list.push_back({n.chunk, n.layer, 0.0f});
    return streamer.readiness(list);
}

void Player::update(WorldStreamer& streamer, float t)
{
    if (!m_seq || m_seq->shots.empty())
        return;
    const auto& shots = m_seq->shots;
    int now = m_seq->shotAt(t);
    if (now < 0)
        now = t < shots.front().start ? 0 : int(shots.size()) - 1;

    // A new shot on screen: was its place ready?
    if (now != m_lastShot) {
        if (!shots[size_t(now)].card) {
            const float ready = readiness(streamer, now);
            ++m_stats.cuts;
            m_stats.lastCutReadiness = ready;
            m_stats.worstReadiness = std::min(m_stats.worstReadiness, ready);
            if (ready < m_settings.readyShare) {
                ++m_stats.lateCuts;
                m_stats.lastLate = shots[size_t(now)].name;
                char buf[160];
                std::snprintf(buf, sizeof buf, "Streaming list '%s': shot '%s' cut in at %.0f%% loaded", m_seq->name.c_str(),
                              shots[size_t(now)].name.c_str(), double(ready * 100.0f));
                log::warn(buf);
            }
        }
        m_lastShot = now;
    }

    // The shot on screen, then the ones coming, soonest first: always the
    // next minLookahead seconds, then more while there's room.
    m_list.clear();
    float covered = shots[size_t(now)].end - t;
    for (size_t i = size_t(now); i < shots.size(); ++i) {
        const float startsIn = shots[i].start - t;
        if (i > size_t(now) && startsIn > m_settings.maxLookahead)
            break;
        const auto& needs = m_seq->needs[i];
        if (i > size_t(now) && startsIn > m_settings.minLookahead && m_list.size() + needs.size() > m_settings.maxLayers)
            break;
        for (const Need& n : needs)
            m_list.push_back({n.chunk, n.layer, std::max(0.0f, n.from - t)});
        covered = shots[i].end - t;
    }
    m_stats.lookahead = std::max(0.0f, covered);
    m_stats.requested = m_list.size();
    m_stats.requestedPeak = std::max(m_stats.requestedPeak, m_list.size());
    streamer.setRequests(m_list);
}

bool Player::hold(const WorldStreamer& streamer, float t, float dt)
{
    if (!m_seq)
        return false;
    const int now = m_seq->shotAt(t);
    if (now < 0 || !m_seq->shots[size_t(now)].card || size_t(now) + 1 >= m_seq->shots.size()) {
        m_heldCard = -1;
        return false;
    }
    if (t + dt < m_seq->shots[size_t(now)].end)
        return false; // the card still has time of its own
    if (m_heldCard != now) {
        m_heldCard = now;
        m_heldFor = 0.0f;
    }
    if (m_heldFor >= m_settings.maxHold || readiness(streamer, now + 1) >= m_settings.readyShare)
        return false;
    m_heldFor += dt;
    m_stats.holdSeconds += dt;
    return true;
}

} // namespace redline::srl
