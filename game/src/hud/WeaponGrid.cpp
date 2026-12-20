#include "hud/WeaponGrid.h"

#include "combat/Combat.h"
#include "ui/Theme.h"

#include <redline/Renderer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::hud {

using combat::WeaponId;
using redline::Rgba;
using redline::TextAlign;

namespace {

constexpr float kPi = 3.14159265f;

float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// Weapon names gold, equipment teal (as the reference does), the rest white.
const Rgba kGold{1.0f, 0.80f, 0.36f, 1.0f};
const Rgba kTeal{0.36f, 0.88f, 0.84f, 1.0f};
const Rgba kRed{0.86f, 0.13f, 0.16f, 1.0f};

std::string upper(std::string s)
{
    for (char& c : s)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

int itemOrder(GridSlot s)
{
    // Pocket items read like a page: top-left, top, top-right, left, right, then the bottom row.
    static const int order[kGridSlots] = {1, 2, 4, 7, 6, 5, 3, 0};
    const int i = int(s);
    return i >= 0 && i < kGridSlots ? order[i] : 0;
}

std::string itemLabel(const std::string& name)
{
    // "QuitSmart Patches (7)": the pack size is the shop's business; the grid shows how many are left.
    const size_t open = name.rfind(" (");
    return open != std::string::npos && name.back() == ')' ? name.substr(0, open) : name;
}

const char* slotName(GridSlot s)
{
    switch (s) {
    case GridSlot::Handgun: return "HANDGUNS";
    case GridSlot::Smg: return "SMGS";
    case GridSlot::Unarmed: return "UNARMED";
    case GridSlot::Equipment: return "EQUIPMENT";
    case GridSlot::Heavy: return "HEAVY";
    case GridSlot::Melee: return "MELEE";
    case GridSlot::Longarm: return "LONGARMS";
    case GridSlot::Throwable: return "THROWABLES";
    default: return "";
    }
}

const char* slotSingular(GridSlot s)
{
    switch (s) {
    case GridSlot::Handgun: return "HANDGUN";
    case GridSlot::Smg: return "SMG";
    case GridSlot::Unarmed: return "UNARMED";
    case GridSlot::Equipment: return "EQUIPMENT";
    case GridSlot::Heavy: return "HEAVY WEAPON";
    case GridSlot::Melee: return "MELEE";
    case GridSlot::Longarm: return "LONGARM";
    case GridSlot::Throwable: return "THROWABLE";
    default: return "";
    }
}

GridSlot slotOf(WeaponId id)
{
    switch (id) {
    case WeaponId::Fists: return GridSlot::Unarmed;
    case WeaponId::Knife:
    case WeaponId::Bat: return GridSlot::Melee;
    case WeaponId::Pistol: return GridSlot::Handgun;
    case WeaponId::Smg: return GridSlot::Smg;
    case WeaponId::Rifle:
    case WeaponId::Shotgun:
    case WeaponId::HuntingRifle:
    case WeaponId::Bow: return GridSlot::Longarm;
    case WeaponId::Grenade:
    case WeaponId::Sticky: return GridSlot::Throwable;
    case WeaponId::Rocket: return GridSlot::Heavy;
    default: return GridSlot::Unarmed;
    }
}

const char* weaponKind(WeaponId id)
{
    switch (id) {
    case WeaponId::Fists: return "UNARMED";
    case WeaponId::Knife: return "FOLDING KNIFE";
    case WeaponId::Bat: return "BASEBALL BAT";
    case WeaponId::Pistol: return "HANDGUN";
    case WeaponId::Smg: return "SUBMACHINE GUN";
    case WeaponId::Rifle: return "ASSAULT RIFLE";
    case WeaponId::Shotgun: return "PUMP SHOTGUN";
    case WeaponId::HuntingRifle: return "HUNTING RIFLE";
    case WeaponId::Bow: return "COMPOUND BOW";
    case WeaponId::Grenade: return "FRAG GRENADE";
    case WeaponId::Sticky: return "PLASTIC CHARGE";
    case WeaponId::Rocket: return "ROCKET LAUNCHER";
    default: return "";
    }
}

glm::ivec2 slotCell(GridSlot s)
{
    static const glm::ivec2 cells[kGridSlots] = {{1, 0}, {2, 0}, {2, 1}, {2, 2}, {1, 2}, {0, 2}, {0, 1}, {0, 0}};
    const int i = int(s);
    return i >= 0 && i < kGridSlots ? cells[i] : glm::ivec2(1, 1);
}

int slotToward(glm::vec2 dir, float deadZone)
{
    if (glm::length(dir) <= deadZone)
        return -1;
    // 0 at the top, going clockwise (screen y is down).
    float a = std::atan2(dir.x, -dir.y);
    if (a < 0.0f)
        a += 2.0f * kPi;
    return int(std::floor(a / (kPi / 4.0f) + 0.5f)) % kGridSlots;
}

GridStats weaponStats(WeaponId id)
{
    const combat::WeaponInfo& w = combat::weaponInfo(id);
    GridStats st;
    const bool melee = w.magazine == 0;
    const bool thrown = combat::isThrown(id);
    // Damage: one trigger pull (every pellet), on a root scale so a pistol isn't a sliver.
    float hit = w.damage * float(std::max(1, w.pellets));
    if (combat::isExplosive(id))
        hit = id == WeaponId::Rocket ? 160.0f : id == WeaponId::Sticky ? 150.0f : 135.0f; // the blast's, in person terms
    st.damage = std::clamp(std::sqrt(hit / 160.0f), 0.05f, 1.0f);
    // Accuracy: the aimed cone; melee by how quick the swing lands, thrown things are a lob.
    if (melee)
        st.accuracy = std::clamp(1.0f - w.swingSeconds * 0.5f, 0.1f, 1.0f);
    else if (thrown)
        st.accuracy = 0.45f;
    else
        st.accuracy = std::clamp(1.0f - w.spreadAimed / 4.0f, 0.15f, 1.0f);
    // Handling: a whole reload and the kick per shot (melee: the swing time).
    if (melee)
        st.handling = std::clamp(1.0f - w.swingSeconds * 0.45f, 0.1f, 1.0f);
    else if (thrown)
        st.handling = 0.7f;
    else {
        const float reload = w.reloadSeconds * (w.reloadsByShell ? float(w.magazine) : 1.0f);
        st.handling = std::clamp(1.0f - 0.5f * std::min(reload / 6.0f, 1.0f) - 0.5f * std::min(w.recoilPitch / 6.0f, 1.0f), 0.1f, 1.0f);
    }
    // Range on a root scale up to the rocket's 920 m; melee by its reach.
    st.range = w.range > 0.0f ? std::clamp(std::sqrt(w.range / 920.0f), 0.05f, 1.0f) : std::clamp(w.reach / 8.0f, 0.05f, 1.0f);
    st.mods = 0.0f; // no attachments yet
    return st;
}

GridHands handsOf(const combat::Combat& combat)
{
    GridHands h;
    for (int i = 0; i < combat::kWeaponCount; ++i) {
        const WeaponId id = WeaponId(i);
        h.owned[i] = combat.owned(id) || id == WeaponId::Fists;
        h.magazine[i] = combat.magazine(id);
        h.spare[i] = combat.spare(id);
    }
    h.current = int(combat.current());
    return h;
}

// ---------------------------------------------------------------------------

void WeaponGrid::rebuild(const GridHands& hands, const std::vector<GearEntry>& gear)
{
    for (auto& e : m_entries)
        e.clear();
    for (int i = 0; i < combat::kWeaponCount; ++i) {
        const WeaponId id = WeaponId(i);
        if (!hands.owned[i] && id != WeaponId::Fists)
            continue;
        Entry e;
        e.weapon = i;
        e.name = upper(combat::weaponInfo(id).name);
        e.kind = weaponKind(id);
        e.owned = true;
        m_entries[size_t(slotOf(id))].push_back(e);
    }
    for (size_t g = 0; g < gear.size(); ++g) {
        if (!gear[g].owned)
            continue;
        Entry e;
        e.gear = int(g);
        e.name = upper(gear[g].name);
        e.kind = upper(gear[g].category.empty() ? std::string("EQUIPMENT") : gear[g].category);
        e.owned = true;
        m_entries[size_t(GridSlot::Equipment)].push_back(e);
    }
    for (int s = 0; s < kGridSlots; ++s) {
        const int n = int(m_entries[s].size());
        m_chosen[s] = n > 0 ? std::clamp(m_chosen[s], 0, n - 1) : 0;
    }
}

const WeaponGrid::Entry* WeaponGrid::hoveredEntry() const
{
    if (m_hover < 0 || m_tab != Tab::Weapons)
        return nullptr;
    const auto& list = m_entries[size_t(m_hover)];
    if (list.empty())
        return nullptr;
    return &list[size_t(std::clamp(m_chosen[m_hover], 0, int(list.size()) - 1))];
}

void WeaponGrid::close()
{
    m_open = false;
}

WeaponGrid::Result WeaponGrid::update(const Input& in, const GridHands& hands, const std::vector<GearEntry>& gear,
                                      const std::vector<ItemEntry>& items, float realDt)
{
    Result r;
    const float dt = std::max(0.0f, realDt);
    m_time += dt;
    m_itemFlashAge += dt;
    const auto take = [&](const Entry* e) {
        if (!e || !e->owned)
            return;
        if (e->weapon >= 0)
            r.selectWeapon = e->weapon;
        else if (e->gear >= 0 && e->gear < int(gear.size()))
            r.equipGear = gear[size_t(e->gear)].id;
    };

    if (in.held && !m_open) {
        m_open = true;
        m_tab = Tab::Weapons;
        m_cursor = glm::vec2(0.0f);
        m_itemPage = 0;
        rebuild(hands, gear);
        // Start out pointing at what's in your hands.
        const GridSlot cur = slotOf(WeaponId(hands.current));
        m_hover = int(cur);
        const auto& list = m_entries[size_t(cur)];
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].weapon == int(WeaponId(hands.current)))
                m_chosen[size_t(cur)] = int(i);
        m_cardFor = -2;
    } else if (!in.held && m_open) {
        // Letting go takes out whatever is pointed at.
        if (m_tab == Tab::Weapons)
            take(hoveredEntry());
        m_open = false;
    }

