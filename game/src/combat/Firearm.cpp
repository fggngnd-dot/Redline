#include "Firearm.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace sandbox::combat {

bool isCartridgeGun(WeaponId id)
{
    return id == WeaponId::Pistol || id == WeaponId::Smg || id == WeaponId::Rifle || id == WeaponId::Shotgun ||
           id == WeaponId::HuntingRifle;
}

ActionKind actionOf(WeaponId id)
{
    switch (id) {
    case WeaponId::Rifle: return ActionKind::SemiNoLock;
    case WeaponId::Shotgun: return ActionKind::Pump;
    case WeaponId::HuntingRifle: return ActionKind::Bolt;
    default: return ActionKind::SemiLockBack;
    }
}

namespace {

bool magFed(WeaponId id) { return !weaponInfo(id).reloadsByShell; }
int capacity(WeaponId id) { return std::max(1, weaponInfo(id).magazine); }

// name, mass, speed, penetration, damage, pellets, expands, stoppages, loudness
const std::array<AmmoInfo, size_t(AmmoKind::Count)> kAmmo = {{
    {"Standard", 1.0f, 1.0f, 1.0f, 1.0f, 0, -1, 1.0f, 1.0f},
    // Jacketed hollow point: opens up in tissue (and in wet drywall), keeps its energy in the target.
    {"Hollow point", 1.0f, 1.0f, 0.75f, 1.2f, 0, 1, 1.2f, 1.0f},
    // Steel or tungsten core: a third more through barriers, a smaller wound channel.
    {"Armour piercing", 0.9f, 1.05f, 1.6f, 0.85f, 0, 0, 1.0f, 1.0f},
    // 147 gr 9 mm at ~300 m/s: below the sound barrier, no crack. Weaker gas can short-cycle a semi-auto.
    {"Subsonic", 1.25f, 0.83f, 0.85f, 0.95f, 0, -1, 1.6f, 0.55f},
    // A 1 oz (28 g) rifled slug.
    {"Slug", 8.1f, 1.05f, 4.0f, 5.5f, 1, 0, 1.0f, 1.0f},
    // #7.5 birdshot: hundreds of 0.08 g pellets (simulated as 24 heavier ones).
    {"Birdshot", 0.12f, 1.05f, 0.15f, 0.18f, 24, 0, 1.0f, 1.0f},
}};

} // namespace

const AmmoInfo& ammoInfo(AmmoKind kind) { return kAmmo[size_t(std::min(kind, AmmoKind::Birdshot))]; }

bool ammoFits(WeaponId id, AmmoKind kind)
{
    if (!isCartridgeGun(id))
        return kind == AmmoKind::Standard;
    if (id == WeaponId::Shotgun)
        return kind == AmmoKind::Standard || kind == AmmoKind::Slug || kind == AmmoKind::Birdshot;
    if (kind == AmmoKind::Slug || kind == AmmoKind::Birdshot)
        return false;
    if (id == WeaponId::HuntingRifle && kind == AmmoKind::Subsonic)
        return false;
    return true;
}

RoundSpec roundFor(WeaponId id, AmmoKind kind)
{
    RoundSpec r = roundOf(id);
    if (!ammoFits(id, kind) || kind == AmmoKind::Standard)
        return r;
    const AmmoInfo& a = ammoInfo(kind);
    r.massKg *= a.massScale;
    r.muzzleSpeed *= a.speedScale;
    r.penetrationCm *= a.penScale;
    if (a.expands >= 0)
        r.expands = a.expands != 0;
    if (kind == AmmoKind::Slug) {
        r.calibre = "12 ga slug";
        r.diameterM = 0.0185f;
        r.bc = 0.10f;
    } else if (kind == AmmoKind::Birdshot) {
        r.calibre = "12 ga #7.5";
        r.diameterM = 0.0024f;
        r.bc = 0.012f;
    } else {
        // Heavier for the same calibre carries better (sectional density).
        r.bc *= a.massScale;
    }
    return r;
}

int pelletsFor(WeaponId id, AmmoKind kind)
{
    const AmmoInfo& a = ammoInfo(kind);
    return ammoFits(id, kind) && a.pellets > 0 ? a.pellets : std::max(1, weaponInfo(id).pellets);
}

