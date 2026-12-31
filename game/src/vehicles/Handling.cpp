#include "Handling.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <sstream>

namespace sandbox {

using redline::physics::DriveLayout;
using redline::physics::VehicleSettings;

namespace {

struct Tyre {
    std::vector<glm::vec2> longitudinal, lateral;
    // Set when the curve comes from Pacejka's Magic Formula (B C D E): written back that way.
    glm::vec4 longMF{0.0f}, latMF{0.0f};
};

Tyre magicTyre(const glm::vec4& lon, const glm::vec4& lat)
{
    Tyre t;
    t.longMF = lon;
    t.latMF = lat;
    t.longitudinal = VehicleSettings::magicFormula(lon.x, lon.y, lon.z, lon.w, 1.0f);
    t.lateral = VehicleSettings::magicFormula(lat.x, lat.y, lat.z, lat.w, 90.0f);
    return t;
}

// The tyres every build knows (the file may change them or add more). Pacejka Magic Formula
// coefficients (B stiffness, C shape, D peak grip, E fall-off), longitudinal against slip ratio,
// lateral against slip angle in degrees.
std::map<std::string, Tyre> builtInTyres()
{
    std::map<std::string, Tyre> t;
    // All-season touring: peaks ~10% slip / ~6 degrees at about 1.15.
    t["street"] = magicTyre({13.67f, 1.417f, 1.168f, -1.55f}, {0.1919f, 1.569f, 1.138f, -1.402f});
    // Low-profile performance tyres: more grip at the peak, a sharper fall-off past it.
    t["performance"] = magicTyre({13.47f, 1.496f, 1.265f, -2.384f}, {0.1944f, 1.626f, 1.236f, -1.936f});
    // Truck and SUV all-season tyres: tall sidewalls, a soft, forgiving peak.
    t["truck"] = magicTyre({10.49f, 1.36f, 1.076f, -2.038f}, {0.1663f, 1.499f, 1.041f, -0.8357f});
    // Heavy truck tyres (11R22.5 and the like): stiff, hard-wearing compounds with much less grip
    // than a car's, about 0.85 at the peak on dry asphalt. That's why a rig slides or tips long
    // before a car would.
    t["semi"] = magicTyre({12.71f, 1.415f, 0.8661f, -0.5442f}, {0.1709f, 1.512f, 0.846f, -0.7487f});
    // Mud-terrain tyres (lifted off-roaders): big blocks squirm on tarmac, a late, low peak that
    // hardly falls away.
    t["mud"] = magicTyre({8.652f, 1.312f, 0.9921f, -1.969f}, {0.1226f, 1.492f, 0.9651f, -0.9245f});
    return t;
}

bool parseFour(const std::string& s, glm::vec4& out)
{
    std::istringstream in(s);
    return bool(in >> out.x >> out.y >> out.z >> out.w) && out.z > 0.0f;
}

// Every number in a car section: its key, and where it lives in VehicleSettings.
struct Field {
    const char* key;
    float VehicleSettings::*member;
};
// Numbers that live on the model rather than in VehicleSettings (crash structure).
struct ModelField {
    const char* key;
    float CarModelData::*member;
};
const ModelField kModelFields[] = {
    {"crumple_strength", &CarModelData::crumpleStrength},
    {"cabin_strength", &CarModelData::cabinStrength},
};
const Field kFields[] = {
    {"mass", &VehicleSettings::mass},
    {"center_of_mass_height", &VehicleSettings::centerOfMassHeight},
    {"center_of_mass_forward", &VehicleSettings::centerOfMassForward},
    {"suspension_travel", &VehicleSettings::suspensionTravel},
    {"front_spring_hz", &VehicleSettings::frontSpringHz},
    {"rear_spring_hz", &VehicleSettings::rearSpringHz},
    {"damping", &VehicleSettings::damping},
    {"anti_roll", &VehicleSettings::antiRollStiffness},
    {"rear_anti_roll_share", &VehicleSettings::rearAntiRollShare},
    {"max_steer_degrees", &VehicleSettings::maxSteerDegrees},
    {"front_grip", &VehicleSettings::frontGrip},
    {"rear_grip", &VehicleSettings::rearGrip},
    {"brake_torque", &VehicleSettings::brakeTorque},
    {"handbrake_torque", &VehicleSettings::handbrakeTorque},
    {"engine_torque", &VehicleSettings::engineTorque},
    {"idle_rpm", &VehicleSettings::idleRpm},
    {"redline_rpm", &VehicleSettings::redlineRpm},
    {"reverse_ratio", &VehicleSettings::reverseRatio},
    {"final_drive", &VehicleSettings::finalDrive},
    {"shift_up_rpm", &VehicleSettings::shiftUpRpm},
    {"shift_down_rpm", &VehicleSettings::shiftDownRpm},
    {"shift_time", &VehicleSettings::shiftTime},
    {"drag_coefficient", &VehicleSettings::dragCoefficient},
    {"downforce_area", &VehicleSettings::downforceArea},
    {"downforce_front", &VehicleSettings::downforceFront},
    {"diff_lock", &VehicleSettings::diffLock},
    {"launch_rpm", &VehicleSettings::launchRpm},
    {"extra_droop", &VehicleSettings::extraDroop},
    {"lift_front", &VehicleSettings::liftFront},
    {"lift_rear", &VehicleSettings::liftRear},
    {"lift_kmh", &VehicleSettings::liftKmh},
    {"frontal_area", &VehicleSettings::frontalArea},
    {"governed_speed", &VehicleSettings::governedSpeed}, // m/s
    {"engine_inertia", &VehicleSettings::engineInertia}, // kg m2: a scooter-engined car's tiny flywheel (its drag goes with it)
    {"wheel_mass", &VehicleSettings::wheelMass},         // kg per wheel and tyre: a bubble car's 10 inch wheels (their drag goes with it)
};

std::string trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos)
        return "";
    const size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

std::string modelName(size_t i)
{
    const std::vector<CarDesign>& designs = carCatalogue();
    return i < designs.size() ? designs[i].make + " " + designs[i].model : "car " + std::to_string(i);
}

bool parseNumber(const std::string& s, float& out)
{
    char* end = nullptr;
    const float v = std::strtof(s.c_str(), &end);
    if (end == s.c_str() || trim(end) != "")
        return false;
    out = v;
    return true;
}

bool parseCurve(const std::string& s, std::vector<glm::vec2>& out)
{
    std::istringstream in(s);
    std::string pair;
    std::vector<glm::vec2> pts;
    while (in >> pair) {
        const size_t colon = pair.find(':');
        glm::vec2 p;
        if (colon == std::string::npos || !parseNumber(pair.substr(0, colon), p.x) || !parseNumber(pair.substr(colon + 1), p.y))
            return false;
        if (!pts.empty() && p.x <= pts.back().x)
            return false; // slip must keep growing along the curve
        pts.push_back(p);
    }
    if (pts.size() < 2)
        return false;
    out = std::move(pts);
    return true;
}

std::string curveText(const std::vector<glm::vec2>& c)
{
    std::string s;
    char buf[48];
    for (const glm::vec2& p : c) {
        std::snprintf(buf, sizeof buf, "%s%g:%g", s.empty() ? "" : "  ", double(p.x), double(p.y));
        s += buf;
    }
    return s;
}

} // namespace

