#include "furniture/FurnitureCatalog.h"

#include <redline/Log.h>
#include <redline/Model.h>
#include <redline/Textures.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <glm/glm.hpp>
#include <sstream>

namespace sandbox::furniture {

namespace fs = std::filesystem;

namespace {
constexpr float kRad = 3.14159265f / 180.0f;

fs::path utf8(const std::string& s) { return fs::path(reinterpret_cast<const char8_t*>(s.c_str())); }
std::string text(const fs::path& p)
{
    const std::u8string s = p.generic_u8string();
    return {reinterpret_cast<const char*>(s.data()), s.size()};
}

bool readVec(std::istream& in, glm::vec3& v) { return bool(in >> v.x >> v.y >> v.z); }

bool readSwap(const std::string& word, MaterialSwap& out)
{
    const size_t eq = word.find('=');
    if (eq == std::string::npos || eq == 0 || eq + 1 == word.size())
        return false;
    out.material = word.substr(0, eq);
    const std::string value = word.substr(eq + 1);
    if (value.find(',') == std::string::npos) {
        // A folder's name, never a path out of _shared.
        if (value.find_first_of("/\\.:") != std::string::npos)
            return false;
        out.sharedSet = value;
        return true;
    }
    std::string numbers = value;
    std::replace(numbers.begin(), numbers.end(), ',', ' ');
    std::istringstream n(numbers);
    out.tinted = readVec(n, out.tint);
    out.tint = glm::clamp(out.tint, glm::vec3(0.0f), glm::vec3(1.0f));
    return out.tinted;
}
} // namespace

void MovingPart::pose(float t, glm::mat3& rotation, glm::vec3& offset) const
{
    const float at = closed + (open - closed) * (swivels() ? t : std::clamp(t, 0.0f, 1.0f)); // (a desk chair goes round and round)
    if (kind == Kind::Slide) {
        rotation = glm::mat3(1.0f);
        offset = axis * at;
        return;
    }
    // Rodrigues' rotation about the axis, through the pivot.
    const float c = std::cos(at), s = std::sin(at), k = 1.0f - c;
    const glm::vec3 a = axis;
    rotation = glm::mat3(glm::vec3(c + a.x * a.x * k, a.y * a.x * k + a.z * s, a.z * a.x * k - a.y * s),
                         glm::vec3(a.x * a.y * k - a.z * s, c + a.y * a.y * k, a.z * a.y * k + a.x * s),
                         glm::vec3(a.x * a.z * k + a.y * s, a.y * a.z * k - a.x * s, c + a.z * a.z * k));
    offset = pivot - rotation * pivot;
}

void readParts(const std::string& contents, Piece& out, std::vector<std::string>& problems)
{
    std::istringstream lines(contents);
    std::string line;
    int number = 0;
    std::vector<std::pair<std::string, std::string>> rides, behind, either, with;
    std::vector<std::array<std::string, 3>> uses; // part, open words, shut words
    while (std::getline(lines, line)) {
        ++number;
        if (line.starts_with("# parent ")) // (how the first pieces wrote it)
            line.erase(0, 2);
        if (const size_t hash = line.find('#'); hash != std::string::npos)
            line.resize(hash);
        std::istringstream in(line);
        std::string word;
        if (!(in >> word))
            continue;
        bool ok = false;
        if (word == "hinge") {
            MovingPart p;
            float a = 0.0f, b = 0.0f;
            ok = bool(in >> p.node) && readVec(in, p.pivot) && readVec(in, p.axis) && bool(in >> a >> b) &&
                 glm::length(p.axis) > 1e-4f;
            if (ok) {
                p.axis = glm::normalize(p.axis);
                p.closed = a * kRad;
                p.open = b * kRad;
                out.moving.push_back(p);
            }
        } else if (word == "slide") {
            MovingPart p;
            p.kind = MovingPart::Kind::Slide;
            ok = bool(in >> p.node) && readVec(in, p.axis) && bool(in >> p.open) && glm::length(p.axis) > 1e-4f;
            if (ok) {
                p.axis = glm::normalize(p.axis);
                out.moving.push_back(p);
            }
        } else if (word == "lamp") {
            MovingPart p;
            p.kind = MovingPart::Kind::Slide;
            ok = bool(in >> p.node) && readVec(in, p.pivot) && bool(in >> p.lumens >> p.kelvin) && p.lumens > 0.0f && p.kelvin >= 1000.0f &&
                 p.kelvin <= 20000.0f;
            if (ok)
                out.moving.push_back(p);
        } else if (word == "box") {
            SolidBox b;
            ok = readVec(in, b.centre) && readVec(in, b.half) && b.half.x > 0.0f && b.half.y > 0.0f && b.half.z > 0.0f;
            if (ok)
                out.boxes.push_back(b);
        } else if (word == "seat") {
            Seat s;
            ok = readVec(in, s.position) && bool(in >> s.yaw);
            if (ok) {
                s.yaw *= kRad;
                out.seats.push_back(s);
            }
        } else if (word == "soft") {
            SoftPart s;
            ok = bool(in >> s.node >> s.press) && s.press > 0.0f;
            if (ok) {
                out.soft.push_back(s);
                MovingPart p; // it gives under whoever sits on it
                p.node = s.node;
                p.kind = MovingPart::Kind::Slide;
                p.axis = {0.0f, -1.0f, 0.0f};
                p.open = s.press;
                p.seat = MovingPart::kAnySeat; // (which one: below)
                out.moving.push_back(p);
            }
        } else if (word == "parent") {
            std::string child, on;
            ok = bool(in >> child >> on) && child != on;
            if (ok)
                rides.emplace_back(child, on);
        } else if (word == "use") {
            std::array<std::string, 3> u;
            std::string rest;
            ok = bool(in >> u[0]) && bool(std::getline(in >> std::ws, rest));
            const size_t bar = rest.find('|');
            u[1] = rest.substr(0, bar);
            u[2] = bar == std::string::npos ? std::string() : rest.substr(bar + 1);
            for (int i = 1; i < 3; ++i) {
                u[i].erase(0, std::min(u[i].find_first_not_of(" \t"), u[i].size()));
                u[i].erase(u[i].find_last_not_of(" \t\r") + 1);
            }
            if (u[2].empty())
                u[2] = u[1];
            ok = ok && !u[1].empty();
            if (ok)
                uses.push_back(u);
        } else if (word == "rock") {
            float back = 0.0f, forward = 0.0f;
            ok = bool(in >> out.rockRadius >> back >> forward) && out.rockRadius > 0.2f && back > 0.0f && back < 45.0f && forward > 0.0f && forward < 45.0f;
            if (!ok)
                out.rockRadius = back = forward = 0.0f;
            out.rockBack = back * kRad;
            out.rockForward = forward * kRad;
        } else if (word == "behind" || word == "either" || word == "with") {
            std::string a, b;
            ok = bool(in >> a >> b) && a != b;
            if (ok)
                (word == "behind" ? behind : word == "either" ? either : with).emplace_back(a, b);
        } else if (word == "wall") {
            ok = bool(in >> out.wallHeight) && out.wallHeight >= 0.0f && out.wallHeight < 3.0f;
            if (ok)
                out.stands = Piece::Stands::Wall;
            else
                out.wallHeight = 1.4f;
        } else if (word == "ceiling" || word == "tabletop") {
            ok = true;
            out.stands = word == "ceiling" ? Piece::Stands::Ceiling : Piece::Stands::Top;
        } else if (word == "name") {
            std::getline(in >> std::ws, out.name);
            while (!out.name.empty() && (out.name.back() == '\r' || out.name.back() == ' '))
                out.name.pop_back();
            ok = !out.name.empty();
        } else if (word == "price") {
            ok = bool(in >> out.price) && out.price > 0;
            if (!ok)
                out.price = 0;
        } else if (word == "variant") {
            Variant v;
            ok = bool(in >> v.name);
            while (ok && in >> word) {
                MaterialSwap swap;
                ok = readSwap(word, swap);
                v.swaps.push_back(swap);
            }
            ok = ok && !v.swaps.empty();
            if (ok)
                out.variants.push_back(v);
        }
        if (!ok)
            problems.push_back("line " + std::to_string(number) + ": " + line);
    }
    // cushion_2 is under the second seat; one without a number, or numbered past the seats, is under them all.
    for (MovingPart& p : out.moving) {
        const size_t digits = p.node.find_last_not_of("0123456789") + 1;
        if (p.seat < 0 || digits >= p.node.size() || p.node.size() - digits > 3)
            continue;
        const int n = std::stoi(p.node.substr(digits));
        if (n >= 1 && size_t(n) <= out.seats.size())
            p.seat = n - 1;
    }
    // seat_2: a cinema seat that tips up when nobody is on the second seat.
    for (MovingPart& p : out.moving)
        if (p.kind == MovingPart::Kind::Hinge && p.node.size() == 6 && p.node.starts_with("seat_") && p.node[5] >= '1' && p.node[5] <= '9' &&
            size_t(p.node[5] - '1') < out.seats.size())
            p.tips = p.node[5] - '1';
    // Parts that ride on others: a part that doesn't move by itself gets an entry that stays still.
    auto part = [&](const std::string& node) {
        for (size_t i = 0; i < out.moving.size(); ++i)
            if (out.moving[i].node == node)
                return int(i);
        MovingPart still;
        still.node = node;
        still.kind = MovingPart::Kind::Slide;
        out.moving.push_back(still);
        return int(out.moving.size()) - 1;
    };
    // A mirror's or a door's glass given the same hinge as its frame: it rides on the frame.
    for (size_t g = 0; g < out.moving.size(); ++g)
        for (size_t f = 0; f < out.moving.size() && out.moving[g].node.starts_with("glass_"); ++f) {
            MovingPart& a = out.moving[g];
            const MovingPart& b = out.moving[f];
            if (g != f && !b.node.starts_with("glass_") && a.kind == b.kind && a.pivot == b.pivot && a.axis == b.axis && a.open == b.open &&
                a.closed == b.closed && a.kind == MovingPart::Kind::Hinge) {
                a.kind = MovingPart::Kind::Slide;
                a.closed = a.open = 0.0f;
                a.parent = int(f);
                break;
            }
        }
    const auto find = [&](const std::string& node) {
        for (size_t i = 0; i < out.moving.size(); ++i)
            if (out.moving[i].node == node)
                return int(i);
        return -1;
    };
    for (const auto& u : uses) {
        if (const int i = find(u[0]); i >= 0) {
            out.moving[size_t(i)].openWords = u[1];
            out.moving[size_t(i)].shutWords = u[2];
        } else {
            problems.push_back("use " + u[0] + ": no such moving part");
        }
    }
    for (const auto& [a, b] : with) {
        const int i = find(a), j = find(b);
        bool round = i < 0 || j < 0;
        for (int k = j; k >= 0 && !round; k = out.moving[size_t(k)].with)
            round = k == i;
        if (round)
            problems.push_back("with " + a + " " + b + ": no such moving part, or they follow each other");
        else
            out.moving[size_t(i)].with = j;
    }
    for (const auto* list : {&behind, &either})
        for (const auto& [a, b] : *list) {
            const int i = find(a), j = find(b);
            if (i < 0 || j < 0) {
                problems.push_back((list == &behind ? "behind " : "either ") + a + " " + b + ": no such moving part");
            } else if (list == &behind) {
                out.moving[size_t(i)].behind = j;
            } else {
                out.moving[size_t(i)].either = j;
                out.moving[size_t(j)].either = i;
            }
        }
    for (const auto& [child, on] : rides) {
        const int c = part(child), p = part(on);
        bool loops = false;
        for (int k = p; k >= 0 && !loops; k = out.moving[size_t(k)].parent)
            loops = k == c;
        if (loops)
            problems.push_back("parent " + child + " " + on + ": they would ride on each other");
        else
            out.moving[size_t(c)].parent = p;
    }
}

const char* MovingPart::action(bool opened) const
{
    const auto is = [&](const char* word) { return node.find(word) != std::string::npos; };
    if (lumens > 0.0f && !openWords.empty())
        return (opened ? shutWords : openWords).c_str();
    if (lumens > 0.0f && is("clock"))
        return nullptr; // (an oven's clock is always on)
    if (lumens > 0.0f && (is("ember") || is("fire")))
        return opened ? "put the fire out" : "light the fire";
    if (lumens > 0.0f && is("flame"))
        return opened ? "blow the candles out" : "light the candles";
    if (lumens > 0.0f)
        return is("screen") ? (opened ? "switch it off" : "switch it on") : (opened ? "switch the lamp off" : "switch the lamp on");
    if (seat >= 0 || tips >= 0 || open == closed)
        return nullptr;
    if (!openWords.empty() && !swivels())
        return (opened ? shutWords : openWords).c_str();
    if (is("swivel") || is("wheel") || is("castor") || (is("seat") && !is("lid")))
        return nullptr;
    if (is("mirror"))
        return opened ? "tilt the mirror back" : "tilt the mirror";
    if (is("spout"))
        return opened ? "swing the spout back" : "swing the spout";
    if (is("tap"))
        return opened ? "turn the tap back" : "turn the tap";
    if (is("door"))
        return opened ? "shut the door" : "open the door";
    if (is("drawer"))
        return opened ? "shut the drawer" : "open the drawer";
    if (is("lid"))
        return opened ? "shut the lid" : "lift the lid";
    if (is("flap") || is("leaf"))
        return opened ? "fold the flap back" : "fold out the flap";
    if (is("footrest") || is("recline"))
        return opened ? "sit it upright" : "recline it";
    if (is("dial") || is("knob"))
        return opened ? "turn the dial back" : "turn the dial";
    if (is("handle"))
        return opened ? "turn the handle back" : "turn the handle";
    if (is("antenna"))
        return opened ? "fold the antenna back" : "swing the antenna out";
    if (is("tray"))
        return opened ? "put the tray back" : "lift out the tray";
    return opened ? "move it back" : "move it";
}

void Piece::rockPose(float angle, glm::mat3& rotation, glm::vec3& offset) const
{
    // Rolling back: the runners' centre moves back as far as they unroll along the floor.
    const float c = std::cos(angle), s = std::sin(angle);
    rotation = glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, c, -s), glm::vec3(0, s, c));
    const glm::vec3 centre{0.0f, rockRadius, 0.0f};
    offset = centre - rotation * centre - glm::vec3(0.0f, 0.0f, rockRadius * angle);
}

