// Saving and loading (save/): the file format and its checksum, the registry
// (reset, order, versions, blocks kept from newer builds), the slots on disk
// (autosave rotation, backups, damaged files falling back), the background
// writer, old PR 52 saves still loading, and the whole game round-tripping
// through a slot with its world changes.

#include "Simulation.h"
#include "World.h"
#include "places/PlaceSystem.h"
#include "save/GameSave.h"
#include "save/SaveArchive.h"
#include "save/SaveRegistry.h"
#include "save/SaveStore.h"
#include "services/Services.h"
#include "story/SaveGame.h"
#include "story/StoryState.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <glm/geometric.hpp>
#include <memory>
#include <sstream>
#include <string>
#include <thread>

using namespace sandbox;
using namespace sandbox::save;
namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool ok, const char* what, double value = 0.0)
{
    std::printf("  [%s] %s (%g)\n", ok ? "ok" : "FAIL", what, value);
    if (!ok)
        ++g_failures;
}

static void writeText(const std::string& path, const std::string& text)
{
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << text;
}

static std::string readText(const std::string& path)
{
    std::string s;
    readFileText(path, s);
    return s;
}

// A tiny system for the registry checks.
struct Counter {
    int value = 0;
    int readVersion = -1;
    int resets = 0;
};

static void addCounter(SaveRegistry& reg, Counter& c, const char* key, int version, int minVersion, int ord,
                       std::vector<std::string>* readOrder = nullptr)
{
    std::string k = key;
    reg.addLines(
        key, version, minVersion, [&c, k](std::ostream& f) { f << k << " " << c.value << "\n"; },
        [&c, k, readOrder](const std::string& line, int v) {
            if (line.rfind(k + " ", 0) != 0)
                return false;
            c.value = std::atoi(line.c_str() + k.size() + 1);
            c.readVersion = v;
            if (readOrder)
                readOrder->push_back(k);
            return true;
        },
        [&c] {
            c.value = 0;
            ++c.resets;
        },
        ord);
}

