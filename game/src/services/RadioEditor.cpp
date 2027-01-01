#include "RadioEditor.h"

#include <cctype>

namespace sandbox::radio {

namespace {

bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

std::string lower(const std::string& s)
{
    std::string out = s;
    for (char& c : out)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

} // namespace

std::string gist(const std::string& text)
{
    const std::string s = lower(text);
    std::string out;
    out.reserve(s.size());
    bool space = false;
    for (size_t i = 0; i < s.size();) {
        const char c = s[i];
        // Callsigns: "squad 12", "guard 6", "k9 13", "unit 20", "engine 3", "medic 2" -> "unit".
        for (const char* sign : {"squad ", "guard ", "k9 ", "unit ", "engine ", "medic "}) {
            const size_t n = std::char_traits<char>::length(sign);
            if (s.compare(i, n, sign) == 0 && i + n < s.size() && std::isdigit(static_cast<unsigned char>(s[i + n]))) {
                if (space && !out.empty())
                    out += ' ';
                out += "unit";
                space = false;
                i += n;
                while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])))
                    ++i;
                goto next;
            }
        }
        if (std::isdigit(static_cast<unsigned char>(c))) {
            if (space && !out.empty())
                out += ' ';
            out += '#';
            space = false;
            while (i < s.size() && std::isalnum(static_cast<unsigned char>(s[i])))
                ++i;
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '\'') {
            if (space && !out.empty())
                out += ' ';
            out += c;
            space = false;
        } else {
            space = true;
        }
        ++i;
    next:;
    }
    return out;
}

LineKind classify(const RadioLine& line)
{
    if (line.urgent)
        return LineKind::Urgent;
    const std::string s = lower(line.text);
    // A new call for service: a code, a place, what's known.
    if (has(s, "we have a") || has(s, "report of") || has(s, "units respond") || has(s, "please investigate") ||
        has(s, "caller") || has(s, "any unit") || has(s, "unit to respond"))
        return LineKind::Call;
    // The military joining in is news, never routine.
    if (has(s, "guard six") || has(s, "national guard"))
        return LineKind::Info;
    // Routine: units saying where they are and what they're doing, the helicopter's comings and goings.
    if (has(s, "responding") || has(s, "en route") || has(s, "show me") || has(s, "back in service") ||
        has(s, "is overhead") || has(s, "spooling up") || has(s, "spinning up") || has(s, "on station") ||
        has(s, "lifting off") || has(s, "returning to") || has(s, "on scene") || has(s, "few blocks away") ||
        has(s, "i'm close") || has(s, "ten-four") || has(s, "copy,") || has(s, "you're clear") || has(s, "meal break") ||
        has(s, "paperwork") || has(s, "traffic stop") || has(s, "noise complaint") || has(s, "code six"))
        return LineKind::Routine;
    return LineKind::Info;
}

bool RadioEditor::admit(const RadioLine& line, float time)
{
    while (!m_said.empty() && time - m_said.front().time > std::max(repeatWindow, 60.0f))
        m_said.pop_front();
    const LineKind kind = classify(line);
    const std::string g = gist(line.text);
    // Never the same words again so soon.
    const float window = kind == LineKind::Urgent ? urgentRepeat : repeatWindow;
    for (const Said& s : m_said)
        if (s.gist == g && time - s.time < window) {
            ++m_dropped;
            return false;
        }
    if (kind != LineKind::Urgent) {
        int lastMinute = 0;
        for (const Said& s : m_said)
            if (s.kind != LineKind::Urgent && time - s.time < 60.0f)
                ++lastMinute;
        const bool crowded = time - m_lastAt < minGap || lastMinute >= maxPerMinute;
        // A new call always gets out (it's why there's a dispatcher) unless the minute's full.
        const bool drop = kind == LineKind::Routine ? (crowded || time - m_lastRoutine < routineEvery)
                        : kind == LineKind::Call    ? lastMinute >= maxPerMinute + 2
                                                    : crowded && line.overlap;
        if (drop) {
            ++m_dropped;
            return false;
        }
        if (kind == LineKind::Routine)
            m_lastRoutine = time;
    }
    m_said.push_back({time, g, kind});
    m_lastAt = time;
    return true;
}

void RadioEditor::clear()
{
    m_said.clear();
    m_lastAt = m_lastRoutine = -1e9f;
}

} // namespace sandbox::radio
