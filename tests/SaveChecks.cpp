// Saving and loading (save/): the file format and its checksum, the registry
// (reset, order, versions, blocks kept from newer builds), the slots on disk
// (autosave rotation, backups, damaged files falling back), the background
// writer, old PR 52 saves still loading, and the whole game round-tripping
// through a slot with its world changes.

#include "Cars.h"
#include "Simulation.h"
#include "World.h"
#include "places/PlaceSystem.h"
#include "hunting/Hunting.h"
#include "save/Completion.h"
#include "save/GameSave.h"
#include "save/Stats.h"
#include "save/StatsTracker.h"
#include "save/SaveArchive.h"
#include "save/SaveRegistry.h"
#include "save/SaveStore.h"
#include "services/Services.h"
#include "city/CityServices.h"
#include "weather/Seasons.h"
#include "story/SaveGame.h"
#include "story/StoryState.h"

#include <algorithm>
#include <chrono>
#include <cmath>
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
    // ---- Stats: numbers, favourites, the text they save as ----
    std::printf("\n-- stats --\n");
    {
        Stats st;
        st.add("general.saves");
        st.add("general.saves", 2);
        st.max("travel.top_speed", 140.0);
        st.max("travel.top_speed", 90.0);
        st.favourite("fav.vehicle", "Pegasus Ripper GT", 30.0);
        st.favourite("fav.vehicle", "Old Faithful Wagon", 10.0);
        st.favourite("fav.vehicle", "Old Faithful Wagon", 25.0);
        check(st.get("general.saves") == 3.0, "add counts up", st.get("general.saves"));
        check(st.get("travel.top_speed") == 140.0, "max keeps the highest", st.get("travel.top_speed"));
        check(st.favouriteOf("fav.vehicle") == "Old Faithful Wagon", "the most-used choice is the favourite");
        check(st.get("no.such.stat") == 0.0, "an unknown stat reads 0");
        const std::vector<Stats::Entry> es = st.entries();
        check(es.size() >= statTable().size(), "the screen lists every stat in the table", double(es.size()));
        bool groupsKnown = true;
        for (const Stats::Entry& e : es)
            groupsKnown = groupsKnown && std::find(statGroups().begin(), statGroups().end(), e.group) != statGroups().end();
        check(groupsKnown, "every stat belongs to a listed group");
        check(!Stats::format(StatKind::Money, 1234567).empty() && Stats::format(StatKind::Count, 3) == "3",
              "numbers are formatted for the screen");
        std::ostringstream out;
        st.save(out);
        Stats back;
        std::istringstream in(out.str());
        int lines = 0, taken = 0;
        for (std::string line; std::getline(in, line);) {
            ++lines;
            taken += back.loadLine(line) ? 1 : 0;
        }
        check(lines > 0 && lines == taken, "every saved stat line reads back", lines);
        check(back.get("general.saves") == 3.0 && back.get("travel.top_speed") == 140.0 &&
                  back.favouriteOf("fav.vehicle") == "Old Faithful Wagon",
              "stats and favourites (names with spaces) survive a save");
        back.clear();
        check(back.get("general.saves") == 0.0 && back.favouriteOf("fav.vehicle").empty(), "clear empties everything");
    }

    // ---- The tracker: counts by watching ----
    std::printf("\n-- stats tracker --\n");
    {
        Stats st;
        StatsTracker tr;
        StatsFrame f;
        f.dt = 0.1f;
        f.cash = 1000;
        f.gameHours = 23.0;
        tr.update(f, st); // primes
        for (int i = 0; i < 100; ++i) {
            f.position.x += 0.15f;   // 1.5 m/s: walking
            tr.update(f, st);
        }
        check(std::abs(st.get("travel.walked") - 15.0) < 0.2, "walking 15 m counts 15 m walked", st.get("travel.walked"));
        f.position.x += 500.0f; // a teleport
        tr.update(f, st);
        check(std::abs(st.get("travel.walked") - 15.0) < 0.2 && st.get("travel.ran") == 0.0, "a teleport isn't travel");
        f.inCar = true;
        f.vehicle = "Pegasus Ripper GT";
        tr.update(f, st); // getting in: not travel
        for (int i = 0; i < 40; ++i) {
            f.position.z += 2.5f; // 25 m/s = 90 km/h
            tr.update(f, st);
        }
        check(std::abs(st.get("travel.driven") - 100.0) < 0.5, "100 m driven", st.get("travel.driven"));
        check(std::abs(st.get("travel.top_speed") - 90.0) < 1.0, "top speed in km/h", st.get("travel.top_speed"));
        check(st.get("vehicles.entered") == 1.0, "a car driven past 50 m counts once", st.get("vehicles.entered"));
        check(st.favouriteOf("fav.vehicle") == "Pegasus Ripper GT", "the car becomes the favourite");
        f.inCar = false;
        f.vehicle.clear();
        f.stars = 2;
        tr.update(f, st);
        f.stars = 4;
        tr.update(f, st);
        f.stars = 0;
        tr.update(f, st);
        check(st.get("crime.times_wanted") == 1.0 && st.get("crime.highest_stars") == 4.0 &&
                  st.get("crime.stars_evaded") == 4.0,
              "a chase: wanted once, four stars at most, four evaded", st.get("crime.stars_evaded"));
        f.stars = 1;
        tr.update(f, st);
        f.cuffed = true;
        tr.update(f, st);
        f.stars = 0;
        tr.update(f, st);
        check(st.get("general.cuffed") == 1.0 && st.get("crime.stars_evaded") == 4.0, "cuffed: counted, nothing evaded");
        f.cuffed = false;
        f.cash = 1500;
        tr.update(f, st);
        f.cash = 1200;
        tr.update(f, st);
        check(st.get("money.earned") == 500.0 && st.get("money.spent") == 300.0, "money in and out",
              st.get("money.earned"));
        f.gameHours = 25.0;
        tr.update(f, st);
        check(st.get("general.days") == 1.0, "midnight passing counts a day", st.get("general.days"));
        tr.reset();
        f.cash = 900000;
        f.position = glm::vec3(4000.0f);
        tr.update(f, st);
        check(st.get("money.earned") == 500.0, "after a load (reset), the jump in money isn't earned");
        check(st.get("general.play_time") > 0.0, "play time counts");
    }

    // ---- Hunting progress and the 100% checklist ----
    std::printf("\n-- hunting + completion --\n");
    {
        hunting::Hunting h;
        check(h.loadLine("hunt kills 0 3") && h.loadLine("hunt legendary 0 1 1") && h.loadLine("hunt legendary 1 0 1"),
              "hunting lines read");
        check(!h.loadLine("stat general.saves 1"), "other sections' lines aren't taken");
        std::ostringstream out;
        h.save(out);
        hunting::Hunting back;
        std::istringstream in(out.str());
        for (std::string line; std::getline(in, line);)
            back.loadLine(line);
        check(back.legendaryTaken(0) && !back.legendaryTaken(1) && back.legendaryKnown(1) &&
                  back.kills(wildlife::SpeciesId(0)) == 3,
              "kills and legendary animals survive a save");
        back.clearProgress();
        check(!back.legendaryTaken(0) && back.kills(wildlife::SpeciesId(0)) == 0, "a new game's hunter starts fresh");

        story::StoryState story;
        CompletionSources src;
        src.story = &story;
        src.hunting = &h;
        const Completion c0 = buildCompletion(src);
        const CompletionCategory* leg = c0.find("legendary");
        check(leg && leg->total == wildlife::kLegendaryCount && leg->done == 1, "legendary animals: one of them taken",
              leg ? leg->done : -1);
        const CompletionCategory* coll = c0.find("collection");
        check(coll && coll->total > 0 && coll->done == 0, "the Collection: none found yet", coll ? coll->total : -1);
        bool hidden = coll != nullptr;
        if (coll)
            for (const CompletionItem& it : coll->items)
                hidden = hidden && it.name == "???" && !it.hasPlace;
        check(hidden, "unfound cars stay secret (no name, no place)");
        const float p0 = c0.percent();
        check(p0 > 0.0f && p0 < 100.0f, "the percentage is partial", p0);
        if (coll && !coll->items.empty())
            story.set(coll->items.front().id, 1);
        const Completion c1 = buildCompletion(src);
        check(c1.percent() > p0 && c1.find("collection")->done == 1 && c1.find("collection")->items.front().name != "???",
              "finding a car raises the percentage and names it", c1.percent());
        for (int i = 0; i < wildlife::kLegendaryCount; ++i)
            h.loadLine("hunt legendary " + std::to_string(i) + " 1 1");
        if (coll)
            for (const CompletionItem& it : coll->items)
                story.set(it.id, 1);
        check(std::abs(buildCompletion(src).percent() - 100.0f) < 0.01f, "everything done (of what exists) = 100%",
              buildCompletion(src).percent());
        refreshCompletion(src);
        check(std::abs(completion().percent() - 100.0f) < 0.01f, "refreshCompletion updates what the screens read");
    }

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
        {
            const SlotInfo di = readSlotInfo(manualSlot(3));
            check(di.exists && di.damaged && di.fromBackup && di.cash == 10, "the list shows it damaged, with its backup's details",
                  di.cash);
        }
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
        // Delete: the slot and its backup both go (else the backup would come back as the save).
        check(deleteSlot(manualSlot(3)), "slot 3 deleted");
        check(!fs::exists(slotFile(manualSlot(3))) && !fs::exists(backupFile(manualSlot(3))) && !loadSlotFile(manualSlot(3), ls),
              "nothing of slot 3 is left to load");
        check(!deleteSlot(manualSlot(3)), "deleting an empty slot says so");

        // Pictures: written with the save, moved down with the autosaves, gone with a delete.
        {
            redline::image::Rgba frame;
            frame.width = 1280;
            frame.height = 720;
            frame.pixels.assign(size_t(1280) * 720 * 4, 200);
            const redline::image::Rgba pic = makeThumb(frame);
            check(pic.width == kThumbW && pic.height == kThumbH, "a frame becomes a 512 x 288 picture", pic.width);
            check(commitSlot(manualSlot(4), fileFor(40), nullptr, &pic) && fs::exists(thumbFile(manualSlot(4))),
                  "slot 4 saved with its picture");
            check(!redline::image::read(thumbFile(manualSlot(4))).empty(), "the picture reads back");
            check(commitSlot(manualSlot(4), fileFor(41)) && !fs::exists(thumbFile(manualSlot(4))),
                  "saved again without one: the old picture isn't left behind");
            SaveWriter w;
            w.write(autosaveSlot(0), fileFor(50));
            w.writePicture(autosaveSlot(0), pic);
            w.write(autosaveSlot(0), fileFor(51));
            w.writePicture(autosaveSlot(0), pic);
            w.write(autosaveSlot(0), fileFor(52)); // no picture yet
            w.flush();
            check(!fs::exists(thumbFile(autosaveSlot(0))) && fs::exists(thumbFile(autosaveSlot(1))) &&
                      fs::exists(thumbFile(autosaveSlot(2))),
                  "autosave pictures move down with their saves");
            check(thumbFile(manualSlot(4)).find("slot4.jpg") != std::string::npos, "slot4.jpg beside slot4.sav");
            deleteSlot(autosaveSlot(1));
            check(!fs::exists(thumbFile(autosaveSlot(1))), "a delete takes the picture too");
        }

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
        weather::SeasonClock seasons;
        seasons.mode = weather::SeasonMode::Fast;
        refs.seasons = &seasons;
        registerGameSections(reg, refs);
        for (const char* key : {"clock", "grid", "destruction", "fuel", "reactor", "construction", "heroes", "spans", "weather",
                                "places", "record", "story", "residents", "cases", "body", "hunting", "stats", "impound", "seasons", "player", "boats"})
            check(reg.has(key), key);

        for (int i = 0; i < 30; ++i)
            sim.update({}, Simulation::kStep);
        places->addCash(4321);
        const int cash = places->cash();
        story.set("done.out", 1);
        sim.services().record().ticket(250, sim.time());
        sim.combat().give(combat::WeaponId::Pistol, 30);
        sim.city().loadImpoundLine("impound 3 77 0.4 1 2");
        seasons.startDay = 300.0f;
        stats().clear();
        stats().add("combat.kills", 7);
        session.timeOfDay = 2;
        session.playSeconds = 777.0f;
        const glm::vec3 where = sim.player().feet();
        // Teo's car, left at the kerb beside him.
        Car* mine = sim.cars().spawn(2, 5, where + glm::vec3(6.0f, 0.5f, 0.0f), 0.0f);
        check(mine != nullptr, "a car to leave on the street");
        if (mine) {
            mine->damage = 0.25f;
            sim.city().setPlayerCar(mine->id);
        }
        const uint32_t mineId = mine ? mine->id : 0;
        // Teo's boat: one of the marina's, taken out and left at anchor off the pier.
        water::Boat* myBoat = sim.marinaBoats().empty() ? nullptr : sim.marinaBoats().front();
        check(myBoat != nullptr, "a boat at the marina to take");
        glm::vec3 boatAt{0.0f}, boatHome{0.0f};
        int boatModel = -1;
        if (myBoat) {
            boatHome = myBoat->home;
            boatModel = myBoat->model;
            boatAt = boatHome + glm::vec3(0.0f, 0.0f, -45.0f);
            sim.boats().relocate(*myBoat, boatAt, 1.0f);
            sim.boats().dropAnchor(*myBoat);
            myBoat->owned = true;
            myBoat->uid = 7;
        }
        const std::string text = writeArchive(reg.capture(makeMeta("Test Spot", "Free roam", session, cash), buildName()));
        check(commitSlot(manualSlot(1), text), "the game saved to slot 1", double(text.size()));
        std::printf("    %zu bytes; build line: %s\n", text.size(), buildName().c_str());

        // Change everything, then load.
        places->spend(1000);
        story.set("done.out", 0);
        story.set("junk", 1);
        sim.services().record().clear();
        sim.combat().take(combat::WeaponId::Pistol);
        sim.city().clearImpound();
        if (mine)
            sim.cars().remove(mine);
        if (myBoat) {
            // Run back to its slip (as a new game would have it).
            sim.boats().relocate(*myBoat, boatHome, 0.0f);
            sim.boats().moor(*myBoat);
            myBoat->owned = false;
        }
        seasons.startDay = 10.0f;
        stats().clear();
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
        check(sim.city().impounded().size() == 1 && sim.city().impounded()[0].model == 3 &&
                  std::abs(sim.city().impounded()[0].damage - 0.4f) < 0.01f,
              "the impounded car is still waiting at the pound", double(sim.city().impounded().size()));
        {
            const Car* back = nullptr;
            for (const auto& c : sim.cars().cars())
                if (c->id == sim.city().playerCarId())
                    back = c.get();
            check(back && back->id != mineId && back->model == 2 && back->paintPick == 5 &&
                      std::abs(back->damage - 0.25f) < 0.01f && glm::length(back->current.position - (where + glm::vec3(6, 0.5f, 0))) < 2.0f,
                  "his car is back at the kerb, dents and all");
        }
        check(seasons.startDay == 300.0f, "the season clock keeps its start day", seasons.startDay);
        check(stats().get("combat.kills") == 7.0, "stats back", stats().get("combat.kills"));
        check(session.timeOfDay == 2 && session.playSeconds > 776.0f, "time of day and play time back", session.playSeconds);
        const float off = glm::length(glm::vec2(sim.player().feet().x - where.x, sim.player().feet().z - where.z));
        check(off < 3.0f, "Teo back where he saved (m off)", off);
        {
            const water::Boat* back = nullptr;
            int owned = 0;
            for (const auto& b : sim.boats().boats())
                if (b->owned) {
                    ++owned;
                    back = b.get();
                }
            check(owned == 1 && back && back->uid == 7 && back->model == boatModel &&
                      glm::length(glm::vec2(back->current.position.x - boatAt.x, back->current.position.z - boatAt.z)) < 1.0f,
                  "his boat is back where he left it, still his", double(owned));
            check(back && back->anchored && !back->moored, "at anchor, the way he left it");
            check(back == myBoat, "it's the marina's own boat, moved (no second copy in its slip)");
            // (Counted round the marina: boats tied up at the coast piers can be the same model.)
            size_t inWater = 0;
            for (const auto& b : sim.boats().boats())
                inWater += b->model == boatModel && glm::length(glm::vec2(b->current.position.x - boatHome.x, b->current.position.z - boatHome.z)) < 150.0f
                               ? 1
                               : 0;
            check(inWater == 1, "one of that boat in the water", double(inWater));
            check(water::boatModelByKey(water::boatModelKey(boatModel)) == boatModel, "its model key reads back",
                  double(boatModel));
            check(water::boatModelKey(int(water::BoatModel::BigShoulders25)) == "halcyon-gannet-21-dual",
                  "a handed-over boat is kept by its pack's name");
        }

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
        check(sim.city().impounded().empty() && seasons.startDay < 0.0f && stats().get("combat.kills") == 0.0,
              "no impound, a fresh season clock, no stats");

        // The story's own API (PR 52) goes through the same code.
        story::SaveExtras ex;
        ex.place = "Facade";
        check(story::writeSave(story::slotPath(5), sim, *places, story, ex), "story::writeSave");
        check(story::readSummary(5).place == "Facade", "story::readSummary");

        // Golden saves: files written by earlier builds, kept in the repo. Every
        // later build must still load them, so a change to any system's lines
        // that would break old saves fails here first. (REDLINE_WRITE_GOLDEN=1
        // rewrites golden-v3.sav from this run: only when adding a new golden.)
        const std::string goldenDir = std::string(REDLINE_SOURCE_DIR) + "/tests/data/saves/";
        if (const char* w = std::getenv("REDLINE_WRITE_GOLDEN"); w && *w == '1')
            writeText(goldenDir + "golden-v3.sav", text);
        {
            std::printf("\n-- golden saves --\n");
            Archive g;
            std::string why;
            const std::string gtext = readText(goldenDir + "golden-v3.sav");
            check(readArchive(gtext, g, &why) == ReadStatus::Ok, "golden-v3.sav (S1-S3 build) reads", double(gtext.size()));
            const LoadReport gr = reg.apply(g);
            check(gr.tooOld.empty() && gr.tooNew.empty() && gr.unknown.empty(), "every block in it is still understood");
            check(places->cash() == 304321, "its money", places->cash());
            check(story.get("done.out") == 1, "its story");
            check(sim.services().record().owed() == 250, "its unpaid ticket", sim.services().record().owed());
            check(sim.combat().owned(combat::WeaponId::Pistol), "its pistol");
            check(sim.city().impounded().size() == 1, "its impounded car", double(sim.city().impounded().size()));
            check(stats().get("combat.kills") == 7.0 && seasons.startDay == 300.0f, "its stats and season clock");
            check(session.timeOfDay == 2 && session.playSeconds > 776.0f, "its clock");

            Archive v2;
            const std::string v2text = readText(goldenDir + "golden-v2.sav");
            check(readArchive(v2text, v2, &why) == ReadStatus::Ok && v2.isLegacy(), "golden-v2.sav (PR 52 build) reads");
            reg.apply(v2);
            check(places->cash() == 999 && story.get("done.calle26") == 1, "its money and story", places->cash());
        }
    }

    fs::remove_all(dir);
    if (g_failures)
        std::printf("\n%d check(s) FAILED\n", g_failures);
    else
        std::printf("\nAll save checks passed\n");
    return g_failures ? 1 : 0;
}