    if (m_open) {
        rebuild(hands, gear);
        m_cursor += in.mouse;
        const float len = glm::length(m_cursor);
        if (len > kReach)
            m_cursor *= kReach / len;
        if (glm::length(in.stick) > 0.35f)
            m_cursor = in.stick * kReach;
        const int toward = slotToward(m_cursor, kDeadZone);
        if (toward >= 0)
            m_hover = toward;
        if (in.switchTab) {
            m_tab = m_tab == Tab::Weapons ? Tab::Items : Tab::Weapons;
            m_itemPage = 0;
        }
        const int pages = std::max(1, (int(items.size()) + kGridSlots - 1) / kGridSlots);
        if (in.cycle != 0) {
            if (m_tab == Tab::Weapons && m_hover >= 0) {
                const int n = int(m_entries[m_hover].size());
                if (n > 1)
                    m_chosen[m_hover] = ((m_chosen[m_hover] + in.cycle) % n + n) % n;
            } else if (m_tab == Tab::Items) {
                m_itemPage = std::clamp(m_itemPage + in.cycle, 0, pages - 1);
            }
        }
        m_itemPage = std::clamp(m_itemPage, 0, pages - 1);
        if (in.click) {
            if (m_tab == Tab::Weapons) {
                take(hoveredEntry());
            } else if (m_hover >= 0) {
                const size_t k = size_t(m_itemPage * kGridSlots + itemOrder(GridSlot(m_hover)));
                if (k < items.size() && items[k].count > 0) {
                    r.useItem = items[k].id;
                    m_itemFlash = upper(itemLabel(items[k].name));
                    m_itemFlashAge = 0.0f;
                }
            }
        }
        if (in.drop && m_tab == Tab::Weapons) {
            const Entry* e = hoveredEntry();
            if (e && e->weapon > 0) // never your fists
                r.dropWeapon = e->weapon;
        }
    }

    // Eases: the grid fades in fast, the world's speed takes kRampIn to come down.
    m_shown = m_open ? std::min(1.0f, m_shown + dt / 0.15f) : std::max(0.0f, m_shown - dt / 0.2f);
    m_slow = m_open ? std::min(1.0f, m_slow + dt / kRampIn) : std::max(0.0f, m_slow - dt / kRampOut);
    // The stat card slides in once something is pointed at, again for each new thing.
    const Entry* e = hoveredEntry();
    const int key = e ? (e->weapon >= 0 ? e->weapon : 100 + e->gear) : -1;
    if (key != m_cardFor) {
        m_cardFor = key;
        m_cardSince = 0.0f;
    }
    m_cardSince += dt;
    m_card = e && m_open ? std::min(1.0f, m_card + dt / 0.18f) : std::max(0.0f, m_card - dt / 0.12f);
    return r;
}

float WeaponGrid::timeScale() const
{
    return 1.0f + (kSlowTo - 1.0f) * smooth01(m_slow);
}

