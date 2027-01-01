#include "save/SaveArchive.h"

#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace sandbox::save {

Section* Archive::find(const std::string& key)
{
    for (Section& s : sections)
        if (s.key == key)
            return &s;
    return nullptr;
}

const Section* Archive::find(const std::string& key) const
{
    for (const Section& s : sections)
        if (s.key == key)
            return &s;
    return nullptr;
}

Section& Archive::put(const std::string& key, int version)
{
    if (Section* s = find(key)) {
        s->version = version;
        s->lines.clear();
        return *s;
    }
    sections.push_back({key, version, {}});
    return sections.back();
}

uint32_t crc32(const void* data, size_t size, uint32_t crc)
{
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    const auto* p = static_cast<const unsigned char*>(data);
    crc = ~crc;
    for (size_t i = 0; i < size; ++i)
        crc = table[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

namespace {

std::string oneLine(const std::string& s)
{
    std::string out = s;
    for (char& c : out)
        if (c == '\n' || c == '\r')
            c = ' ';
    return out;
}

bool validKey(const std::string& k)
{
    if (k.empty() || k.size() > 48)
        return false;
    for (char c : k)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.'))
            return false;
    return true;
}

// "[key 3]" -> key, 3. "[/key]" -> closing.
bool parseOpen(const std::string& line, std::string& key, int& version)
{
    if (line.size() < 3 || line.front() != '[' || line.back() != ']' || line[1] == '/')
        return false;
    std::istringstream in(line.substr(1, line.size() - 2));
    version = 1;
    if (!(in >> key))
        return false;
    in >> version;
    return validKey(key);
}

} // namespace

std::string writeArchive(const Archive& a)
{
    std::string body;
    body.reserve(4096);
    body += kMagic;
    body += " " + std::to_string(kFormatVersion) + "\n";
    if (!a.build.empty())
        body += "game " + oneLine(a.build) + "\n";
    for (const Section& s : a.sections) {
        if (!validKey(s.key))
            continue;
        body += "[" + s.key + " " + std::to_string(s.version) + "]\n";
        for (const std::string& l : s.lines) {
            const std::string line = oneLine(l);
            if (!line.empty() && (line[0] == '[' || line[0] == '\\'))
                body += '\\';
            body += line;
            body += '\n';
        }
        body += "[/" + s.key + "]\n";
    }
    char crc[64];
    std::snprintf(crc, sizeof crc, "crc %08x %zu\n", unsigned(crc32(body.data(), body.size())), body.size());
    body += crc;
    body += "end\n";
    return body;
}

const char* statusName(ReadStatus s)
{
    switch (s) {
    case ReadStatus::Ok: return "ok";
    case ReadStatus::NotASave: return "not a save";
    case ReadStatus::Damaged: return "damaged";
    }
    return "?";
}

ReadStatus readArchive(const std::string& text, Archive& out, std::string* why)
{
    auto fail = [&](ReadStatus s, const std::string& w) {
        if (why)
            *why = w;
        return s;
    };
    out = Archive{};
    // Split into lines, remembering where each starts (for the crc).
    std::vector<std::pair<size_t, std::string>> lines;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        const bool last = nl == std::string::npos;
        std::string l = text.substr(pos, last ? std::string::npos : nl - pos);
        if (!l.empty() && l.back() == '\r')
            l.pop_back();
        lines.push_back({pos, std::move(l)});
        if (last)
            break;
        pos = nl + 1;
    }
    if (lines.empty() || lines[0].second.rfind(kMagic, 0) != 0)
        return fail(ReadStatus::NotASave, "no redline-save header");
    out.format = std::atoi(lines[0].second.c_str() + std::char_traits<char>::length(kMagic));
    if (out.format <= 0)
        out.format = 1;

    if (out.format < 3) {
        for (size_t i = 1; i < lines.size(); ++i) {
            if (lines[i].second == "end")
                break;
            out.legacy.push_back(lines[i].second);
        }
        return ReadStatus::Ok;
    }

    Section* open = nullptr;
    bool sawCrc = false;
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string& l = lines[i].second;
        if (open) {
            if (l == "[/" + open->key + "]") {
                open = nullptr;
                continue;
            }
            if (!l.empty() && l[0] == '[') // a block opened inside another: the old one was cut short
                return fail(ReadStatus::Damaged, "block [" + open->key + "] never closes");
            open->lines.push_back(!l.empty() && l[0] == '\\' ? l.substr(1) : l);
            continue;
        }
        if (l.empty())
            continue;
        std::string key;
        int version = 1;
        if (parseOpen(l, key, version)) {
            out.sections.push_back({key, version, {}});
            open = &out.sections.back();
            continue;
        }
        if (l.rfind("game ", 0) == 0) {
            out.build = l.substr(5);
            continue;
        }
        if (l.rfind("crc ", 0) == 0) {
            unsigned crc = 0;
            unsigned long long bytes = 0;
            if (std::sscanf(l.c_str() + 4, "%x %llu", &crc, &bytes) != 2)
                return fail(ReadStatus::Damaged, "unreadable crc line");
            const size_t covered = lines[i].first;
            if (bytes != covered)
                return fail(ReadStatus::Damaged, "size doesn't match (" + std::to_string(covered) + " bytes, file says " +
                                                     std::to_string(bytes) + ")");
            if (crc32(text.data(), covered) != crc)
                return fail(ReadStatus::Damaged, "checksum doesn't match");
            sawCrc = true;
            continue;
        }
        if (l == "end")
            break;
        // Anything else at the top level is ignored (a newer build's extra header line).
    }
    if (open)
        return fail(ReadStatus::Damaged, "block [" + open->key + "] never closes");
    if (!sawCrc)
        return fail(ReadStatus::Damaged, "the file is cut short (no crc line)");
    return ReadStatus::Ok;
}

bool readMetaOnly(const std::string& path, std::vector<std::pair<std::string, std::string>>& meta, int& format)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    std::string line;
    if (!std::getline(f, line) || line.rfind(kMagic, 0) != 0)
        return false;
    format = std::atoi(line.c_str() + std::char_traits<char>::length(kMagic));
    auto split = [&](std::string l, bool stripMeta) {
        if (!l.empty() && l.back() == '\r')
            l.pop_back();
        if (stripMeta) {
            if (l.rfind("meta ", 0) != 0) {
                if (l.rfind("cash ", 0) == 0)
                    meta.push_back({"cash", l.substr(5)});
                return;
            }
            l = l.substr(5);
        }
        const size_t sp = l.find(' ');
        if (sp == std::string::npos)
            meta.push_back({l, ""});
        else
            meta.push_back({l.substr(0, sp), l.substr(sp + 1)});
    };
    if (format < 3) {
        int read = 0;
        while (std::getline(f, line) && ++read < 400)
            split(line, true);
        return true;
    }
    bool inMeta = false;
    int read = 0;
    while (std::getline(f, line) && ++read < 200) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!inMeta) {
            if (line.rfind("[meta", 0) == 0)
                inMeta = true;
            else if (!line.empty() && line[0] == '[')
                break; // meta always comes first: there's none
            continue;
        }
        if (line == "[/meta]")
            break;
        split(!line.empty() && line[0] == '\\' ? line.substr(1) : line, false);
    }
    return true;
}

} // namespace sandbox::save
