#include "valuables/LootSystem.h"

#include "Random.h"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ostream>
#include <sstream>

namespace sandbox::valuables {

namespace {

constexpr float kPocketLitres = 2.0f, kPocketKg = 4.0f;

glm::quat randomTurn(Random& rng)
{
    const float u1 = rng.unit(), u2 = rng.unit() * 6.2831853f, u3 = rng.unit() * 6.2831853f;
    return glm::normalize(glm::quat(std::sqrt(u1) * std::cos(u3), std::sqrt(1.0f - u1) * std::sin(u2),
                                    std::sqrt(1.0f - u1) * std::cos(u2), std::sqrt(u1) * std::sin(u3)));
}

float radiusOf(const Kind& k)
{
    const glm::vec3 s = k.shape == Shape::Chain ? glm::vec3(k.size.z * 0.3f) : k.size;
    return 0.5f * std::max(s.x, std::max(s.y, s.z));
}

} // namespace

LootSystem::LootSystem(Catalogue& catalogue) : m_catalogue(catalogue) {}

const std::vector<glm::vec3>& LootSystem::hullOf(int kind)
{
    if (size_t(kind) >= m_hulls.size())
        m_hulls.resize(size_t(m_catalogue.count()));
    std::vector<glm::vec3>& h = m_hulls[size_t(kind)];
    if (h.empty() && m_catalogue.kind(kind).shape == Shape::Hull) {
        const redline::MeshData mesh = m_catalogue.meshFor(kind);
        h.reserve(mesh.vertices.size());
        for (const redline::Vertex& v : mesh.vertices)
            h.push_back(v.position);
    }
    return h;
}

uint32_t LootSystem::spawn(int kind, const Pose& pose, const glm::vec3& velocity, const std::string& where, const glm::vec3& spin)
{
    if (kind < 0 || kind >= m_catalogue.count())
        return 0;
    LootItem it;
    it.id = m_nextId++;
    it.kind = kind;
    it.pose = pose;
    it.where = where;
    it.body = m_physics.add(m_catalogue.kind(kind), pose, hullOf(kind), velocity, spin);
    m_physics.links(it.body, it.links);
    m_items.push_back(std::move(it));
    return m_items.back().id;
}

uint32_t LootSystem::spawn(const std::string& kindId, const Pose& pose, const std::string& where)
{
    return spawn(m_catalogue.find(kindId), pose, glm::vec3(0.0f), where);
}

void LootSystem::scatter(int kind, int count, const glm::vec3& centre, const glm::vec2& half, uint32_t seed, const std::string& where)
{
    if (kind < 0 || kind >= m_catalogue.count())
        return;
    Random rng(seed);
    const Kind& k = m_catalogue.kind(kind);
    const float lift = radiusOf(k) + 0.01f;
    for (int i = 0; i < count; ++i) {
        Pose p;
        p.position = centre + glm::vec3(rng.range(-half.x, half.x), lift + float(i) * radiusOf(k) * 0.6f, rng.range(-half.y, half.y));
        p.rotation = k.shape == Shape::Chain || k.shape == Shape::Sheet || k.family == Family::Cash || k.family == Family::Metal
                         ? glm::angleAxis(rng.range(0.0f, 6.2831853f), glm::vec3(0.0f, 1.0f, 0.0f))
                         : randomTurn(rng);
        spawn(kind, p, glm::vec3(0.0f), where);
    }
}

std::vector<uint32_t> LootSystem::layOut(const std::vector<std::vector<int>>& rows, const glm::vec3& front, const glm::vec3& forward,
                                         const std::string& where)
{
    std::vector<uint32_t> ids;
    glm::vec3 fw(forward.x, 0.0f, forward.z);
    fw = glm::length(fw) > 1e-4f ? glm::normalize(fw) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 side(-fw.z, 0.0f, fw.x);
    const float gap = 0.03f;
    float depth = 0.0f; // how far the next row starts from the front edge
    for (const std::vector<int>& row : rows) {
        // Each thing lies with its long side across the row.
        float width = 0.0f, rowDepth = 0.0f;
        for (int k : row) {
            if (k < 0 || k >= m_catalogue.count())
                continue;
            const Kind& kd = m_catalogue.kind(k);
            width += std::max(kd.size.x, kd.size.z) + gap;
            rowDepth = std::max(rowDepth, std::min(kd.size.x, kd.size.z));
        }
        float across = -width * 0.5f;
        for (int k : row) {
            if (k < 0 || k >= m_catalogue.count())
                continue;
            const Kind& kd = m_catalogue.kind(k);
            const float w = std::max(kd.size.x, kd.size.z);
            Pose p;
            p.position = front + fw * (depth + rowDepth * 0.5f) + side * (across + (w + gap) * 0.5f) +
                         glm::vec3(0.0f, kd.size.y * 0.5f + 0.004f, 0.0f);
            // Long side across the row: the row runs along `side`.
            const float yaw = std::atan2(-fw.x, -fw.z) + (kd.size.z > kd.size.x ? 1.5707963f : 0.0f);
            p.rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            ids.push_back(spawn(k, p, glm::vec3(0.0f), where));
            across += w + gap;
        }
        depth += rowDepth + 0.08f;
    }
    return ids;
}

void LootSystem::remove(uint32_t id)
{
    for (LootItem& it : m_items)
        if (it.id == id && it.alive) {
            m_physics.remove(it.body);
            it.body = -1;
            it.alive = false;
        }
}

void LootSystem::clear()
{
    for (LootItem& it : m_items)
        m_physics.remove(it.body);
    m_items.clear();
    m_aimed = -1;
}

void LootSystem::setKey(uint32_t id, const std::string& key)
{
    for (LootItem& it : m_items)
        if (it.id == id)
            it.key = key;
}

void LootSystem::reset()
{
    clear();
    m_haul.clear();
    m_taken.clear();
    m_bag = -1;
    m_message.clear();
}

const LootItem* LootSystem::item(uint32_t id) const
{
    for (const LootItem& it : m_items)
        if (it.id == id && it.alive)
            return &it;
    return nullptr;
}

void LootSystem::say(const std::string& m)
{
    m_message = m;
    m_messageAge = 0.0f;
}

float LootSystem::carriedKg() const
{
    float kg = 0.0f;
    for (const Carried& c : m_haul)
        kg += m_catalogue.kind(c.kind).mass;
    return kg;
}

float LootSystem::carriedLitres(bool inPockets) const
{
    float l = 0.0f;
    for (const Carried& c : m_haul) {
        const Kind& k = m_catalogue.kind(c.kind);
        if (!inPockets || k.pocket)
            l += k.volumeLitres();
    }
    return l;
}

long long LootSystem::haulValue() const
{
    long long v = 0;
    for (const Carried& c : m_haul)
        v += m_catalogue.kind(c.kind).value;
    return v;
}

long long LootSystem::fenceValue() const
{
    double v = 0;
    for (const Carried& c : m_haul)
        v += double(m_catalogue.kind(c.kind).value) * double(m_catalogue.kind(c.kind).fence);
    return (long long)(v);
}

bool LootSystem::take(int kind, const std::string& where, std::string* why)
{
    const Kind& k = m_catalogue.kind(kind);
    if (k.family == Family::Bag) {
        if (m_bag >= 0) {
            if (why) *why = "You already have a bag";
            return false;
        }
        m_bag = kind;
        return true;
    }
    if (k.family == Family::Cash && onCash) { // money's money
        // (A cassette or a stuffed cash bag is too big to stuff in a jacket: it needs a bag.)
        if (!k.pocket && m_bag < 0) {
            if (why) *why = "Too big for your pockets: find a bag";
            return false;
        }
        onCash(k.value);
        return true;
    }
    const float litres = carriedLitres(false) + k.volumeLitres();
    const float kg = carriedKg() + k.mass;
    const float maxL = kPocketLitres + (m_bag >= 0 ? m_catalogue.kind(m_bag).carryLitres : 0.0f);
    const float maxKg = kPocketKg + (m_bag >= 0 ? m_catalogue.kind(m_bag).carryKg : 0.0f);
    if (!k.pocket && m_bag < 0) {
        if (why) *why = "Too big for your pockets: find a bag";
        return false;
    }
    if (litres > maxL) {
        if (why) *why = m_bag >= 0 ? "The bag's full" : "Your pockets are full";
        return false;
    }
    if (kg > maxKg) {
        if (why) *why = m_bag >= 0 ? "The strap won't take any more weight" : "Too heavy to carry in your pockets";
        return false;
    }
    m_haul.push_back({kind, where});
    return true;
}

bool LootSystem::dropLast(const glm::vec3& at, const glm::vec3& forward)
{
    if (m_haul.empty()) {
        if (m_bag < 0)
            return false;
        Pose p;
        p.position = at + forward * 0.4f;
        p.rotation = glm::angleAxis(std::atan2(forward.x, forward.z), glm::vec3(0, 1, 0));
        spawn(m_bag, p, forward * 1.0f);
        m_bag = -1;
        return true;
    }
    const Carried c = m_haul.back();
    m_haul.pop_back();
    Pose p;
    p.position = at + forward * 0.35f;
    p.rotation = glm::angleAxis(std::atan2(forward.x, forward.z), glm::vec3(0, 1, 0));
    spawn(c.kind, p, forward * 0.8f + glm::vec3(0.0f, 0.6f, 0.0f), c.where, glm::vec3(2.0f, 1.0f, 0.5f));
    say("Dropped: " + m_catalogue.kind(c.kind).name);
    return true;
}

long long LootSystem::sellToFence(int family)
{
    double paid = 0;
    std::vector<Carried> keep;
    for (const Carried& c : m_haul) {
        const Kind& k = m_catalogue.kind(c.kind);
        if (family < 0 || int(k.family) == family)
            paid += double(k.value) * double(k.fence);
        else
            keep.push_back(c);
    }
    m_haul.swap(keep);
    return (long long)(paid);
}

std::string LootSystem::describe(const Kind& k) const
{
    char line[200];
    if (k.family == Family::Gem) {
        std::snprintf(line, sizeof line, "%.2f ct  -  about %s  -  hardness %s", double(k.carats), money(k.value).c_str(), k.mohs.c_str());
        return line;
    }
    if (k.family == Family::Cash)
        return money(k.value);
    if (k.value <= 0)
        return k.blurb.substr(0, std::min<size_t>(k.blurb.size(), 90));
    const float g = k.mass * 1000.0f;
    if (g >= 1000.0f)
        std::snprintf(line, sizeof line, "%.2f kg  -  about %s", double(k.mass), money(k.value).c_str());
    else
        std::snprintf(line, sizeof line, "%.1f g  -  about %s", double(g), money(k.value).c_str());
    return line;
}

int LootSystem::findAimed(const LootInput& in) const
{
    int best = -1;
    float bestScore = 1e9f;
    const glm::vec3 d = glm::normalize(in.viewDir);
    for (size_t i = 0; i < m_items.size(); ++i) {
        const LootItem& it = m_items[i];
        if (!it.alive)
            continue;
        const Kind& k = m_catalogue.kind(it.kind);
        // Chains: aim at any link.
        float miss = 1e9f, along = 0.0f;
        auto test = [&](const glm::vec3& p) {
            const glm::vec3 to = p - in.viewPos;
            const float t = glm::dot(to, d);
            if (t < 0.1f || t > reach)
                return;
            const float m = glm::length(to - d * t);
            if (m < miss) {
                miss = m;
                along = t;
            }
        };
        if (it.links.size() > 1)
            for (const Pose& l : it.links)
                test(l.position);
        else
            test(it.pose.position);
        // Small things are hard to point at exactly: a few centimetres of grace.
        const float grace = radiusOf(k) + 0.06f + along * 0.02f;
        if (miss > grace)
            continue;
        const float score = miss / grace + along * 0.15f;
        if (score < bestScore) {
            bestScore = score;
            best = int(i);
        }
    }
    return best;
}

void LootSystem::takeItem(size_t index)
{
    LootItem& it = m_items[index];
    const Kind& k = m_catalogue.kind(it.kind);
    std::string why;
    if (!take(it.kind, it.where, &why)) {
        say(why);
        return;
    }
    if (!it.key.empty() && !wasTaken(it.key))
        m_taken.push_back(it.key);
    if (m_pickUps.size() < 16)
        m_pickUps.push_back({it.pose.position, it.kind});
    if (!it.where.empty() && onTaken)
        onTaken(it);
    say(k.family == Family::Bag ? "Took the " + k.name + ": you can carry more now"
                                : "Took: " + k.name + (k.family == Family::Cash ? " (" + money(k.value) + ")" : ""));
    m_physics.remove(it.body);
    it.body = -1;
    it.alive = false;
}

void LootSystem::update(float dt, const LootInput& in)
{
    m_messageAge += dt;
    // Bodies for what's near, poses kept for what's not.
    for (LootItem& it : m_items) {
        if (!it.alive)
            continue;
        const float d = glm::length(it.pose.position - in.feet);
        if (it.body < 0 && d < activeRadius) {
            it.body = m_physics.add(m_catalogue.kind(it.kind), it.links.size() > 1 ? it.links.front() : it.pose, hullOf(it.kind),
                                    glm::vec3(0.0f), glm::vec3(0.0f), true);
        } else if (it.body >= 0 && d > activeRadius + 10.0f && m_physics.sleeping(it.body)) {
            m_physics.remove(it.body);
            it.body = -1;
        }
    }
    if (in.onFoot)
        m_physics.setPusher(in.feet, 0.28f, 1.75f);
    m_physics.step(dt);
    for (LootItem& it : m_items) {
        if (!it.alive || it.body < 0)
            continue;
        it.pose = m_physics.pose(it.body);
        if (m_catalogue.kind(it.kind).shape == Shape::Chain)
            m_physics.links(it.body, it.links);
    }
    // Drop out what fell out of the world.
    for (LootItem& it : m_items)
        if (it.alive && it.pose.position.y < -300.0f)
            remove(it.id);
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [](const LootItem& i) { return !i.alive; }), m_items.end());

    m_prompt.clear();
    m_detail.clear();
    m_aimed = in.onFoot ? findAimed(in) : -1;
    if (m_aimed >= 0) {
        const Kind& k = m_catalogue.kind(m_items[size_t(m_aimed)].kind);
        m_prompt = "E  Take " + k.name;
        m_detail = describe(k);
        if (in.take) {
            takeItem(size_t(m_aimed));
            m_sweepClock = 0.0f;
            m_aimed = -1;
        } else if (in.takeHeld) {
            // Holding E sweeps up everything small in front of you, one a beat.
            m_sweepClock += dt;
            if (m_sweepClock > 0.35f && k.pocket) {
                m_sweepClock = 0.2f;
                takeItem(size_t(m_aimed));
                m_aimed = -1;
            }
        }
    } else {
        m_sweepClock = 0.0f;
    }
    if (in.drop && in.onFoot) {
        glm::vec3 f(in.viewDir.x, 0.0f, in.viewDir.z);
        f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, -1);
        dropLast(in.feet + glm::vec3(0.0f, 1.1f, 0.0f), f);
    }
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [](const LootItem& i) { return !i.alive; }), m_items.end());
}

