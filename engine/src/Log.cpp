#include <redline/Log.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <mutex>

namespace redline::log {
namespace {

constexpr std::size_t kRing = 256;

struct State {
    std::mutex lock;
    std::array<std::string, kRing> ring;
    std::size_t next = 0, count = 0;
    std::FILE* file = nullptr;
    std::string path;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};

State& state()
{
    static State* s = new State; // never destroyed: logging works until the very end
    return *s;
}

const char* prefix(Level level)
{
    switch (level) {
    case Level::Warning: return "[redline] warning: ";
    case Level::Error: return "[redline] ERROR: ";
    default: return "[redline] ";
    }
}

} // namespace

void write(Level level, std::string_view msg)
{
    State& s = state();
    const char* p = prefix(level);
    std::FILE* out = level == Level::Info ? stdout : stderr;
    std::lock_guard<std::mutex> g(s.lock);
    std::fprintf(out, "%s%.*s\n", p, int(msg.size()), msg.data());
    if (level == Level::Info)
        std::fflush(stdout);
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - s.start).count();
    char stamp[24];
    std::snprintf(stamp, sizeof stamp, "%9.3f ", t);
    std::string line = stamp;
    line += p + 10; // without "[redline] "
    line.append(msg.data(), msg.size());
    if (s.file) {
        std::fputs(line.c_str(), s.file);
        std::fputc('\n', s.file);
        std::fflush(s.file);
    }
    s.ring[s.next] = std::move(line);
    s.next = (s.next + 1) % kRing;
    s.count = s.count < kRing ? s.count + 1 : kRing;
}

bool openFile(const std::string& path)
{
    namespace fs = std::filesystem;
    State& s = state();
    std::error_code ec;
    const fs::path file(path);
    fs::create_directories(file.parent_path(), ec);
    if (fs::exists(file, ec)) {
        fs::path previous = file.parent_path() / (file.stem().string() + "-previous" + file.extension().string());
        fs::rename(file, previous, ec);
    }
    std::FILE* f = std::fopen(path.c_str(), "w");
    if (!f)
        return false;
    {
        std::lock_guard<std::mutex> g(s.lock);
        if (s.file)
            std::fclose(s.file);
        s.file = f;
        s.path = path;
        // What was logged before the file opened goes in first.
        const std::size_t first = (s.next + kRing - s.count) % kRing;
        for (std::size_t i = 0; i < s.count; ++i) {
            std::fputs(s.ring[(first + i) % kRing].c_str(), f);
            std::fputc('\n', f);
        }
        std::fflush(f);
    }
    return true;
}

const std::string& filePath() { return state().path; }

std::string recent(std::size_t maxLines)
{
    State& s = state();
    std::unique_lock<std::mutex> g(s.lock, std::try_to_lock);
    if (!g.owns_lock())
        return "(the log was busy when this was written)\n";
    std::string out;
    const std::size_t n = std::min(maxLines, s.count);
    const std::size_t first = (s.next + kRing - n) % kRing;
    for (std::size_t i = 0; i < n; ++i) {
        out += s.ring[(first + i) % kRing];
        out += '\n';
    }
    return out;
}

} // namespace redline::log
