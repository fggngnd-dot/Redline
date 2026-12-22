#include "story/SaveGame.h"

#include "Simulation.h"
#include "places/PlaceSystem.h"
#include "story/StoryState.h"

#include <redline/Log.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace sandbox::story {

namespace fs = std::filesystem;

namespace {

constexpr const char* kMagic = "redline-save";
constexpr int kVersion = 2;

std::string oneLine(std::string s)
{
    for (char& c : s)
        if (c == '\n' || c == '\r')
            c = ' ';
    return s;
}

} // namespace

std::string saveDirectory()
{
    if (const char* env = std::getenv("REDLINE_SAVE_DIR"); env && *env)
        return env;
    fs::path dir;
#if defined(_WIN32)
    if (const char* appData = std::getenv("APPDATA"))
        dir = fs::path(appData) / "Redline" / "saves";
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        dir = fs::path(xdg) / "redline" / "saves";
    else if (const char* home = std::getenv("HOME"))
        dir = fs::path(home) / ".config" / "redline" / "saves";
#endif
    if (dir.empty())
        dir = fs::current_path() / "saves";
    return dir.string();
}

std::string slotPath(int slot)
{
    return (fs::path(saveDirectory()) / ("slot" + std::to_string(std::clamp(slot, 0, kSaveSlots - 1)) + ".sav")).string();
}

SlotSummary readSummary(int slot)
{
    SlotSummary s;
    std::ifstream f(slotPath(slot));
    if (!f)
        return s;
    std::string line;
    if (!std::getline(f, line) || line.rfind(kMagic, 0) != 0)
        return s;
    s.exists = true;
    int read = 0;
    while (std::getline(f, line) && read < 400) {
        ++read;
        std::istringstream in(line);
        std::string what;
        in >> what;
        if (what == "cash") {
            in >> s.cash;
            continue;
        }
        if (what != "meta")
            continue;
        std::string key, rest;
        in >> key;
        std::getline(in, rest);
        if (!rest.empty() && rest[0] == ' ')
            rest.erase(0, 1);
        if (key == "place") s.place = rest;
        else if (key == "when") s.when = rest;
        else if (key == "progress") s.progress = rest;
        else if (key == "playtime") s.playSeconds = float(std::atof(rest.c_str()));
        else if (key == "stamp") s.stamp = std::atoll(rest.c_str());
    }
    return s;
}

int newestSlot()
{
    int best = -1;
    long long stamp = -1;
    for (int i = 0; i < kSaveSlots; ++i) {
        const SlotSummary s = readSummary(i);
        if (s.exists && s.stamp > stamp) {
            stamp = s.stamp;
            best = i;
        }
    }
    return best;
}

std::string readStateKey(const std::string& path)
{
    std::ifstream f(path);
    std::string line;
    if (!f || !std::getline(f, line) || line.rfind(kMagic, 0) != 0)
        return {};
    while (std::getline(f, line)) {
        if (line.rfind("state ", 0) == 0) {
            std::string key = line.substr(6);
            while (!key.empty() && (key.back() == '\r' || key.back() == ' '))
                key.pop_back();
            return key;
        }
        if (line.rfind("player ", 0) == 0)
            break; // written after the state line: an older save
    }
    return "kaskaw";
}

bool readFlags(const std::string& path, StoryState& story)
{
    std::ifstream f(path);
    std::string line;
    if (!f || !std::getline(f, line) || line.rfind(kMagic, 0) != 0)
        return false;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        story.loadLine(line);
    }
    return true;
}

std::string playTimeText(float seconds)
{
    const int minutes = int(seconds / 60.0f);
    if (minutes < 60)
        return std::to_string(minutes) + " min";
    return std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
}

bool writeSave(std::ostream& f, const Simulation& sim, const PlaceSystem& places, const StoryState& story,
               const SaveExtras& extras)
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char when[32];
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", &local);

    f << kMagic << " " << kVersion << "\n";
    f << "meta place " << oneLine(extras.place) << "\n";
    f << "meta when " << when << "\n";
    f << "meta stamp " << (long long)t << "\n";
    f << "meta playtime " << extras.playSeconds << "\n";
    f << "meta progress " << oneLine(extras.progress) << "\n";
    if (!extras.state.empty())
        f << "state " << oneLine(extras.state) << "\n";

    // Where Teo stands (in a car: beside it, the way a load always starts on foot).
    const Car* car = sim.playerCar();
    glm::vec3 at = car ? car->current.position : sim.player().feet();
    float yaw = sim.player().yaw();
    if (car) {
        const glm::vec3 fwd = car->current.rotation * glm::vec3(0, 0, 1);
        const glm::vec3 side = car->current.rotation * glm::vec3(1, 0, 0);
        at += side * 2.2f;
        yaw = std::atan2(fwd.x, fwd.z);
    }
    f << "player " << at.x << " " << at.y << " " << at.z << " " << yaw << " " << sim.health() << "\n";
    f << "clock " << extras.timeOfDay << " " << sim.time() << "\n";
    const combat::Combat& c = sim.combat();
    for (int w = 1; w < combat::kWeaponCount; ++w)
        if (c.owned(combat::WeaponId(w)))
            f << "weapon " << w << " " << c.magazine(combat::WeaponId(w)) << " " << c.spare(combat::WeaponId(w)) << "\n";
    f << "holding " << int(c.current()) << "\n";
    if (sim.hunting().licence())
        f << "licence 1\n";
    places.writeLines(f);
    for (const std::string& e : extras.elsewhere)
        f << "elsewhere " << oneLine(e) << "\n";
    sim.body().save(f);
    sim.grid().save(f);
    sim.encounters().save(f);
    story.save(f);
    f << "end\n";
    return bool(f);
}

