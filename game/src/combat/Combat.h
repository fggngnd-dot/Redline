#pragma once
// Fighting: the player's weapons (inventory, ammo, reloading, switching),
// aiming, shooting and melee, and what bullets do to whatever they hit:
// the street, props, cars (holes, glass, tyres) and people (range dummies
// for now; pedestrians later through the same HitTarget path).
//
// Pure simulation, stepped with the rest of it at 60 Hz. It never draws
// or plays anything: it hands out events (takeShots, takeImpacts) and the
// game's CombatView turns those into flashes, sparks, holes and bangs.

#include "Attachments.h"
#include "Ballistics.h"
#include "Firearm.h"
#include "GunHandling.h"
#include "CombatEvents.h"
#include "TargetDummies.h"
#include "WeaponPose.h"
#include "Weapons.h"

#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <array>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

namespace sandbox {
class Player;
class CarSystem;
struct Car;
struct CarModelData;
} // namespace sandbox

namespace sandbox::combat {

struct CombatInput {
    bool aim = false;          // right mouse held
    bool fire = false;         // left mouse held
    bool firePressed = false;  // left mouse went down (semi-automatics)
    bool reload = false;       // pressed
    int select = -1;           // switch to this weapon (WeaponId), -1 = no change
    int cycle = 0;             // +1 next weapon, -1 previous
    bool spawnDummies = false; // pressed: a row of range dummies ahead
    bool refillAmmo = false;   // pressed (sandbox)
    bool detonate = false;     // pressed: sets off every sticky charge you've placed
    bool holdBreath = false;   // held while aiming: steadies the sights for a few seconds
    bool focusPressed = false; // pressed while aiming: focus (time slows, the world goes violet)
    glm::vec3 cameraPos{0.0f};
    glm::vec3 cameraDir{0.0f, 0.0f, -1.0f};
};

// People bullets and blows can land on besides the range dummies (the
// pedestrians), behind a small interface so combat needs no AI headers.
class ShotTargets {
public:
    virtual ~ShotTargets() = default;
    // The nearest person on foot along the ray (not ragdolls: those are physics bodies).
    virtual bool raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, uint32_t& who,
                         HitResult& hit) const = 0;
    // Whose ragdoll a physics body is, and which bone.
    virtual bool findBody(const JPH::BodyID& body, uint32_t& who, int& bone) const = 0;
    // A hit: damage (a person has 100), the push (N·s), where. True if it put them down for good.
    virtual bool hit(uint32_t who, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point, bool melee) = 0;
    // Aim assist: the person standing nearest the sight line within `coneDeg`
    // (their chest), and where someone already picked is now. False = nobody / gone.
    virtual bool aimTarget(const glm::vec3& from, const glm::vec3& dir, float coneDeg, float maxDistance, uint32_t& who,
                           glm::vec3& point) const
    {
        (void)from, (void)dir, (void)coneDeg, (void)maxDistance, (void)who, (void)point;
        return false;
    }
    virtual bool targetPoint(uint32_t who, glm::vec3& point) const
    {
        (void)who, (void)point;
        return false;
    }
};

enum class Surface { World, Prop, CarBody, CarGlass, Tyre, Flesh };

struct ShotEvent {
    WeaponId weapon = WeaponId::Pistol;
    glm::vec3 muzzle{0.0f}, end{0.0f};
    bool hit = false;   // the bullet landed on something (else it flew off)
    bool fromCar = false;
    bool dry = false;   // trigger pulled on an empty gun: click
    bool swing = false; // a melee swing starting (muzzle = the hand)
    bool squib = false;  // a weak pop: no bullet left the barrel (Firearm.h)
    bool cycled = false; // a pump or bolt worked by hand after the shot (its sound)
    bool actionOnly = false; // not a shot: only the action worked (cycled), or a stoppage's click
    bool suppressed = false; // through a suppressor: small flash, the muffled report (Attachments.h)
    float flash = 1.0f;      // muzzle flash size (compensators flare, suppressors hide it)
    GunModel model = GunModel::None; // the gun (GunRoster.h) and what's in it: the flash, the case (GunEffects.h)
    AmmoKind ammo = AmmoKind::Standard;
    uint16_t attachments = 0;
};

