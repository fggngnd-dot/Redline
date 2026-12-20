#include "redline/DiskCache.h"
#include "redline/Log.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <random>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace redline::cache {

namespace fs = std::filesystem;

namespace {

constexpr char kMagic[4] = {'R', 'L', 'C', '1'};
constexpr uint32_t kFormat = 1;

struct Header {
    char magic[4];
    uint32_t format;
    uint64_t keyA, keyB;
    uint64_t bytes;
    uint64_t check; // hash of the payload: catches a torn or damaged file
};

uint64_t mix(uint64_t h)
{
    // splitmix64 finaliser
    h ^= h >> 30;
    h *= 0xbf58476d1ce4e5b9ull;
    h ^= h >> 27;
    h *= 0x94d049bb133111ebull;
    h ^= h >> 31;
    return h;
}

uint64_t quickHash(const uint8_t* p, size_t n)
{
    uint64_t h = 0x9e3779b97f4a7c15ull ^ n;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t v;
        std::memcpy(&v, p + i, 8);
        h = mix(h ^ v) + 0x9e3779b97f4a7c15ull;
    }
    uint64_t tail = 0;
    for (size_t j = 0; i + j < n; ++j)
        tail |= uint64_t(p[i + j]) << (8 * j);
    return mix(h ^ tail);
}

fs::path exeFolder()
{
#if defined(_WIN32)
    wchar_t buf[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(nullptr, buf, DWORD(std::size(buf)));
    if (n > 0)
        return fs::path(std::wstring(buf, n)).parent_path();
#else
    std::error_code ec;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec)
        return exe.parent_path();
#endif
    return fs::current_path();
}

std::mutex& countersMutex()
{
    static std::mutex m;
    return m;
}

std::map<std::string, Counters>& allCounters()
{
    static std::map<std::string, Counters> c;
    return c;
}

fs::path entryPath(const std::string& kind, const Key& key)
{
    return fs::path(folder(kind)) / (key.hex() + ".bin");
}

} // namespace

std::string Key::hex() const
{
    char s[33];
    std::snprintf(s, sizeof s, "%016llx%016llx", static_cast<unsigned long long>(a), static_cast<unsigned long long>(b));
    return s;
}

Hasher& Hasher::add(const void* data, size_t bytes)
{
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < bytes; ++i) {
        m_a = (m_a ^ p[i]) * 0x100000001b3ull;
        m_b = (m_b ^ p[i]) * 0x100000001b3ull;
        m_b = (m_b << 7) | (m_b >> 57);
    }
    m_length += bytes;
    return *this;
}

Hasher& Hasher::separator()
{
    // Marks where one field ends, so ("ab","c") and ("a","bc") differ.
    const uint8_t sep[2] = {0xff, 0x00};
    return add(sep, 2);
}

Key Hasher::key() const
{
    return {mix(m_a ^ m_length), mix(m_b + 0x632be59bd9b4e019ull * (m_length + 1))};
}

bool enabled()
{
    static const bool on = [] {
        const char* off = std::getenv("REDLINE_NO_CACHE");
        return !(off && off[0] == '1');
    }();
    return on;
}

std::string folder(const std::string& kind)
{
    static const fs::path root = [] {
        if (const char* env = std::getenv("REDLINE_CACHE_DIR"); env && *env)
            return fs::path(env);
        return exeFolder() / "cache";
    }();
    const fs::path dir = root / kind;
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir.string();
}

bool readFile(const std::string& path, std::vector<uint8_t>& out)
{
    out.clear();
    std::FILE* f = nullptr;
#if defined(_WIN32)
    if (_wfopen_s(&f, fs::path(path).wstring().c_str(), L"rb") != 0)
        f = nullptr;
#else
    f = std::fopen(path.c_str(), "rb");
#endif
    if (!f)
        return false;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    bool ok = size >= 0;
    if (ok) {
        out.resize(size_t(size));
        ok = size == 0 || std::fread(out.data(), 1, out.size(), f) == out.size();
    }
    std::fclose(f);
    if (!ok)
        out.clear();
    return ok;
}

