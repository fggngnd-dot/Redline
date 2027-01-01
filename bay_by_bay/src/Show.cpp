#include "Show.h"

#include <redline/Textures.h>
#include <redline/Log.h>
#include <vehicles/VehicleControls.h>

#include <algorithm>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

namespace bay {

using glm::quat;
using glm::vec3;
using sandbox::PieceDriver;

namespace {

float smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }

std::string words(std::string s) // "arm_lift" -> "Arm lift"
{
    for (char& c : s)
        if (c == '_')
            c = ' ';
    if (!s.empty())
        s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

// What opens with the hood's or the trunk's control: on a bus or a fire engine it isn't those.
std::string lidName(const sandbox::CarModelData& md, PieceDriver d)
{
    const std::pair<const char*, const char*> names[] = {{"trunk", "Trunk"}, {"hood", "Hood"}, {"cab", "Cab tilts"}, {"tailgate", "Tailgate"}, {"locker", "Lockers"}, {"toolbox", "Toolboxes"}, {"stabilizer", "Stabilizers"}, {"engine", "Engine covers"}, {"door", "Other doors"}, {"hatch", "Hatches"}};
    for (const auto& [word, title] : names)
        for (const auto& p : md.parts)
            if (p.driver == d && (std::string(word) == "cab" ? p.name == "cab" : p.name.find(word) != std::string::npos && p.name.find("livery") == std::string::npos && p.name.find("badge") == std::string::npos))
                return title;
    return d == PieceDriver::Hood ? "Engine cover" : "Covers and lids";
}

// The gear's own name, in plain words.
std::string gearName(const std::string& n)
{
    static const std::map<std::string, const char*> plain = {{"slew", "Turns round"}, {"reach", "Reaches out"}, {"boom", "Boom up"}, {"fifth", "Fifth wheel"}, {"landing", "Landing legs"}, {"fill", "Load"}, {"hoist", "Bed up"}, {"monitor", "Water cannon"}, {"monitor_tip", "Water cannon tips"},
                                                           {"stoparm", "Stop arm"}, {"cot", "Stretcher"}, {"kneel", "Kneels"}, {"tilt", "Tilts"}, {"pack", "Packer"}, {"eject", "Ejector"}, {"aim", "Takes aim"}, {"camp", "Sets up camp"}, {"bin", "Bin lift"}, {"gunner", "Gunner's ring"}};
    const auto f = plain.find(n);
    return f != plain.end() ? f->second : words(n.rfind("spin_", 0) == 0 ? n.substr(5) : n);
}

bool turnsOn(const std::string& c) { return c == "wheels" || c == "engineturn"; } // (these don't go back: they stop)

} // namespace

Show::Show(const Model& m, const std::array<float, 8>& work, bool inRow) : m_model(m)
{
    m_own = !m.own.empty();
    if (m_own)
        readOwn();
    build(work, inRow);
}

Show::~Show()
{
    if (m_reading.valid())
        m_reading.wait();
}

void Show::readOwn()
{
    const std::string at = redline::assetPath("bay/" + m_model.own + "/" + m_model.own + ".show");
    std::ifstream in(at + ".txt");
    std::string line, parent, how;
    std::vector<std::string> parents, others;
    auto named = [&](const std::string& n) {
        for (size_t k = 0; k < m_parts.size(); ++k)
            if (m_parts[k].name == n)
                return int(k);
        return -1;
    };
    while (std::getline(in, line)) {
        std::istringstream s(line);
        std::string w;
        s >> w;
        if (w == "part") {
            Part p;
            s >> p.name >> parent >> how >> p.pivot.x >> p.pivot.y >> p.pivot.z >> p.axis.x >> p.axis.y >> p.axis.z >> p.degrees >> p.slide;
            p.axis = glm::normalize(p.axis);
            const size_t k = how.find(':');
            const std::string head = how.substr(0, k), tail = k == std::string::npos ? "" : how.substr(k + 1);
            static const std::map<std::string, How> kinds = {{"use", How::Use}, {"steer", How::Steer}, {"steerslide", How::SteerSlide}, {"gear", How::Gear}, {"pedal", How::Pedal}, {"needle", How::Needle}, {"wiper", How::Wiper},
                                                             {"spin", How::Spin}, {"axle", How::Axle}, {"aim", How::Aim}, {"level", How::Level}, {"posed", How::Posed}, {"spot", How::Spot}};
            if (const auto f = kinds.find(head); f != kinds.end())
                p.how = f->second;
            for (size_t i = 0; i < m_model.data.workNames.size(); ++i)
                if (m_model.data.workNames[i] == "arm_" + head)
                    p.how = How::Lever, p.which = int(i);
            if (p.how == How::Use)
                p.control = "use_" + tail;
            else if (p.how != How::Aim && !tail.empty())
                p.which = std::atoi(tail.c_str());
            m_parts.push_back(p);
            parents.push_back(parent);
            others.push_back(p.how == How::Aim ? tail : "");
        } else if (w == "both") {
            s >> w;
            s >> m_parts[size_t(named(w))].both;
        } else if (w == "far") {
            s >> w;
            s >> m_parts[size_t(named(w))].far;
        } else if (w == "track") {
            s >> w;
            glm::vec4 v;
            while (s >> v.x >> v.y >> v.z >> v.w)
                m_parts[size_t(named(w))].track.push_back(v);
        } else if (w == "path") {
            s >> w;
            vec3 v;
            while (s >> v.x >> v.y >> v.z)
                m_parts[size_t(named(w))].path.push_back(v);
        } else if (w == "scene") {
            Scene x;
            s >> x.depth;
            while (s >> w && w != "|")
                x.text += (x.text.empty() ? "" : " ") + w;
            while (s >> w)
                x.controls.push_back("use_" + w);
            m_scenes.push_back(x);
        } else if (w == "play") {
            Play p;
            std::getline(s >> std::ws, p.text);
            m_plays.push_back(p);
        } else if (w == "key") {
            Key k;
            s >> k.seconds >> k.lift >> k.roll;
            m_plays.back().keys.push_back(k);
        } else if (w == "move") {
            s >> w;
            Move v;
            s >> v.by.x >> v.by.y >> v.by.z >> v.turn.x >> v.turn.y >> v.turn.z;
            if (const int p = named(w); p >= 0)
                m_plays.back().keys.back().moves[p] = v;
        } else if (w == "own")
            m_ownSteer = true;
    }
    for (size_t k = 0; k < m_parts.size(); ++k) {
        m_parts[k].parent = named(parents[k]);
        if (m_parts[k].how == How::Aim && (m_parts[k].which = named(others[k])) < 0)
            m_parts[k].how = How::Fixed;
    }
    m_reading = std::async(std::launch::async, [path = at + ".carpack"] { return sandbox::readOneOffPack(path); });
}

bool Show::ready() const
{
    return m_model.bike >= 0 || (m_own ? !m_reading.valid() && m_waiting.empty() : m_detailReady || m_model.data.nearPack.empty() || !m_model.data.oneOff);
}

void Show::load(int most)
{
    if (m_reading.valid() && m_reading.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        m_waiting = m_reading.get();
    for (; most > 0 && !m_waiting.empty(); --most) {
        auto& [name, d] = m_waiting.back();
        if (!d.indices.empty()) {
            Piece p{-1, name.rfind("glass", 0) == 0, std::make_shared<redline::Mesh>(d)};
            const std::string part = p.glass && name.size() > 6 ? name.substr(6) : name;
            for (size_t k = 0; k < m_parts.size(); ++k)
                if (m_parts[k].name == part)
                    p.part = int(k);
            m_pieces.push_back(p);
        }
        m_waiting.pop_back();
    }
}

// --- What is shown, and when ------------------------------------------------------------------------------

void Show::key(const std::string& c, float in, float to)
{
    auto& k = m_keys[c];
    if (k.empty())
        k.push_back({0, 0});
    const float had = k.back().y;
    if (m_cursor > k.back().x)
        k.push_back({m_cursor, had});
    k.push_back({m_cursor + in, to});
}

void Show::sweep(const std::string& c, float seconds, float to)
{
    key(c, seconds, to);
    wait(seconds + 0.5f);
    key(c, seconds, 0);
    wait(seconds + 0.3f);
}

float Show::value(const std::string& c) const
{
    const auto f = m_keys.find(c);
    if (f == m_keys.end() || f->second.empty())
        return 0;
    const auto& k = f->second;
    const auto after = std::upper_bound(k.begin(), k.end(), m_t, [](float t, const glm::vec2& x) { return t < x.x; });
    float v = k.back().y;
    if (after != k.end() && after != k.begin()) {
        const auto& a = *(after - 1);
        v = a.y + (after->y - a.y) * smooth((m_t - a.x) / std::max(after->x - a.x, 1e-4f));
    }
    return turnsOn(c) ? v : v * (1 - smooth(m_ending)) + (m_ending > 0 ? k.back().y * smooth(m_ending) : 0);
}

int Show::line() const
{
    int n = 0;
    for (size_t k = 0; k < m_lines.size(); ++k)
        if (m_lines[k].from <= m_t)
            n = int(k);
    return n;
}

void Show::step(float dt)
{
    if (m_ending > 0)
        m_ending = std::min(1.0f, m_ending + dt / 1.2f);
    else
        m_t += dt;
}

// One thing opens; what is on it is shown while it stands open; then it shuts.
void Show::scenes(size_t from, size_t to)
{
    for (size_t i = from; i < to;) {
        size_t next = i + 1;
        while (next < to && m_scenes[next].depth > m_scenes[i].depth)
            ++next;
        const Scene& s = m_scenes[i];
        float seconds = 0.9f;
        bool stays = false;
        for (const std::string& c : s.controls)
            for (const Part& p : m_parts)
                if (p.control == c) {
                    const float goes = p.degrees >= 720 ? 3.5f : std::max(glm::radians(p.degrees) * p.far, p.slide) * (p.both != 0 ? 1.7f : 1.0f);
                    seconds = std::max(seconds, std::clamp(0.8f + goes / 1.3f, 0.9f, 6.0f) * (p.both != 0 ? 1.8f : 1.0f));
                    stays |= p.both == 0 && p.degrees < 720;
                }
        say(words(s.text));
        for (const std::string& c : s.controls) {
            float both = 0;
            bool spins = false;
            for (const Part& p : m_parts)
                if (p.control == c)
                    both = p.both != 0 ? p.both : both, spins |= p.degrees >= 720;
            key(c, both != 0 ? seconds * 0.3f : seconds, 1);
            if (both != 0) { // the other way too, and home
                auto& k = m_keys[c];
                k.push_back({m_cursor + seconds * 0.7f, both});
                k.push_back({m_cursor + seconds, 0});
            } else if (spins)
                m_keys[c].push_back({m_cursor + seconds + 0.001f, 0}); // (whole turns: it is where it was)
        }
        wait(seconds + 0.5f);
        if (next > i + 1) {
            scenes(i + 1, next);
            say(words(s.text));
        }
        if (stays) {
            for (const std::string& c : s.controls)
                if (m_keys[c].back().y != 0)
                    key(c, seconds * 0.85f, 0);
            wait(seconds * 0.85f + 0.25f);
        }
        i = next;
    }
}

float Show::low(const std::array<float, 8>& work) const
{
    sandbox::OneOffPose pose;
    pose.work = work;
    std::vector<glm::mat3> turn;
    std::vector<vec3> shift;
    sandbox::posePieces(m_model.data, pose, turn, shift);
    float y = 1e9f;
    for (const auto& t : m_model.tools) {
        const JPH::AABox b = t.shape->GetLocalBounds();
        const JPH::Vec3 c = t.shape->GetCenterOfMass();
        for (int k = 0; k < 8; ++k) {
            const vec3 p(k & 1 ? b.mMax.GetX() : b.mMin.GetX(), k & 2 ? b.mMax.GetY() : b.mMin.GetY(), k & 4 ? b.mMax.GetZ() : b.mMin.GetZ());
            y = std::min(y, (turn[size_t(t.part)] * (p + vec3(c.GetX(), c.GetY(), c.GetZ())) + shift[size_t(t.part)]).y);
        }
    }
    return y;
}

// A machine's own gear: its arm first (up, out, round), then the rest, each through all it can do.
void Show::work()
{
    const auto& md = m_model.data;
    const size_t n = std::min<size_t>(8, md.workNames.size());
    auto control = [](size_t k) { return "work" + std::to_string(k); };
    std::array<float, 8> at{};
    auto find = [&](const std::string& name) {
        for (size_t k = 0; k < n; ++k)
            if (md.workNames[k] == name)
                return int(k);
        return -1;
    };
    std::vector<char> done(n, 0);
    static const char* const arms[6] = {"arm_lift", "arm_swing", "arm_reach", "arm_tilt", "arm_swing2", "arm_reach2"};
    const float ground = std::min(low(at), 0.02f) - 0.02f;
    // As far as it goes one way without digging into the ground.
    auto reach = [&](size_t k, float to) {
        auto a = at;
        float v = 0;
        for (int i = 1; i <= 25; ++i) {
            a[k] = to * float(i) / 25.0f;
            if (low(a) < ground)
                break;
            v = a[k];
        }
        return v;
    };
    auto both = [&](size_t k, int lever, float seconds) {
        const bool wraps = lever == 1 && md.swingWraps;
        const float a = reach(k, wraps ? 1.0f : md.leverHigh[size_t(lever)]), b = reach(k, wraps ? -1.0f : md.leverLow[size_t(lever)]);
        say(md.leverNames[size_t(lever)].empty() ? words(md.workNames[k]) : words(md.leverNames[size_t(lever)]));
        for (float v : {a, b, 0.0f}) {
            const float from = m_keys[control(k)].empty() ? 0.0f : m_keys[control(k)].back().y, s = std::max(0.3f, seconds * std::abs(v - from));
            if (std::abs(v - from) < 0.01f)
                continue;
            key(control(k), s, v);
            wait(s + 0.35f);
        }
    };
    const int lift = find("arm_lift");
    float up = 0;
    if (lift >= 0) {
        done[size_t(lift)] = 1;
        up = md.leverHigh[0];
        say(md.leverNames[0].empty() ? "Arm up and down" : words(md.leverNames[0]));
        if (std::abs(up) > 0.01f) {
            const float s = 1.0f + 3.5f * std::abs(up);
            key(control(size_t(lift)), s, up);
            wait(s + 0.4f);
            at[size_t(lift)] = up;
        }
    }
    for (int lever : {2, 3, 1, 4, 5})
        if (const int k = find(arms[lever]); k >= 0)
            done[size_t(k)] = 1, both(size_t(k), lever, lever == 1 ? (md.swingWraps ? 6.0f : 3.5f) : 2.6f);
    if (lift >= 0) {
        say(md.leverNames[0].empty() ? "Arm up and down" : words(md.leverNames[0]));
        at[size_t(lift)] = 0;
        const float down = reach(size_t(lift), md.leverLow[0]), s = 1.0f + 3.5f * std::abs(up - down);
        key(control(size_t(lift)), s, down);
        wait(s + 0.4f);
        if (std::abs(down) > 0.01f) {
            key(control(size_t(lift)), 1.0f + 3.0f * std::abs(down), 0);
            wait(1.3f + 3.0f * std::abs(down));
        }
    }
    // A crane or a ladder: its feet down first, then up, out and round; and all of it back again.
    std::vector<size_t> held;
    for (const char* name : {"outriggers", "fill", "tailgate", "hoist", "boom", "ladder", "reach", "mast", "slew", "aim", "monitor", "monitor_tip"})
        if (const int f = find(name); f >= 0 && !done[size_t(f)]) {
            const size_t k = size_t(f);
            if ((std::string(name) == "tailgate" || std::string(name) == "fill") && find("hoist") < 0)
                continue;
            done[k] = 1;
            const float s = std::string(name) == "hoist" ? 5.0f : std::string(name) == "outriggers" ? 3.0f : 4.0f;
            say(gearName(name));
            key(control(k), s, 1);
            wait(s + 0.5f);
            held.push_back(k);
        }
    for (size_t i = held.size(); i-- > 0;) {
        say("And back");
        key(control(held[i]), 3.0f, 0);
        wait(3.3f);
    }
    for (size_t k = 0; k < n; ++k)
        if (!done[k]) {
            const std::string& name = md.workNames[k];
            const bool spins = name == "drum" || name.rfind("spin_", 0) == 0;
            say(gearName(name));
            if (spins) {
                key(control(k), 5.0f, 3.0f);
                m_keys[control(k)].push_back({m_cursor + 5.001f, 0});
                wait(5.4f);
            } else if (name == "fifth") {
                for (float v : {1.0f, -1.0f, 0.0f})
                    key(control(k), 1.0f, v), wait(1.1f);
            } else
                sweep(control(k), 3.0f, 1);
        }
}

void Show::build(const std::array<float, 8>& work0, bool inRow)
{
    const Model& m = m_model;
    const auto& md = m.data;
    const auto& ps = md.physics;
    const bool bike = m.bike >= 0, tracked = !bike && ps.tracked;
    std::set<PieceDriver> has;
    std::array<bool, 4> door{}, window{};
    if (!bike && !m_own)
        for (const auto& p : md.parts) {
            has.insert(p.driver);
            if (p.driver == PieceDriver::Door)
                door[size_t(p.which & 3)] = true;
            if (p.driver == PieceDriver::Window)
                window[size_t(p.which & 3)] = true;
        }
    auto any = [&](How h) { return std::any_of(m_parts.begin(), m_parts.end(), [&](const Part& p) { return p.how == h; }); };

    bool moved = false;
    for (size_t k = 0; k < 8 && !bike; ++k)
        if (std::abs(work0[k]) > 1e-3f) { // (its gear put away first)
            m_keys["work" + std::to_string(k)] = {{0, work0[k]}, {2.0f, 0}};
            moved = true;
        }
    if (moved)
        say("Ready"), wait(2.2f);
    say("Lights");
    for (const char* l : {"head", "brake", "reverse", "left", "right"}) {
        if (bike && std::string(l) == "reverse")
            continue;
        const float s = std::string(l) == "left" || std::string(l) == "right" ? 1.6f : 0.9f;
        key(l, 0.01f, 1);
        wait(s);
        key(l, 0.01f, 0);
        wait(0.1f);
    }
    if (!m.trailer && !tracked && !m_ownSteer) {
        say(bike ? "Handlebars" : "Steering, lock to lock");
        for (float v : {1.0f, -1.0f, 0.0f})
            key("steer", v < 0 ? 2.2f : 1.3f, v), wait((v < 0 ? 2.2f : 1.3f) + 0.4f);
    }
    if (bike) {
        say("Levers and pedals");
        for (const char* l : {"frontbrake", "clutch", "throttle", "rearbrake"})
            sweep(l, 0.5f, 1);
        say("Gear lever");
        key("gear", 0.25f, -1), wait(0.5f), key("gear", 0.25f, 0), wait(0.4f), key("gear", 0.25f, 1), wait(0.5f), key("gear", 0.25f, 0), wait(0.5f);
    } else if (!tracked) {
        say("Suspension");
        for (float v : {1.0f, -1.0f, 0.0f})
            key("heave", 0.8f, v), wait(0.9f);
        for (float v : {1.0f, -1.0f, 0.0f})
            key("roll", 0.8f, v), wait(0.85f);
        for (float v : {1.0f, -1.0f, 0.0f})
            key("pitch", 0.8f, v), wait(0.85f);
    }
    // The wheels, off the ground if nothing holds it down.
    say(tracked ? "Tracks" : m.trailer ? "Wheels" : "Engine, gears and wheels");
    if (!inRow && !tracked)
        key("lift", 1.2f, 1), wait(1.4f);
    if (!m.trailer) {
        key("drive", 0.4f, 1);
        key("throttle", 1.0f, 1);
        key("engine", 2.0f, 1);
        key("engineturn", 7.0f, 7200);
    }
    wait(0.4f);
    key("wheels", 5.0f, 360.0f * 6);
    wait(3.4f);
    if (!m.trailer)
        key("throttle", 0.3f, 0), key("engine", 2.0f, 0);
    wait(0.5f);
    if (!m.trailer)
        key("pedal", 0.3f, 1);
    key("brake", 0.1f, 1);
    wait(1.5f);
    if (!m.trailer)
        key("pedal", 0.3f, 0), key("drive", 0.4f, 0);
    key("brake", 0.1f, 0);
    wait(0.4f);
    if (!inRow && !tracked)
        key("lift", 1.2f, 0), wait(1.4f);

    if (bike) {
        say("Side stand");
        key("stand", 0.01f, 1), wait(2.0f), key("stand", 0.01f, 0), wait(0.6f);
    } else if (!m_own) {
        if (has.count(PieceDriver::PopUp))
            say("Pop-up headlamps"), key("head", 0.01f, 1), sweep("popup", 1.0f, 1), key("head", 0.01f, 0);
        if (has.count(PieceDriver::Wiper)) {
            say("Wipers");
            for (int k = 0; k < 3; ++k)
                key("wiper", 0.7f, 1), wait(0.75f), key("wiper", 0.7f, 0), wait(0.75f);
        }
        for (int row = 0; row < 2; ++row) {
            const size_t a = size_t(row * 2);
            if (!door[a] && !door[a + 1] && !window[a] && !window[a + 1])
                continue;
            const bool four = (door[0] || door[1]) && (door[2] || door[3]);
            const std::string title = four ? row ? "Rear doors" : "Front doors" : "Doors";
            if (door[a] || door[a + 1]) {
                say(title);
                for (size_t k : {a, a + 1})
                    if (door[k])
                        key("door" + std::to_string(k), 1.5f, 1);
                wait(1.9f);
            }
            if (window[a] || window[a + 1]) {
                say("Windows");
                for (size_t k : {a, a + 1})
                    if (window[k])
                        key("window" + std::to_string(k), 1.3f, 1);
                wait(1.7f);
                for (size_t k : {a, a + 1})
                    if (window[k])
                        key("window" + std::to_string(k), 1.3f, 0);
                wait(1.5f);
            }
            if (door[a] || door[a + 1]) {
                say(title);
                for (size_t k : {a, a + 1})
                    if (door[k])
                        key("door" + std::to_string(k), 1.3f, 0);
                wait(1.5f);
            }
        }
        if (has.count(PieceDriver::Hood))
            say(lidName(md, PieceDriver::Hood)), sweep("hood", 1.6f, 1);
        if (has.count(PieceDriver::Trunk))
            say(lidName(md, PieceDriver::Trunk)), sweep("trunk", 1.6f, 1);
        if (has.count(PieceDriver::Flap))
            say("Fuel flap"), sweep("flap", 0.7f, 1);
        if (has.count(PieceDriver::Spoiler))
            say("Spoiler"), sweep("spoiler", 1.4f, 1);
        // What is opened by hand in one you can walk about in: those that share a control together, a kind at a time.
        std::map<std::string, std::set<int>> kinds;
        for (const auto& p : md.parts)
            if (p.driver == PieceDriver::Use && p.which >= 0) {
                if (m_use.size() <= size_t(p.which))
                    m_use.resize(size_t(p.which) + 1);
                if (m_use[size_t(p.which)].empty()) {
                    m_use[size_t(p.which)] = p.name;
                    std::string stem;
                    std::istringstream s(p.name);
                    for (std::string w; std::getline(s, w, '_');)
                        if (!w.empty() && !std::isdigit(static_cast<unsigned char>(w[0])) && w != "left" && w != "right" && w != "L" && w != "R")
                            stem += (stem.empty() ? "" : "_") + w;
                    kinds[stem].insert(p.which);
                }
            }
        for (const auto& [stem, which] : kinds) {
            say(words(stem));
            for (int k : which)
                key("use" + std::to_string(k), 1.2f, 1);
            wait(1.6f);
            for (int k : which)
                key("use" + std::to_string(k), 1.1f, 0);
            wait(1.3f);
        }
        work();
    } else {
        if (any(How::Wiper)) {
            say("Wipers");
            for (int k = 0; k < 3; ++k)
                key("wiper", 0.8f, 1), wait(0.85f), key("wiper", 0.8f, 0), wait(0.85f);
        }
        scenes(0, m_scenes.size());
        for (Play& p : m_plays) {
            say(words(p.text));
            p.from = m_cursor;
            p.at.push_back({m_cursor, -1});
            bool loop = false;
            for (size_t k = 0; k < p.keys.size(); ++k) {
                wait(p.keys[k].seconds);
                p.at.push_back({m_cursor, int(k)});
                loop |= p.keys[k].seconds < 0.3f;
                if (!loop) {
                    wait(0.45f);
                    p.at.push_back({m_cursor, int(k)});
                }
            }
            if (!loop) { // and back the way it came
                wait(0.6f);
                p.at.push_back({m_cursor, int(p.keys.size()) - 1});
                for (size_t k = p.keys.size() - 1; k-- > 0;) {
                    wait(p.keys[k].seconds * 0.9f);
                    p.at.push_back({m_cursor, int(k)});
                }
                wait(p.keys[0].seconds);
            } else
                wait(0.01f);
            p.at.push_back({m_cursor, -1});
            wait(0.4f);
        }
        work();
    }
    for (size_t k = 0; k < 8 && !bike; ++k)
        if (std::abs(work0[k]) > 1e-3f)
            key("work" + std::to_string(k), 2.0f, work0[k]);
    if (moved)
        wait(2.2f);
    m_length = m_cursor;
}

// --- How it stands at this moment ------------------------------------------------------------------------

// A vehicle of our own: where each of its pieces is, on the vehicle.
void Show::places(const sandbox::OneOffPose& pose, std::vector<glm::mat3>& turns, std::vector<vec3>& shifts, float& lift, float& roll) const
{
    const size_t n = m_parts.size();
    turns.assign(n, glm::mat3(1.0f));
    shifts.assign(n, vec3(0.0f));
    std::vector<char> done(n, 0);
    // The sequence that is on, if one is.
    std::map<int, Move> posed;
    for (const Play& p : m_plays)
        if (!p.at.empty() && m_t >= p.at.front().first && m_t <= p.at.back().first)
            for (size_t k = 0; k + 1 < p.at.size(); ++k)
                if (m_t <= p.at[k + 1].first) {
                    const float span = p.at[k + 1].first - p.at[k].first, x = std::clamp((m_t - p.at[k].first) / std::max(span, 1e-4f), 0.0f, 1.0f);
                    const float keep = 1 - smooth(m_ending);
                    for (const auto& [which, w] : {std::pair{p.at[k].second, 1 - (span < 0.3f ? x : smooth(x))}, std::pair{p.at[k + 1].second, span < 0.3f ? x : smooth(x)}})
                        if (which >= 0) {
                            const Key& key = p.keys[size_t(which)];
                            lift += key.lift * w * keep, roll += key.roll * w * keep;
                            for (const auto& [part, mv] : key.moves)
                                posed[part].by += mv.by * (w * keep), posed[part].turn += mv.turn * (w * keep);
                        }
                    break;
                }
    std::function<void(size_t)> place = [&](size_t i) {
        if (done[i])
            return;
        done[i] = 1;
        const Part& q = m_parts[i];
        glm::mat3 pt(1.0f);
        vec3 ps(0.0f);
        if (q.parent >= 0 && size_t(q.parent) != i) {
            place(size_t(q.parent));
            pt = turns[size_t(q.parent)], ps = shifts[size_t(q.parent)];
        }
        glm::mat3 turn(1.0f);
        vec3 shift(0.0f);
        float v = 0;
        switch (q.how) {
        case How::Use: v = value(q.control); break;
        case How::Steer: v = -pose.steer; break;
        case How::SteerSlide: v = pose.steer; break;
        case How::Gear: v = -pose.gear; break;
        case How::Pedal: v = -pose.pedals[size_t(q.which & 1)]; break;
        case How::Needle: v = pose.needles[size_t(q.which & 1)]; break;
        case How::Wiper: v = pose.wiper; break;
        case How::Lever: v = pose.work[size_t(q.which & 7)]; break;
        default: break;
        }
        if (q.how == How::Aim) { // (as the engine's own rams do: from its pin to its partner's)
            const Part& o = m_parts[size_t(q.which)];
            glm::mat3 ot(1.0f);
            vec3 os(0.0f);
            if (o.parent >= 0 && size_t(o.parent) != i && o.parent != q.which) {
                place(size_t(o.parent));
                ot = turns[size_t(o.parent)], os = shifts[size_t(o.parent)];
            }
            const vec3 now = glm::transpose(pt) * (ot * o.pivot + os - pt * q.pivot - ps), rest = o.pivot - q.pivot;
            if (glm::length(now) > 1e-4f && glm::length(rest) > 1e-4f) {
                const vec3 a = glm::normalize(rest), b = glm::normalize(now);
                if (glm::dot(a, b) > -0.9999f)
                    turn = glm::mat3_cast(glm::normalize(quat(1 + glm::dot(a, b), glm::cross(a, b))));
            }
        } else if (q.how == How::Level) {
            vec3 up = glm::transpose(pt) * vec3(0, 1, 0), rest = vec3(0, 1, 0) - q.axis * q.axis.y;
            up -= q.axis * glm::dot(up, q.axis);
            if (glm::length(up) > 1e-4f && glm::length(rest) > 1e-4f) {
                up = glm::normalize(up), rest = glm::normalize(rest);
                turn = glm::mat3_cast(glm::angleAxis(std::atan2(glm::dot(glm::cross(rest, up), q.axis), glm::dot(rest, up)), q.axis));
            }
        } else if (q.how == How::Axle) {
            const size_t a = size_t(q.which & 2);
            shift.y = 0.5f * (pose.travel[a] + pose.travel[a + 1]);
            turn = glm::mat3_cast(glm::angleAxis(std::atan2(pose.travel[a] - pose.travel[a + 1], std::max(m_model.data.physics.frontTrack, 0.5f)), vec3(0, 0, 1)));
        } else if (q.how == How::Spin)
            turn = glm::mat3_cast(glm::angleAxis(glm::radians(q.which == 1 ? pose.driveTurn : pose.engineTurn), q.axis));
        else if (!q.track.empty()) {
            const float f = std::clamp(v, 0.0f, 1.0f) * float(q.track.size() - 1);
            const size_t a = std::min(size_t(f), q.track.size() - 1), b = std::min(a + 1, q.track.size() - 1);
            const glm::vec4 row = glm::mix(q.track[a], q.track[b], f - float(a));
            shift = vec3(row);
            turn = glm::mat3_cast(glm::angleAxis(glm::radians(row.w), vec3(1, 0, 0)));
        } else if (q.path.size() >= 2) {
            float total = 0;
            for (size_t k = 1; k < q.path.size(); ++k)
                total += glm::distance(q.path[k], q.path[k - 1]);
            float left = std::clamp(v, 0.0f, 1.0f) * total;
            shift = q.path.back();
            for (size_t k = 1; k < q.path.size(); ++k) {
                const float d = glm::distance(q.path[k], q.path[k - 1]);
                if (left <= d && d > 1e-6f) {
                    shift = glm::mix(q.path[k - 1], q.path[k], left / d);
                    break;
                }
                left -= d;
            }
        } else if (q.slide != 0)
            shift = q.axis * (q.slide * v);
        else if (v != 0)
            turn = glm::mat3_cast(glm::angleAxis(glm::radians(q.degrees * v), q.axis));
        if (const auto f = posed.find(int(i)); f != posed.end()) {
            shift += f->second.by;
            if (const float a = glm::length(f->second.turn); a > 1e-4f)
                turn = glm::mat3_cast(glm::angleAxis(glm::radians(a), f->second.turn / a)) * turn;
        }
        turns[i] = pt * turn;
        shifts[i] = pt * (q.pivot - turn * q.pivot + shift) + ps;
    };
    for (size_t i = 0; i < n; ++i)
        place(i);
}

static int lampBitsOf(bool head, bool brake, bool reverse, bool left, bool right, float t)
{
    using namespace sandbox::vehicles;
    const bool lit = std::fmod(t, 0.7f) < 0.4f;
    return (head ? 1 : 0) | (brake ? 2 : 0) | (reverse ? 4 : 0) | (left ? kLampSignallingLeft | (lit ? kLampSignalLeft : 0) : 0) | (right ? kLampSignallingRight | (lit ? kLampSignalRight : 0) : 0);
}

void Show::draw(Fleet& fleet, sandbox::OneOffDetail& detail, std::vector<redline::MeshInstance>& out, const vec3& at0, const quat& turn0, int lights,
                const vec3& eye, const std::array<redline::physics::WheelState, 4>& wheels0, const sandbox::OneOffPose& now)
{
    const Model& m = m_model;
    const auto& md = m.data;
    const auto& ps = md.physics;
    auto wheels = wheels0;
    const vec3 up = turn0 * vec3(0, 1, 0);
    lights |= lampBitsOf(value("head") > 0.5f, value("brake") > 0.5f, value("reverse") > 0.5f, value("left") > 0.5f, value("right") > 0.5f, m_t);
    sandbox::OneOffPose pose = now;
    const vec3 f = glm::inverse(turn0) * wheels[0].steering * vec3(0, 0, 1);
    const float lock = glm::radians(std::max(m_own ? ps.maxSteerDegrees : md.steerLockDegrees, 5.0f)), angle = m.trailer || ps.tracked ? 0.0f : std::atan2(f.x, f.z);
    pose.steer = m_own ? std::clamp(angle / lock, -1.0f, 1.0f) : angle;
    const float heave = 0.06f * value("heave"), rollBy = 2.2f * value("roll"), pitchBy = std::min(1.6f, glm::degrees(0.09f / m.half.z)) * value("pitch"), air = value("lift");
    for (size_t k = 0; k < 8; ++k) {
        pose.work[k] = value("work" + std::to_string(k));
        if (k < md.workNames.size() && (md.workNames[k] == "drum" || md.workNames[k].rfind("spin_", 0) == 0))
            pose.work[k] -= std::floor(pose.work[k]);
    }
    for (size_t k = 0; k < 4; ++k)
        pose.doors[k] = value("door" + std::to_string(k)), pose.windows[k] = value("window" + std::to_string(k));
    pose.hood = value("hood"), pose.trunk = value("trunk"), pose.flap = value("flap"), pose.spoiler = value("spoiler"), pose.popup = value("popup"), pose.wiper = value("wiper");
    pose.pedals = {value("throttle"), value("pedal")};
    pose.needles = {0.6f * value("engine"), 0.08f + 0.75f * value("engine")};
    pose.gear = value("drive");
    const float spun = value("wheels");
    pose.wheelTurn = std::fmod(glm::degrees(wheels[2].spinAngle) + spun, 360.0f);
    pose.driveTurn = std::fmod(now.driveTurn + spun * std::max(ps.finalDrive, 1.0f), 360.0f);
    pose.engineTurn = std::fmod(now.engineTurn + value("engineturn"), 360.0f);
    std::vector<float> use(m_use.size());
    for (size_t k = 0; k < use.size(); ++k)
        use[k] = value("use" + std::to_string(k));
    pose.use = &use;

    // The body, and its wheels under it: on the ground while it rocks, hanging a little when it is up.
    std::vector<glm::mat3> turns;
    std::vector<vec3> shifts;
    float lift = 0, lean = 0;
    const float droop = 0.05f * air, high = 0.32f * air;
    auto travel = [&](size_t i) {
        const vec3 w = glm::inverse(turn0) * (wheels0[i].position - at0);
        return -heave - droop - glm::radians(rollBy) * w.x + glm::radians(pitchBy) * w.z;
    };
    for (size_t i = 0; i < 4; ++i)
        pose.travel[i] = travel(i);
    if (m_own)
        places(pose, turns, shifts, lift, lean);
    const quat turn = turn0 * glm::angleAxis(glm::radians(rollBy + lean), vec3(0, 0, 1)) * glm::angleAxis(glm::radians(pitchBy), vec3(1, 0, 0));
    const vec3 at = at0 + up * (heave + high + lift);
    for (auto& w : wheels) {
        w.position += up * (high - droop + lift);
        w.steering = turn * (glm::inverse(turn0) * w.steering);
        w.spinAngle += glm::radians(spun);
    }
    const glm::mat3 r = glm::mat3_cast(turn);
    const glm::vec4 params(vec3(m.paint), m.paint.w + float(lights));
    bool whole = false;
    std::vector<Fleet::Moved> moved;
    if (m_own && ready() && !m_pieces.empty()) {
        for (int pass = 0; pass < 2; ++pass)
            for (const Piece& p : m_pieces)
                if (p.glass == (pass == 1)) {
                    redline::MeshInstance i;
                    i.mesh = p.mesh.get();
                    i.rotation = p.part >= 0 ? r * turns[size_t(p.part)] : r;
                    i.position = p.part >= 0 ? at + r * shifts[size_t(p.part)] : at;
                    i.params = p.glass ? glm::vec4(0, 0, 0, 32) : params;
                    out.push_back(i);
                }
        whole = true;
        for (size_t k = 0; k < m_parts.size(); ++k)
            if (m_parts[k].how == How::Spot) {
                if (moved.size() < m.spots.size())
                    moved.resize(m.spots.size());
                if (size_t(m_parts[k].which) < moved.size())
                    moved[size_t(m_parts[k].which)] = {turns[k], shifts[k]};
            }
    } else if (!m_own && md.oneOff) {
        const size_t had = out.size();
        whole = m_detailReady = detail.draw(int(&m - fleet.models().data()), md, 0.0f, at, r, params, pose, nullptr, out);
        for (size_t k = had; k < out.size(); ++k) { // (each piece throws its own shadow: the boom's moves with it)
            out[k].shadowMesh = nullptr;
            out[k].shadowMeshEverywhere = false;
            out[k].fade = 0;
        }
    }
    fleet.draw(out, m, at, turn, lights, eye, &wheels, true, &pose, whole, moved.empty() ? nullptr : &moved);
}

void Show::bike(sandbox::bikes::BikePackPose& p, vec3& at, int& lights) const
{
    lights |= lampBitsOf(value("head") > 0.5f, value("brake") > 0.5f || value("frontbrake") > 0.1f || value("rearbrake") > 0.1f, false, value("left") > 0.5f, value("right") > 0.5f, m_t);
    p.frontBrake = value("frontbrake");
    p.rearBrake = std::max(value("rearbrake"), value("pedal"));
    p.clutch = value("clutch");
    p.throttle = value("throttle");
    p.gearLever = value("gear");
    p.standDown = value("stand") > 0.5f;
    at.y += 0.25f * value("lift");
    for (auto& w : p.wheel)
        w = w * glm::angleAxis(glm::radians(value("wheels")), vec3(1, 0, 0));
}

std::string Show::check()
{
    std::string bad;
    int n = 0;
    for (auto& [c, k] : m_keys) {
        float far = 0;
        for (const auto& v : k)
            far = std::max(far, std::abs(v.y - k.front().y));
        if (k.empty())
            continue;
        ++n;
        if (far < 0.05f)
            bad += " still:" + c;
        if (!turnsOn(c) && std::abs(k.back().y - (c.rfind("work", 0) == 0 ? k.front().y : 0.0f)) > 1e-3f)
            bad += " open:" + c;
        for (size_t i = 1; i < k.size(); ++i)
            if (k[i].x < k[i - 1].x - 1e-4f) {
                bad += " order:" + c;
                break;
            }
        if (k.back().x > m_length + 0.01f)
            bad += " late:" + c;
    }
    for (const Part& p : m_parts)
        if (p.how == How::Use && !m_keys.count(p.control))
            bad += " unused:" + p.name;
    for (const Piece& p : m_pieces)
        if (p.part < 0 && !p.glass && p.mesh == nullptr)
            bad += " empty";
    return std::to_string(n) + " controls, " + std::to_string(m_lines.size()) + " scenes, " + std::to_string(int(m_length)) + " s," + (m_own ? " own," : "") + (bad.empty() ? " ok" : " BAD" + bad);
}

} // namespace bay
