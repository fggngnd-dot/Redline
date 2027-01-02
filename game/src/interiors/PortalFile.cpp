#include "interiors/PortalFile.h"

#include <glm/gtc/matrix_inverse.hpp>
#include <algorithm>
#include <array>
#include <sstream>

namespace sandbox::interiors {

namespace {
int cellIndex(PortalFile& f, const std::string& name, bool create)
{
    for (size_t i = 0; i < f.cells.size(); ++i)
        if (f.cells[i].name == name)
            return int(i);
    if (!create)
        return -1;
    f.cells.push_back({name, {}, false});
    return int(f.cells.size()) - 1;
}
} // namespace

bool parsePortalFile(const std::string& text, PortalFile& out, std::string& error)
{
    out = PortalFile{};
    std::istringstream in(text);
    std::string line;
    int lineNo = 0;
    std::vector<std::pair<int, PortalFile::Opening>> pending; // portals: cell names resolved at the end
    std::vector<std::array<std::string, 2>> names;
    std::vector<int> lines;
    auto fail = [&](int n, const std::string& what) {
        error = "line " + std::to_string(n) + ": " + what;
        return false;
    };
    while (std::getline(in, line)) {
        ++lineNo;
        if (const size_t hash = line.find('#'); hash != std::string::npos)
            line.resize(hash);
        std::istringstream ls(line);
        std::string kind;
        if (!(ls >> kind))
            continue;
        if (kind == "cell" || kind == "court") {
            std::string name;
            glm::vec3 lo, hi;
            if (!(ls >> name >> lo.x >> lo.y >> lo.z >> hi.x >> hi.y >> hi.z))
                return fail(lineNo, "a " + kind + " needs a name and 6 numbers (min x y z, max x y z)");
            if (name == "outside")
                return fail(lineNo, "'outside' is not a cell name");
            if (!(hi.x > lo.x && hi.y > lo.y && hi.z > lo.z))
                return fail(lineNo, "the box's max must be above its min on every axis");
            const int c = cellIndex(out, name, true);
            out.cells[size_t(c)].boxes.push_back({lo, hi});
            out.cells[size_t(c)].court = out.cells[size_t(c)].court || kind == "court";
        } else if (kind == "portal") {
            std::string a, b;
            PortalFile::Opening o;
            if (!(ls >> a >> b))
                return fail(lineNo, "a portal needs the two cells it joins");
            for (glm::vec3& c : o.corner)
                if (!(ls >> c.x >> c.y >> c.z))
                    return fail(lineNo, "a portal needs 4 corners (12 numbers)");
            std::string word;
            while (ls >> word) {
                if (word == "window")
                    o.window = true;
                else if (word == "door") {
                    std::string d;
                    if (!(ls >> d))
                        return fail(lineNo, "'door' needs a name");
                    auto it = std::find(out.doors.begin(), out.doors.end(), d);
                    if (it == out.doors.end()) {
                        out.doors.push_back(d);
                        it = out.doors.end() - 1;
                    }
                    o.door = int(it - out.doors.begin());
                } else
                    return fail(lineNo, "unknown word '" + word + "' (only 'door NAME' and 'window' may follow the corners)");
            }
            pending.push_back({lineNo, o});
            names.push_back({a, b});
        } else if (kind == "redline") {
            continue; // the "# redline portals 1" header without its #
        } else {
            return fail(lineNo, "unknown line '" + kind + "' (cell, court or portal)");
        }
    }
    for (size_t i = 0; i < pending.size(); ++i) {
        PortalFile::Opening o = pending[i].second;
        o.a = cellIndex(out, names[i][0], false);
        o.b = names[i][1] == "outside" ? -1 : cellIndex(out, names[i][1], false);
        if (o.a < 0)
            return fail(pending[i].first, "no cell called '" + names[i][0] + "'");
        if (o.b < 0 && names[i][1] != "outside")
            return fail(pending[i].first, "no cell called '" + names[i][1] + "'");
        if (o.a == o.b)
            return fail(pending[i].first, "a portal joins two different cells");
        out.portals.push_back(o);
    }
    if (out.cells.empty())
        return fail(lineNo, "no cells");
    return true;
}

void PortalSet::place(const glm::mat4& modelToWorld)
{
    toWorld = modelToWorld;
    toModel = glm::inverse(modelToWorld);
    graph = PortalGraph{};
    graph.byRoom.resize(file.cells.size());
    graph.roomBox.resize(file.cells.size());
    graph.openToSky.assign(file.cells.size(), 0);
    graph.box = {glm::vec3(1e30f), glm::vec3(-1e30f)};
    for (size_t i = 0; i < file.cells.size(); ++i) {
        redline::Bounds w{glm::vec3(1e30f), glm::vec3(-1e30f)};
        for (const redline::Bounds& b : file.cells[i].boxes)
            for (int k = 0; k < 8; ++k) {
                const glm::vec3 c((k & 1) ? b.max.x : b.min.x, (k & 2) ? b.max.y : b.min.y, (k & 4) ? b.max.z : b.min.z);
                const glm::vec3 p = glm::vec3(toWorld * glm::vec4(c, 1.0f));
                w.min = glm::min(w.min, p);
                w.max = glm::max(w.max, p);
            }
        graph.roomBox[i] = w;
        graph.openToSky[i] = file.cells[i].court ? 1 : 0;
        graph.box.min = glm::min(graph.box.min, w.min);
        graph.box.max = glm::max(graph.box.max, w.max);
    }
    for (const PortalFile::Opening& o : file.portals) {
        Portal p;
        p.a = o.a;
        p.b = o.b;
        p.door = o.door;
        p.window = o.window;
        for (int k = 0; k < 4; ++k)
            p.corner[k] = glm::vec3(toWorld * glm::vec4(o.corner[k], 1.0f));
        const int idx = int(graph.portals.size());
        graph.portals.push_back(p);
        graph.byRoom[size_t(o.a)].push_back(idx);
        if (o.b >= 0)
            graph.byRoom[size_t(o.b)].push_back(idx);
    }
    graph.leafOf.assign(file.doors.size(), -1); // (the game ties door names to its leaves)
}

int PortalSet::cellContaining(const glm::vec3& world) const
{
    const glm::vec3 m = glm::vec3(toModel * glm::vec4(world, 1.0f));
    for (size_t i = 0; i < file.cells.size(); ++i)
        for (const redline::Bounds& b : file.cells[i].boxes)
            if (glm::all(glm::greaterThanEqual(m, b.min)) && glm::all(glm::lessThanEqual(m, b.max)))
                return int(i);
    return -1;
}

} // namespace sandbox::interiors