// ---------------------------------------------------------------------------
// Drawing

void WeaponGrid::loadFonts()
{
    ui::theme::bakeMenuFonts(m_canvas);
    m_ready = m_canvas.capHeight(20.0f) > 0.0f;
}

void WeaponGrid::roundRect(glm::vec2 p, glm::vec2 size, float r, Rgba col)
{
    r = std::min(r, std::min(size.x, size.y) * 0.5f);
    m_canvas.rect({p.x + r, p.y}, {size.x - 2.0f * r, size.y}, col);
    m_canvas.rect({p.x, p.y + r}, {r, size.y - 2.0f * r}, col);
    m_canvas.rect({p.x + size.x - r, p.y + r}, {r, size.y - 2.0f * r}, col);
    m_canvas.arc({p.x + r, p.y + r}, 0.0f, r, kPi, kPi * 1.5f, col, 6);
    m_canvas.arc({p.x + size.x - r, p.y + r}, 0.0f, r, kPi * 1.5f, kPi * 2.0f, col, 6);
    m_canvas.arc({p.x + size.x - r, p.y + size.y - r}, 0.0f, r, 0.0f, kPi * 0.5f, col, 6);
    m_canvas.arc({p.x + r, p.y + size.y - r}, 0.0f, r, kPi * 0.5f, kPi, col, 6);
}

// Flat side-on silhouettes, muzzle to the right, about 100 x 50 units.
void WeaponGrid::weaponIcon(WeaponId id, glm::vec2 c, float u, Rgba col)
{
    auto& k = m_canvas;
    const auto R = [&](float x, float y, float w, float h) { k.rect(c + glm::vec2(x, y) * u, glm::vec2(w, h) * u, col); };
    const auto L = [&](float x0, float y0, float x1, float y1, float w) { k.line(c + glm::vec2(x0, y0) * u, c + glm::vec2(x1, y1) * u, w * u, col); };
    const auto Q = [&](glm::vec2 a, glm::vec2 b, glm::vec2 cc, glm::vec2 d) { k.quad(c + a * u, c + b * u, c + cc * u, c + d * u, col); };
    switch (id) {
    case WeaponId::Fists: { // a closed fist seen from the front: four knuckles, the thumb across, the wrist
        const Rgba cut = Rgba::black(col.a * 0.55f);
        for (int i = 0; i < 4; ++i)
            roundRect(c + glm::vec2(-22.0f + float(i) * 11.0f, -24.0f) * u, glm::vec2(10.0f, 22.0f) * u, 4.5f * u, col);
        roundRect(c + glm::vec2(-22.0f, -10.0f) * u, glm::vec2(43.0f, 26.0f) * u, 6.0f * u, col);
        for (int i = 1; i < 4; ++i) // the gaps between the fingers
            k.rect(c + glm::vec2(-22.0f + float(i) * 11.0f - 1.0f, -22.0f) * u, glm::vec2(1.2f, 12.0f) * u, cut);
        Q({-24, -2}, {6, -4}, {8, 4}, {-22, 8});                  // thumb across the fingers
        k.line(c + glm::vec2(-22.0f, 8.0f) * u, c + glm::vec2(7.0f, 4.0f) * u, 1.2f * u, cut);
        roundRect(c + glm::vec2(-16.0f, 14.0f) * u, glm::vec2(30.0f, 14.0f) * u, 3.0f * u, col); // wrist
        break;
    }
    case WeaponId::Knife:
        R(-44, -4, 34, 10);                                   // handle
        R(-12, -8, 4, 18);                                    // guard
        Q({-8, -5}, {34, -5}, {46, 3}, {-8, 5});              // blade
        break;
    case WeaponId::Bat:
        Q({-50, -2.5f}, {-10, -4}, {44, -7}, {44, 7});
        Q({-50, -2.5f}, {44, 7}, {-10, 4}, {-50, 2.5f});
        k.disc(c + glm::vec2(44.0f, 0.0f) * u, 7.0f * u, col);
        R(-54, -4, 5, 8);                                     // knob
        break;
    case WeaponId::Pistol:
        R(-26, -14, 52, 11);                                  // slide
        R(-22, -3, 40, 6);                                    // frame
        Q({-24, 2}, {-8, 2}, {-14, 26}, {-28, 24});           // grip
        L(-6, 4, 2, 12, 2.5f);                                // trigger guard
        L(2, 12, 6, 3, 2.5f);
        break;
    case WeaponId::Smg:
        R(-28, -12, 60, 13);                                  // receiver
        R(32, -8, 10, 5);                                     // barrel
        Q({-10, 1}, {0, 1}, {-2, 24}, {-12, 24});             // grip
        R(6, 1, 8, 26);                                       // magazine
        L(-28, -8, -48, -4, 3);                               // folded stock
        L(-48, -4, -46, 8, 3);
        break;
    case WeaponId::Rifle:
        R(-30, -10, 56, 11);                                  // receiver
        R(26, -8, 26, 5);                                     // barrel
        R(14, -12, 16, 5);                                    // handguard top
        Q({-8, 1}, {6, 1}, {14, 26}, {2, 28});                // curved magazine
        Q({-22, 1}, {-14, 1}, {-18, 18}, {-26, 18});          // grip
        Q({-30, -10}, {-30, 3}, {-56, 8}, {-56, -6});         // stock
        break;
    case WeaponId::Shotgun:
        R(-24, -8, 76, 6);                                    // barrel
        R(-4, -2, 34, 7);                                     // pump
        R(-24, -10, 22, 13);                                  // receiver
        Q({-24, -6}, {-24, 3}, {-58, 12}, {-58, -2});         // stock
        Q({-26, 3}, {-18, 3}, {-24, 14}, {-30, 12});
        break;
    case WeaponId::HuntingRifle:
        R(-26, -6, 80, 5);                                    // barrel
        R(-16, -18, 32, 7);                                   // scope
        R(-20, -20, 6, 11);
        R(10, -20, 6, 11);
        Q({-26, -6}, {-26, 4}, {-60, 12}, {-60, -4});         // stock
        L(-6, -1, 2, 6, 3);                                   // bolt
        break;
    case WeaponId::Bow:
        for (int i = 0; i < 10; ++i) {
            const float a0 = -1.15f + float(i) * 0.23f, a1 = a0 + 0.23f;
            L(-34.0f + 36.0f * std::cos(a0) * 0.55f, 38.0f * std::sin(a0), -34.0f + 36.0f * std::cos(a1) * 0.55f, 38.0f * std::sin(a1), 4);
        }
        L(-24, -35, -24, 35, 1.2f);                           // string
        k.disc(c + glm::vec2(-14.0f, -34.0f) * u, 4.0f * u, col);
        k.disc(c + glm::vec2(-14.0f, 34.0f) * u, 4.0f * u, col);
        L(-28, 0, 42, 0, 2.0f);                               // arrow
        Q({42, -4}, {50, 0}, {42, 4}, {44, 0});
        break;
    case WeaponId::Grenade:
        k.disc(c + glm::vec2(0.0f, 6.0f) * u, 17.0f * u, col);
        R(-6, -16, 12, 8);
        L(4, -14, 18, 2, 3);                                  // lever
        k.arc(c + glm::vec2(-12.0f, -14.0f) * u, 4.0f * u, 6.5f * u, 0.0f, 2.0f * kPi, col);
        break;
    case WeaponId::Sticky:
        R(-30, -10, 52, 22);
        R(-20, -18, 18, 8);                                   // detonator box
        L(-11, -18, -11, -26, 2);                             // antenna
        k.disc(c + glm::vec2(-11.0f, -26.0f) * u, 2.5f * u, col);
        L(-2, -14, 16, -10, 2);
        break;
    case WeaponId::Rocket:
        R(-50, -7, 82, 14);                                   // tube
        Q({32, -6}, {44, -14}, {60, 0}, {44, 14});            // warhead
        Q({32, -6}, {44, 14}, {32, 6}, {32, 0});
        R(-14, 7, 8, 16);                                     // grip
        R(-30, -16, 14, 9);                                   // sight
        break;
    default: break;
    }
}