void LootSystem::save(std::ostream& out) const
{
    for (const std::string& t : m_taken)
        out << "loot_taken " << t << "\n";
    if (m_bag >= 0)
        out << "loot_bag " << m_catalogue.kind(m_bag).id << "\n";
    for (const Carried& c : m_haul)
        out << "loot_haul " << m_catalogue.kind(c.kind).id << (c.where.empty() ? "" : " " + c.where) << "\n";
}

bool LootSystem::loadLine(const std::string& line)
{
    std::istringstream in(line);
    std::string tag, id;
    in >> tag;
    if (tag == "loot_taken") {
        in >> id;
        if (!id.empty() && !wasTaken(id))
            m_taken.push_back(id);
        return true;
    }
    if (tag == "loot_bag") {
        in >> id;
        m_bag = m_catalogue.find(id);
        return true;
    }
    if (tag == "loot_haul") {
        in >> id;
        std::string where;
        std::getline(in, where);
        if (!where.empty() && where[0] == ' ')
            where.erase(0, 1);
        const int k = m_catalogue.find(id);
        if (k >= 0)
            m_haul.push_back({k, where});
        return true;
    }
    return false;
}

bool LootSystem::wasTaken(const std::string& key) const
{
    return std::find(m_taken.begin(), m_taken.end(), key) != m_taken.end();
}

} // namespace sandbox::valuables
