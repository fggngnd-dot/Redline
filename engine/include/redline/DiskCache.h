#pragma once
// A small on-disk cache for work that is slow to redo at every launch:
// compiled shaders, the driver's pipeline library, OpenGL program binaries
// (and later baked textures). Files live in <game folder>/cache/<kind>/,
// named by a 128-bit hash of everything that went into them, so a change to
// a shader's source, the compiler, the driver or the GPU simply misses and
// makes a new entry. A cache file that is damaged or stale is never trusted:
// each one carries a header with the key it was made for.
//
// REDLINE_CACHE_DIR moves the folder; REDLINE_NO_CACHE=1 turns caching off
// (every lookup misses, nothing is written), which is how the CI checks the
// cold path.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace redline::cache {

// A 128-bit content hash (two independent 64-bit FNV-1a style lanes with a
// final mix): not cryptographic, only to tell inputs apart.
struct Key {
    uint64_t a = 0, b = 0;
    bool operator==(const Key& o) const { return a == o.a && b == o.b; }
    bool operator!=(const Key& o) const { return !(*this == o); }
    std::string hex() const; // 32 hex digits
};

class Hasher {
public:
    Hasher& add(const void* data, size_t bytes);
    Hasher& add(std::string_view text) { add(text.data(), text.size()); return separator(); }
    Hasher& add(const char* text) { return add(std::string_view(text ? text : "")); }
    Hasher& add(const std::string& text) { return add(std::string_view(text)); }
    Hasher& addU64(uint64_t v) { return add(&v, sizeof v); }
    Key key() const;

private:
    Hasher& separator();
    uint64_t m_a = 0xcbf29ce484222325ull;
    uint64_t m_b = 0x84222325cbf29ce4ull;
    uint64_t m_length = 0;
};

inline Key hashOf(std::string_view text) { return Hasher().add(text).key(); }

// False when REDLINE_NO_CACHE=1 (or the folder can't be made).
bool enabled();
// <game folder>/cache/<kind> (made on first use), or REDLINE_CACHE_DIR/<kind>.
std::string folder(const std::string& kind);
// Reads an entry written by store(): true and `out` filled only if the file
// exists, is whole and was stored under exactly this key.
bool load(const std::string& kind, const Key& key, std::vector<uint8_t>& out);
// Writes an entry (to a temporary name first, then renamed, so a crash or a
// second copy of the game never leaves half a file). False on any failure.
bool store(const std::string& kind, const Key& key, const void* data, size_t bytes);
// Plain whole-file helpers for caches that keep one big file (the pipeline library).
bool readFile(const std::string& path, std::vector<uint8_t>& out);
bool writeFileAtomic(const std::string& path, const void* data, size_t bytes);
bool removeFile(const std::string& path);

// Hits and misses so far, per kind, for the start-up log and the bench report.
struct Counters {
    uint32_t hits = 0, misses = 0, stored = 0;
};
Counters counters(const std::string& kind);
void count(const std::string& kind, bool hit);
std::string summary(); // "shaders 26/26 hits, gl-programs 0/19 hits (19 stored)"

} // namespace redline::cache