// The gear thread's items (gear::GearId order, stable): small flat pictograms, about 80 x 50 units.
void WeaponGrid::gearIcon(int icon, glm::vec2 c, float u, Rgba col)
{
    auto& k = m_canvas;
    const Rgba cut = Rgba::black(col.a * 0.6f);
    const auto R = [&](float x, float y, float w, float h, Rgba cc) { k.rect(c + glm::vec2(x, y) * u, glm::vec2(w, h) * u, cc); };
    const auto L = [&](float x0, float y0, float x1, float y1, float w, Rgba cc) {
        k.line(c + glm::vec2(x0, y0) * u, c + glm::vec2(x1, y1) * u, w * u, cc);
    };
    const auto D = [&](float x, float y, float r, Rgba cc) { k.disc(c + glm::vec2(x, y) * u, r * u, cc); };
    const auto O = [&](float x, float y, float r0, float r1, Rgba cc) { k.arc(c + glm::vec2(x, y) * u, r0 * u, r1 * u, 0.0f, 2.0f * kPi, cc); };
    const auto B = [&](float x, float y, float w, float h, float r, Rgba cc) { roundRect(c + glm::vec2(x, y) * u, glm::vec2(w, h) * u, r * u, cc); };
    switch (icon) {
    case 0: // binoculars
        B(-30, -16, 24, 36, 6, col); B(6, -16, 24, 36, 6, col); R(-8, -8, 16, 10, col); O(-18, 12, 4, 8, cut); O(18, 12, 4, 8, cut); break;
    case 1: // flashlight
        R(-34, -6, 42, 12, col); k.quad(c + glm::vec2(8, -6) * u, c + glm::vec2(24, -13) * u, c + glm::vec2(24, 13) * u, c + glm::vec2(8, 6) * u, col);
        R(-14, -9, 7, 3, col); L(30, -8, 40, -14, 2, col); L(31, 0, 42, 0, 2, col); L(30, 8, 40, 14, 2, col); break;
    case 2: // duffel bag
        B(-34, -10, 68, 30, 12, col); L(-16, -10, -8, -24, 3, col); L(16, -10, 8, -24, 3, col); L(-8, -24, 8, -24, 3, col); L(-26, 0, 26, 0, 1.5f, cut); break;
    case 3: // headphones
        k.arc(c + glm::vec2(0, 6) * u, 22 * u, 27 * u, kPi, 2.0f * kPi, col); B(-30, 2, 11, 22, 4, col); B(19, 2, 11, 22, 4, col); break;
    case 4: // pry bar
        L(-30, 22, 24, -18, 5, col); L(24, -18, 32, -12, 5, col); L(-30, 22, -36, 18, 4, col); break;
    case 5: // mask
        B(-22, -24, 44, 50, 18, col); k.quad(c + glm::vec2(-14, -6) * u, c + glm::vec2(-3, -6) * u, c + glm::vec2(-4, 1) * u, c + glm::vec2(-13, 1) * u, cut);
        k.quad(c + glm::vec2(3, -6) * u, c + glm::vec2(14, -6) * u, c + glm::vec2(13, 1) * u, c + glm::vec2(4, 1) * u, cut); R(-7, 12, 14, 3, cut); break;
    case 6: // metal detector
        L(-26, -26, 8, 14, 3.5f, col); B(-30, -30, 10, 8, 2, col); B(-6, 14, 38, 10, 5, col); R(0, 17, 26, 4, cut); break; // shaft, grip, flat coil
    case 7: // slim jim
        R(-36, -3, 64, 6, col); L(28, 0, 34, 10, 4, col); L(34, 10, 26, 14, 4, col); R(-36, -6, 16, 12, col); break;
    case 8: // snap gun
        B(-26, -14, 40, 16, 4, col); B(-22, 0, 12, 24, 3, col); R(14, -8, 22, 3, col); L(-6, 2, 4, 12, 2.5f, col); break;
    case 9: // cut-off tool (angle grinder)
        B(-34, -8, 40, 16, 6, col); O(18, 0, 0, 18, col); D(18, 0, 4, cut); R(-10, -18, 6, 10, col); break;
    case 10: // key cloner
        B(-30, -18, 34, 36, 5, col); R(-24, -12, 22, 12, cut); L(4, 0, 34, 0, 4, col); R(22, 0, 3, 7, col); R(28, 0, 3, 5, col); break;
    case 11: // dye pack jammer
        B(-22, -16, 44, 32, 6, col); L(-12, -16, -16, -30, 2.5f, col); D(-16, -30, 3, col); O(6, 0, 4, 7, cut); O(6, 0, 10, 12, cut); break;
    case 12: // camera
        B(-30, -14, 60, 32, 6, col); R(-14, -20, 18, 8, col); O(0, 2, 7, 12, cut); D(20, -8, 3, cut); break;
    case 13: // fishing rod
        L(-34, 24, 34, -22, 3, col); O(-18, 14, 3, 7, col); L(34, -22, 34, 14, 1.2f, col); k.arc(c + glm::vec2(30, 14) * u, 2 * u, 4 * u, 0.0f, kPi, col); break;
    case 14: // lock picks
        L(-30, 10, 26, 10, 3, col); L(26, 10, 32, 2, 3, col); L(-30, -2, 24, -2, 3, col); L(24, -2, 28, -8, 3, col); L(-30, -2, -30, 22, 3, col); break;
    case 15: // thermal drill
        B(-30, -14, 40, 22, 5, col); B(-20, 6, 14, 22, 4, col); R(10, -8, 10, 10, col); L(20, -3, 38, -3, 4, col); break;
    case 16: // glass cutter
        D(-20, -14, 12, col); L(-14, -8, 26, 22, 5, col); O(-20, -14, 0, 5, cut); break;
    case 17: // zip ties
        k.arc(c + glm::vec2(-10, 0) * u, 14 * u, 18 * u, 0.0f, 2.0f * kPi, col); k.arc(c + glm::vec2(10, 0) * u, 14 * u, 18 * u, 0.0f, 2.0f * kPi, col);
        R(-3, -22, 6, 8, col); break;
    case 18: // night vision
        // goggles face-on: two tubes on a bridge, the head strap behind
        L(-34, -14, 34, -14, 3, col); B(-20, -14, 40, 12, 4, col); D(-14, 8, 13, col); D(14, 8, 13, col); D(-14, 8, 7, cut); D(14, 8, 7, cut);
        D(-14, 8, 3, col); D(14, 8, 3, col); break;
    case 19: // police scanner
        B(-14, -18, 28, 44, 5, col); L(6, -18, 10, -34, 3, col); R(-8, -10, 16, 10, cut); for (int i = 0; i < 3; ++i) R(-8, 6.0f + float(i) * 6.0f, 16, 2, cut); break;
    case 20: // mini drone
        R(-10, -6, 20, 12, col); L(-10, -4, -24, -16, 3, col); L(10, -4, 24, -16, 3, col); L(-10, 4, -24, 16, 3, col); L(10, 4, 24, 16, 3, col);
        for (float x : {-24.0f, 24.0f})
            for (float y : {-16.0f, 16.0f})
                O(x, y, 6, 8, col);
        break;
    case 21: // GPS tracker
        // a map pin
        D(0, -8, 16, col); k.triangle(c + glm::vec2(-13, 2) * u, c + glm::vec2(13, 2) * u, c + glm::vec2(0, 28) * u, col); D(0, -8, 6, cut); break;
    case 22: // laptop
        B(-26, -22, 52, 32, 3, col); R(-22, -18, 44, 24, cut); k.quad(c + glm::vec2(-32, 12) * u, c + glm::vec2(32, 12) * u, c + glm::vec2(38, 20) * u, c + glm::vec2(-38, 20) * u, col); break;
    case 23: // grappling hook
        L(0, -26, 0, 16, 4, col); k.arc(c + glm::vec2(-11, 16) * u, 9 * u, 13 * u, 0.0f, kPi, col); k.arc(c + glm::vec2(11, 16) * u, 9 * u, 13 * u, 0.0f, kPi, col);
        O(0, -28, 3, 6, col); break;
    case 24: // first aid kit
        B(-28, -16, 56, 36, 5, col); R(-4, -10, 8, 24, cut); R(-12, -2, 24, 8, cut); R(-8, -22, 16, 6, col); break;
    case 25: // jerry can
        B(-22, -18, 40, 44, 4, col); L(-12, -18, 2, -18, 4, cut); k.quad(c + glm::vec2(10, -18) * u, c + glm::vec2(18, -26) * u, c + glm::vec2(24, -22) * u, c + glm::vec2(18, -12) * u, col);
        L(-14, -6, 10, 18, 2, cut); L(10, -6, -14, 18, 2, cut); break;
    case 26: // lighter
        B(-12, -8, 24, 36, 4, col); R(-12, -14, 24, 6, col); k.quad(c + glm::vec2(0, -34) * u, c + glm::vec2(7, -22) * u, c + glm::vec2(0, -16) * u, c + glm::vec2(-7, -22) * u, col); break;
    case 27: // bolt cutters
        L(-34, 18, 10, -2, 4, col); L(-34, -18, 10, 2, 4, col); L(10, -2, 30, -10, 5, col); L(10, 2, 30, 10, 5, col); D(10, 0, 4, col); break;
    case 28: // scuba set
        B(-24, -26, 18, 52, 8, col); B(-2, -26, 18, 52, 8, col); L(-15, -26, 22, -30, 2.5f, col); D(24, -30, 4, col); break;
    default:
        slotIcon(GridSlot::Equipment, c, u, col);
        break;
    }
}