void Piece::partPose(size_t k, const std::vector<float>& at, glm::mat3& rotation, glm::vec3& offset) const
{
    rotation = glm::mat3(1.0f);
    offset = glm::vec3(0.0f);
    for (int i = int(k); i >= 0; i = moving[size_t(i)].parent) {
        if (moving[size_t(i)].seat >= 0)
            continue;
        glm::mat3 r;
        glm::vec3 o;
        moving[size_t(i)].pose(size_t(i) < at.size() ? at[size_t(i)] : 0.0f, r, o);
        offset = r * offset + o;
        rotation = r * rotation;
    }
}

int Piece::partAt(const glm::vec3& from, const glm::vec3& dir, const std::vector<float>& at, bool nearest) const
{
    int hit = -1, close = -1;
    float first = 1e9f, best = -2.0f;
    for (size_t k = 0; k < moving.size(); ++k) {
        const MovingPart& p = moving[k];
        if (!p.action(false))
            continue;
        glm::mat3 r;
        glm::vec3 o;
        partPose(k, at, r, o);
        // The ray in the part's own, shut place; its box a little fat (a knob is a small thing to aim at).
        const glm::vec3 f = glm::transpose(r) * (from - o), d = glm::transpose(r) * dir;
        const bool known = p.lo != p.hi;
        const glm::vec3 lo = known ? p.lo : p.pivot - 0.1f, hi = known ? p.hi : p.pivot + 0.1f;
        const auto meets = [&](float fat, float& enter) {
            float leave = 1e9f;
            enter = 0.0f;
            for (int i = 0; i < 3; ++i) {
                const float v = std::abs(d[i]) < 1e-6f ? 1e-6f : d[i];
                const float a = (lo[i] - fat - f[i]) / v, b = (hi[i] + fat - f[i]) / v;
                enter = std::max(enter, std::min(a, b));
                leave = std::min(leave, std::max(a, b));
            }
            return enter <= leave;
        };
        // Straight at a part beats just past the edge of its neighbour (drawers sit millimetres apart), and a
        // bulb beats the shade or lamp head around it.
        float enter = 0.0f;
        const bool lamp = p.lumens > 0.0f;
        if (meets(lamp ? 0.02f : 0.0f, enter))
            enter -= lamp ? 0.2f : 0.0f;
        else if (meets(0.02f, enter))
            enter += 100.0f;
        else
            enter = 1e9f;
        if (enter < first) {
            first = enter;
            hit = int(k);
        }
        const glm::vec3 to = (lo + hi) * 0.5f - f;
        const float along = glm::dot(to, d) / std::max(glm::length(to), 1e-3f);
        if (along > best) {
            best = along;
            close = int(k);
        }
    }
    hit = hit >= 0 ? hit : nearest ? close : -1;
    while (hit >= 0 && moving[size_t(hit)].with >= 0)
        hit = moving[size_t(hit)].with;
    return hit;
}

