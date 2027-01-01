#pragma once
// The save file format (v3): plain text, one block per system.
//
//   redline-save 3
//   game <build>                    which build wrote it (for bug reports)
//   [meta 1]                        what the load screen shows, always first
//   place Kowal Park
//   ...
//   [/meta]
//   [places 1]                      every system's own lines inside its own block
//   cash 12450
//   [/places]
//   ...
//   crc 9f3a1c22 18234              CRC-32 and byte count of everything above
//   end
//
// Why blocks: a system that misreads its own lines can't spill into the next
// one's (the old flat format offered every line to every system), each block
// carries its own version so one system can change its lines without the
// others noticing, and a block the game doesn't know (a newer build, another
// branch) is kept as it is and written back out on the next save.
//
// Lines inside a block that start with '[' or '\' are written with a '\' in
// front, so nothing a system writes can close its block early.
//
// Old saves (v1 redline_save.txt, v2 slotN.sav) have no blocks: they read as
// `legacy` lines, and the registry offers each line to every system the way
// the old loader did.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::save {

constexpr const char* kMagic = "redline-save";
constexpr int kFormatVersion = 3;

struct Section {
    std::string key;
    int version = 1;
    std::vector<std::string> lines;
};

struct Archive {
    int format = kFormatVersion;  // the file's own version (1 and 2 are legacy)
    std::string build;            // "game ..." line
    std::vector<Section> sections;
    std::vector<std::string> legacy; // v1/v2: every line after the header

    Section* find(const std::string& key);
    const Section* find(const std::string& key) const;
    // Adds (or replaces) a block.
    Section& put(const std::string& key, int version);
    bool isLegacy() const { return format < 3; }
};

// CRC-32 (IEEE 802.3, the zip/PNG one).
uint32_t crc32(const void* data, size_t size, uint32_t crc = 0);

// The whole file, crc line and all.
std::string writeArchive(const Archive& archive);

enum class ReadStatus {
    Ok,
    NotASave, // empty, or doesn't start with the magic
    Damaged,  // the crc doesn't match, the file is cut short, or a block never closes
};
const char* statusName(ReadStatus s);

// Reads a whole file's text. A v3 file without a matching crc line is Damaged
// (`out` still holds what could be read, for a last-resort look). `why` says
// what was wrong.
ReadStatus readArchive(const std::string& text, Archive& out, std::string* why = nullptr);

// The meta block alone, reading no further than it (for the slot list).
// False if it isn't a save. Legacy files give their top-level "meta" and
// "cash" lines as "key value" pairs the same way.
bool readMetaOnly(const std::string& path, std::vector<std::pair<std::string, std::string>>& meta, int& format);

} // namespace sandbox::save
