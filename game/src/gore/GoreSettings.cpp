#include "gore/GoreSettings.h"

#include <cctype>
#include <string>

namespace sandbox::gore {

namespace {
GoreLevel g_level = GoreLevel::Full;
}

GoreLevel goreLevel() { return g_level; }
void setGoreLevel(GoreLevel level) { g_level = level; }

const char* goreLevelName(GoreLevel level)
{
    switch (level) {
    case GoreLevel::Off: return "Off";
    case GoreLevel::Reduced: return "Reduced";
    case GoreLevel::Full: return "Full";
    }
    return "Full";
}

bool parseGoreLevel(const char* text, GoreLevel& out)
{
    if (!text)
        return false;
    std::string s;
    for (const char* c = text; *c; ++c)
        s += char(std::tolower(static_cast<unsigned char>(*c)));
    if (s == "off" || s == "0" || s == "none") {
        out = GoreLevel::Off;
        return true;
    }
    if (s == "reduced" || s == "1" || s == "low") {
        out = GoreLevel::Reduced;
        return true;
    }
    if (s == "full" || s == "2" || s == "on") {
        out = GoreLevel::Full;
        return true;
    }
    return false;
}

} // namespace sandbox::gore