struct ImpactEvent {
    Surface surface = Surface::World;
    glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f}, direction{0.0f, 0.0f, 1.0f};
    WeaponId weapon = WeaponId::Pistol;
    bool melee = false;
    uint32_t carId = 0;               // car hits: which car
    glm::vec3 carPoint{0.0f}, carNormal{0.0f}; // and where, in the car's own frame
    bool killed = false;              // a person went down from this
    // Gunplay G1 (real bullets): what it was made of, and what the bullet did there.
    SurfaceKind material = SurfaceKind::Generic;
    bool ricochet = false;            // glanced off (and flew on)
    bool exit = false;                // the hole where a bullet came out the far side
    bool pierced = false;             // went through (an entry hole with a way out)
    float speed = 0.0f;               // the bullet's speed arriving (m/s); 0 for blows
    float energy = 0.0f;              // and its energy (J): how big the hit looks (GunEffects.h)
};

// An arrow in flight (or stuck where it landed).
struct Arrow {
    glm::vec3 position{0.0f}, previous{0.0f}, velocity{0.0f};
    bool flying = true;
    bool inFlesh = false; // went into someone: not drawn sticking out of thin air
    float age = 0.0f;
};

// A grenade, sticky charge or rocket you threw or fired, until it goes off.
struct Ordnance {
    WeaponId kind = WeaponId::Grenade;
    glm::vec3 position{0.0f}, previous{0.0f}, velocity{0.0f};
    glm::vec3 spinAxis{1.0f, 0.0f, 0.0f};
    float spin = 0.0f;       // radians turned (tumbling in the air, for drawing)
    float age = 0.0f;
    float fuse = 4.2f;       // grenades: seconds until it goes off
    bool resting = false;    // came to rest on the ground
    bool stuck = false;      // a sticky charge holding on to something
    glm::vec3 stuckNormal{0.0f, 1.0f, 0.0f};
    uint32_t stuckCar = 0;   // ...to a car (its id), riding along with it
    glm::vec3 carLocal{0.0f}, carLocalNormal{0.0f, 1.0f, 0.0f};
    float motor = 0.0f;      // rockets: seconds the motor has burned
};

// Small sounds ordnance makes before it goes off (GunAudio).
struct OrdnanceSound {
    enum class Kind { Bounce, Stick, Detonator } kind = Kind::Bounce;
    glm::vec3 position{0.0f};
    float strength = 1.0f; // bounces: impact speed (m/s)
};

// Something that just went off: Simulation turns it into Simulation::blastAt.
struct Detonation {
    WeaponId kind = WeaponId::Grenade;
    glm::vec3 position{0.0f};
    float tntKg = 0.25f;
};

class Combat {
public:
    Combat(redline::physics::PhysicsWorld& physics, const redline::physics::HumanoidRig& rig, CarSystem& cars,
           const std::vector<CarModelData>& carModels);
    ~Combat();

    // Each step: before the player moves (sets up the arms and the aim),
    // after it (fires, using where the hands ended up), and after physics.
    void beforePlayer(const CombatInput& input, Player& player, const Car* playerCar, float dt, double simTime);
    void afterPlayer(Player& player, const Car* playerCar);
    void afterPhysics(const Player& player);
    void clear(); // a new world: dummies and events go

