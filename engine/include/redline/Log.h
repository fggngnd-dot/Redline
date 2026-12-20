#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace redline::log {

enum class Level { Info, Warning, Error };

// Prints a line (info to stdout, the rest to stderr, all prefixed
// "[redline]"), keeps it in a small in-memory ring for crash reports, and
// appends it to the log file if one is open. Thread-safe.
void write(Level level, std::string_view msg);

inline void info(std::string_view msg) { write(Level::Info, msg); }
inline void warn(std::string_view msg) { write(Level::Warning, msg); }
inline void error(std::string_view msg) { write(Level::Error, msg); }

// Also write every line to this file from now on (the previous one is kept
// as <name>-previous<ext>). Flushed line by line, so it survives a crash.
bool openFile(const std::string& path);
const std::string& filePath();

// The last `maxLines` lines logged (oldest first), for crash reports. Safe to
// call from a crash handler: it gives up rather than wait for a lock.
std::string recent(std::size_t maxLines = 200);

} // namespace redline::log