void fitBuiltInTyres(std::vector<CarModelData>& models)
{
    const std::map<std::string, Tyre> tyres = builtInTyres();
    for (CarModelData& m : models) {
        const auto it = tyres.find(m.tyre);
        if (it != tyres.end()) {
            m.physics.longitudinalGrip = it->second.longitudinal;
            m.physics.lateralGrip = it->second.lateral;
        }
    }
}

bool applyHandling(const std::string& text, std::vector<CarModelData>& models, std::string* report)
{
    std::map<std::string, Tyre> tyres = builtInTyres();
    std::map<std::string, size_t> byName;
    for (size_t i = 0; i < models.size(); ++i)
        byName[modelName(i)] = i;
    std::string problems;
    auto problem = [&](int line, const std::string& what) { problems += "line " + std::to_string(line) + ": " + what + "\n"; };

    // Pass 1: tyres (a car may name a tyre defined further down). Pass 2: cars.
    bool readAnything = false;
    for (int pass = 0; pass < 2; ++pass) {
        std::istringstream in(text);
        std::string raw;
        int lineNo = 0;
        Tyre* tyre = nullptr;
        CarModelData* car = nullptr;
        bool skipping = false;
        while (std::getline(in, raw)) {
            ++lineNo;
            const std::string line = trim(raw.substr(0, raw.find('#')));
            if (line.empty())
                continue;
            if (line.front() == '[') {
                tyre = nullptr;
                car = nullptr;
                skipping = true;
                if (line.back() != ']') {
                    if (pass == 1)
                        problem(lineNo, "section header without ']'");
                    continue;
                }
                const std::string head = trim(line.substr(1, line.size() - 2));
                if (head.rfind("tyre ", 0) == 0) {
                    if (pass == 0)
                        tyre = &tyres[trim(head.substr(5))];
                    skipping = pass != 0;
                } else if (head.rfind("car ", 0) == 0) {
                    const auto it = byName.find(trim(head.substr(4)));
                    if (it == byName.end()) {
                        if (pass == 1)
                            problem(lineNo, "no car called '" + trim(head.substr(4)) + "'");
                    } else if (pass == 1) {
                        car = &models[it->second];
                        skipping = false;
                    }
                } else if (pass == 1) {
                    problem(lineNo, "unknown section '" + head + "' (use [tyre NAME] or [car MAKE MODEL])");
                }
                continue;
            }
            if (skipping && !tyre && !car)
                continue;
            const size_t eq = line.find('=');
            if (eq == std::string::npos) {
                if (pass == (tyre ? 0 : 1))
                    problem(lineNo, "expected key = value");
                continue;
            }
            const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
            if (tyre) {
                std::vector<glm::vec2> c;
                glm::vec4 mf;
                if (key == "longitudinal_pacejka" || key == "lateral_pacejka") {
                    if (!parseFour(value, mf)) {
                        problem(lineNo, "a Magic Formula is four numbers: B C D E (D, the peak grip, above 0)");
                    } else if (key == "longitudinal_pacejka") {
                        tyre->longMF = mf;
                        tyre->longitudinal = VehicleSettings::magicFormula(mf.x, mf.y, mf.z, mf.w, 1.0f);
                        readAnything = true;
                    } else {
                        tyre->latMF = mf;
                        tyre->lateral = VehicleSettings::magicFormula(mf.x, mf.y, mf.z, mf.w, 90.0f);
                        readAnything = true;
                    }
                    continue;
                }
                if (key != "longitudinal" && key != "lateral")
                    problem(lineNo, "a tyre has 'longitudinal' and 'lateral' curves (or '_pacejka' B C D E), not '" + key + "'");
                else if (!parseCurve(value, c))
                    problem(lineNo, "bad curve (slip:grip pairs, slip growing, at least two)");
                else {
                    (key == "longitudinal" ? tyre->longitudinal : tyre->lateral) = c;
                    (key == "longitudinal" ? tyre->longMF : tyre->latMF) = glm::vec4(0.0f);
                    readAnything = true;
                }
                continue;
            }
            if (!car)
                continue;
            VehicleSettings& s = car->physics;
            readAnything = true;
            if (key == "tyre") {
                const auto it = tyres.find(value);
                if (it == tyres.end()) {
                    problem(lineNo, "no tyre called '" + value + "'");
                } else {
                    car->tyre = value;
                    s.longitudinalGrip = it->second.longitudinal;
                    s.lateralGrip = it->second.lateral;
                }
            } else if (key == "drive") {
                if (value == "front")
                    s.drive = DriveLayout::FrontWheel;
                else if (value == "rear")
                    s.drive = DriveLayout::RearWheel;
                else if (value == "all")
                    s.drive = DriveLayout::AllWheel;
                else
                    problem(lineNo, "drive is front, rear or all");
            } else if (key == "gears") {
                std::istringstream g(value);
                std::vector<float> ratios;
                std::string word;
                bool ok = true;
                while (g >> word) {
                    float r;
                    ok = ok && parseNumber(word, r) && r > 0.0f;
                    ratios.push_back(r);
                }
                if (!ok || ratios.empty())
                    problem(lineNo, "gears = forward ratios, biggest first");
                else
                    s.gearRatios = ratios;
            } else {
                const Field* f = nullptr;
                for (const Field& k : kFields)
                    if (key == k.key)
                        f = &k;
                const ModelField* mf = nullptr;
                for (const ModelField& k : kModelFields)
                    if (key == k.key)
                        mf = &k;
                float v = 0.0f;
                if (!f && !mf)
                    problem(lineNo, "unknown key '" + key + "'");
                else if (!parseNumber(value, v))
                    problem(lineNo, "'" + value + "' isn't a number");
                else if (mf && !(v > 0.05f && v < 20.0f))
                    problem(lineNo, key + " is a multiplier: 1 = as built, between 0.05 and 20");
                else if (mf)
                    car->*(mf->member) = v;
                else
                    s.*(f->member) = v;
            }
        }
    }
    if (report)
        *report = problems;
    return readAnything;
}