void Piece::work(size_t k, bool wide, std::vector<bool>& goal) const
{
    goal.resize(moving.size(), false);
    if (k >= moving.size())
        return;
    const auto lead = [&](size_t i) {
        while (moving[i].with >= 0)
            i = size_t(moving[i].with);
        return i;
    };
    for (size_t i = 0; i < moving.size(); ++i)
        if (lead(i) == lead(k))
            goal[i] = wide;
    int cover = wide ? -1 : int(k); // the door that comes over what is behind it
    if (const int other = moving[k].either; wide && other >= 0) {
        goal[size_t(other)] = false;
        cover = other;
    }
    for (size_t i = 0; i < moving.size() && cover >= 0; ++i)
        if (moving[i].behind == cover)
            goal[i] = false;
}

bool Piece::waits(size_t k, const std::vector<bool>& goal, const std::vector<float>& at) const
{
    const auto open = [&](int i) { return i >= 0 && size_t(i) < at.size() ? at[size_t(i)] : 0.0f; };
    // A drawer waits for its door to be out of the way; a door for the drawers behind it, or behind the one it passes.
    if (moving[k].behind >= 0 && goal[k] && open(moving[k].behind) < 0.97f)
        return true;
    const int cover = goal[k] ? moving[k].either : int(k);
    for (size_t i = 0; i < moving.size() && cover >= 0; ++i)
        if (moving[i].behind == cover && open(int(i)) > 0.03f)
            return true;
    return false;
}