void WeaponGrid::slotIcon(GridSlot s, glm::vec2 c, float u, Rgba col)
{
    switch (s) {
    case GridSlot::Handgun: weaponIcon(WeaponId::Pistol, c, u, col); break;
    case GridSlot::Smg: weaponIcon(WeaponId::Smg, c, u, col); break;
    case GridSlot::Unarmed: weaponIcon(WeaponId::Fists, c, u, col); break;
    case GridSlot::Heavy: weaponIcon(WeaponId::Rocket, c, u, col); break;
    case GridSlot::Melee: weaponIcon(WeaponId::Knife, c, u, col); break;
    case GridSlot::Longarm: weaponIcon(WeaponId::Shotgun, c, u, col); break;
    case GridSlot::Throwable: weaponIcon(WeaponId::Grenade, c, u, col); break;
    case GridSlot::Equipment: { // a flashlight
        m_canvas.rect(c + glm::vec2(-30.0f, -6.0f) * u, glm::vec2(40.0f, 12.0f) * u, col);
        m_canvas.quad(c + glm::vec2(10.0f, -6.0f) * u, c + glm::vec2(24.0f, -12.0f) * u, c + glm::vec2(24.0f, 12.0f) * u,
                      c + glm::vec2(10.0f, 6.0f) * u, col);
        m_canvas.rect(c + glm::vec2(-10.0f, -9.0f) * u, glm::vec2(6.0f, 3.0f) * u, col);
        break;
    }
    default: break;
    }
}

