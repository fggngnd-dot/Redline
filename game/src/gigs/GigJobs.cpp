#include "gigs/GigJobs.h"

#include "Simulation.h"
#include "story/Missions.h"
#include "story/StoryState.h"

#include <cmath>

namespace sandbox::gigs {

std::vector<int> jobsFor(const story::MissionSystem& missions, const story::StoryState& story, App app)
{
    std::vector<int> out;
    for (int i : missions.phoneJobs(story)) {
        App a;
        if (appFromName(missions.missions()[size_t(i)].app, a) && a == app)
            out.push_back(i);
    }
    return out;
}

void describe(Offer& o, glm::vec2 teo)
{
    const story::Marker* first = nullptr;
    const story::Marker* last = nullptr;
    int stops = 0;
    for (const story::Marker& k : o.run.markers) {
        if (k.category < 0)
            continue;
        if (!first)
            first = &k;
        last = &k;
        if (k.id.rfind("stop", 0) == 0)
            ++stops;
    }
    o.stops = std::max(1, stops);
    if (!first)
        return;
    o.pickupAt = first->at;
    o.dropAt = last->at;
    o.pickup = first->name;
    o.drop = stops > 1 ? std::to_string(stops) + " stops" : last->name;
    // Along the streets: the grid's blocks, not a crow's line; a route through
    // every stop in order.
    auto blocks = [](glm::vec2 a, glm::vec2 b) { return std::abs(a.x - b.x) + std::abs(a.y - b.y); };
    float metres = 0.0f;
    glm::vec2 at = first->at;
    for (const story::Marker& k : o.run.markers)
        if (k.category >= 0 && &k != first) {
            metres += blocks(at, k.at);
            at = k.at;
        }
    o.metres = metres;
    o.toPickup = blocks(teo, first->at);
}

bool rollOffer(story::MissionSystem& missions, Simulation& sim, const story::StoryState& story, App app, Offer& out,
               std::mt19937& rng)
{
    const std::vector<int> jobs = jobsFor(missions, story, app);
    if (jobs.empty())
        return false;
    // Weighted: everyday jobs come up often, the odd ones now and then (Mission::weight).
    float total = 0.0f;
    for (int j : jobs)
        total += missions.missions()[size_t(j)].weight;
    float pick = std::uniform_real_distribution<float>(0.0f, total)(rng);
    int chosen = jobs.back();
    for (int j : jobs) {
        pick -= missions.missions()[size_t(j)].weight;
        if (pick < 0.0f) {
            chosen = j;
            break;
        }
    }
    const story::Mission& m = missions.missions()[size_t(chosen)];
    if (!missions.preview(sim, m.id, out.run))
        return false;
    const glm::vec3 me = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
    describe(out, {me.x, me.z});
    // The customer: the job's first stranger (a random-named cast member).
    out.customer.clear();
    for (const story::CastMember& c : m.cast)
        if (c.randomName) {
            out.customer = out.run.name(c.id);
            break;
        }
    if (out.customer.empty()) // a rider with a name of their own (a regular: Mabel)
        for (const story::CastMember& c : m.cast)
            if (c.id == "fare")
                out.customer = c.name;
    if (app == App::RideLine && !out.customer.empty())
        out.pickup = out.customer + " at " + out.pickup;
    // Nowhere sensible (all markers fell back on Teo): no offer.
    return out.metres > 50.0f;
}

} // namespace sandbox::gigs