const char* stoppageName(Stoppage s)
{
    switch (s) {
    case Stoppage::Dud: return "Dud";
    case Stoppage::HangFire: return "Hang fire";
    case Stoppage::Stovepipe: return "Stovepipe";
    case Stoppage::FailureToFeed: return "Failure to feed";
    case Stoppage::DoubleFeed: return "Double feed";
    case Stoppage::Squib: return "Weak pop";
    case Stoppage::Runaway: return "Runaway gun";
    default: return "";
    }
}

const char* clearHint(Stoppage s)
{
    switch (s) {
    case Stoppage::Dud:
    case Stoppage::FailureToFeed: return "Fire or R: tap, rack";
    case Stoppage::Stovepipe: return "Fire or R: rack it";
    case Stoppage::HangFire: return "Keep it pointed: it may still go off";
    case Stoppage::DoubleFeed: return "R: strip the magazine and clear it";
    case Stoppage::Squib: return "R: check the barrel. Don't fire";
    case Stoppage::Runaway: return "Hold it on target";
    default: return "";
    }
}

int GunState::inGun() const { return std::max(magazine, 0) + (chamber == Chamber::Live ? 1 : 0); }
int GunState::spare() const { return std::accumulate(pouch.begin(), pouch.end(), 0) + loose; }

void addRounds(GunState& g, WeaponId id, int rounds, int limit)
{
    rounds = std::min(rounds, std::max(0, limit - g.spare()));
    if (rounds <= 0)
        return;
    if (!magFed(id)) {
        g.loose += rounds;
        return;
    }
    const int cap = capacity(id);
    // Top up part-used magazines, then fill new ones.
    for (int& m : g.pouch) {
        const int put = std::min(cap - m, rounds);
        m += std::max(put, 0);
        rounds -= std::max(put, 0);
    }
    while (rounds > 0) {
        const int put = std::min(cap, rounds);
        g.pouch.push_back(put);
        rounds -= put;
    }
}

void loadFresh(GunState& g, WeaponId id, int rounds, int limit)
{
    const AmmoKind ammo = g.ammo;
    const float condition = g.condition;
    g = GunState{};
    g.ammo = ammo;
    g.condition = condition;
    if (rounds <= 0)
        return;
    g.chamber = Chamber::Live; // carried with one up the spout
    --rounds;
    g.magazine = std::min(capacity(id), rounds);
    rounds -= g.magazine;
    addRounds(g, id, rounds, limit);
}

float stoppageChance(WeaponId id, const GunState& g, const GunConditions& c)
{
    // Clean gun, good ammo: a service pistol goes a few thousand rounds between
    // stoppages; a cheap stamped SMG less; an AK and a bolt gun shrug everything off.
    float p = 0.0f;
    switch (id) {
    case WeaponId::Pistol: p = 1.0f / 4000.0f; break;
    case WeaponId::Smg: p = 1.0f / 1500.0f; break;
    case WeaponId::Rifle: p = 1.0f / 6000.0f; break;
    case WeaponId::Shotgun: p = 1.0f / 3000.0f; break; // short-stroked pumps, swollen paper hulls
    case WeaponId::HuntingRifle: p = 1.0f / 8000.0f; break;
    default: return 0.0f;
    }
    p *= 1.0f + 40.0f * g.condition * g.condition; // filthy: ~1 in 100 for the pistol
    p *= ammoInfo(g.ammo).stoppageScale;
    if (c.wet) p *= 1.5f;
    if (c.frozen) p *= 2.0f;
    const ActionKind a = actionOf(id);
    if (c.limpWrist && a == ActionKind::SemiLockBack && id == WeaponId::Pistol)
        p *= 6.0f; // a pistol needs a firm frame to cycle against
    if (g.bulged)
        p *= 3.0f;
    return std::min(p, 0.5f);
}