    // --- Inventory ---
    WeaponId current() const { return m_current; }
    bool owned(WeaponId id) const { return m_slots[size_t(id)].owned; }
    // Rounds ready to fire (cartridge guns: magazine + the chambered round) and spare.
    int magazine(WeaponId id) const;
    int spare(WeaponId id) const;
    // --- The manual of arms (gunplay G3, Firearm.h): chamber, magazines, stoppages ---
    const GunState& gun(WeaponId id) const { return m_slots[size_t(id)].gun; }
    GunState& gun(WeaponId id) { return m_slots[size_t(id)].gun; }
    // Loads a different kind of ammunition (if it fits): a full reload with it next.
    bool setAmmo(WeaponId id, AmmoKind kind);
    // Which roster gun fills a slot (GunRoster.h): the slot's default until another is fitted.
    GunModel fitted(WeaponId id) const { return model(id); }
    // Puts `m` in its slot (owned or not: the rounds carried over are unloaded and loaded into it
    // where the calibre matches, otherwise the slot starts on the new gun's starting rounds).
    bool fit(GunModel m);
    // The slot's weapon-table entry for the fitted gun.
    const WeaponInfo& info(WeaponId id) const { return isCartridgeGun(id) ? m_slots[size_t(id)].info : weaponInfo(id); }
    // Attachments (Attachments.h) on a slot's gun; false if it doesn't fit or the mount's taken.
    bool attach(WeaponId id, Attachment a, bool on = true);
    uint16_t attachments(WeaponId id) const { return m_slots[size_t(id)].attachments; }
    const AttachmentEffect& attachmentEffect(WeaponId id) const { return m_slots[size_t(id)].fx; }
    // Looking through glass now: its field of view (degrees, vertical), 0 = none.
    float scopeFov() const;
    ReloadKind reloadKind() const { return m_reload >= 0.0f ? m_reloadKind : ReloadKind::None; }
    ReloadStage reloadStage() const { return m_reloadStage; }
    // Rain, cold, a one-handed grip: set each step (Simulation).
    GunConditions gunConditions;
    // The next shot of the gun in hand goes wrong this way (tests, --jam-at).
    Stoppage forceStoppage = Stoppage::None;
    void give(WeaponId id, int rounds);
    void select(WeaponId id);

    // --- State, for the HUD and the camera ---
    bool aiming() const { return m_aimHeld; }         // the aim button (camera zooms in)
    bool raised() const { return m_hold.aiming; }      // weapon up (aiming or just fired)
    bool reloading() const { return m_reload >= 0.0f; }
    float reloadProgress() const;
    bool switching() const { return m_switch > 0.0f; }
    float spreadDegrees() const;                       // the crosshair's size
    // Added to every firearm's spread (degrees): set each step from the body
    // (a broken arm, drink, withdrawal shakes).
    float bodySpread = 0.0f;
    float sinceHit() const { return m_sinceHit; }      // seconds since a bullet hit a person (hit marker)
    bool lastHitKilled() const { return m_lastHitKilled; }
    const WeaponHold& hold() const { return m_hold; }
    // Where the shot would land (for the HUD to show it red over a person).
    bool aimOnPerson() const { return m_aimOnPerson; }

    // View kick from recoil since the last call (degrees: x = pitch up, y = yaw right).
    glm::vec2 takeRecoil();

    // --- Handling (gunplay G2, GunHandling.h) ---
    // Where the muzzle points off the sight line right now (degrees, x = up,
    // y = right): recoil the arms haven't brought back yet. Bullets leave along
    // it and the crosshair is drawn there, so the reticle never lies.
    glm::vec2 reticleOffset() const;
    float aimUp() const { return m_aimUp; }              // 0 hip .. 1 steady on the sights
    bool holdingBreath() const { return m_holding; }
    float breath01() const;                              // breath left to hold (HUD)
    bool gasping() const { return m_gasp > 0.0f; }
    bool focusing() const { return m_focus; }            // focus aim: time slows (main.cpp), violet screen
    // Breathing and heart sway since the last call (degrees, x = pitch, y = yaw): the camera adds it.
    glm::vec2 takeSway();
    // Aim assist's turn of the camera since the last call (degrees, x = pitch up, y = yaw right).
    glm::vec2 takeAssist();
    // How much of the body's own sway (drink, nerves) gets through: less when holding the breath.
    float steadiness() const;
    // Set each step from the body (Simulation): how rested and scared the shooter is.
    float bodyStamina01 = 1.0f, bodyStress01 = 0.15f;
    bool focusAvailable = true; // the focus bar has some left
    int aimAssist = 0;          // 0 free aim, 1 soft (a gentle pull), 2 lock-on (settings)
    std::vector<ShotEvent> takeShots();
    std::vector<ImpactEvent> takeImpacts();