int main()
{
    const fs::path dir = fs::temp_directory_path() / "redline-save-checks-s1";
    fs::remove_all(dir);
#if defined(_WIN32)
    _putenv_s("REDLINE_SAVE_DIR", dir.string().c_str());
#else
    setenv("REDLINE_SAVE_DIR", dir.string().c_str(), 1);
#endif

    // --- The file format ---
    std::printf("File format\n");
    {
        Archive a;
        a.build = "redline test";
        Section& m = a.put("meta", 1);
        m.lines = {"place Kowal Park", "playtime 61"};
        Section& s = a.put("odd", 4);
        s.lines = {"[odd 9]", "[/odd]", "\\backslash", "plain words", "crc 0 0", "end"};
        const std::string text = writeArchive(a);
        Archive b;
        std::string why;
        check(readArchive(text, b, &why) == ReadStatus::Ok, "a written file reads back");
        const Section* bs = b.find("odd");
        check(bs && bs->version == 4 && bs->lines == s.lines, "lines that look like block markers, crc or end survive",
              bs ? double(bs->lines.size()) : 0.0);
        check(b.build == "redline test" && b.format == kFormatVersion, "build and format version kept", b.format);

        std::string flipped = text;
        flipped[text.find("plain") + 1] ^= 0x20;
        check(readArchive(flipped, b, &why) == ReadStatus::Damaged, "one changed byte: damaged (checksum)");
        check(readArchive(text.substr(0, text.size() / 2), b, &why) == ReadStatus::Damaged, "cut in half: damaged");
        check(readArchive("", b, &why) == ReadStatus::NotASave, "empty: not a save");
        check(readArchive("hello\nworld\n", b, &why) == ReadStatus::NotASave, "some other file: not a save");
        std::string crlf;
        for (char c : text) {
            if (c == '\n')
                crlf += '\r';
            crlf += c;
        }
        check(readArchive(crlf, b, &why) == ReadStatus::Damaged, "Windows line endings change the bytes: caught");
        check(crc32("123456789", 9) == 0xCBF43926u, "CRC-32 matches the standard check value");
    }

    // --- The registry ---
    std::printf("Registry\n");
    {
        SaveRegistry reg;
        Counter world, money, player;
        std::vector<std::string> order;
        addCounter(reg, player, "player", 1, 1, order::Player, &order);
        addCounter(reg, world, "world", 2, 1, order::World, &order);
        addCounter(reg, money, "money", 1, 1, order::Economy, &order);
        world.value = 7, money.value = 300, player.value = 1;
        Archive a = reg.capture({{"place", "Here"}}, "test");
        check(a.sections.front().key == "meta", "meta goes first");
        check(a.find("world") && a.find("world")->version == 2, "each block carries its section's version");

        // Shuffle the file's blocks: loading still follows the registry's order.
        std::swap(a.sections[1], a.sections[3]);
        world.value = money.value = player.value = 99;
        const LoadReport r = reg.apply(Archive(a));
        check(world.value == 7 && money.value == 300 && player.value == 1, "every value back");
        check(order.size() == 3 && order[0] == "world" && order[1] == "money" && order[2] == "player",
              "loaded world, then money, then the player");
        check(world.resets == 1 && player.resets == 1, "every section reset before reading");
        check(r.missing.empty() && r.linesRead == 3, "nothing missing", r.linesRead);

        // A save without a section: that system is left as a new game.
        Archive noMoney = a;
        for (size_t i = 0; i < noMoney.sections.size(); ++i)
            if (noMoney.sections[i].key == "money") {
                noMoney.sections.erase(noMoney.sections.begin() + long(i));
                break;
            }
        money.value = 55;
        const LoadReport r2 = reg.apply(noMoney);
        check(money.value == 0 && r2.missing.size() == 1, "a missing block leaves its system at a new game's state", money.value);

        // Old blocks: older than minVersion is skipped; the version is passed on.
        Archive old = a;
        old.find("world")->version = 1;
        reg.apply(old);
        check(world.readVersion == 1 && world.value == 7, "an older block reads with its version (1)", world.readVersion);
        SaveRegistry strict;
        addCounter(strict, world, "world", 3, 2, order::World);
        const LoadReport r3 = strict.apply(old);
        check(r3.tooOld.size() == 1 && world.value == 0, "older than the oldest it reads: left as new", world.value);

        // From a newer build: a newer block and a block nobody here knows are kept.
        Archive newer = a;
        newer.find("money")->version = 5;
        newer.find("money")->lines = {"money 123456", "money_extra 9"};
        Section& alien = newer.put("gigs", 2);
        alien.lines = {"rating 4.8"};
        const LoadReport r4 = reg.apply(newer);
        check(r4.tooNew.size() == 1 && r4.unknown.size() == 1, "a newer block and an unknown block reported", double(r4.unknown.size()));
        const Archive again = reg.capture({}, "test");
        const Section* keptMoney = again.find("money");
        const Section* keptGigs = again.find("gigs");
        check(keptMoney && keptMoney->version == 5 && keptMoney->lines.size() == 2, "the newer build's block is written back untouched");
        check(keptGigs && keptGigs->lines.size() == 1 && keptGigs->lines[0] == "rating 4.8", "the unknown block too: progress never lost");

        // An old flat file (v2): every line offered to every section.
        Archive flat;
        readArchive("redline-save 2\nmeta place Old\nworld 4\nmoney 10\nplayer 2\nwhatever 1\nend\n", flat);
        const LoadReport r5 = reg.apply(flat);
        check(r5.legacy && world.value == 4 && money.value == 10 && player.value == 2 && world.readVersion == 0,
              "an old flat save loads, version 0", r5.linesRead);
        check(r5.linesIgnored == 1, "the line nobody knows is counted, not fatal", r5.linesIgnored);
    }

    // --- Slots on disk ---
    std::printf("Slots on disk\n");
    {
        auto fileFor = [](int n) {
            Archive a;
            a.put("meta", 1).lines = {"place Place " + std::to_string(n), "stamp " + std::to_string(1000 + n), "cash " + std::to_string(n)};
            a.put("n", 1).lines = {"n " + std::to_string(n)};
            return writeArchive(a);
        };
        check(!newestSlot().has_value(), "an empty folder has no saves");
        for (int n = 1; n <= 4; ++n)
            check(commitSlot(autosaveSlot(0), fileFor(n)), "autosave written", n);
        check(readSlotInfo(autosaveSlot(0)).place == "Place 4", "newest autosave in slot0.sav");
        check(readSlotInfo(autosaveSlot(1)).place == "Place 3", "the one before in auto-1.sav");
        check(readSlotInfo(autosaveSlot(2)).place == "Place 2", "and before that in auto-2.sav");
        check(fs::path(slotFile(autosaveSlot(0))).filename() == "slot0.sav", "the autosave keeps PR 52's file name");
        check(!fs::exists(slotFile(autosaveSlot(0)) + ".tmp"), "no temp file left behind");

        check(commitSlot(manualSlot(3), fileFor(10)) && commitSlot(manualSlot(3), fileFor(11)), "slot 3 written twice");
        check(readText(backupFile(manualSlot(3))) == fileFor(10), "overwriting keeps the old one as slot3.bak");
        check(readSlotInfo(manualSlot(3)).cash == 11 && readSlotInfo(manualSlot(12)).exists == false, "slot info reads its meta block");
        check(newestSlot() && *newestSlot() == manualSlot(3), "the newest save (by stamp) is slot 3");

        // Damage slot 3: it loads from its backup.
        std::string bad = readText(slotFile(manualSlot(3)));
        bad[bad.size() / 2] ^= 0x01;
        writeText(slotFile(manualSlot(3)), bad);
        LoadedSave ls;
        check(loadSlotFile(manualSlot(3), ls) && ls.fromBackup && ls.archive.find("n")->lines[0] == "n 10",
              "a damaged slot loads its .bak instead");
        // Damage the newest autosave: the next older one loads.
        writeText(slotFile(autosaveSlot(0)), readText(slotFile(autosaveSlot(0))).substr(0, 40));
        check(loadSlotFile(autosaveSlot(0), ls) && ls.fromBackup && ls.archive.find("n")->lines[0] == "n 3",
              "a cut-short autosave falls back to the one before");
        check(!loadSlotFile(manualSlot(7), ls), "an empty slot doesn't load");
        check(slotTitle(autosaveSlot(1)) == "AUTOSAVE 2" && slotTitle(quickSlot()) == "QUICKSAVE" && slotTitle(manualSlot(12)) == "SLOT 12",
              "slot names");
        check(allSlots().size() == size_t(kAutosaves + 1 + kManualSlots), "16 rows in the list", double(allSlots().size()));

        // The background writer: queued writes land in order; flush waits.
        {
            SaveWriter w;
            const auto t0 = std::chrono::steady_clock::now();
            for (int n = 20; n < 25; ++n)
                w.write(quickSlot(), fileFor(n));
            const double queuedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            check(queuedMs < 50.0, "queuing five saves doesn't wait for the disk (ms)", queuedMs);
            w.flush();
            check(!w.busy() && readSlotInfo(quickSlot()).place == "Place 24", "after flush the last one is on disk");
            check(readText(backupFile(quickSlot())) == fileFor(23), "the quicksave before it is quick.bak");
            const auto done = w.takeDone();
            check(done.size() == 5 && done.back().ok, "five writes reported done", double(done.size()));
            w.write(manualSlot(9), fileFor(30));
        } // the destructor waits for the write still queued
        check(readSlotInfo(manualSlot(9)).place == "Place 30", "quitting waits for a save still being written");
    }

    // --- The whole game ---
    std::printf("The whole game\n");
    {
        fs::remove_all(dir);
        WorldSettings settings;
        auto world = std::make_shared<const World>(settings);
        Simulation sim(world);
        sim.city().scheduledRuns = false;
        auto places = std::make_unique<PlaceSystem>(*world);
        story::StoryState story;
        SessionState session;
        SaveRegistry reg;
        GameRefs refs;
        refs.sim = &sim;
        refs.places = [&places] { return places.get(); };
        refs.story = &story;
        refs.session = &session;
        registerGameSections(reg, refs);
        for (const char* key : {"clock", "grid", "destruction", "fuel", "reactor", "construction", "heroes", "spans", "weather",
                                "places", "record", "story", "residents", "cases", "body", "player"})
            check(reg.has(key), key);

        for (int i = 0; i < 30; ++i)
            sim.update({}, Simulation::kStep);
        places->addCash(4321);
        const int cash = places->cash();
        story.set("done.out", 1);
        sim.services().record().ticket(250, sim.time());
        sim.combat().give(combat::WeaponId::Pistol, 30);
        session.timeOfDay = 2;
        session.playSeconds = 777.0f;
        const glm::vec3 where = sim.player().feet();
        const std::string text = writeArchive(reg.capture(makeMeta("Test Spot", "Free roam", session, cash), buildName()));
        check(commitSlot(manualSlot(1), text), "the game saved to slot 1", double(text.size()));
        std::printf("    %zu bytes; build line: %s\n", text.size(), buildName().c_str());

        // Change everything, then load.
        places->spend(1000);
        story.set("done.out", 0);
        story.set("junk", 1);
        sim.services().record().clear();
        sim.combat().take(combat::WeaponId::Pistol);
        session = SessionState{};
        sim.dropPlayerAt(where.x + 150.0f, where.z + 150.0f, 0.0f);
        // (A new PlaceSystem, the way main.cpp remakes it: the section asks for the current one.)
        places = std::make_unique<PlaceSystem>(*world);
        LoadedSave ls;
        check(loadSlotFile(manualSlot(1), ls), "slot 1 read");
        const LoadReport r = reg.apply(ls.archive);
        check(r.missing.empty() && r.tooNew.empty() && r.unknown.empty(), "every block understood", r.linesRead);
        check(places->cash() == cash, "money back", places->cash());
        check(story.get("done.out") == 1 && !story.has("junk"), "story flags back exactly");
        check(sim.services().record().owed() == 250, "the unpaid ticket is back (was lost from slots before)",
              sim.services().record().owed());
        check(sim.combat().owned(combat::WeaponId::Pistol), "the pistol back");
        check(session.timeOfDay == 2 && session.playSeconds > 776.0f, "time of day and play time back", session.playSeconds);
        const float off = glm::length(glm::vec2(sim.player().feet().x - where.x, sim.player().feet().z - where.z));
        check(off < 3.0f, "Teo back where he saved (m off)", off);

        // A PR 52 save (v2 flat file) still loads through the new code.
        const std::string v2 = "redline-save 2\nmeta place Old Place\nmeta stamp 5\nmeta playtime 120\nplayer " +
                               std::to_string(where.x) + " " + std::to_string(where.y) + " " + std::to_string(where.z) +
                               " 0 80\nclock 1 500\ncash 999\nstory flag done.calle26 1\nend\n";
        writeText(slotFile(manualSlot(2)), v2);
        check(readSlotInfo(manualSlot(2)).place == "Old Place" && readSlotInfo(manualSlot(2)).cash == 999, "an old slot lists with its details");
        check(loadSlotFile(manualSlot(2), ls), "an old slot reads");
        reg.apply(ls.archive);
        check(places->cash() == 999 && story.get("done.calle26") == 1 && !story.has("done.out"), "an old slot loads its money and story");
        check(session.timeOfDay == 1 && session.playSeconds > 119.0f, "and its clock and play time", session.playSeconds);
        check(sim.services().record().owed() == 0, "systems it never had start fresh (no ticket)", sim.services().record().owed());

        // The story's own API (PR 52) goes through the same code.
        story::SaveExtras ex;
        ex.place = "Facade";
        check(story::writeSave(story::slotPath(5), sim, *places, story, ex), "story::writeSave");
        check(story::readSummary(5).place == "Facade", "story::readSummary");
    }

    fs::remove_all(dir);
    if (g_failures)
        std::printf("\n%d check(s) FAILED\n", g_failures);
    else
        std::printf("\nAll save checks passed\n");
    return g_failures ? 1 : 0;
}
