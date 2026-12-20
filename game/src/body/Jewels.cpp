#include "body/Jewels.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace sandbox::body {

const char* jewelMetalName(JewelMetal m)
{
    switch (m) {
    case JewelMetal::Gold: return "gold";
    case JewelMetal::Silver: return "silver";
    case JewelMetal::Black: return "black steel";
    default: return "?";
    }
}

const std::vector<JewelDef>& jewelTable()
{
    // Slots: 0 left lobe, 1 right lobe, 2 right helix, 3 brow, 4 nostril, 5 septum, 6 lip,
    // 7 neck, 8 left wrist, 9 right little finger, 10 left ring finger, 11 right wrist.
    static const std::vector<JewelDef> t{
        {"Lobe stud (left)", "a stud earring", true, true, 60, 0, 0.35f},
        {"Lobe stud (right)", "a stud earring", true, true, 60, 1, 0.35f},
        {"Lobe hoop (left)", "a hoop earring", true, true, 80, 0, 0.45f},
        {"Lobe hoop (right)", "a hoop earring", true, true, 80, 1, 0.45f},
        {"Helix hoop (right ear)", "a ring up the ear", true, true, 70, 2, 0.45f},
        {"Eyebrow bar", "an eyebrow piercing", true, true, 70, 3, 0.7f},
        {"Nose stud", "a nose stud", true, true, 60, 4, 0.55f},
        {"Nose ring", "a nose ring", true, true, 70, 4, 0.7f},
        {"Septum ring", "a septum ring", true, true, 80, 5, 0.8f},
        {"Lip ring", "a lip ring", true, true, 70, 6, 0.75f},
        {"Cuban link chain", "a heavy chain", false, false, 900, 7, 0.6f},
        {"Rope chain", "a chain", false, false, 450, 7, 0.45f},
        {"Dog tag on a ball chain", "dog tags", false, false, 120, 7, 0.45f},
        {"Watch", "a watch", false, false, 350, 8, 0.25f},
        {"Pinky ring", "a pinky ring", false, false, 220, 9, 0.35f},
        {"Signet ring", "a signet ring", false, false, 260, 10, 0.3f},
        {"Chain bracelet", "a bracelet", false, false, 300, 11, 0.3f},
    };
    return t;
}

const JewelDef& jewelDef(JewelPiece p)
{
    const auto& t = jewelTable();
    return t[size_t(std::clamp(int(p), 0, int(t.size()) - 1))];
}

int jewelPrice(JewelPiece p, JewelMetal m)
{
    const float k = m == JewelMetal::Gold ? 4.0f : m == JewelMetal::Black ? 0.6f : 1.0f;
    return int(std::lround(float(jewelDef(p).price) * k / 5.0f)) * 5;
}

std::string jewelName(JewelPiece p, JewelMetal m)
{
    std::string n = jewelDef(p).name;
    if (!n.empty())
        n[0] = char(std::tolower(static_cast<unsigned char>(n[0])));
    return std::string(jewelMetalName(m)) + " " + n;
}

} // namespace sandbox::body
