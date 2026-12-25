#pragma once
// Shared by the minimap and the pause map (MapUi.cpp, MapScreen.cpp): the
// minimap's dark colours, the route and pin colours, and small helpers.

#include "map/MapPlaces.h"

#include <redline/Overlay.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace sandbox::map::style {

using redline::Rgba;


// The palette: a dark, quiet base so the icons and the route stand out.
inline const Rgba kWater{0.063f, 0.157f, 0.255f, 1.0f};
inline const Rgba kLand{0.133f, 0.149f, 0.161f, 1.0f};
inline const Rgba kForest{0.118f, 0.180f, 0.137f, 1.0f};
inline const Rgba kUrban{0.165f, 0.188f, 0.212f, 1.0f};
inline const Rgba kPark{0.122f, 0.231f, 0.157f, 1.0f};
inline const Rgba kLandmark{0.215f, 0.200f, 0.255f, 1.0f};
inline const Rgba kStreet{0.345f, 0.380f, 0.416f, 1.0f};
inline const Rgba kStreetNear{0.420f, 0.455f, 0.490f, 1.0f};
inline const Rgba kCountry{0.470f, 0.445f, 0.380f, 1.0f};
inline const Rgba kArterial{0.560f, 0.540f, 0.470f, 1.0f}; // mile and half-mile arterials: a warmer, brighter grey
inline const Rgba kCasing{0.06f, 0.07f, 0.08f, 1.0f};
inline const Rgba kRoute{0.70f, 0.42f, 1.0f, 1.0f};
inline const Rgba kWaypoint{0.98f, 0.80f, 0.22f, 1.0f};
inline const Rgba kMissionRoute{1.0f, 0.74f, 0.12f, 1.0f}; // a mission's route: deeper gold than the waypoint pin
inline const Rgba kPanel{0.035f, 0.040f, 0.048f, 0.86f};
inline const Rgba kOwned{0.38f, 0.84f, 0.52f, 1.0f};
inline const Rgba kAccent{0.95f, 0.78f, 0.25f, 1.0f};

inline float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline std::string upper(std::string s)
{
    for (char& c : s)
        if (c >= 'a' && c <= 'z')
            c = char(c - 32);
    return s;
}

// Metres and km, or (metric = false) feet and miles, as the settings say.
inline std::string distanceText(float metres, bool metric = true)
{
    char t[32];
    if (!metric) {
        const float feet = metres * 3.28084f;
        if (feet < 1000.0f)
            std::snprintf(t, sizeof t, "%d FT", int(std::round(feet / 10.0f) * 10.0f));
        else
            std::snprintf(t, sizeof t, "%.1f MI", double(metres / 1609.34f));
        return t;
    }
    if (metres < 950.0f)
        std::snprintf(t, sizeof t, "%d M", int(std::round(metres / 10.0f) * 10.0f));
    else
        std::snprintf(t, sizeof t, "%.1f KM", double(metres / 1000.0f));
    return t;
}

inline std::string money(int dollars)
{
    std::string d = std::to_string(dollars);
    for (int i = int(d.size()) - 3; i > 0; i -= 3)
        d.insert(size_t(i), ",");
    return "$" + d;
}

inline Rgba catColour(const MapPlace& p, bool owned)
{
    if (owned)
        return kOwned;
    const CategoryInfo& c = categoryInfo(p.category);
    return {c.r, c.g, c.b, 1.0f};
}


} // namespace sandbox::map::style
