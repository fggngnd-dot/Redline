#include "save/Completion.h"

#include "buildings/Collection.h"
#include "hunting/Hunting.h"
#include "places/PlaceCatalog.h"
#include "places/PlaceSystem.h"
#include "story/Missions.h"
#include "story/StoryState.h"
#include "wildlife/Wildlife.h"

#include <algorithm>
#include <map>

namespace sandbox::save {

float Completion::percent() const
{
    float weights = 0.0f, done = 0.0f;
    for (const CompletionCategory& c : categories)
        if (c.total > 0) {
            weights += c.weight;
            done += c.weight * c.fraction();
        }
    return weights > 0.0f ? 100.0f * done / weights : 0.0f;
}

const CompletionCategory* Completion::find(const std::string& id) const
{
    for (const CompletionCategory& c : categories)
        if (c.id == id)
            return &c;
    return nullptr;
}

namespace {

void finish(Completion& out, CompletionCategory c)
{
    c.total = int(c.items.size());
    c.done = int(std::count_if(c.items.begin(), c.items.end(), [](const CompletionItem& i) { return i.done; }));
    if (c.total > 0)
        out.categories.push_back(std::move(c));
}

} // namespace

Completion buildCompletion(const CompletionSources& src)
{
    Completion out;
    const story::StoryState* st = src.story;
    auto flag = [st](const std::string& k) { return st && st->get(k) > 0; };

    // Missions, by kind. Versions of one mission (variant_of) count once:
    // done when any of them is done (the story picks one).
    if (src.missions) {
        struct Kind {
            story::MissionKind kind;
            const char* id;
            const char* name;
            float weight;
        };
        const Kind kinds[] = {
            {story::MissionKind::Story, "story", "Story missions", 40.0f},
            {story::MissionKind::Side, "side", "Side missions", 12.0f},
            {story::MissionKind::Stranger, "strangers", "Strangers", 8.0f},
            {story::MissionKind::Bounty, "bounties", "Bounties", 5.0f},
            {story::MissionKind::Job, "jobs", "Gig jobs tried", 5.0f},
        };
        for (const Kind& k : kinds) {
            CompletionCategory c;
            c.id = k.id;
            c.name = k.name;
            c.weight = k.weight;
            std::map<std::string, size_t> group; // group key -> item index
            for (const story::Mission& m : src.missions->missions()) {
                if (m.kind != k.kind)
                    continue;
                const std::string key = m.variantOf.empty() ? m.id : m.variantOf;
                const bool done = flag("done." + m.id) || flag("jobs." + m.id);
                auto it = group.find(key);
                if (it == group.end()) {
                    CompletionItem item;
                    item.id = "mission." + key;
                    item.name = m.title;
                    item.done = done;
                    if (!m.startMarker.empty()) {
                        item.hasPlace = true;
                        item.place = src.missions->markerPosition(m, m.startMarker);
                    }
                    group[key] = c.items.size();
                    c.items.push_back(item);
                } else {
                    c.items[it->second].done = c.items[it->second].done || done;
                }
            }
            finish(out, std::move(c));
        }
    }

    // Homes: every home that can be bought.
    if (src.places) {
        CompletionCategory c;
        c.id = "homes";
        c.name = "Homes owned";
        c.weight = 10.0f;
        const auto& list = src.places->places();
        for (size_t i = 0; i < list.size(); ++i) {
            const PlaceState& p = list[i];
            if (p.design.id == PlaceId::None || placeInfo(p.design.id).kind != PlaceKind::Home)
                continue;
            CompletionItem item;
            item.id = "home." + std::to_string(i);
            item.name = placeInfo(p.design.id).name;
            item.done = p.owned;
            item.hasPlace = true;
            item.place = {p.design.entrance.x, p.design.entrance.z};
            c.items.push_back(item);
        }
        finish(out, std::move(c));
    }

    // The Collection: Marina Pity's one-off cars. Where an unfound one waits
    // stays a secret (no map place).
    {
        CompletionCategory c;
        c.id = "collection";
        c.name = "The Collection";
        c.weight = 12.0f;
        for (const buildings::OneOff& car : buildings::collection()) {
            CompletionItem item;
            item.id = buildings::collectionKey(car);
            item.done = flag(item.id);
            item.name = item.done ? car.name : "???";
            c.items.push_back(item);
        }
        finish(out, std::move(c));
    }

    // Legendary animals.
    if (src.hunting) {
        CompletionCategory c;
        c.id = "legendary";
        c.name = "Legendary animals";
        c.weight = 8.0f;
        for (int i = 0; i < wildlife::kLegendaryCount; ++i) {
            CompletionItem item;
            item.id = "legendary." + std::to_string(i);
            item.name = wildlife::legendary(i).name;
            item.done = src.hunting->legendaryTaken(i);
            c.items.push_back(item);
        }
        finish(out, std::move(c));
    }
    return out;
}

namespace {
Completion& current()
{
    static Completion c;
    return c;
}
} // namespace

const Completion& completion() { return current(); }

void refreshCompletion(const CompletionSources& src) { current() = buildCompletion(src); }

} // namespace sandbox::save
