#include "valuables/LootView.h"

#include <redline/Textures.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::valuables {

using redline::Rgba;

LootView::LootView(Catalogue& catalogue) : m_catalogue(catalogue) {}
LootView::~LootView() = default;

void LootView::loadHud()
{
    m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

float LootView::drawDistance(Family f)
{
    switch (f) {
    case Family::Gem: case Family::Coin: case Family::Jewelry: return 22.0f;
    case Family::Cash: case Family::Paper: case Family::Gadget: return 35.0f;
    case Family::Metal: return 50.0f;
    case Family::Bag: return 90.0f;
    }
    return 40.0f;
}

const redline::Mesh* LootView::mesh(int kind)
{
    if (kind < 0 || kind >= m_catalogue.count())
        return nullptr;
    if (m_meshes.size() < size_t(m_catalogue.count())) {
        m_meshes.resize(size_t(m_catalogue.count()));
        m_tried.resize(size_t(m_catalogue.count()), 0);
    }
    if (!m_tried[size_t(kind)]) {
        m_tried[size_t(kind)] = 1;
        const redline::MeshData data = m_catalogue.meshFor(kind);
        if (!data.empty())
            m_meshes[size_t(kind)] = std::make_unique<redline::Mesh>(data);
    }
    return m_meshes[size_t(kind)].get();
}

void LootView::draw(const LootSystem& loot, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    for (const LootItem& it : loot.items()) {
        if (!it.alive)
            continue;
        const Kind& k = m_catalogue.kind(it.kind);
        if (glm::length(it.pose.position - viewPos) > drawDistance(k.family))
            continue;
        const redline::Mesh* m = mesh(it.kind);
        if (!m)
            continue;
        if (k.shape == Shape::Chain && it.links.size() > 1) {
            // Each physics link carries a few real links (or pearls) along its length.
            const float seg = k.size.z / float(it.links.size());
            const float pitch = std::max(k.size.x, 0.002f);
            const int per = std::max(1, int(std::lround(seg / pitch)));
            int n = 0;
            for (const Pose& l : it.links) {
                const glm::mat3 r = glm::mat3_cast(l.rotation);
                for (int j = 0; j < per; ++j, ++n) {
                    redline::MeshInstance inst;
                    inst.mesh = m;
                    // Curb links are twisted to lie flat, each the other way up from the
                    // last so they nest (a quarter turn would be a cable chain).
                    inst.rotation = n % 2 ? r * glm::mat3_cast(glm::angleAxis(3.14159265f, glm::vec3(0, 0, 1))) : r;
                    inst.position = l.position + r * glm::vec3(0.0f, 0.0f, (float(j) + 0.5f) * seg / float(per) - seg * 0.5f);
                    out.push_back(inst);
                }
            }
            continue;
        }
        redline::MeshInstance inst;
        inst.mesh = m;
        inst.rotation = glm::mat3_cast(it.pose.rotation);
        if (k.family == Family::Bag)
            inst.rotation = inst.rotation * bagShape(loot.bagFill({it.kind, it.contents}));
        inst.position = it.pose.position;
        out.push_back(inst);
    }
}

namespace {

glm::vec3 flatDir(float yaw) { return {std::sin(yaw), 0.0f, std::cos(yaw)}; }

} // namespace

glm::mat3 LootView::bagShape(float fill)
{
    // The model is a full duffel; empty, the sides fall in and it slumps.
    const float f = std::clamp(fill, 0.0f, 1.0f);
    const float sag = 0.55f + 0.45f * std::sqrt(f);
    return glm::mat3(glm::vec3(0.9f + 0.1f * f, 0, 0), glm::vec3(0, sag, 0), glm::vec3(0, 0, 1.0f));
}

void LootView::drawCarried(const LootSystem& loot, const CarryPose& pose, float dt, std::vector<redline::MeshInstance>& out)
{
    const auto& bags = loot.bags();
    for (int i = 0; i < LootSystem::kMaxBags; ++i) {
        Swing& s = m_swing[i];
        if (!pose.show || i >= int(bags.size())) {
            s.live = false;
            continue;
        }
        const StashBag& b = bags[size_t(i)];
        const redline::Mesh* m = mesh(b.kind);
        if (!m)
            continue;
        const Kind& k = m_catalogue.kind(b.kind);
        const float fill = loot.bagFill(b);
        const float height = k.size.y * (0.55f + 0.45f * std::sqrt(fill));
        const glm::vec3 fwd = flatDir(pose.yaw), left(fwd.z, 0.0f, -fwd.x);
        const glm::mat3 chest = glm::mat3_cast(pose.chestRotation);
        // Where it hangs from, and how far below that its middle sits.
        glm::vec3 pivot;
        float drop;
        if (i == 0) {
            // Across the back: the strap over the right shoulder holds it at the left hip,
            // the bag's back against his.
            pivot = pose.chest + chest * glm::vec3(0.10f, 0.05f, -0.20f);
            drop = 0.16f + 0.5f * height;
        } else {
            pivot = pose.rightHandBusy ? pose.handL : pose.handR;
            drop = 0.11f + 0.5f * height; // the gripped handles, then half the bag
        }
        // A damped pendulum (Verlet): gravity pulls the middle down, the strap or the
        // handles hold it at `drop` from the pivot, air and the cloth's give damp it.
        const glm::vec3 rest = pivot - glm::vec3(0.0f, drop, 0.0f);
        if (!s.live || glm::length(s.bob - rest) > 1.5f) {
            s.bob = s.last = rest;
            s.live = true;
        }
        const float h = std::clamp(dt, 0.0f, 1.0f / 20.0f);
        const float damp = i == 0 ? 0.80f : 0.94f; // the back bag rubs on him: it settles fast
        const glm::vec3 next = s.bob + (s.bob - s.last) * damp + glm::vec3(0.0f, -9.81f, 0.0f) * h * h;
        s.last = s.bob;
        s.bob = next;
        const glm::vec3 d = s.bob - pivot;
        const float len = glm::length(d);
        s.bob = pivot + (len > 1e-4f ? d / len : glm::vec3(0, -1, 0)) * drop;
        if (i == 0) {
            // His back is in the way: it can swing out behind him but not into him.
            const float into = glm::dot(s.bob - pivot, fwd);
            if (into > -0.02f)
                s.bob -= fwd * (into + 0.02f);
        } else {
            // Held at his side, clear of the leg.
            const glm::vec3 outward = pose.rightHandBusy ? left : -left;
            const float into = glm::dot(s.bob - pivot, -outward);
            if (into > 0.0f)
                s.bob += outward * into;
        }
        // Its up is along the strap or handles; its length runs along his facing (in hand)
        // or across his back (slung).
        const glm::vec3 up = glm::normalize(pivot - s.bob);
        glm::vec3 along = i == 0 ? left : fwd;
        along = glm::normalize(along - up * glm::dot(along, up));
        const glm::vec3 side = glm::cross(up, along);
        redline::MeshInstance inst;
        inst.mesh = m;
        inst.rotation = glm::mat3(side, up, along) * bagShape(fill);
        inst.position = s.bob;
        out.push_back(inst);
    }
}


void LootView::drawHud(const LootSystem& loot, redline::Renderer& renderer, glm::ivec2 size, bool hidden, bool otherPrompt,
                       const VehicleStash* stash)
{
    if (hidden || size.x <= 0)
        return;
    m_hud.begin(m_scratch);
    const float W = float(size.x), H = float(size.y);
    const float u = H / 1080.0f;
    const Rgba gold{0.95f, 0.78f, 0.25f, 1.0f};
    if (!loot.prompt().empty() && !otherPrompt) {
        const float baseY = H - 150.0f * u;
        const float tw = std::max(m_hud.textWidth(loot.prompt(), 34.0f * u), m_hud.textWidth(loot.detail(), 24.0f * u));
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 40.0f * u}, {tw + 44.0f * u, 84.0f * u}, Rgba::black(0.55f));
        m_hud.text(loot.prompt(), {W * 0.5f, baseY}, 34.0f * u, Rgba::white(), redline::TextAlign::Center);
        m_hud.text(loot.detail(), {W * 0.5f, baseY + 32.0f * u}, 24.0f * u, gold, redline::TextAlign::Center);
    }
    if (loot.prompt().empty() && !extraPrompt.empty() && !otherPrompt) {
        const float baseY = H - 150.0f * u;
        const float tw = std::max(m_hud.textWidth(extraPrompt, 34.0f * u), m_hud.textWidth(extraDetail, 24.0f * u));
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 40.0f * u}, {tw + 44.0f * u, 84.0f * u}, Rgba::black(0.55f));
        m_hud.text(extraPrompt, {W * 0.5f, baseY}, 34.0f * u, Rgba::white(), redline::TextAlign::Center);
        m_hud.text(extraDetail, {W * 0.5f, baseY + 32.0f * u}, 24.0f * u, gold, redline::TextAlign::Center);
    }
    if (!extraMessage.empty() && (loot.message().empty() || loot.messageAge() >= 4.0f))
        m_hud.shadowedText(extraMessage, {W * 0.5f, H - 270.0f * u}, 30.0f * u, Rgba::white(), redline::TextAlign::Center);
    if (!loot.message().empty() && loot.messageAge() < 4.0f) {
        const float a = std::clamp(4.0f - loot.messageAge(), 0.0f, 1.0f);
        m_hud.shadowedText(loot.message(), {W * 0.5f, H - 270.0f * u}, 30.0f * u, Rgba::white(a), redline::TextAlign::Center);
    }
    // The trunk's list, beside the car (valuables/VehicleStash.h), or its prompt.
    if (stash && stash->open() && !otherPrompt) {
        const auto& rows = stash->rows();
        const float x = W * 0.5f + 140.0f * u, rowH = 46.0f * u;
        float y = H * 0.5f - rowH * float(rows.size()) * 0.5f;
        m_hud.shadowedText(stash->header(), {x, y - 18.0f * u}, 24.0f * u, gold, redline::TextAlign::Left);
        y += 6.0f * u;
        for (size_t i = 0; i < rows.size(); ++i) {
            const bool sel = int(i) == stash->selected();
            const float w = 420.0f * u;
            m_hud.rect({x, y}, {w, rowH - 6.0f * u}, sel ? Rgba{0.95f, 0.95f, 0.95f, 0.92f} : Rgba::black(0.6f));
            const Rgba ink = sel ? Rgba{0.05f, 0.05f, 0.06f, 1.0f} : Rgba::white();
            m_hud.text(rows[i].label, {x + 14.0f * u, y + 30.0f * u}, 28.0f * u, ink, redline::TextAlign::Left);
            if (!rows[i].detail.empty())
                m_hud.text(rows[i].detail, {x + w - 12.0f * u, y + 28.0f * u}, 20.0f * u,
                           sel ? Rgba{0.3f, 0.3f, 0.32f, 1.0f} : Rgba::white(0.7f), redline::TextAlign::Right);
            y += rowH;
        }
        m_hud.shadowedText("UP / DOWN  choose     E  select     walk away  close", {x, y + 22.0f * u}, 20.0f * u, Rgba::white(0.75f),
                           redline::TextAlign::Left);
    } else if (stash && !stash->prompt().empty() && loot.prompt().empty() && extraPrompt.empty() && !otherPrompt) {
        const float baseY = H - 150.0f * u;
        const float tw = m_hud.textWidth(stash->prompt(), 34.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 40.0f * u}, {tw + 44.0f * u, 60.0f * u}, Rgba::black(0.55f));
        m_hud.text(stash->prompt(), {W * 0.5f, baseY}, 34.0f * u, Rgba::white(), redline::TextAlign::Center);
    }
    if (stash && !stash->message().empty() && stash->messageAge() < 4.0f) {
        const float a = std::clamp(4.0f - stash->messageAge(), 0.0f, 1.0f);
        m_hud.shadowedText(stash->message(), {W * 0.5f, H - 300.0f * u}, 30.0f * u, Rgba::white(a), redline::TextAlign::Center);
    }
    // The stash-bag card, bottom right, while you've got a bag: the one in hand, how full,
    // what's in it by kind; the one on your back above it. Then what's in your pockets.
    const float cx = W - 40.0f * u;
    float cy = H - 120.0f * u;
    if (!loot.pockets().empty()) {
        long long v = 0;
        for (const Carried& c : loot.pockets())
            v += m_catalogue.kind(c.kind).value;
        char line[128];
        std::snprintf(line, sizeof line, "POCKETS  %s  -  %zu %s", money(v).c_str(), loot.pockets().size(),
                      loot.pockets().size() == 1 ? "thing" : "things");
        m_hud.shadowedText(line, {cx, cy + 4.0f * u}, 22.0f * u, Rgba::white(0.85f), redline::TextAlign::Right);
    }
    if (!loot.pockets().empty() || loot.hasBag()) {
        char line[128];
        std::snprintf(line, sizeof line, "ALL OF IT  %s  -  A FENCE PAYS %s", money(loot.haulValue()).c_str(), money(loot.fenceValue()).c_str());
        m_hud.shadowedText(line, {cx, cy + 30.0f * u}, 22.0f * u, gold, redline::TextAlign::Right);
        cy -= loot.pockets().empty() ? 0.0f : 26.0f * u;
    }
    const auto& bags = loot.bags();
    for (int i = int(bags.size()) - 1; i >= 0; --i) {
        const StashBag& b = bags[size_t(i)];
        const bool inHand = i == int(bags.size()) - 1;
        const std::vector<BagLine> lines = loot.bagLines(b);
        const float cardW = 330.0f * u;
        const int shown = inHand ? std::min<int>(int(lines.size()), 4) : 0;
        const float cardH = 86.0f * u + float(shown) * 26.0f * u;
        cy -= cardH + 8.0f * u;
        m_hud.rect({cx - cardW, cy}, {cardW, cardH}, Rgba::black(0.55f));
        m_hud.text("STASH BAG", {cx - cardW + 14.0f * u, cy + 30.0f * u}, 26.0f * u, Rgba::white(), redline::TextAlign::Left);
        m_hud.text(inHand ? "IN HAND" : "ON YOUR BACK", {cx - 14.0f * u, cy + 30.0f * u}, 20.0f * u, Rgba::white(0.7f),
                   redline::TextAlign::Right);
        // How full: by volume or weight, whichever's nearer the limit.
        const float fill = loot.bagFill(b);
        m_hud.rect({cx - cardW + 14.0f * u, cy + 40.0f * u}, {cardW - 28.0f * u, 6.0f * u}, Rgba::white(0.18f));
        m_hud.rect({cx - cardW + 14.0f * u, cy + 40.0f * u}, {(cardW - 28.0f * u) * fill, 6.0f * u},
                   fill > 0.97f ? Rgba{0.95f, 0.35f, 0.25f, 1.0f} : gold);
        char kg[48];
        std::snprintf(kg, sizeof kg, "%.1f kg", double(loot.bagKg(b)));
        m_hud.text(money(loot.bagValue(b)), {cx - cardW + 14.0f * u, cy + 72.0f * u}, 26.0f * u, gold, redline::TextAlign::Left);
        m_hud.text(kg, {cx - 14.0f * u, cy + 72.0f * u}, 20.0f * u, Rgba::white(0.7f), redline::TextAlign::Right);
        for (int j = 0; j < shown; ++j) {
            const float ly = cy + 98.0f * u + float(j) * 26.0f * u;
            m_hud.text(lines[size_t(j)].label, {cx - cardW + 14.0f * u, ly}, 20.0f * u, Rgba::white(0.85f), redline::TextAlign::Left);
            m_hud.text(money(lines[size_t(j)].value), {cx - 14.0f * u, ly}, 20.0f * u, Rgba::white(0.85f), redline::TextAlign::Right);
        }
    }
    renderer.overlay.insert(renderer.overlay.end(), m_scratch.begin(), m_scratch.end());
}

} // namespace sandbox::valuables
