#include "investigation/Cases.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ostream>
#include <sstream>

namespace sandbox::investigation {

namespace {

uint64_t mix(uint64_t x)
{
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ull;
    x ^= x >> 33;
    return x;
}

float unit(uint64_t x) { return float(mix(x) >> 40) / float(1ull << 24); }

// How hard the detectives work it: homicides always, a broken window hardly.
float attention(CrimeKind k)
{
    switch (k) {
    case CrimeKind::Homicide: return 1.0f;
    case CrimeKind::Shooting: return 0.85f;
    case CrimeKind::Robbery: return 0.6f;
    case CrimeKind::Assault: return 0.4f;
    case CrimeKind::CarTheft: return 0.25f;
    case CrimeKind::Vandalism: return 0.1f;
    default: return 0.2f;
    }
}

// What one piece of evidence is worth toward naming him.
float worth(const Evidence& e)
{
    switch (e.kind) {
    case EvidenceKind::Statement: return e.quality * (e.named ? 0.6f : 0.22f);
    case EvidenceKind::Camera: return e.pulled ? e.quality * 0.3f : 0.0f;
    case EvidenceKind::Casing: return 0.06f;
    case EvidenceKind::Plate: return e.quality * 0.25f;
    case EvidenceKind::Sighting: return e.quality * 0.2f;
    default: return 0.0f;
    }
}

} // namespace

const char* crimeName(CrimeKind k)
{
    switch (k) {
    case CrimeKind::Assault: return "assault";
    case CrimeKind::Robbery: return "robbery";
    case CrimeKind::Shooting: return "shooting";
    case CrimeKind::Homicide: return "homicide";
    case CrimeKind::CarTheft: return "car theft";
    case CrimeKind::Vandalism: return "vandalism";
    default: return "crime";
    }
}

Heat CaseFile::heat(double now) const
{
    const double since = now - lastLead;
    return since < Cases::kHotHours ? Heat::Hot : since < Cases::kColdHours ? Heat::Warm : Heat::Cold;
}

float CaseFile::sketchQuality() const
{
    float best = 0.0f, sum = 0.0f;
    for (const Evidence& e : evidence)
        if (e.kind == EvidenceKind::Statement || (e.kind == EvidenceKind::Camera && e.pulled)) {
            best = std::max(best, e.quality);
            sum += e.quality * 0.25f;
        }
    return std::clamp(best * 0.7f + sum, 0.0f, 1.0f);
}

std::string CaseFile::headline() const
{
    std::string who = named ? "Teo Marisol" : sketched ? "a man seen in the sketch" : "a man";
    switch (kind) {
    case CrimeKind::Homicide: return (named ? "Police name " + who + " in killing: " : "Detectives seek " + who + " in killing: ") + what;
    case CrimeKind::Shooting: return "Detectives hunt " + who + " after shooting: " + what;
    case CrimeKind::Robbery: return "Police look for " + who + " after robbery: " + what;
    case CrimeKind::Assault: return "Police seek " + who + " in attack: " + what;
    case CrimeKind::CarTheft: return "Stolen car: police want to talk to " + who;
    default: return "Police investigate: " + what;
    }
}

CaseFile& Cases::open(uint32_t incident, CrimeKind kind, const std::string& what, glm::vec2 where, int district, double now, uint32_t outfit)
{
    if (CaseFile* c = byIncident(incident)) {
        if (int(kind) < int(c->kind) || kind == CrimeKind::Homicide)
            c->kind = kind; // (a shooting that became a killing)
        c->lastLead = now;
        return *c;
    }
    CaseFile c;
    c.id = m_nextId++;
    c.incident = incident;
    c.kind = kind;
    c.what = what;
    c.where = where;
    c.district = district;
    c.opened = c.lastLead = now;
    c.outfit = outfit;
    c.solvable = unit(uint64_t(incident) * 0x9E37ull + uint64_t(now * 10.0));
    m_cases.push_back(c);
    return m_cases.back();
}

CaseFile* Cases::byIncident(uint32_t incident)
{
    for (CaseFile& c : m_cases)
        if (c.incident == incident && incident)
            return &c;
    return nullptr;
}

CaseFile* Cases::byId(uint32_t id)
{
    for (CaseFile& c : m_cases)
        if (c.id == id)
            return &c;
    return nullptr;
}

void Cases::add(CaseFile& c, const Evidence& e)
{
    // The same witness or the same camera once; a better statement replaces a worse one.
    for (Evidence& o : c.evidence)
        if (o.kind == e.kind && o.source == e.source && e.kind != EvidenceKind::Sighting) {
            if (e.quality > o.quality || (e.named && !o.named))
                o = e;
            return;
        }
    if (e.kind == EvidenceKind::Casing)
        c.weapon = e.source;
    if (e.kind == EvidenceKind::Statement) {
        // A canvass writes up a dozen statements at most: past that, only a better one counts.
        Evidence* worst = nullptr;
        int n = 0;
        for (Evidence& o : c.evidence)
            if (o.kind == EvidenceKind::Statement) {
                ++n;
                if (!worst || (o.named < worst->named) || (o.named == worst->named && o.quality < worst->quality))
                    worst = &o;
            }
        if (n >= kMaxStatements) {
            if (worst && (e.named > worst->named || (e.named == worst->named && e.quality > worst->quality)))
                *worst = e;
            return;
        }
    }
    c.evidence.push_back(e);
    c.lastLead = std::max(c.lastLead, e.when);
}

int Cases::reportSighting(glm::vec2 where, double now, uint32_t outfit, const std::string& source)
{
    int n = 0;
    for (CaseFile& c : m_cases) {
        if (c.closed || !outfit || c.outfit != outfit || now - c.opened > 24.0 * 14.0)
            continue;
        // The same clothes, posted near the scene or within a few days: worth a look.
        const float near = std::clamp(1.0f - (glm::length(where - c.where) - 200.0f) / 3000.0f, 0.2f, 1.0f);
        const float fresh = float(std::clamp(1.0 - (now - c.opened) / (24.0 * 7.0), 0.2, 1.0));
        Evidence e;
        e.kind = EvidenceKind::Sighting;
        e.when = now;
        e.quality = near * fresh;
        e.outfit = outfit;
        e.note = "a photo posted on " + source;
        add(c, e);
        c.lastLead = now;
        ++n;
    }
    return n;
}

Cases::Step Cases::work(double now)
{
    Step out;
    // Guns used in more than one case: one solved case gives the others a lead.
    for (CaseFile& c : m_cases) {
        if (c.closed)
            continue;
        // Footage nobody asked for is gone after 30 days (the recorders loop over it).
        for (Evidence& e : c.evidence)
            if (e.kind == EvidenceKind::Camera && !e.pulled && now - e.when > kFootageHours)
                e.quality = 0.0f;
        const Heat h = c.heat(now);
        if (h == Heat::Cold)
            continue;
        const float effort = attention(c.kind) * (h == Heat::Hot ? 1.0f : 0.25f);
        for (Evidence& e : c.evidence)
            // Asking round the businesses for their footage (hot cases first) before it's overwritten.
            if (e.kind == EvidenceKind::Camera && !e.pulled && e.quality > 0.0f &&
                unit(uint64_t(c.id) * 131u + uint64_t(now)) < effort * 0.5f)
                e.pulled = true;
        float miss = 1.0f;
        for (const Evidence& e : c.evidence)
            miss *= 1.0f - std::clamp(worth(e), 0.0f, 0.95f);
        if (c.weapon)
            for (const CaseFile& o : m_cases)
                if (&o != &c && o.weapon == c.weapon && o.named)
                    miss *= 0.6f; // the same gun as a case already pinned on him
        const float target = (1.0f - miss) * (0.55f + 0.45f * c.solvable);
        // Detectives get there over the days they work it, not at once.
        c.confidence = std::max(c.confidence, c.confidence + (target - c.confidence) * std::clamp(effort * 0.35f + 0.05f, 0.0f, 1.0f));
        const bool seen = std::any_of(c.evidence.begin(), c.evidence.end(), [](const Evidence& e) {
            return e.kind == EvidenceKind::Statement || (e.kind == EvidenceKind::Camera && e.pulled && e.quality > 0.0f);
        });
        const bool identifies = std::any_of(c.evidence.begin(), c.evidence.end(), [](const Evidence& e) { return e.named; }) ||
                                c.confidence > 0.8f;
        if (!c.sketched && seen && c.confidence >= 0.3f && c.sketchQuality() > 0.25f) {
            c.sketched = true;
            out.sketched.push_back(c.id);
        }
        if (!c.named && identifies && c.confidence >= 0.6f) {
            c.named = true;
            out.named.push_back(c.id);
        }
        // A warrant: named, and a judge signs it (not before the next day).
        if (c.named && !c.warrant && c.confidence >= 0.6f && now - c.opened >= 24.0 && c.kind != CrimeKind::Vandalism &&
            c.kind != CrimeKind::Other) {
            c.warrant = true;
            out.warrants.push_back(c.id);
        }
    }
    return out;
}

std::vector<const CaseFile*> Cases::openCases() const
{
    std::vector<const CaseFile*> v;
    for (const CaseFile& c : m_cases)
        if (!c.closed)
            v.push_back(&c);
    return v;
}

bool Cases::warrant() const
{
    return std::any_of(m_cases.begin(), m_cases.end(), [](const CaseFile& c) { return c.warrant && !c.closed; });
}

void Cases::closeAll()
{
    for (CaseFile& c : m_cases)
        c.closed = true;
}

void Cases::save(std::ostream& f) const
{
    char buf[512];
    for (const CaseFile& c : m_cases) {
        std::string what = c.what;
        std::replace(what.begin(), what.end(), '|', '/');
        std::snprintf(buf, sizeof buf, "case %u %u %d %.1f %.1f %d %.4f %.4f %.4f %.4f %d%d%d%d %u %u |%s\n", c.id, c.incident, int(c.kind),
                      double(c.where.x), double(c.where.y), c.district, c.opened, c.lastLead, double(c.confidence), double(c.solvable),
                      c.sketched, c.named, c.warrant, c.closed, c.weapon, c.outfit, what.c_str());
        f << buf;
        for (const Evidence& e : c.evidence) {
            std::string note = e.note;
            std::replace(note.begin(), note.end(), '|', '/');
            std::snprintf(buf, sizeof buf, "evidence %u %d %.4f %.3f %u %u %d %d |%s\n", c.id, int(e.kind), e.when, double(e.quality), e.source,
                          e.outfit, e.named ? 1 : 0, e.pulled ? 1 : 0, note.c_str());
            f << buf;
        }
    }
}

bool Cases::loadLine(const std::string& line)
{
    const auto bar = line.find('|');
    const std::string text = bar == std::string::npos ? std::string() : line.substr(bar + 1);
    if (line.rfind("case ", 0) == 0) {
        std::istringstream in(line.substr(5, bar == std::string::npos ? std::string::npos : bar - 5));
        CaseFile c;
        int kind = 0;
        std::string flags;
        if (in >> c.id >> c.incident >> kind >> c.where.x >> c.where.y >> c.district >> c.opened >> c.lastLead >> c.confidence >> c.solvable >>
            flags >> c.weapon >> c.outfit) {
            c.kind = CrimeKind(std::clamp(kind, 0, int(CrimeKind::Count) - 1));
            if (flags.size() == 4) {
                c.sketched = flags[0] == '1';
                c.named = flags[1] == '1';
                c.warrant = flags[2] == '1';
                c.closed = flags[3] == '1';
            }
            c.what = text;
            m_cases.push_back(c);
            m_nextId = std::max(m_nextId, c.id + 1);
        }
        return true;
    }
    if (line.rfind("evidence ", 0) == 0) {
        std::istringstream in(line.substr(9, bar == std::string::npos ? std::string::npos : bar - 9));
        uint32_t id = 0;
        int kind = 0, named = 0, pulled = 1;
        Evidence e;
        if (in >> id >> kind >> e.when >> e.quality >> e.source >> e.outfit >> named >> pulled)
            if (CaseFile* c = byId(id)) {
                e.kind = EvidenceKind(std::clamp(kind, 0, int(EvidenceKind::Count) - 1));
                e.named = named != 0;
                e.pulled = pulled != 0;
                e.note = text;
                c->evidence.push_back(e);
            }
        return true;
    }
    return false;
}

bool blockHasCamera(int bx, int bz, int districtKind)
{
    // PopDistrict order: Downtown, Midrise, Neighbour, Bungalow, Industrial, Park, Town, Country.
    static const float kShare[] = {0.85f, 0.55f, 0.3f, 0.12f, 0.35f, 0.2f, 0.15f, 0.03f};
    const float share = districtKind >= 0 && districtKind < 8 ? kShare[districtKind] : 0.05f;
    return unit(uint64_t(uint32_t(bx)) << 32 | uint32_t(bz)) < share;
}

} // namespace sandbox::investigation