Stoppage pickStoppage(WeaponId id, float u)
{
    struct W {
        Stoppage s;
        float w;
    };
    static const W semi[] = {{Stoppage::Dud, 0.22f},       {Stoppage::HangFire, 0.06f},   {Stoppage::Stovepipe, 0.26f},
                             {Stoppage::FailureToFeed, 0.22f}, {Stoppage::DoubleFeed, 0.12f}, {Stoppage::Squib, 0.04f},
                             {Stoppage::Runaway, 0.08f}};
    static const W pump[] = {{Stoppage::Dud, 0.45f}, {Stoppage::HangFire, 0.1f}, {Stoppage::FailureToFeed, 0.35f},
                             {Stoppage::Squib, 0.1f}};
    static const W bolt[] = {{Stoppage::Dud, 0.6f}, {Stoppage::HangFire, 0.2f}, {Stoppage::FailureToFeed, 0.1f},
                             {Stoppage::Squib, 0.1f}};
    const ActionKind a = actionOf(id);
    const W* t = a == ActionKind::Pump ? pump : a == ActionKind::Bolt ? bolt : semi;
    const size_t n = a == ActionKind::Pump ? std::size(pump) : a == ActionKind::Bolt ? std::size(bolt) : std::size(semi);
    float total = 0.0f;
    for (size_t i = 0; i < n; ++i)
        total += t[i].w;
    float x = std::clamp(u, 0.0f, 0.9999f) * total;
    for (size_t i = 0; i < n; ++i) {
        if (x < t[i].w) {
            if (t[i].s == Stoppage::Runaway && !weaponInfo(id).automatic)
                return Stoppage::Stovepipe;
            return t[i].s;
        }
        x -= t[i].w;
    }
    return t[n - 1].s;
}

namespace {

void wear(GunState& g, const GunConditions& c)
{
    // ~3000 rounds from clean to filthy; rain and mud speed it up.
    g.condition = std::min(1.0f, g.condition + (c.wet ? 2.0f : 1.0f) / 3000.0f);
    ++g.fired;
}

// Feeds the next round from the magazine into an empty chamber.
void feed(GunState& g, WeaponId id, bool* lockedBack = nullptr)
{
    g.chamber = Chamber::Empty;
    if (g.magazine > 0) {
        --g.magazine;
        g.chamber = Chamber::Live;
        g.lockedBack = false;
    } else if (actionOf(id) == ActionKind::SemiLockBack && g.magazine == 0) {
        g.lockedBack = true;
        if (lockedBack)
            *lockedBack = true;
    }
}

// After a round went off: the action ejects and feeds, unless it fails to.
void cycle(GunState& g, WeaponId id, Stoppage failure, TriggerResult& r)
{
    switch (failure) {
    case Stoppage::Stovepipe:
        g.stoppage = Stoppage::Stovepipe; // the case is caught standing up in the port
        return;
    case Stoppage::FailureToFeed:
        g.chamber = Chamber::Empty;
        g.stoppage = Stoppage::FailureToFeed;
        return;
    case Stoppage::DoubleFeed:
        g.chamber = Chamber::Empty;
        if (g.magazine > 0)
            --g.magazine; // the next round is jammed in against the one behind it
        g.stoppage = Stoppage::DoubleFeed;
        return;
    default: break;
    }
    feed(g, id, &r.lockedBack);
    const ActionKind a = actionOf(id);
    r.cycled = a == ActionKind::Pump || a == ActionKind::Bolt;
    g.stoppage = failure == Stoppage::Runaway && g.chamber == Chamber::Live ? Stoppage::Runaway : Stoppage::None;
}

} // namespace

TriggerResult pullTrigger(GunState& g, WeaponId id, const GunConditions& c, float uChance, float uKind, float uHang,
                          Stoppage force)
{
    TriggerResult r;
    const bool runaway = g.stoppage == Stoppage::Runaway;
    if ((g.stoppage != Stoppage::None && !runaway) || g.chamber != Chamber::Live) {
        r.click = true;
        return r;
    }
    Stoppage s = force;
    if (s == Stoppage::None && !runaway && uChance < stoppageChance(id, g, c))
        s = pickStoppage(id, uKind);
    if (runaway)
        s = Stoppage::Runaway; // keeps going till the magazine runs dry
    if (s == Stoppage::Runaway && !weaponInfo(id).automatic)
        s = Stoppage::Stovepipe;
    switch (s) {
    case Stoppage::Dud:
        g.chamber = Chamber::Dud;
        g.stoppage = Stoppage::Dud;
        r.click = true;
        return r;
    case Stoppage::HangFire:
        g.stoppage = Stoppage::HangFire;
        g.hangFire = 0.1f + 0.4f * std::clamp(uHang, 0.0f, 1.0f);
        r.click = true;
        return r;
    case Stoppage::Squib:
        // Too little powder: the bullet stops in the barrel and the action doesn't cycle.
        g.chamber = Chamber::Spent;
        g.stoppage = Stoppage::Squib;
        g.barrelBlocked = true;
        wear(g, c);
        r.squib = true;
        return r;
    default: break;
    }
    r.fired = true;
    if (g.barrelBlocked) {
        // Fired into a bullet stuck in the bore: the barrel bulges. It still shoots, badly.
        g.barrelBlocked = false;
        g.bulged = true;
        r.bulged = true;
    }
    wear(g, c);
    g.chamber = Chamber::Spent;
    cycle(g, id, s, r);
    return r;
}

