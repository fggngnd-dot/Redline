#include "water/BoatMeshes.h"

#include "water/Boats.h"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <sstream>
#include <vector>

// Every boat is drawn from its model (vvslov's handed-over boats, BoatPackView.h): nothing of a boat is built in code
// any more (vvslov 01-02: no code-made stand-ins on any vehicle). What's left here is the waterline each floats at, and
// the numbers the Blender tools read.

namespace sandbox::water {

namespace {

// Where the boat floats at rest on flat water: the height (hull frame) at which it
// pushes aside its own weight of water.
float restWaterline(const BoatDesign& d, const HullModel& hull)
{
    FlatWater flat;
    HydroMemory memory;
    HullPose pose;
    pose.centreOfMass = d.centreOfMass;
    const float want = d.mass / 1000.0f;
    float lo = -0.5f, hi = hull.depth + 1.5f;
    for (int i = 0; i < 40; ++i) {
        const float mid = 0.5f * (lo + hi);
        flat.level = mid;
        memory.wetArea.clear();
        const HydroForces f = hullForces(hull, pose, flat, d.tuning, memory, 0.0f);
        (f.displaced < want ? lo : hi) = mid;
    }
    return 0.5f * (lo + hi);
}

} // namespace

std::string boatSlug(int model)
{
    std::string slug;
    for (char c : boatCatalogue()[size_t(model)].name) {
        if (std::isalnum(static_cast<unsigned char>(c)))
            slug += char(std::tolower(static_cast<unsigned char>(c)));
        else if (!slug.empty() && slug.back() != '-')
            slug += '-';
    }
    while (!slug.empty() && slug.back() == '-')
        slug.pop_back();
    return slug;
}

std::string boatDesignJson(int model)
{
    const BoatDesign& d = boatCatalogue()[size_t(model)];
    const HullModel& single = boatHull(model);
    const float waterline = boatRestWaterline(model);
    // Where the sole (the floor) lies: never lower than a fifth of the way up the hull, never above the gunwale.
    auto soleAt = [&](const HullModel::Station& s, float soleY) {
        return std::min(std::max(soleY, s.keelY + 0.22f * d.hull.depth), s.sheerY - 0.04f);
    };
    std::ostringstream o;
    o.precision(5);
    o << std::fixed;
    auto v3 = [&](const glm::vec3& v) { o << "[" << v.x << ", " << v.y << ", " << v.z << "]"; };
    o << "{\n  \"name\": \"" << d.name << "\",\n  \"slug\": \"" << boatSlug(model) << "\",\n  \"model\": " << model << ",\n";
    o << "  \"length\": " << d.hull.length << ", \"beam\": " << d.hull.beam << ", \"depth\": " << d.hull.depth
      << ", \"sheerRise\": " << d.hull.sheerRise << ",\n";
    o << "  \"hulls\": " << std::max(d.hull.hulls, 1) << ", \"hullSpacing\": " << d.hull.hullSpacing << ",\n";
    o << "  \"deckY\": " << d.deckY << ", \"liner\": " << d.liner << ", \"cockpit\": [" << d.cockpitAft << ", " << d.cockpitFore
      << "],\n";
    o << "  \"waterline\": " << waterline << ",\n";
    o << "  \"hullColour\": "; v3(d.hullColour); o << ", \"stripeColour\": "; v3(d.stripeColour);
    o << ", \"bottomColour\": "; v3(d.bottomColour); o << ", \"deckColour\": "; v3(d.deckColour); o << ",\n";
    o << "  \"helmSeat\": "; v3(d.helmSeat); o << ", \"standAtHelm\": "; v3(d.standAtHelm); o << ",\n";
    o << "  \"propeller\": "; v3(d.propeller); o << ", \"enginePivot\": "; v3(d.propeller); o << ",\n";
    o << "  \"blocks\": [";
    for (size_t i = 0; i < d.blocks.size(); ++i) {
        o << (i ? ", " : "") << "[";
        v3(d.blocks[i].lo);
        o << ", ";
        v3(d.blocks[i].hi);
        o << "]";
    }
    o << "],\n";
    // Stations: z, chine, sheer (half-widths), keelY, chineY, sheerY, sole height.
    o << "  \"stations\": [\n";
    const int n = 200;
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / float(n);
        const HullModel::Station s = single.station(t);
        o << "    [" << t << ", " << s.z << ", " << s.chine << ", " << s.sheer << ", " << s.keelY << ", " << s.chineY << ", " << s.sheerY
          << ", " << soleAt(s, d.deckY) << "]" << (i < n ? ",\n" : "\n");
    }
    o << "  ]\n}\n";
    return o.str();
}

float boatRestWaterline(int model)
{
    // Solving for the waterline runs the hull sums dozens of times: boat traffic asked for it
    // for every boat on every step (~1 ms a step headless, 5-8 ms a frame on vvslov's PC as
    // "boats before"). It never changes for a model, so it's worked out once.
    static std::mutex lock;
    static std::vector<float> drafts;
    std::lock_guard<std::mutex> hold(lock);
    if (drafts.size() <= size_t(model))
        drafts.resize(size_t(model) + 1, -1.0f);
    float& d = drafts[size_t(model)];
    if (d < 0.0f)
        d = restWaterline(boatCatalogue()[size_t(model)], boatHull(model));
    return d;
}

} // namespace sandbox::water
