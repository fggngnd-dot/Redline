#pragma once
// Where saves live and how they get to disk.
//
// Folder: %APPDATA%\Redline\saves on Windows, ~/.config/redline/saves
// elsewhere (XDG_CONFIG_HOME respected); REDLINE_SAVE_DIR overrides both.
//
// Slots (file names kept from PR 52 so every old save still shows up):
//   Autosave     slot0.sav (newest), auto-1.sav, auto-2.sav: each autosave
//                moves the older ones down, so the last three are kept
//   Quicksave    quick.sav (+ quick.bak, the one before)
//   Slot 1..12   slot1.sav .. slot12.sav (+ slotN.bak, what you overwrote)
//
// A write never touches the file you have until the new one is complete:
// it goes to name.tmp, is flushed to the disk, then swapped in with one
// atomic rename (MoveFileExW with write-through on Windows, retried while a
// virus scanner holds the file). Writes run on one background thread, one at
// a time, in the order asked; quitting waits for the last one.
//
// A damaged file (bad checksum, cut short) falls back to its backup: the
// .bak, or for the autosave the next older autosave.

#include "save/SaveArchive.h"

#include <redline/Image.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace sandbox::save {

enum class SlotKind { Auto, Quick, Manual };
constexpr int kAutosaves = 3;     // slot0, auto-1, auto-2
constexpr int kManualSlots = 12;  // slot1 .. slot12

struct SlotId {
    SlotKind kind = SlotKind::Manual;
    int index = 1; // Auto: 0 newest .. 2; Quick: 0; Manual: 1..12
    bool operator==(const SlotId& o) const { return kind == o.kind && index == o.index; }
    bool operator!=(const SlotId& o) const { return !(*this == o); }
};
inline SlotId autosaveSlot(int age = 0) { return {SlotKind::Auto, age}; }
inline SlotId quickSlot() { return {SlotKind::Quick, 0}; }
inline SlotId manualSlot(int n) { return {SlotKind::Manual, n}; }

std::string saveDirectory();
std::string slotFile(SlotId slot);   // full path
std::string backupFile(SlotId slot); // its .bak (manual and quick), "" for autosaves
std::string thumbFile(SlotId slot);  // its picture (a JPEG of the moment it was saved): slot1.jpg
constexpr uint32_t kThumbW = 512, kThumbH = 288;
// The world as it looked (renderer capture, any size) made into a slot picture.
redline::image::Rgba makeThumb(const redline::image::Rgba& frame);
std::string slotTitle(SlotId slot);  // "AUTOSAVE", "AUTOSAVE 2", "QUICKSAVE", "SLOT 1"
// Every slot as the load screen lists them: autosaves, quicksave, slots 1..12.
std::vector<SlotId> allSlots();

// What the slot list shows (read without loading the rest of the file).
struct SlotInfo {
    SlotId id;
    bool exists = false;
    bool newer = false;     // written by a newer Redline: may not load everything
    int format = 0;         // file version (1, 2: old flat files)
    std::string place, when, progress, build;
    float playSeconds = 0.0f;
    int cash = 0;
    int saveCount = 0;
    long long stamp = 0;    // seconds since 1970, to find the newest
    bool damaged = false;   // the slot's own file doesn't read (cut short, changed bytes)
    bool fromBackup = false; // damaged, and the details are its backup's (that's what loads)
};
SlotInfo readSlotInfo(SlotId slot);
std::optional<SlotId> newestSlot();
std::string playTimeText(float seconds); // "1 h 12 min"

bool readFileText(const std::string& path, std::string& out);
// name.tmp, flush, atomic swap. False (with why) if it couldn't; the old file is untouched then.
bool writeFileSafely(const std::string& path, const std::string& text, std::string* why = nullptr);
// The work of one save: autosave rotation or the .bak copy, then the safe write.
// With a picture (may be empty: then the slot keeps none, not an old one).
bool commitSlot(SlotId slot, const std::string& text, std::string* why = nullptr,
                const redline::image::Rgba* thumb = nullptr);
// Deletes a slot's file, its backup and its picture (the menu's Delete). True if anything was there.
bool deleteSlot(SlotId slot);

struct LoadedSave {
    Archive archive;
    std::string file;        // the file it came from
    bool fromBackup = false; // the slot's own file was damaged
    std::string why;         // what was wrong with the slot's own file
};
// Reads a slot, falling back to its backups if it's damaged. False if
// neither it nor any backup is a readable save.
bool loadSlotFile(SlotId slot, LoadedSave& out);

// One background thread writing saves in order.
class SaveWriter {
public:
    SaveWriter();
    ~SaveWriter(); // waits for anything still being written
    SaveWriter(const SaveWriter&) = delete;
    SaveWriter& operator=(const SaveWriter&) = delete;

    void write(SlotId slot, std::string text, redline::image::Rgba thumb = {}); // queued; see takeDone()
    bool writeNow(SlotId slot, std::string text, std::string* why = nullptr, redline::image::Rgba thumb = {}); // after the queue, waits
    // A picture for a save queued earlier (taken a frame after it): written
    // after it, so an autosave's picture lands on the newest autosave.
    void writePicture(SlotId slot, redline::image::Rgba thumb);
    void flush();                                // waits for every queued write
    bool busy() const;

    struct Done {
        SlotId slot;
        bool ok = false;
        std::string why;
    };
    std::vector<Done> takeDone(); // finished background writes since the last call

private:
    struct Job {
        SlotId slot;
        std::string text;
        redline::image::Rgba thumb;
        bool pictureOnly = false;
    };
    void run();
    mutable std::mutex m_mutex;
    std::condition_variable m_wake, m_idle;
    std::deque<Job> m_jobs;
    std::vector<Done> m_done;
    bool m_working = false;
    bool m_stop = false;
    std::thread m_thread;
};

} // namespace sandbox::save
