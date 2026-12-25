#include "save/SaveStore.h"

#include <redline/Log.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace sandbox::save {

namespace fs = std::filesystem;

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

namespace {

std::string fileName(SlotId s)
{
    switch (s.kind) {
    case SlotKind::Auto: return s.index <= 0 ? "slot0.sav" : "auto-" + std::to_string(std::min(s.index, kAutosaves - 1)) + ".sav";
    case SlotKind::Quick: return "quick.sav";
    case SlotKind::Manual: return "slot" + std::to_string(std::clamp(s.index, 1, kManualSlots)) + ".sav";
    }
    return "slot1.sav";
}

} // namespace

std::string slotFile(SlotId slot) { return (fs::path(saveDirectory()) / fileName(slot)).string(); }

std::string backupFile(SlotId slot)
{
    if (slot.kind == SlotKind::Auto)
        return "";
    fs::path p = slotFile(slot);
    p.replace_extension(".bak");
    return p.string();
}

std::string thumbFile(SlotId slot)
{
    std::string f = slotFile(slot);
    const size_t dot = f.rfind(".sav");
    return (dot == std::string::npos ? f : f.substr(0, dot)) + ".jpg";
}

redline::image::Rgba makeThumb(const redline::image::Rgba& frame)
{
    if (frame.empty())
        return {};
    return redline::image::fit(frame, kThumbW, kThumbH);
}

std::string slotTitle(SlotId slot)
{
    switch (slot.kind) {
    case SlotKind::Auto: return slot.index <= 0 ? "AUTOSAVE" : "AUTOSAVE " + std::to_string(slot.index + 1);
    case SlotKind::Quick: return "QUICKSAVE";
    case SlotKind::Manual: return "SLOT " + std::to_string(slot.index);
    }
    return "";
}

std::vector<SlotId> allSlots()
{
    std::vector<SlotId> out;
    for (int i = 0; i < kAutosaves; ++i)
        out.push_back(autosaveSlot(i));
    out.push_back(quickSlot());
    for (int i = 1; i <= kManualSlots; ++i)
        out.push_back(manualSlot(i));
    return out;
}

SlotInfo readSlotInfo(SlotId slot)
{
    SlotInfo s;
    s.id = slot;
    std::vector<std::pair<std::string, std::string>> meta;
    std::string text;
    if (!readFileText(slotFile(slot), text))
        return s;
    s.exists = true;
    Archive whole;
    if (readArchive(text, whole) != ReadStatus::Ok) {
        // Damaged: list what would load instead (its backup, or the autosave before it).
        s.damaged = true;
        LoadedSave instead;
        if (!loadSlotFile(slot, instead) || !readMetaOnly(instead.file, meta, s.format))
            return s;
        s.fromBackup = true;
    } else if (!readMetaOnly(slotFile(slot), meta, s.format)) {
        return s;
    }
    s.newer = s.format > kFormatVersion;
    for (const auto& [k, v] : meta) {
        if (k == "place") s.place = v;
        else if (k == "when") s.when = v;
        else if (k == "progress") s.progress = v;
        else if (k == "playtime") s.playSeconds = float(std::atof(v.c_str()));
        else if (k == "stamp") s.stamp = std::atoll(v.c_str());
        else if (k == "cash") s.cash = std::atoi(v.c_str());
        else if (k == "saves") s.saveCount = std::atoi(v.c_str());
        else if (k == "build") s.build = v;
    }
    return s;
}

std::optional<SlotId> newestSlot()
{
    std::optional<SlotId> best;
    long long stamp = -1;
    for (SlotId id : allSlots()) {
        const SlotInfo s = readSlotInfo(id);
        if (s.exists && s.stamp > stamp) {
            stamp = s.stamp;
            best = id;
        }
    }
    return best;
}

std::string playTimeText(float seconds)
{
    const int minutes = int(seconds / 60.0f);
    if (minutes < 60)
        return std::to_string(minutes) + " min";
    return std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
}

