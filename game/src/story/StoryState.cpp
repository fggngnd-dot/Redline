#include "story/StoryState.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ostream>
#include <sstream>

namespace sandbox::story {

namespace {

std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a])))
        ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
        --b;
    return s.substr(a, b - a);
}

// Splits on a whole word (" and ", " or ").
std::vector<std::string> splitWord(const std::string& s, const std::string& word)
{
    std::vector<std::string> out;
    const std::string sep = " " + word + " ";
    size_t from = 0;
    while (true) {
        const size_t at = s.find(sep, from);
        if (at == std::string::npos) {
            out.push_back(s.substr(from));
            return out;
        }
        out.push_back(s.substr(from, at - from));
        from = at + sep.size();
    }
}

bool isNumber(const std::string& s)
{
    if (s.empty())
        return false;
    size_t i = (s[0] == '-' || s[0] == '+') ? 1 : 0;
    if (i >= s.size())
        return false;
    for (; i < s.size(); ++i)
        if (!std::isdigit(static_cast<unsigned char>(s[i])))
            return false;
    return true;
}

bool isKey(const std::string& s)
{
    if (s.empty())
        return false;
    for (char c : s)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-'))
            return false;
    return !isNumber(s);
}

struct Atom {
    bool negate = false;
    std::string key;
    std::string op; // empty: "non-zero"
    std::string rhs;
};

bool parseAtom(const std::string& text, Atom& a, std::string* error)
{
    std::string t = trim(text);
    static const char* kOps[] = {"==", "!=", "<=", ">=", "<", ">"};
    for (const char* op : kOps) {
        const size_t at = t.find(op);
        if (at == std::string::npos)
            continue;
        a.key = trim(t.substr(0, at));
        a.op = op;
        a.rhs = trim(t.substr(at + std::string(op).size()));
        if (!isKey(a.key) || !(isNumber(a.rhs) || isKey(a.rhs))) {
            if (error)
                *error = "can't read the comparison \"" + t + "\"";
            return false;
        }
        return true;
    }
    if (!t.empty() && t[0] == '!') {
        a.negate = true;
        t = trim(t.substr(1));
    } else if (t.rfind("not ", 0) == 0) {
        a.negate = true;
        t = trim(t.substr(4));
    }
    if (!isKey(t)) {
        if (error)
            *error = "\"" + t + "\" isn't a flag name";
        return false;
    }
    a.key = t;
    return true;
}

} // namespace

int StoryState::get(const std::string& key, int fallback) const
{
    const auto it = m_flags.find(key);
    return it == m_flags.end() ? fallback : it->second;
}

void StoryState::set(const std::string& key, int value) { m_flags[key] = value; }

void StoryState::add(const std::string& key, int delta)
{
    int v = get(key) + delta;
    // Loyalty and standing stay in their ranges.
    if (key.rfind("loyalty.", 0) == 0)
        v = std::clamp(v, 0, 100);
    else if (key.rfind("standing.", 0) == 0)
        v = std::clamp(v, -100, 100);
    m_flags[key] = v;
}

bool StoryState::valid(const std::string& condition, std::string* error)
{
    if (trim(condition).empty()) {
        if (error)
            *error = "empty condition";
        return false;
    }
    for (const std::string& either : splitWord(condition, "or"))
        for (const std::string& both : splitWord(either, "and")) {
            Atom a;
            if (!parseAtom(both, a, error))
                return false;
        }
    return true;
}

bool StoryState::test(const std::string& condition, std::string* error) const
{
    if (trim(condition).empty())
        return true;
    for (const std::string& either : splitWord(condition, "or")) {
        bool all = true;
        for (const std::string& both : splitWord(either, "and")) {
            Atom a;
            if (!parseAtom(both, a, error))
                return false;
            const int lhs = a.key.rfind("alive.", 0) == 0 ? get(a.key, 1) : get(a.key);
            bool ok;
            if (a.op.empty()) {
                ok = lhs != 0;
            } else {
                const int rhs = isNumber(a.rhs) ? std::atoi(a.rhs.c_str()) : get(a.rhs);
                if (a.op == "==") ok = lhs == rhs;
                else if (a.op == "!=") ok = lhs != rhs;
                else if (a.op == "<") ok = lhs < rhs;
                else if (a.op == "<=") ok = lhs <= rhs;
                else if (a.op == ">") ok = lhs > rhs;
                else ok = lhs >= rhs;
            }
            if (a.negate)
                ok = !ok;
            if (!ok) {
                all = false;
                break;
            }
        }
        if (all)
            return true;
    }
    return false;
}

void StoryState::save(std::ostream& out) const
{
    for (const auto& [k, v] : m_flags)
        out << "story flag " << k << " " << v << "\n";
    for (const std::string& l : m_log)
        out << "story log " << l << "\n";
}

bool StoryState::loadLine(const std::string& line)
{
    if (line.rfind("story ", 0) != 0)
        return false;
    std::istringstream s(line.substr(6));
    std::string what;
    s >> what;
    if (what == "flag") {
        std::string key;
        int v = 0;
        if (s >> key >> v)
            m_flags[key] = v;
    } else if (what == "log") {
        std::string rest;
        std::getline(s, rest);
        m_log.push_back(trim(rest));
    }
    return true;
}

} // namespace sandbox::story