std::string writeHandling(const std::vector<CarModelData>& models)
{
    std::string out =
        "# Redline handling: every car's engine, gearbox, brakes, springs, grip and tyres.\n"
        "# Edit and save while the game runs: cars take the new numbers within a second\n"
        "# (mass, centre of mass, suspension travel and drive apply to cars spawned after).\n"
        "# A key left out keeps the value built into the game (game/src/CarModels.cpp).\n"
        "#\n"
        "# Tyres: grip against slip. longitudinal = slip ratio : grip (0 rolling, 1 locked or spinning);\n"
        "# lateral = slip angle in degrees : grip. Grip peaks at a little slip, then falls off as it slides.\n"
        "# Or as Pacejka's Magic Formula, y = D sin(C atan(Bx - E(Bx - atan Bx))): longitudinal_pacejka /\n"
        "# lateral_pacejka = B C D E (B stiffness, C shape, D peak grip, E fall-off past the peak).\n"
        "# Grip is shared between braking/driving and cornering (the friction ellipse), and falls a\n"
        "# little per newton as a tyre is loaded (weight transfer costs grip).\n"
        "# Units: mass kg, torque Nm (brakes per wheel), springs as a bounce frequency (Hz), damping 0..1\n"
        "# of critical, anti_roll N/m (the front bar; rear_anti_roll_share = the rear bar as a share of it),\n"
        "# frontal_area m2. drive = front, rear or all.\n"
        "# Crashes: crumple_strength (how hard the front and rear crumple zones are to fold) and\n"
        "# cabin_strength (how well the cabin keeps its shape around the driver) multiply the built-in\n"
        "# structure: 1 = as built, 2 = twice as stiff. They apply to cars that haven't crashed yet.\n\n";
    char buf[160];
    for (const auto& [name, t] : builtInTyres()) {
        out += "[tyre " + name + "]\n";
        if (t.longMF.z > 0.0f) {
            std::snprintf(buf, sizeof buf, "longitudinal_pacejka = %g %g %g %g\n", t.longMF.x, t.longMF.y, t.longMF.z, t.longMF.w);
            out += buf;
        } else {
            out += "longitudinal = " + curveText(t.longitudinal) + "\n";
        }
        if (t.latMF.z > 0.0f) {
            std::snprintf(buf, sizeof buf, "lateral_pacejka = %g %g %g %g\n\n", t.latMF.x, t.latMF.y, t.latMF.z, t.latMF.w);
            out += buf;
        } else {
            out += "lateral = " + curveText(t.lateral) + "\n\n";
        }
    }
    for (size_t i = 0; i < models.size(); ++i) {
        const VehicleSettings& s = models[i].physics;
        out += "[car " + modelName(i) + "]\n";
        out += "tyre = " + models[i].tyre + "\n";
        out += std::string("drive = ") +
               (s.drive == DriveLayout::FrontWheel ? "front" : s.drive == DriveLayout::RearWheel ? "rear" : "all") + "\n";
        for (const Field& f : kFields) {
            std::snprintf(buf, sizeof buf, "%s = %g\n", f.key, double(s.*(f.member)));
            out += buf;
        }
        for (const ModelField& f : kModelFields) {
            std::snprintf(buf, sizeof buf, "%s = %g\n", f.key, double(models[i].*(f.member)));
            out += buf;
        }
        out += "gears =";
        for (float g : s.gearRatios) {
            std::snprintf(buf, sizeof buf, " %g", double(g));
            out += buf;
        }
        out += "\n\n";
    }
    return out;
}

std::string handlingPath()
{
    namespace fs = std::filesystem;
    std::error_code ec;
#ifdef REDLINE_SOURCE_DIR
    const fs::path source = fs::path(REDLINE_SOURCE_DIR) / "assets" / "handling" / "handling.txt";
    if (fs::exists(source, ec))
        return source.string();
#endif
    const std::string copy = redline::assetPath("handling/handling.txt");
    return fs::exists(copy, ec) ? copy : std::string();
}

HandlingWatch::HandlingWatch(std::string path) : m_path(std::move(path))
{
    std::error_code ec;
    if (!m_path.empty())
        m_stamp = std::filesystem::last_write_time(m_path, ec).time_since_epoch().count();
}

bool HandlingWatch::changed(double now)
{
    if (m_path.empty() || (m_lastCheck >= 0.0 && now - m_lastCheck < 1.0))
        return false;
    m_lastCheck = now;
    std::error_code ec;
    const long long stamp = std::filesystem::last_write_time(m_path, ec).time_since_epoch().count();
    if (ec || stamp == m_stamp)
        return false;
    m_stamp = stamp;
    return true;
}

} // namespace sandbox