void WeaponGrid::statCard(glm::vec2 at, float u, const Entry& e, const GridHands& hands, const std::vector<GearEntry>& gear,
                          float alpha)
{
    auto& k = m_canvas;
    const float W = 360.0f * u;
    const bool weapon = e.weapon >= 0;
    const int rows = weapon ? 5 : 0;
    const float H = (weapon ? 118.0f + float(rows) * 38.0f + 18.0f : 128.0f) * u;
    roundRect(at, {W, H}, 6.0f * u, Rgba::black(0.62f * alpha));
    k.rect(at, {4.0f * u, H}, (weapon ? kGold : kTeal).withAlpha(alpha));
    k.setFont(ui::theme::kTitleFont);
    k.text(e.name, at + glm::vec2(24.0f, 46.0f) * u, 34.0f * u, (weapon ? kGold : kTeal).withAlpha(alpha));
    k.setFont(ui::theme::kTextFont);
    k.text(e.kind, at + glm::vec2(24.0f, 72.0f) * u, 16.0f * u, Rgba::white(0.6f * alpha));
    if (!weapon) {
        if (e.gear >= 0 && e.gear < int(gear.size()))
            k.text(gear[size_t(e.gear)].blurb, at + glm::vec2(24.0f, 104.0f) * u, 18.0f * u, Rgba::white(0.85f * alpha));
        return;
    }
    const WeaponId id = WeaponId(e.weapon);
    k.text(combat::weaponInfo(id).blurb, at + glm::vec2(24.0f, 98.0f) * u, 17.0f * u, Rgba::white(0.82f * alpha));
    const GridStats st = weaponStats(id);
    const float values[5] = {st.damage, st.accuracy, st.handling, st.range, st.mods};
    const char* labels[5] = {"DAMAGE", "ACCURACY", "HANDLING", "RANGE", "MODS"};
    // The bars fill left to right as the card lands, one after another.
    const float grow = m_cardSince;
    for (int i = 0; i < 5; ++i) {
        const float y = at.y + (126.0f + float(i) * 38.0f) * u;
        k.text(labels[i], {at.x + 24.0f * u, y + 6.0f * u}, 16.0f * u, Rgba::white(0.78f * alpha));
        const glm::vec2 bar(at.x + 140.0f * u, y - 5.0f * u);
        const float bw = W - 164.0f * u;
        k.rect(bar, {bw, 9.0f * u}, Rgba::white(0.14f * alpha));
        const float fill = values[i] * smooth01((grow - 0.03f * float(i)) / 0.22f);
        k.rect(bar, {bw * fill, 9.0f * u}, Rgba::white(0.92f * alpha));
        // Quarter ticks over the bar.
        for (int t = 1; t < 4; ++t)
            k.rect({bar.x + bw * float(t) * 0.25f - 1.0f * u, bar.y}, {2.0f * u, 9.0f * u}, Rgba::black(0.55f * alpha));
        if (i == 4)
            k.text("NONE FITTED", {bar.x + bw, y + 6.0f * u}, 13.0f * u, Rgba::white(0.45f * alpha), TextAlign::Right);
    }
    (void)hands;
}

