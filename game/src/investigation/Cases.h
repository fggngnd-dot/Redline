#pragma once
// Living city L5: detectives working Teo's crimes after the fact. Every crime that
// got called in and that he's behind opens a case file; what goes in it decides
// whether it's ever pinned on him:
//   * statements: residents who saw it (or were its victims) and remember him
//     (memory/Memory.h): the better they knew him the better the statement, and
//     anyone who knows his name gives it;
//   * city cameras: blocks with a camera (more downtown) caught him, if it was
//     light enough; footage is kept 30 days, so a case nobody pulls it for loses it;
//   * shell casings: the gun's calibre, and cases linked by the same gun;
//   * plates: some of the plate of the car he left in;
//   * sightings: his photo posted near the scene in the same clothes (the phone's
//     Squawk and Flexagram: reportSighting).
// A case runs hot for two days, warm for a month, then goes cold unless something
// new turns up (a sighting in the same clothes, the same gun used again). Detectives
// work the hot ones hardest. When the evidence adds up: a sketch on the news, then
// his name, then a warrant (and police at his door: L6).
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <deque>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::investigation {

enum class CrimeKind : uint8_t { Assault, Robbery, Shooting, Homicide, CarTheft, Vandalism, Other, Count };
const char* crimeName(CrimeKind k);

enum class EvidenceKind : uint8_t { Statement, Camera, Casing, Plate, Sighting, Count };

struct Evidence {
    EvidenceKind kind = EvidenceKind::Statement;
    double when = 0.0;       // game hours it was gathered (a camera: when it filmed)
    float quality = 0.5f;    // 0..1: how much it says
    uint32_t source = 0;     // resident id (statement), block key (camera), weapon id (casing)
    uint32_t outfit = 0;     // what he wore in it (0: not seen)
    bool named = false;      // a witness who knows him by name
    std::string note;        // "a partial plate: 7KX", ".40 casings"
    bool pulled = true;      // a camera: detectives asked for the footage (else it is overwritten after 30 days)
};

enum class Heat : uint8_t { Hot, Warm, Cold };

struct CaseFile {
    uint32_t id = 0;
    uint32_t incident = 0;    // the police incident it came from
    CrimeKind kind = CrimeKind::Other;
    std::string what;         // "a man shot outside a bar"
    glm::vec2 where{0.0f};
    int district = -1;
    double opened = 0.0, lastLead = 0.0; // game hours
    std::vector<Evidence> evidence;
    float confidence = 0.0f;  // 0..1: how sure they are it's him
    float solvable = 0.5f;    // the luck of the case (some never crack)
    bool sketched = false, named = false, warrant = false, closed = false;
    uint32_t weapon = 0;      // the gun used (casings), 0 none
    uint32_t outfit = 0;      // what he wore

    Heat heat(double now) const;
    std::string headline() const; // "Detectives seek man in grey jacket after Fulton Market shooting"
    // How good a sketch would be (0..1): statements and camera stills.
    float sketchQuality() const;
};

class Cases {
public:
    // A crime he's behind. Returns the case (one per incident: a second call adds to it).
    CaseFile& open(uint32_t incident, CrimeKind kind, const std::string& what, glm::vec2 where, int district, double now,
                   uint32_t outfit);
    CaseFile* byIncident(uint32_t incident);
    CaseFile* byId(uint32_t id);

    // Evidence into a case (a fresh lead: it heats the case back up).
    void add(CaseFile& c, const Evidence& e);
    // A photo of him posted somewhere (the phone's social apps): any open case where he wore
    // the same clothes, near enough in time, gets a lead. Returns how many cases it touched.
    int reportSighting(glm::vec2 where, double now, uint32_t outfit, const std::string& source);

    // The detectives' day (call once a game hour or so): working the hot cases, cameras
    // overwritten after 30 days, cases going cold, sketches, names and warrants.
    struct Step {
        std::vector<uint32_t> sketched, named, warrants; // case ids that reached these this step
    };
    Step work(double now);

    // (a deque: references from open() stay good as more cases open)
    const std::deque<CaseFile>& all() const { return m_cases; }
    std::vector<const CaseFile*> openCases() const;
    // Any warrant out for him.
    bool warrant() const;
    void closeAll();
    void clear() { m_cases.clear(); m_nextId = 1; }

    // Save lines "case ..." and "evidence ...".
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

    static constexpr double kFootageHours = 24.0 * 30.0; // city cameras keep 30 days
    static constexpr double kHotHours = 48.0;
    static constexpr int kMaxStatements = 12;
    static constexpr double kColdHours = 24.0 * 30.0;

private:
    std::deque<CaseFile> m_cases;
    uint32_t m_nextId = 1;
};

// A crime scene in the world (L6): yellow tape tied round it, numbered evidence markers on
// the ground, and detectives canvassing. Not saved: the tape is down by the time a game loads.
struct CrimeScene {
    uint32_t caseId = 0;
    uint32_t unit = 0;               // the detectives' unit (services), 0 none came
    glm::vec3 centre{0.0f};
    std::vector<glm::vec3> posts;    // the tape runs round these in a loop (poles, walls, posts)
    std::vector<glm::vec3> markers;  // evidence tents, numbered from 1
    float since = 0.0f, until = 0.0f; // simulation seconds
};

// Does this block have a city camera on it (a pole camera, a business's camera police can
// ask for)? Downtown most blocks do; out in the bungalows few.
bool blockHasCamera(int bx, int bz, int districtKind);

} // namespace sandbox::investigation