bool readFileText(const std::string& path, std::string& out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

namespace {

// Writes and flushes all the way to the disk (not just the OS cache).
bool writeDurably(const std::string& path, const std::string& text, std::string& why)
{
#if defined(_WIN32)
    const std::wstring wpath = fs::path(path).wstring();
    HANDLE h = CreateFileW(wpath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        why = "can't create " + path + " (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    size_t done = 0;
    bool ok = true;
    while (done < text.size()) {
        DWORD wrote = 0;
        const DWORD chunk = DWORD(std::min<size_t>(text.size() - done, 1u << 20));
        if (!WriteFile(h, text.data() + done, chunk, &wrote, nullptr) || wrote == 0) {
            ok = false;
            break;
        }
        done += wrote;
    }
    if (ok && !FlushFileBuffers(h))
        ok = false;
    CloseHandle(h);
    if (!ok)
        why = "couldn't write " + path + " (disk full?)";
    return ok;
#else
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        why = "can't create " + path;
        return false;
    }
    size_t done = 0;
    bool ok = true;
    while (done < text.size()) {
        const ssize_t w = ::write(fd, text.data() + done, text.size() - done);
        if (w <= 0) {
            ok = false;
            break;
        }
        done += size_t(w);
    }
    if (ok && ::fsync(fd) != 0)
        ok = false;
    ::close(fd);
    if (!ok)
        why = "couldn't write " + path + " (disk full?)";
    return ok;
#endif
}

// Swaps `from` in as `to` in one step, replacing `to`.
bool swapIn(const std::string& from, const std::string& to, std::string& why)
{
    for (int attempt = 0; attempt < 6; ++attempt) {
#if defined(_WIN32)
        if (MoveFileExW(fs::path(from).wstring().c_str(), fs::path(to).wstring().c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        why = "couldn't replace " + to + " (error " + std::to_string(GetLastError()) + ")";
#else
        std::error_code ec;
        fs::rename(from, to, ec);
        if (!ec)
            return true;
        why = "couldn't replace " + to + " (" + ec.message() + ")";
#endif
        // Usually a virus scanner or a cloud-sync tool looking at the new file: wait a moment.
        std::this_thread::sleep_for(std::chrono::milliseconds(40 << attempt));
    }
    return false;
}

void copyIfThere(const std::string& from, const std::string& to)
{
    std::error_code ec;
    if (fs::exists(from, ec))
        fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
}

void moveIfThere(const std::string& from, const std::string& to)
{
    std::error_code ec;
    if (!fs::exists(from, ec))
        return;
    std::string why;
    swapIn(from, to, why);
}

} // namespace

bool writeFileSafely(const std::string& path, const std::string& text, std::string* why)
{
    std::string w;
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    const std::string temp = path + ".tmp";
    bool ok = writeDurably(temp, text, w) && swapIn(temp, path, w);
    if (!ok) {
        fs::remove(temp, ec);
        redline::log::warn("Save: " + w);
        if (why)
            *why = w;
    }
    return ok;
}

bool commitSlot(SlotId slot, const std::string& text, std::string* why, const redline::image::Rgba* thumb)
{
    std::error_code ec;
    fs::create_directories(saveDirectory(), ec);
    if (slot.kind == SlotKind::Auto) {
        // Older autosaves move down one: auto-1 -> auto-2, slot0 -> auto-1.
        // Each move is one rename, so at worst the newest is briefly only in auto-1.
        for (int i = kAutosaves - 1; i >= 1; --i) {
            moveIfThere(slotFile(autosaveSlot(i - 1)), slotFile(autosaveSlot(i)));
            fs::remove(thumbFile(autosaveSlot(i)), ec);
            moveIfThere(thumbFile(autosaveSlot(i - 1)), thumbFile(autosaveSlot(i)));
        }
        slot = autosaveSlot(0);
    } else {
        copyIfThere(slotFile(slot), backupFile(slot)); // what's being overwritten
    }
    const bool ok = writeFileSafely(slotFile(slot), text, why);
    if (ok) {
        redline::log::info("Saved the game to " + slotFile(slot) + " (" + std::to_string(text.size() / 1024) + " KB)");
        // The picture: never left showing an older save's moment.
        fs::remove(thumbFile(slot), ec);
        if (thumb && !thumb->empty() && !redline::image::writeJpeg(thumbFile(slot), *thumb, 85))
            redline::log::warn("Couldn't write the save's picture " + thumbFile(slot));
    }
    return ok;
}

bool loadSlotFile(SlotId slot, LoadedSave& out)
{
    std::vector<std::string> candidates{slotFile(slot)};
    if (slot.kind == SlotKind::Auto) {
        for (int i = slot.index + 1; i < kAutosaves; ++i)
            candidates.push_back(slotFile(autosaveSlot(i)));
    } else {
        candidates.push_back(backupFile(slot));
    }
    out = LoadedSave{};
    for (size_t i = 0; i < candidates.size(); ++i) {
        std::string text;
        if (!readFileText(candidates[i], text)) {
            if (i == 0)
                out.why = "no save in this slot";
            continue;
        }
        std::string why;
        Archive a;
        const ReadStatus st = readArchive(text, a, &why);
        if (st == ReadStatus::Ok) {
            out.archive = std::move(a);
            out.file = candidates[i];
            out.fromBackup = i > 0;
            if (out.fromBackup)
                redline::log::warn("Save: " + candidates[0] + " couldn't be read (" + out.why + "); loaded " + candidates[i] + " instead");
            return true;
        }
        if (i == 0)
            out.why = why;
        redline::log::warn("Save: " + candidates[i] + " is " + statusName(st) + " (" + why + ")");
    }
    return false;
}

// ---------------------------------------------------------------------------

SaveWriter::SaveWriter() : m_thread([this] { run(); }) {}

SaveWriter::~SaveWriter()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

void SaveWriter::write(SlotId slot, std::string text, redline::image::Rgba thumb)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_jobs.push_back({slot, std::move(text), std::move(thumb)});
    }
    m_wake.notify_one();
}

void SaveWriter::writePicture(SlotId slot, redline::image::Rgba thumb)
{
    if (thumb.empty())
        return;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        Job j;
        j.slot = slot.kind == SlotKind::Auto ? autosaveSlot(0) : slot;
        j.thumb = std::move(thumb);
        j.pictureOnly = true;
        m_jobs.push_back(std::move(j));
    }
    m_wake.notify_one();
}