bool writeFileAtomic(const std::string& path, const void* data, size_t bytes)
{
    // A name of our own: two copies of the game writing the same entry each
    // finish their own file, and whichever rename lands last wins.
    static std::atomic<uint32_t> serial{0};
    const fs::path target(path);
    std::mt19937 rng(uint32_t(std::hash<std::thread::id>{}(std::this_thread::get_id())) ^ ++serial);
    const fs::path temp = target.parent_path() / (target.filename().string() + ".tmp" + std::to_string(rng() % 100000));
    std::FILE* f = nullptr;
#if defined(_WIN32)
    if (_wfopen_s(&f, temp.wstring().c_str(), L"wb") != 0)
        f = nullptr;
#else
    f = std::fopen(temp.string().c_str(), "wb");
#endif
    if (!f)
        return false;
    const bool wrote = bytes == 0 || std::fwrite(data, 1, bytes, f) == bytes;
    const bool closed = std::fclose(f) == 0;
    std::error_code ec;
    if (!wrote || !closed) {
        fs::remove(temp, ec);
        return false;
    }
    fs::rename(temp, target, ec);
    if (ec) {
        // Windows can refuse to replace a file another process has open: keep the old one.
        fs::remove(temp, ec);
        return false;
    }
    return true;
}

bool removeFile(const std::string& path)
{
    std::error_code ec;
    return fs::remove(fs::path(path), ec);
}

bool load(const std::string& kind, const Key& key, std::vector<uint8_t>& out)
{
    out.clear();
    bool hit = false;
    if (enabled()) {
        std::vector<uint8_t> file;
        if (readFile(entryPath(kind, key).string(), file) && file.size() >= sizeof(Header)) {
            Header h;
            std::memcpy(&h, file.data(), sizeof h);
            if (std::memcmp(h.magic, kMagic, 4) == 0 && h.format == kFormat && h.keyA == key.a && h.keyB == key.b &&
                h.bytes == file.size() - sizeof h &&
                quickHash(file.data() + sizeof h, size_t(h.bytes)) == h.check) {
                out.assign(file.begin() + sizeof h, file.end());
                hit = true;
            }
        }
    }
    count(kind, hit);
    return hit;
}

bool store(const std::string& kind, const Key& key, const void* data, size_t bytes)
{
    if (!enabled())
        return false;
    Header h{};
    std::memcpy(h.magic, kMagic, 4);
    h.format = kFormat;
    h.keyA = key.a;
    h.keyB = key.b;
    h.bytes = bytes;
    h.check = quickHash(static_cast<const uint8_t*>(data), bytes);
    std::vector<uint8_t> file(sizeof h + bytes);
    std::memcpy(file.data(), &h, sizeof h);
    if (bytes)
        std::memcpy(file.data() + sizeof h, data, bytes);
    const bool ok = writeFileAtomic(entryPath(kind, key).string(), file.data(), file.size());
    if (ok) {
        std::lock_guard lock(countersMutex());
        ++allCounters()[kind].stored;
    }
    return ok;
}

Counters counters(const std::string& kind)
{
    std::lock_guard lock(countersMutex());
    const auto it = allCounters().find(kind);
    return it == allCounters().end() ? Counters{} : it->second;
}

void count(const std::string& kind, bool hit)
{
    std::lock_guard lock(countersMutex());
    Counters& c = allCounters()[kind];
    (hit ? c.hits : c.misses)++;
}

std::string summary()
{
    std::lock_guard lock(countersMutex());
    std::string s;
    for (const auto& [kind, c] : allCounters()) {
        if (!s.empty())
            s += ", ";
        s += kind + " " + std::to_string(c.hits) + "/" + std::to_string(c.hits + c.misses) + " hits";
        if (c.stored)
            s += " (" + std::to_string(c.stored) + " stored)";
    }
    return s.empty() ? std::string("nothing cached") : s;
}

} // namespace redline::cache
