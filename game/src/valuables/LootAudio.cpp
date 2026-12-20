#include "valuables/LootAudio.h"

#include <redline/Audio.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::valuables {

using redline::audio::ClipPtr;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

LootAudio::LootAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    m_coin = bank.takes("loot/coin");
    m_coins = bank.takes("loot/coins");
    m_bar = bank.takes("loot/bar");
    m_ring = bank.takes("loot/ring");
    m_chain = bank.takes("loot/chain");
    m_necklace = bank.takes("loot/necklace");
    m_bead = bank.takes("loot/bead");
    m_paper = bank.takes("loot/paper");
    m_bag = bank.takes("loot/bag");
    m_grab = bank.takes("dice/grab");
    m_bills = bank.takes("dice/bills");
}

void LootAudio::play(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, float pitch, float cutoff,
                     const glm::vec3& listener, const glm::vec3& right)
{
    if (takes.empty())
        return;
    auto unit = [&] {
        m_seed = m_seed * 1664525u + 1013904223u;
        return float(m_seed >> 8) / float(1u << 24);
    };
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    const float g = gain / (1.0f + dist * dist * 0.11f); // small things: heard close
    if (dist > 30.0f || g < 0.004f)
        return;
    OneShotVoice::Params p;
    p.gain = g;
    p.pan = dist > 0.5f ? glm::dot(d / dist, right) * 0.75f : 0.0f;
    p.pitch = pitch * (0.93f + 0.14f * unit());
    p.cutoffHz = cutoff / (1.0f + dist / 60.0f);
    p.delay = dist / 343.0f;
    m_device.add(std::make_shared<OneShotVoice>(takes[size_t(unit() * float(takes.size())) % takes.size()], p));
    ++m_played;
}

void LootAudio::update(LootSystem& loot, float dt, const glm::vec3& listener, const glm::vec3& right, bool paused, float muffle)
{
    const std::vector<Clink> clinks = loot.takeClinks();
    const std::vector<LootSystem::PickUp> picks = loot.takePickUps();
    if (paused)
        return;
    m_clock += dt;
    m_recent.erase(std::remove_if(m_recent.begin(), m_recent.end(), [&](const auto& r) { return m_clock - r.second > 0.06f; }),
                   m_recent.end());
    for (const Clink& c : clinks) {
        // One sound per spot per few frames: a settling chain reports dozens of contacts.
        bool near = false;
        for (const auto& r : m_recent)
            near = near || glm::length(r.first - c.position) < 0.05f;
        if (near)
            continue;
        m_recent.push_back({c.position, m_clock});
        // Loudness from the impact's energy, squashed: a tossed coin to a dropped 12 kg bar.
        const float e = 0.5f * c.mass * c.speed * c.speed;
        const float hit = std::clamp(0.08f + 0.35f * std::log10(1.0f + e * 400.0f), 0.05f, 1.0f) * muffle;
        switch (c.family) {
        case Family::Coin:
            play(c.onLoot ? m_coins : m_coin, c.position, 0.8f * hit, 1.0f, 16000.0f, listener, right);
            break;
        case Family::Metal: {
            // Heavier bars knock lower; silver and platinum ring a little more.
            const float pitch = std::clamp(1.25f - 0.12f * std::log2(std::max(c.mass, 0.05f) + 1.0f), 0.7f, 1.4f);
            play(m_bar, c.position, 0.95f * hit, pitch, 9000.0f, listener, right);
            if (c.onLoot)
                play(m_ring, c.position, 0.4f * hit, pitch * 1.1f, 12000.0f, listener, right);
            break;
        }
        case Family::Jewelry:
            if (c.shape == Shape::Chain)
                play(c.mass > 0.004f ? m_chain : m_necklace, c.position, 0.7f * hit, 1.0f, 15000.0f, listener, right);
            else if (c.shape == Shape::Sphere)
                play(m_bead, c.position, 0.6f * hit, 1.1f, 15000.0f, listener, right);
            else
                play(m_coin, c.position, 0.55f * hit, 1.35f, 16000.0f, listener, right); // a ring or watch: a smaller, higher strike
            break;
        case Family::Gem:
            play(m_bead, c.position, 0.45f * hit, c.shape == Shape::Sphere ? 1.05f : 1.4f, 16000.0f, listener, right);
            break;
        case Family::Cash:
        case Family::Paper:
            if (c.mass > 0.05f) // a strap or a brick lands like a book
                play(m_bag, c.position, 0.35f * hit, 1.6f, 7000.0f, listener, right);
            else
                play(m_paper, c.position, 0.35f * hit, 1.0f, 11000.0f, listener, right);
            break;
        case Family::Gadget:
            play(m_bead, c.position, 0.5f * hit, 0.75f, 9000.0f, listener, right);
            break;
        case Family::Bag:
            play(m_bag, c.position, 0.9f * hit, 1.0f, 8000.0f, listener, right);
            break;
        }
    }
    const Catalogue& cat = catalogue();
    for (const LootSystem::PickUp& p : picks) {
        if (p.kind < 0 || p.kind >= cat.count())
            continue;
        const Kind& k = cat.kind(p.kind);
        if (k.family == Family::Cash)
            play(m_bills, p.position, 0.5f * muffle, 0.95f, 11000.0f, listener, right);
        else if (k.family == Family::Coin)
            play(m_coin, p.position, 0.25f * muffle, 1.2f, 14000.0f, listener, right);
        else if (k.family == Family::Paper)
            play(m_paper, p.position, 0.3f * muffle, 1.2f, 11000.0f, listener, right);
        else if (k.family == Family::Bag)
            play(m_bag, p.position, 0.35f * muffle, 1.3f, 8000.0f, listener, right);
        else
            play(m_grab, p.position, 0.45f * muffle, 1.1f, 14000.0f, listener, right);
    }
}

} // namespace sandbox::valuables