void WeaponGrid::draw(redline::Renderer& renderer, glm::ivec2 size, const GridHands& hands, const std::vector<GearEntry>& gear,
                      const std::vector<ItemEntry>& items, bool reduceMotion)
{
    if (m_shown <= 0.0f || !m_ready || size.x <= 0 || size.y <= 0)
        return;
    m_canvas.append(renderer.overlay);
    auto& k = m_canvas;
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    const float a = smooth01(m_shown);
    const glm::vec2 centre(W * 0.5f, H * 0.5f);
    // A light shade under the renderer's blur, darker toward the edges.
    k.rect({0, 0}, {W, H}, Rgba::black(0.22f * a));
    k.horizontalGradient({0, 0}, {W * 0.3f, H}, Rgba::black(0.35f * a), Rgba::black(0.0f));
    k.horizontalGradient({W * 0.7f, 0}, {W * 0.3f, H}, Rgba::black(0.0f), Rgba::black(0.35f * a));

    const float cell = 150.0f * u, gap = 10.0f * u;
    const float pop = reduceMotion ? 1.0f : 0.94f + 0.06f * a;
    const float grid = (cell * 3.0f + gap * 2.0f) * pop;
    const glm::vec2 g0 = centre - glm::vec2(grid * 0.5f);
    const float c = cell * pop, step = (cell + gap) * pop;

    // Tabs above the grid.
    {
        const bool weapons = m_tab == Tab::Weapons;
        const float y = g0.y - 40.0f * u;
        k.setFont(ui::theme::kTitleFont);
        const float wW = k.textWidth("WEAPONS", 34.0f * u), iW = k.textWidth("ITEMS", 34.0f * u);
        const float span = wW + iW + 70.0f * u;
        const float x0 = centre.x - span * 0.5f;
        k.text("WEAPONS", {x0, y}, 34.0f * u, Rgba::white((weapons ? 1.0f : 0.45f) * a));
        k.text("ITEMS", {x0 + wW + 70.0f * u, y}, 34.0f * u, Rgba::white((weapons ? 0.45f : 1.0f) * a));
        const float ux = weapons ? x0 : x0 + wW + 70.0f * u, uw = weapons ? wW : iW;
        k.rect({ux, y + 8.0f * u}, {uw, 4.0f * u}, kRed.withAlpha(a));
        // The switch key between them.
        const glm::vec2 kc(x0 + wW + 35.0f * u, y - 12.0f * u);
        roundRect(kc - glm::vec2(18.0f, 12.0f) * u, glm::vec2(36.0f, 24.0f) * u, 4.0f * u, Rgba::white(0.16f * a));
        k.setFont(ui::theme::kTextFont);
        k.text("RMB", kc + glm::vec2(0.0f, 5.0f) * u, 13.0f * u, Rgba::white(0.8f * a), TextAlign::Center);
    }

    const Entry* hov = hoveredEntry();
    for (int s = 0; s < kGridSlots; ++s) {
        const GridSlot slot = GridSlot(s);
        const glm::ivec2 ce = slotCell(slot);
        const glm::vec2 p = g0 + glm::vec2(float(ce.x), float(ce.y)) * step;
        const glm::vec2 mid = p + glm::vec2(c * 0.5f);
        const bool hover = s == m_hover;
        roundRect(p, {c, c}, 8.0f * u, hover ? Rgba{0.2f, 0.2f, 0.22f, 0.86f * a} : Rgba::black(0.55f * a));
        if (hover)
            k.frame(p, {c, c}, 3.0f * u, Rgba::white(0.95f * a));
        k.setFont(ui::theme::kTextFont);
        if (m_tab == Tab::Weapons) {
            const auto& list = m_entries[size_t(s)];
            if (list.empty()) {
                slotIcon(slot, mid + glm::vec2(0.0f, -6.0f * u), 0.9f * u, Rgba::white(0.14f * a));
                k.text("EMPTY", mid + glm::vec2(0.0f, c * 0.38f), 14.0f * u, Rgba::white(0.32f * a), TextAlign::Center);
                continue;
            }
            const Entry& e = list[size_t(std::clamp(m_chosen[s], 0, int(list.size()) - 1))];
            const bool inHand = e.weapon >= 0 && WeaponId(e.weapon) == WeaponId(hands.current);
            const Rgba ic = Rgba::white((hover ? 1.0f : 0.82f) * a);
            if (e.weapon >= 0)
                weaponIcon(WeaponId(e.weapon), mid + glm::vec2(0.0f, -8.0f * u), 1.05f * u, ic);
            else
                gearIcon(e.gear < int(gear.size()) ? gear[size_t(e.gear)].icon : -1, mid + glm::vec2(0.0f, -8.0f * u), 1.05f * u,
                         kTeal.withAlpha(ic.a));
            // Ammo along the bottom: loaded / spare, or a count for things you throw.
            if (e.weapon >= 0 && combat::usesAmmo(WeaponId(e.weapon))) {
                const WeaponId id = WeaponId(e.weapon);
                char ammo[32];
                if (combat::isExplosive(id))
                    std::snprintf(ammo, sizeof ammo, "x%d", hands.magazine[int(id)] + hands.spare[int(id)]);
                else
                    std::snprintf(ammo, sizeof ammo, "%d / %d", hands.magazine[int(id)], hands.spare[int(id)]);
                k.text(ammo, mid + glm::vec2(0.0f, c * 0.40f), 16.0f * u, Rgba::white(0.85f * a), TextAlign::Center);
            } else if (e.gear >= 0 && e.gear < int(gear.size()) && gear[size_t(e.gear)].count >= 0) {
                k.text("x" + std::to_string(gear[size_t(e.gear)].count), mid + glm::vec2(0.0f, c * 0.40f), 16.0f * u,
                       Rgba::white(0.85f * a), TextAlign::Center);
            }
            // In your hands: a red tick in the corner.
            if (inHand) {
                k.triangle(p + glm::vec2(c - 24.0f * u, 0.0f), p + glm::vec2(c, 0.0f), p + glm::vec2(c, 24.0f * u), kRed.withAlpha(a));
            }
            // More than one kept here: dots for each, the shown one bright, and the cycle keys.
            if (list.size() > 1) {
                const float n = float(list.size());
                for (size_t i = 0; i < list.size(); ++i) {
                    const float x = mid.x + (float(i) - (n - 1.0f) * 0.5f) * 11.0f * u;
                    k.disc({x, p.y + 16.0f * u}, 3.0f * u, Rgba::white((int(i) == m_chosen[s] ? 0.95f : 0.3f) * a));
                }
                if (hover) {
                    k.text("< Q", {p.x + 12.0f * u, p.y + c - 14.0f * u}, 14.0f * u, Rgba::white(0.75f * a));
                    k.text("E >", {p.x + c - 12.0f * u, p.y + c - 14.0f * u}, 14.0f * u, Rgba::white(0.75f * a), TextAlign::Right);
                }
            }
        } else {
            const size_t idx = size_t(m_itemPage * kGridSlots + itemOrder(GridSlot(s)));
            if (idx >= items.size()) {
                k.text("EMPTY", mid + glm::vec2(0.0f, c * 0.38f), 14.0f * u, Rgba::white(0.32f * a), TextAlign::Center);
                continue;
            }
            const ItemEntry& it = items[idx];
            // The name, wrapped over up to three lines, and the count.
            std::string name = upper(itemLabel(it.name));
            std::vector<std::string> lines;
            std::string line;
            size_t pos = 0;
            while (pos <= name.size()) {
                const size_t sp = std::min(name.find(' ', pos), name.size());
                const std::string word = name.substr(pos, sp - pos);
                const std::string trial = line.empty() ? word : line + " " + word;
                if (!line.empty() && k.textWidth(trial, 18.0f * u) > c - 22.0f * u) {
                    lines.push_back(line);
                    line = word;
                } else {
                    line = trial;
                }
                pos = sp + 1;
            }
            if (!line.empty())
                lines.push_back(line);
            if (lines.size() > 3)
                lines.resize(3);
            const float top = mid.y - float(lines.size()) * 11.0f * u + 6.0f * u;
            for (size_t i = 0; i < lines.size(); ++i)
                k.text(lines[i], {mid.x, top + float(i) * 22.0f * u}, 18.0f * u, Rgba::white((hover ? 1.0f : 0.85f) * a),
                       TextAlign::Center);
            k.text("x" + std::to_string(it.count), mid + glm::vec2(0.0f, c * 0.40f), 16.0f * u, Rgba::white(0.7f * a),
                   TextAlign::Center);
        }
    }

    // The middle cell: what's pointed at.
    {
        const glm::vec2 p = g0 + glm::vec2(step);
        const glm::vec2 mid = p + glm::vec2(c * 0.5f);
        roundRect(p, {c, c}, 8.0f * u, Rgba::black(0.35f * a));
        // A pointer from the middle toward the slot.
        if (m_hover >= 0) {
            const float ang = float(m_hover) * kPi / 4.0f;
            const glm::vec2 d(std::sin(ang), -std::cos(ang));
            // On the middle cell's edge (its corner for the diagonals), poking out into the gap.
            const float edge = c * 0.5f / std::max(std::abs(d.x), std::abs(d.y));
            const glm::vec2 tip = mid + d * (edge + 6.0f * u);
            const glm::vec2 side(-d.y, d.x);
            k.triangle(tip, tip - d * 13.0f * u + side * 8.0f * u, tip - d * 13.0f * u - side * 8.0f * u, Rgba::white(0.9f * a));
        }
        std::string name, kind;
        Rgba nameCol = Rgba::white(a);
        if (m_tab == Tab::Weapons) {
            if (hov) {
                name = hov->name;
                kind = hov->kind;
                nameCol = (hov->weapon >= 0 ? kGold : kTeal).withAlpha(a);
                if (hov->weapon >= 0 && combat::isExplosive(WeaponId(hov->weapon)))
                    kind += hov->weapon == int(WeaponId::Rocket) ? " - HEAVY" : " - EXPLOSIVES";
            } else if (m_hover >= 0) {
                name = std::string("EMPTY ") + slotSingular(GridSlot(m_hover));
                nameCol = Rgba::white(0.5f * a);
            }
        } else {
            const size_t idx = m_hover >= 0 ? size_t(m_itemPage * kGridSlots + itemOrder(GridSlot(m_hover))) : items.size();
            if (idx < items.size()) {
                name = upper(itemLabel(items[idx].name));
                kind = "CLICK TO USE";
            } else if (items.empty()) {
                name = "POCKETS EMPTY";
                nameCol = Rgba::white(0.5f * a);
            }
            const int pages = std::max(1, (int(items.size()) + kGridSlots - 1) / kGridSlots);
            if (pages > 1) {
                k.setFont(ui::theme::kTextFont);
                k.text(std::to_string(m_itemPage + 1) + " / " + std::to_string(pages), mid + glm::vec2(0.0f, c * 0.40f), 14.0f * u,
                       Rgba::white(0.6f * a), TextAlign::Center);
            }
        }
        // Long names wrap over two lines in the small middle cell.
        k.setFont(ui::theme::kTitleFont);
        std::string first = name, second;
        if (k.textWidth(name, 26.0f * u) > c - 18.0f * u) {
            const size_t sp = name.rfind(' ', name.size() / 2 + 4);
            if (sp != std::string::npos) {
                first = name.substr(0, sp);
                second = name.substr(sp + 1);
            }
        }
        const float px = 26.0f * u;
        const float y0 = mid.y + (second.empty() ? 0.0f : -12.0f * u);
        k.text(first, {mid.x, y0}, px, nameCol, TextAlign::Center);
        if (!second.empty())
            k.text(second, {mid.x, y0 + 26.0f * u}, px, nameCol, TextAlign::Center);
        k.setFont(ui::theme::kTextFont);
        if (!kind.empty())
            k.text(kind, {mid.x, y0 + (second.empty() ? 24.0f : 48.0f) * u}, 12.0f * u, Rgba::white(0.6f * a), TextAlign::Center);
        // A used item flashes up for a moment.
        if (m_itemFlashAge < 1.4f) {
            const float f = 1.0f - smooth01((m_itemFlashAge - 0.9f) / 0.5f);
            k.text("USED " + m_itemFlash, {centre.x, g0.y + grid + 46.0f * u}, 20.0f * u, kTeal.withAlpha(f * a), TextAlign::Center);
        }
    }

    // The stat card on the right.
    if (hov && m_card > 0.0f) {
        const float slide = reduceMotion ? 0.0f : (1.0f - smooth01(m_card)) * 40.0f * u;
        const glm::vec2 at(g0.x + grid + 56.0f * u + slide, g0.y + 8.0f * u);
        statCard(at, u, *hov, hands, gear, smooth01(m_card) * a);
    }

    // Left of the grid: what's in your pockets (the ITEMS tab shows them itself).
    if (m_tab == Tab::Weapons) {
        k.setFont(ui::theme::kTitleFont);
        const glm::vec2 at(g0.x - 330.0f * u, g0.y + grid - 150.0f * u);
        k.text("POCKETS", at, 24.0f * u, Rgba::white(0.85f * a));
        k.setFont(ui::theme::kTextFont);
        if (items.empty())
            k.text("Nothing on you", at + glm::vec2(0.0f, 30.0f * u), 17.0f * u, Rgba::white(0.45f * a));
        for (size_t i = 0; i < std::min<size_t>(items.size(), 4); ++i) {
            const float y = at.y + (30.0f + float(i) * 28.0f) * u;
            roundRect({at.x, y - 17.0f * u}, {38.0f * u, 22.0f * u}, 4.0f * u, Rgba::white(0.14f * a));
            k.text(std::to_string(items[i].count), {at.x + 19.0f * u, y}, 15.0f * u, Rgba::white(0.9f * a), TextAlign::Center);
            k.text(itemLabel(items[i].name), {at.x + 50.0f * u, y}, 17.0f * u, Rgba::white(0.8f * a));
        }
        if (items.size() > 4)
            k.text("+" + std::to_string(items.size() - 4) + " more on the ITEMS tab", {at.x, at.y + 148.0f * u}, 14.0f * u,
                   Rgba::white(0.45f * a));
    }

    // Bottom right: the prompts.
    {
        k.setFont(ui::theme::kTextFont);
        const auto prompt = [&](float y, const char* key, const char* label, bool on) {
            const float x = W - 64.0f * u;
            const float lw = k.textWidth(label, 18.0f * u);
            k.text(label, {x, y}, 18.0f * u, Rgba::white((on ? 0.9f : 0.35f) * a), TextAlign::Right);
            const float kw = std::max(26.0f * u, k.textWidth(key, 13.0f * u) + 14.0f * u);
            const glm::vec2 kp(x - lw - 14.0f * u - kw, y - 17.0f * u);
            roundRect(kp, {kw, 22.0f * u}, 4.0f * u, Rgba::white((on ? 0.2f : 0.08f) * a));
            k.text(key, kp + glm::vec2(kw * 0.5f, 16.0f * u), 13.0f * u, Rgba::white((on ? 0.9f : 0.4f) * a), TextAlign::Center);
        };
        const bool canDrop = m_tab == Tab::Weapons && hov && hov->weapon > 0;
        if (m_tab == Tab::Weapons) {
            prompt(H - 150.0f * u, "LMB", "EQUIP", hov != nullptr);
            prompt(H - 118.0f * u, "-", "CUSTOMIZE", false);
            prompt(H - 86.0f * u, "X", "DROP", canDrop);
        } else {
            prompt(H - 118.0f * u, "LMB", "USE", m_hover >= 0 && size_t(m_itemPage * kGridSlots + itemOrder(GridSlot(m_hover))) < items.size());
            prompt(H - 86.0f * u, "Q E", "PAGE", items.size() > size_t(kGridSlots));
        }
    }
}

} // namespace sandbox::hud