bool Piece::opens() const
{
    return std::any_of(moving.begin(), moving.end(), [](const MovingPart& p) { return p.action(false) != nullptr; });
}

void Piece::extent(glm::vec3& lo, glm::vec3& hi) const
{
    if (boxes.empty()) {
        lo = {-0.25f, 0.0f, -0.25f};
        hi = {0.25f, 0.5f, 0.25f};
        return;
    }
    lo = glm::vec3(1e9f);
    hi = glm::vec3(-1e9f);
    for (const SolidBox& b : boxes) {
        lo = glm::min(lo, b.centre - b.half);
        hi = glm::max(hi, b.centre + b.half);
    }
}

int Piece::variantIndex(const std::string& variant) const
{
    for (size_t i = 0; i < variants.size(); ++i)
        if (variants[i].name == variant)
            return int(i);
    return -1;
}

void fillShopLines(Piece& p)
{
    if (p.name.empty()) {
        p.name = p.id;
        std::replace(p.name.begin(), p.name.end(), '_', ' ');
        if (!p.name.empty() && p.name[0] >= 'a' && p.name[0] <= 'z')
            p.name[0] = char(p.name[0] - 'a' + 'A');
    }
    if (p.price > 0)
        return;
    // Good, well-made furniture: so much for its kind, and more the bigger it is.
    glm::vec3 lo, hi;
    p.extent(lo, hi);
    const glm::vec3 s = hi - lo;
    const float area = s.x * s.z + 0.5f * s.x * s.y;
    const float base = p.group == "seating" ? 750.0f : p.group == "bedroom" ? 520.0f : p.group == "tables-storage" ? 900.0f : 480.0f;
    p.price = std::max(20, int(base * area / 10.0f + 0.5f) * 10);
}