    const CombatNoise& noise() const { return m_noise; }
    const std::vector<Arrow>& arrows() const { return m_arrows; }
    const std::vector<Ordnance>& ordnance() const { return m_ordnance; }
    std::vector<Detonation> takeDetonations();
    // This step's bounces, slaps and detonator clicks (cleared each step).
    const std::vector<OrdnanceSound>& ordnanceSounds() const { return m_ordnanceSounds; }
    // Sticky charges placed and waiting for the detonator.
    int stickiesPlaced() const;
    // Throws (or launches) one of `kind` from `from` along `velocity` as if the player had (tests, scripted scenes).
    void launch(WeaponId kind, const glm::vec3& from, const glm::vec3& velocity);
    // --- Hand-to-hand (fight/FightSystem.h) ---
    // True while the fight system throws the punches and swings the bat or
    // knife: Combat then leaves melee alone (it still draws the weapon).
    bool externalMelee = false;
    // The fight system's own hits and swings, for the same sparks, blood puffs and sounds.
    void pushImpact(const ImpactEvent& e) { m_impacts.push_back(e); }
    void pushShot(const ShotEvent& e) { m_shots.push_back(e); }
    // A noise people notice (a blow landing, a dropped gun going off).
    void makeNoise(const Gunshot& g) { bump(g); }
    // A gun going off on its own (dropped, knocked from a hand): one bullet
    // from `muzzle` along `dir`, landing on whatever it meets.
    void strayShot(WeaponId id, const glm::vec3& muzzle, const glm::vec3& dir);
    // Takes a weapon away (wrestled off you, dropped): returns the rounds it
    // held (magazine + spare); back to fists if it was in your hands.
    int take(WeaponId id);
    // A dent (or smashed glass) in a car from something hard hitting it (world point, outward normal).
    void dentCar(Car& car, const glm::vec3& point, const glm::vec3& normal, float depth, float radius);

    // --- Real bullets (gunplay G1, Ballistics.h) ---
    // The air bullets fly through (the game sets density, temperature and wind from the weather).
    Atmosphere atmosphere;
    // Bullets in flight, for drawing tracers and for tests.
    const std::vector<Projectile>& projectiles() const { return m_projectiles; }
    // Fires one round of `weapon` (shotguns: every pellet) from `muzzle` along `dir`
    // as a real projectile. `zeroed`: tilt the bore up to the weapon's zero, as a
    // sighted-in gun is. For NPC gunfire (AI thread) and tests.
    // `targetDistance`: how far off what it's aimed at is (the sight height matters up close).
    void fireRound(WeaponId weapon, const glm::vec3& muzzle, const glm::vec3& dir, bool fromPlayer, bool zeroed = true,
                   float targetDistance = 50.0f, AmmoKind ammo = AmmoKind::Standard, GunModel model = GunModel::None,
                   float speedScale = 1.0f);
    // Flies every bullet in the air one step. Called from afterPhysics; public for tests.
    void stepProjectiles(float dt);