void hangFireGoesOff(GunState& g, WeaponId id)
{
    g.hangFire = -1.0f;
    g.stoppage = Stoppage::None;
    if (g.chamber != Chamber::Live)
        return;
    g.chamber = Chamber::Spent;
    ++g.fired;
    TriggerResult r;
    cycle(g, id, Stoppage::None, r);
}

const char* reloadStageName(ReloadStage s)
{
    switch (s) {
    case ReloadStage::Start: return "start";
    case ReloadStage::Drop: return "drop";
    case ReloadStage::Grab: return "grab";
    case ReloadStage::Insert: return "insert";
    case ReloadStage::Seat: return "seat";
    case ReloadStage::Release: return "release";
    default: return "done";
    }
}

namespace {

int fullestSpare(const GunState& g)
{
    int best = -1;
    for (size_t i = 0; i < g.pouch.size(); ++i)
        if (g.pouch[i] > 0 && (best < 0 || g.pouch[i] > g.pouch[size_t(best)]))
            best = int(i);
    return best;
}

} // namespace

ReloadKind reloadKindFor(const GunState& g, WeaponId id)
{
    if (!isCartridgeGun(id))
        return ReloadKind::None;
    switch (g.stoppage) {
    case Stoppage::DoubleFeed: return ReloadKind::ClearJam;
    case Stoppage::Squib: return ReloadKind::ClearBarrel;
    case Stoppage::Dud:
    case Stoppage::FailureToFeed:
    case Stoppage::Stovepipe: return ReloadKind::TapRack;
    case Stoppage::HangFire:
    case Stoppage::Runaway: return ReloadKind::None;
    default: break;
    }
    if (!magFed(id)) {
        if (g.magazine < capacity(id) && g.loose > 0)
            return ReloadKind::Shells;
        if (g.chamber != Chamber::Live && g.magazine > 0)
            return ReloadKind::TapRack; // work the action to chamber one
        return ReloadKind::None;
    }
    const int best = fullestSpare(g);
    const bool better = best >= 0 && g.pouch[size_t(best)] > std::max(g.magazine, 0);
    if (!better) {
        if (g.chamber != Chamber::Live && g.magazine > 0)
            return ReloadKind::TapRack;
        return ReloadKind::None;
    }
    return g.chamber == Chamber::Live ? ReloadKind::Tactical : ReloadKind::Empty;
}

ReloadKind triggerClearFor(const GunState& g)
{
    switch (g.stoppage) {
    case Stoppage::Dud:
    case Stoppage::FailureToFeed:
    case Stoppage::Stovepipe:
    case Stoppage::Squib: // the trained reflex, and the wrong one: the bullet's still in the bore
        return ReloadKind::TapRack;
    default: return ReloadKind::None;
    }
}

float reloadDuration(WeaponId id, ReloadKind kind, float baseSeconds)
{
    const ActionKind a = actionOf(id);
    switch (kind) {
    case ReloadKind::Tactical: return baseSeconds * 0.85f;
    case ReloadKind::Empty: return baseSeconds * 0.85f + 0.4f; // the slide release (or the rack)
    case ReloadKind::Shells: return baseSeconds;
    case ReloadKind::TapRack: return a == ActionKind::Pump || a == ActionKind::Bolt ? 0.55f : 0.9f;
    case ReloadKind::ClearJam: return 3.0f;
    case ReloadKind::ClearBarrel: return 6.0f;
    default: return 0.0f;
    }
}