std::vector<Piece> scanCatalogue(const std::string& root)
{
    std::vector<Piece> out;
    auto folders = [](const fs::path& in) {
        std::vector<fs::path> found;
        std::error_code ec;
        for (fs::directory_iterator it(in, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code ec2;
            if (it->is_directory(ec2) && !text(it->path().filename()).starts_with("_"))
                found.push_back(it->path());
        }
        std::sort(found.begin(), found.end());
        return found;
    };
    for (const fs::path& group : folders(utf8(root)))
        for (const fs::path& folder : folders(group)) {
            Piece p;
            p.id = text(folder.filename());
            p.group = text(group.filename());
            p.folder = text(folder);
            p.gltf = p.folder + "/" + p.id + ".gltf";
            p.shared = root + "/_shared";
            if (!redline::fileExists(p.gltf))
                continue; // still being made
            if (std::ifstream f(utf8(p.folder + "/" + p.id + ".parts.txt")); f) {
                std::ostringstream all;
                all << f.rdbuf();
                std::vector<std::string> problems;
                readParts(all.str(), p, problems);
                for (const std::string& bad : problems)
                    redline::log::warn("Furniture " + p.id + ".parts.txt, " + bad);
            }
            {
                std::vector<std::string> names;
                std::vector<redline::Bounds> boxes;
                redline::gltfNodeBounds(p.gltf, names, boxes);
                // The lamps its file names. Its other glowing parts (a machine's sign, buttons, pixels) go on with the nearest
                // of them and only glow: a light each would flood the room.
                std::vector<size_t> named;
                for (size_t k = 0; k < p.moving.size(); ++k)
                    if (p.moving[k].lumens > 0.0f)
                        named.push_back(k);
                // Every shade, bulb and screen can be switched, whether the file has a `lamp` line for it or not.
                for (size_t i = 0; i < boxes.size(); ++i)
                    if (const NodeRole role = nodeRole(names[i], p.id); role.surface == NodeRole::Surface::Glow && role.lod <= 0) {
                        auto m = std::find_if(p.moving.begin(), p.moving.end(), [&](const MovingPart& k) { return k.node == role.base; });
                        if (m == p.moving.end()) {
                            MovingPart lamp;
                            lamp.node = role.base;
                            lamp.kind = MovingPart::Kind::Slide;
                            m = p.moving.insert(p.moving.end(), lamp);
                        }
                        if (m->lumens <= 0.0f) {
                            const bool screen = role.base.find("screen") != std::string::npos;
                            const glm::vec3 size = boxes[i].max - boxes[i].min;
                            m->pivot = (boxes[i].min + boxes[i].max) * 0.5f + glm::vec3(0.0f, 0.0f, screen ? 0.15f : 0.0f);
                            if (!named.empty()) {
                                m->lumens = 1.0f;
                                if (m->with < 0)
                                    m->with = int(*std::min_element(named.begin(), named.end(), [&](size_t a, size_t b) {
                                        return glm::length(p.moving[a].pivot - m->pivot) < glm::length(p.moving[b].pivot - m->pivot);
                                    }));
                                continue;
                            }
                            // (under 35 mm across: a pilot light, not a lamp)
                            m->lumens = screen ? 250.0f : std::max({size.x, size.y, size.z}) < 0.035f ? 1.0f : 600.0f;
                            m->kelvin = screen ? 7500.0f : 2700.0f;
                        }
                    }
                // One switch works a lamp's shade and bulbs; under a shade, the light is the shade's.
                int lead = -1;
                for (size_t k = 0; k < p.moving.size(); ++k)
                    if (p.moving[k].lumens > 0.0f && p.moving[k].with < 0 && p.moving[k].node.find("screen") == std::string::npos &&
                        (lead < 0 || (p.moving[k].node.find("shade") != std::string::npos && p.moving[size_t(lead)].node.find("shade") == std::string::npos)))
                        lead = int(k);
                for (size_t k = 0; lead >= 0 && k < p.moving.size(); ++k)
                    if (MovingPart& m = p.moving[k]; int(k) != lead && m.with < 0 && m.lumens > 0.0f && m.node.find("screen") == std::string::npos) {
                        m.with = lead;
                        if (m.node.find("bulb") != std::string::npos && p.moving[size_t(lead)].node.find("shade") != std::string::npos)
                            m.lumens = 1.0f;
                    }
                for (size_t i = 0; i < boxes.size(); ++i)
                    for (MovingPart& m : p.moving)
                        if (const NodeRole role = nodeRole(names[i]); role.lod <= 0 && role.base == m.node) {
                            m.lo = boxes[i].min;
                            m.hi = boxes[i].max;
                        }
            }
            // <piece>_oak.gltf: the same piece in another finish, not a piece of its own.
            std::vector<Variant> finishes;
            std::error_code ec;
            for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
                const std::string file = text(it->path().filename());
                if (!file.starts_with(p.id + "_") || !file.ends_with(".gltf") || file.size() <= p.id.size() + 6)
                    continue;
                Variant v;
                v.name = file.substr(p.id.size() + 1, file.size() - p.id.size() - 6);
                v.gltf = p.folder + "/" + file;
                if (p.variantIndex(v.name) < 0 && v.name.find(' ') == std::string::npos) // (the save's words are split at spaces)
                    finishes.push_back(std::move(v));
            }
            std::sort(finishes.begin(), finishes.end(), [](const Variant& a, const Variant& b) { return a.name < b.name; });
            p.variants.insert(p.variants.end(), finishes.begin(), finishes.end());
            fillShopLines(p);
            p.rest = p.resting();
            out.push_back(std::move(p));
        }
    return out;
}

std::vector<float> Piece::resting() const
{
    std::vector<float> r(moving.size(), 0.0f);
    for (size_t k = 0; k < r.size(); ++k)
        r[k] = moving[k].lumens > 0.0f || moving[k].tips >= 0 ? 1.0f : 0.0f;
    return r;
}

NodeRole nodeRole(const std::string& node, const std::string& piece)
{
    NodeRole r;
    r.base = node;
    if (node.size() > 5) {
        const std::string end = node.substr(node.size() - 5);
        if ((end.starts_with("_LOD") || end.starts_with("_lod")) && end[4] >= '0' && end[4] <= '2') {
            r.lod = end[4] - '0';
            r.base = node.substr(0, node.size() - 5);
        }
    }
    if (!piece.empty() && r.base == piece)
        return r;
    if (r.base.starts_with("glass_"))
        r.surface = r.base.find("mirror") != std::string::npos ? NodeRole::Surface::Mirror : NodeRole::Surface::Glass;
    else if (r.base.starts_with("glow_"))
        r.surface = NodeRole::Surface::Glow;
    return r;
}

} // namespace sandbox::furniture