bool SaveWriter::writeNow(SlotId slot, std::string text, std::string* why, redline::image::Rgba thumb)
{
    flush();
    return commitSlot(slot, text, why, &thumb);
}

void SaveWriter::flush()
{
    std::unique_lock<std::mutex> lock(m_mutex);
    m_idle.wait(lock, [this] { return m_jobs.empty() && !m_working; });
}

bool SaveWriter::busy() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_working || !m_jobs.empty();
}

std::vector<SaveWriter::Done> SaveWriter::takeDone()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<Done> out;
    out.swap(m_done);
    return out;
}

void SaveWriter::run()
{
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stop || !m_jobs.empty(); });
            if (m_jobs.empty()) // stopping, and nothing left to write
                return;
            job = std::move(m_jobs.front());
            m_jobs.pop_front();
            m_working = true;
        }
        if (job.pictureOnly) {
            // Only if the save it belongs to is there (it may have failed).
            std::error_code ec;
            if (fs::exists(slotFile(job.slot), ec) && !redline::image::writeJpeg(thumbFile(job.slot), job.thumb, 85))
                redline::log::warn("Couldn't write the save's picture " + thumbFile(job.slot));
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_working = false;
            }
            m_idle.notify_all();
            continue;
        }
        Done d;
        d.slot = job.slot;
        d.ok = commitSlot(job.slot, job.text, &d.why, &job.thumb);
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_working = false;
            m_done.push_back(std::move(d));
        }
        m_idle.notify_all();
    }
}

bool deleteSlot(SlotId slot)
{
    std::error_code ec;
    bool any = std::filesystem::remove(slotFile(slot), ec);
    std::filesystem::remove(thumbFile(slot), ec);
    const std::string bak = backupFile(slot);
    if (!bak.empty())
        any = std::filesystem::remove(bak, ec) || any;
    return any;
}

} // namespace sandbox::save
