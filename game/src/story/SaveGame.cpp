#include "story/SaveGame.h"

#include "Simulation.h"
#include "places/PlaceSystem.h"
#include "save/GameSave.h"
#include "save/SaveStore.h"
#include "story/StoryState.h"

#include <redline/Log.h>

#include <algorithm>
#include <sstream>

namespace sandbox::story {

namespace {

save::SlotId toSlot(int slot)
{
    slot = std::clamp(slot, 0, kSaveSlots - 1);
    return slot == kAutosaveSlot ? save::autosaveSlot(0) : save::manualSlot(slot);
}

save::SessionState sessionFrom(const SaveExtras& e)
{
    save::SessionState s;
    s.timeOfDay = e.timeOfDay;
    s.playSeconds = e.playSeconds;
    return s;
}

} // namespace

std::string saveDirectory() { return save::saveDirectory(); }
std::string slotPath(int slot) { return save::slotFile(toSlot(slot)); }

SlotSummary readSummary(int slot)
{
    const save::SlotInfo i = save::readSlotInfo(toSlot(slot));
    SlotSummary s;
    s.exists = i.exists;
    s.place = i.place;
    s.when = i.when;
    s.progress = i.progress;
    s.playSeconds = i.playSeconds;
    s.cash = i.cash;
    s.stamp = i.stamp;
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

bool readFlags(const std::string& path, StoryState& story)
{
    std::string text;
    if (!save::readFileText(path, text))
        return false;
    save::Archive a;
    if (save::readArchive(text, a) != save::ReadStatus::Ok)
        return false;
    if (a.isLegacy()) {
        for (const std::string& line : a.legacy)
            story.loadLine(line);
    } else if (const save::Section* sec = a.find("story")) {
        for (const std::string& line : sec->lines)
            story.loadLine(line);
    }
    return true;
}

std::string playTimeText(float seconds) { return save::playTimeText(seconds); }

bool writeSave(std::ostream& out, const Simulation& sim, const PlaceSystem& places, const StoryState& story,
               const SaveExtras& extras)
{
    // The registry reads through non-const references; writing never changes anything.
    Simulation& s = const_cast<Simulation&>(sim);
    PlaceSystem* p = const_cast<PlaceSystem*>(&places);
    save::SessionState session = sessionFrom(extras);
    save::SaveRegistry reg;
    save::GameRefs refs;
    refs.sim = &s;
    refs.places = [p] { return p; };
    refs.story = const_cast<StoryState*>(&story);
    refs.session = &session;
    save::registerGameSections(reg, refs);
    const save::Archive a = reg.capture(save::makeMeta(extras.place, extras.progress, session, places.cash()), save::buildName());
    out << save::writeArchive(a);
    return bool(out);
}

bool writeSave(const std::string& path, const Simulation& sim, const PlaceSystem& places, const StoryState& story,
               const SaveExtras& extras)
{
    std::ostringstream out;
    if (!writeSave(out, sim, places, story, extras))
        return false;
    return save::writeFileSafely(path, out.str());
}

bool readSave(std::istream& in, Simulation& sim, PlaceSystem& places, StoryState& story, SaveExtras& extras)
{
    std::ostringstream text;
    text << in.rdbuf();
    save::Archive a;
    std::string why;
    const save::ReadStatus st = save::readArchive(text.str(), a, &why);
    if (st != save::ReadStatus::Ok) {
        redline::log::warn("Save: not loaded (" + why + ")");
        return false;
    }
    save::SessionState session = sessionFrom(extras);
    save::SaveRegistry reg;
    save::GameRefs refs;
    refs.sim = &sim;
    refs.places = [&places] { return &places; };
    refs.story = &story;
    refs.session = &session;
    save::registerGameSections(reg, refs);
    reg.apply(a);
    extras.timeOfDay = session.timeOfDay;
    extras.playSeconds = session.playSeconds;
    if (const save::Section* meta = a.find("meta"))
        for (const std::string& l : meta->lines) {
            if (l.rfind("place ", 0) == 0) extras.place = l.substr(6);
            else if (l.rfind("progress ", 0) == 0) extras.progress = l.substr(9);
        }
    return true;
}

bool readSave(const std::string& path, Simulation& sim, PlaceSystem& places, StoryState& story, SaveExtras& extras)
{
    std::string text;
    if (!save::readFileText(path, text))
        return false;
    std::istringstream in(text);
    const bool ok = readSave(in, sim, places, story, extras);
    if (ok)
        redline::log::info("Loaded the game from " + path);
    return ok;
}

} // namespace sandbox::story