ReloadStage stageAt(ReloadKind kind, float f)
{
    struct T {
        ReloadStage s;
        float at;
    };
    static const T tactical[] = {{ReloadStage::Drop, 0.15f}, {ReloadStage::Grab, 0.45f}, {ReloadStage::Insert, 0.7f},
                                 {ReloadStage::Seat, 0.85f}, {ReloadStage::Done, 1.0f}};
    static const T empty[] = {{ReloadStage::Drop, 0.12f}, {ReloadStage::Grab, 0.36f},    {ReloadStage::Insert, 0.56f},
                              {ReloadStage::Seat, 0.7f},  {ReloadStage::Release, 0.88f}, {ReloadStage::Done, 1.0f}};
    static const T tapRack[] = {{ReloadStage::Seat, 0.25f}, {ReloadStage::Release, 0.7f}, {ReloadStage::Done, 1.0f}};
    static const T clearJam[] = {{ReloadStage::Drop, 0.2f}, {ReloadStage::Grab, 0.5f},     {ReloadStage::Insert, 0.72f},
                                 {ReloadStage::Seat, 0.82f}, {ReloadStage::Release, 0.94f}, {ReloadStage::Done, 1.0f}};
    static const T clearBarrel[] = {{ReloadStage::Grab, 0.1f}, {ReloadStage::Release, 0.9f}, {ReloadStage::Done, 1.0f}};
    static const T shells[] = {{ReloadStage::Insert, 0.6f}, {ReloadStage::Done, 1.0f}};
    const T* t = nullptr;
    size_t n = 0;
    switch (kind) {
    case ReloadKind::Tactical: t = tactical, n = std::size(tactical); break;
    case ReloadKind::Empty: t = empty, n = std::size(empty); break;
    case ReloadKind::TapRack: t = tapRack, n = std::size(tapRack); break;
    case ReloadKind::ClearJam: t = clearJam, n = std::size(clearJam); break;
    case ReloadKind::ClearBarrel: t = clearBarrel, n = std::size(clearBarrel); break;
    case ReloadKind::Shells: t = shells, n = std::size(shells); break;
    default: return ReloadStage::Done;
    }
    ReloadStage s = ReloadStage::Start;
    for (size_t i = 0; i < n; ++i)
        if (f >= t[i].at)
            s = t[i].s;
    return s;
}

void reloadStages(GunState& g, WeaponId id, ReloadKind kind, ReloadStage from, ReloadStage to)
{
    for (int st = int(from) + 1; st <= int(to); ++st) {
        switch (ReloadStage(st)) {
        case ReloadStage::Drop:
            if (kind == ReloadKind::TapRack || kind == ReloadKind::ClearBarrel || kind == ReloadKind::Shells)
                break; // the magazine stays in
            // A part-used magazine goes back in the pouch (used last); an empty one hits the floor.
            if (g.magazine > 0)
                g.pouch.push_back(g.magazine);
            g.magazine = -1;
            break;
        case ReloadStage::Grab:
            if (kind == ReloadKind::ClearJam) {
                // Locked back and stripped: racking throws out the jammed round (lost).
                g.stoppage = Stoppage::None;
                g.chamber = Chamber::Empty;
            }
            break;
        case ReloadStage::Seat:
            if (kind == ReloadKind::TapRack)
                break; // the tap: the magazine's already in
            if (g.magazine < 0) {
                const int best = fullestSpare(g);
                if (best >= 0) {
                    g.magazine = g.pouch[size_t(best)];
                    g.pouch.erase(g.pouch.begin() + best);
                } else {
                    g.magazine = 0;
                }
            }
            break;
        case ReloadStage::Release:
            if (kind == ReloadKind::TapRack || kind == ReloadKind::ClearBarrel) {
                // Rack: out goes whatever's in the chamber (a dud is lost), in goes the next.
                if (kind == ReloadKind::ClearBarrel)
                    g.barrelBlocked = false;
                g.stoppage = Stoppage::None;
                g.hangFire = -1.0f;
                feed(g, id);
            } else if (g.chamber != Chamber::Live) {
                feed(g, id); // slide release (or the AK's rack)
            }
            break;
        default: break;
        }
    }
}

bool loadShell(GunState& g, WeaponId id)
{
    if (g.loose <= 0 || g.magazine >= capacity(id))
        return false;
    g.magazine = std::max(g.magazine, 0) + 1;
    --g.loose;
    return g.loose > 0 && g.magazine < capacity(id);
}

} // namespace sandbox::combat