bool writeSave(const std::string& path, const Simulation& sim, const PlaceSystem& places, const StoryState& story,
               const SaveExtras& extras)
{
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    // Written next to it first, then swapped in: a crash mid-save never eats the old one.
    const std::string temp = path + ".tmp";
    {
        std::ofstream f(temp, std::ios::trunc);
        if (!f || !writeSave(f, sim, places, story, extras))
            return false;
    }
    fs::rename(temp, path, ec);
    if (ec) {
        fs::remove(path, ec);
        fs::rename(temp, path, ec);
    }
    if (ec)
        return false;
    redline::log::info("Saved the game to " + path);
    return true;
}

bool readSave(std::istream& f, Simulation& sim, PlaceSystem& places, StoryState& story, SaveExtras& extras)
{
    std::vector<std::string> lines;
    std::string line;
    if (!std::getline(f, line) || line.rfind(kMagic, 0) != 0)
        return false;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        lines.push_back(line);
    }

    places.beginLoad();
    story.clear();
    sim.body() = body::Body();
    // Weapons: start from empty hands, then give back what was saved.
    combat::Combat& c = sim.combat();
    for (int w = 1; w < combat::kWeaponCount; ++w)
        c.take(combat::WeaponId(w));
    bool havePlayer = false;
    glm::vec3 at{0.0f};
    float yaw = 0.0f, health = 100.0f;
    int holding = 0;
    extras.state.clear();
    extras.elsewhere.clear();
    for (const std::string& l : lines) {
        std::istringstream s(l);
        std::string what;
        s >> what;
        if (what == "meta") {
            std::string key, rest;
            s >> key;
            std::getline(s, rest);
            if (!rest.empty() && rest[0] == ' ')
                rest.erase(0, 1);
            if (key == "playtime") extras.playSeconds = float(std::atof(rest.c_str()));
            else if (key == "place") extras.place = rest;
            else if (key == "progress") extras.progress = rest;
        } else if (what == "player") {
            havePlayer = bool(s >> at.x >> at.y >> at.z >> yaw >> health);
        } else if (what == "clock") {
            float t = 0.0f;
            if (s >> extras.timeOfDay >> t)
                sim.setTime(t);
        } else if (what == "weapon") {
            int id = 0, mag = 0, spare = 0;
            if ((s >> id >> mag >> spare) && id > 0 && id < combat::kWeaponCount)
                c.give(combat::WeaponId(id), mag + spare);
        } else if (what == "holding") {
            s >> holding;
        } else if (what == "licence") {
            sim.hunting().giveLicence();
        } else if (what == "state") {
            s >> extras.state;
        } else if (what == "elsewhere") {
            std::string rest;
            std::getline(s, rest);
            if (!rest.empty() && rest[0] == ' ')
                rest.erase(0, 1);
            if (!rest.empty())
                extras.elsewhere.push_back(rest);
        } else if (places.readLine(l)) {
        } else if (sim.grid().loadLine(l)) {
        } else if (sim.encounters().loadLine(l)) {
        } else if (story.loadLine(l)) {
        } else {
            sim.body().loadLine(l);
        }
    }
    if (holding > 0 && holding < combat::kWeaponCount && c.owned(combat::WeaponId(holding)))
        c.select(combat::WeaponId(holding));
    else
        c.select(combat::WeaponId::Fists);

    // No police waiting for you after a load.
    sim.services().clear(sim.traffic(), sim.pedestrians());
    if (havePlayer)
        sim.dropPlayerAt(at.x, at.z, yaw, at.y + 2.5f);
    sim.changeHealth(std::clamp(health, 10.0f, 100.0f) - sim.health());
    return true;
}

bool readSave(const std::string& path, Simulation& sim, PlaceSystem& places, StoryState& story, SaveExtras& extras)
{
    std::ifstream f(path);
    if (!f)
        return false;
    // Check the header before anything changes.
    std::string first;
    if (!std::getline(f, first) || first.rfind(kMagic, 0) != 0)
        return false;
    f.seekg(0);
    const bool ok = readSave(f, sim, places, story, extras);
    if (ok)
        redline::log::info("Loaded the game from " + path);
    return ok;
}

} // namespace sandbox::story