namespace sandbox::hud {

void WeaponGrid::drawIconSheet(redline::Renderer& renderer, glm::ivec2 size)
{
    if (!m_ready || size.y <= 0)
        return;
    m_canvas.append(renderer.overlay);
    const float u = float(size.y) / 1080.0f;
    m_canvas.rect({0, 0}, glm::vec2(size), Rgba::black(0.85f));
    m_canvas.setFont(ui::theme::kTextFont);
    for (int i = 0; i < 29 + combat::kWeaponCount; ++i) {
        const glm::vec2 cell(80.0f * u + float(i % 8) * 220.0f * u, 90.0f * u + float(i / 8) * 190.0f * u);
        roundRect(cell, glm::vec2(150.0f) * u, 8.0f * u, Rgba::black(0.6f));
        const glm::vec2 mid = cell + glm::vec2(75.0f) * u;
        if (i < 29)
            gearIcon(i, mid, 1.05f * u, kTeal);
        else
            weaponIcon(WeaponId(i - 29), mid, 1.05f * u, Rgba::white());
        m_canvas.text(std::to_string(i < 29 ? i : i - 29), cell + glm::vec2(8.0f, 20.0f) * u, 16.0f * u, Rgba::white(0.6f));
    }
}

} // namespace sandbox::hud