    // Pedestrians (or anyone else) to shoot at; null for none.
    void setTargets(ShotTargets* targets) { m_targets = targets; }
    TargetDummies& dummies() { return *m_dummies; }
    const TargetDummies& dummies() const { return *m_dummies; }

private:
    struct Slot {
        bool owned = false;
        int magazine = 0; // the bow, the launcher, explosives (cartridge guns use `gun`)
        int spare = 0;
        GunState gun;
        GunModel model = GunModel::None; // cartridge guns: what's fitted (set in the constructor)
        uint16_t attachments = 0;        // bit(Attachment)
        AttachmentEffect fx;             // what they do
        WeaponInfo info{};               // the fitted gun's entry with the attachments in
        GunHandling hand{};              // likewise its handling
    };
    void refreshSlot(WeaponId id);
    GunModel model(WeaponId id) const { return m_slots[size_t(id)].model; }
    const GunHandling& handling(WeaponId id) const
    {
        return isCartridgeGun(id) ? m_slots[size_t(id)].hand : handlingOf(id);
    }
    struct Hit {
        bool hit = false;
        float distance = 0.0f;
        glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f};
        JPH::BodyID body;
        size_t dummy = SIZE_MAX;
        uint32_t person = 0; // a ShotTargets person (0 = none)
        int bone = -1;
        Car* car = nullptr;
        int tyre = -1;
        uint8_t surfaceTag = 0; // the static world's triangle (SurfaceTags.h)
    };

    // `skipCar`: a car the bullet is flying through (its body and tyres are ignored).
    Hit traceBullet(const glm::vec3& from, const glm::vec3& dir, float range, const Car* skipCar = nullptr) const;
    // `scale` multiplies damage and push (a bullet that has slowed, or went through).
    ImpactEvent& applyHit(const Hit& hit, const glm::vec3& dir, const WeaponInfo& w, WeaponId id, bool melee,
                          float scale = 1.0f);
    // One bullet's step: flies it, and settles every surface it meets on the way. False = it's done.
    bool advance(Projectile& p, float dt);
    SurfaceKind surfaceOf(const Hit& h, const glm::vec3& dir, float& thicknessCm) const;
    std::vector<Projectile> m_projectiles;
    std::array<float, kWeaponCount> m_zero{}; // bore elevation per weapon (radians), -1 = not worked out yet
    float zeroOf(WeaponId id);
    void fire(Player& player, const Car* playerCar, bool hangFire = false);
    void fireCartridge(Player& player, const Car* playerCar, bool firePressed);
    void meleeStrike(Player& player);
    glm::vec3 muzzlePosition(const Player& player, const Car* playerCar, glm::vec3& gunForward) const;
    void startReload();
    void bump(Gunshot g);
    float randomUnit() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng); }

    redline::physics::PhysicsWorld& m_physics;
    const redline::physics::HumanoidRig& m_rig;
    CarSystem& m_cars;
    const std::vector<CarModelData>& m_carModels;
    std::unique_ptr<TargetDummies> m_dummies;
    ShotTargets* m_targets = nullptr;

    std::array<Slot, kWeaponCount> m_slots{};
    WeaponId m_current = WeaponId::Fists;
    WeaponId m_pending = WeaponId::Fists; // being switched to
    WeaponHold m_hold;

    bool m_aimHeld = false;
    bool m_fireHeld = false;
    bool m_firePressed = false;
    float m_cooldown = 0.0f;   // until the next shot may go
    float m_reload = -1.0f;    // seconds into a reload (-1 = not reloading)
    ReloadKind m_reloadKind = ReloadKind::None;
    ReloadStage m_reloadStage = ReloadStage::Start;
    float m_reloadTime = 1.0f; // how long this one takes
    bool m_hangNow = false;    // a hang fire went off this step: fire it in afterPlayer
    void startClear(ReloadKind kind);
    float m_switch = 0.0f;     // seconds left switching weapons
    float m_swing = -1.0f;     // seconds into a melee swing
    bool m_swingHit = false;
    float m_raisedFor = 0.0f;  // keeps the weapon up for a moment after firing
    float m_bloom = 0.0f;      // extra spread from firing (degrees)
    float m_moving = 0.0f;     // how fast the shooter moves (m/s)
    bool m_inCar = false;
    glm::vec2 m_recoil{0.0f};
    float m_sinceHit = 99.0f;
    bool m_lastHitKilled = false;
    bool m_aimOnPerson = false;
    glm::vec3 m_aimPoint{0.0f};
    glm::vec3 m_cameraPos{0.0f}, m_cameraDir{0.0f, 0.0f, -1.0f};
    std::vector<JPH::BodyID> m_ignore; // the shooter's own bodies
    std::vector<ShotEvent> m_shots;
    std::vector<Arrow> m_arrows;
    void stepArrows(float dt);
    std::vector<Ordnance> m_ordnance;
    std::vector<Detonation> m_detonations;
    std::vector<OrdnanceSound> m_ordnanceSounds;
    void stepOrdnance(float dt);
    void detonate(Ordnance& o, const glm::vec3& at);
    void throwHeld(Player& player);
    bool m_detonate = false;
    std::vector<ImpactEvent> m_impacts;
    CombatNoise m_noise;
    std::mt19937 m_rng{1234u};

    // Handling (G2).
    void stepHandling(const CombatInput& input, bool firearm, float dt);
    RecoilSpring m_gun;
    int m_burstShot = 0;
    float m_sinceShot = 99.0f;
    float m_aimUp = 0.0f;
    float m_breath = 4.0f, m_gasp = 0.0f;
    bool m_holding = false;
    bool m_focus = false;
    float m_breathPhase = 0.0f, m_heartPhase = 0.0f;
    glm::vec2 m_sway{0.0f}, m_swayTaken{0.0f};
    glm::vec2 m_assist{0.0f};
    uint32_t m_lockTarget = 0;
    bool m_aimWas = false;
    float m_steady = 1.0f; // steadiness(), eased
};

} // namespace sandbox::combat
