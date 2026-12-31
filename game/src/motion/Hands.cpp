#include "motion/Hands.h"

#include "Pedestrians.h"
#include "combat/Weapons.h"
#include "dice/DicePose.h"

namespace sandbox::motion {

using redline::anim::Grip;

GripPair gripsForProp(Prop prop, bool leftHanded)
{
    GripPair g;
    Grip hand = Grip::Relaxed, other = Grip::Relaxed;
    switch (prop) {
    case Prop::Phone: hand = Grip::Phone; break;
    case Prop::Cup: case Prop::Can: hand = Grip::Cup; break;
    case Prop::Bottle: case Prop::BeerBag: hand = Grip::Bottle; break;
    case Prop::Sandwich: hand = Grip::Cup; break;
    case Prop::FoodBox: hand = Grip::Pinch; other = Grip::Flat; break; // a fork, the box on the other palm
    case Prop::Cigarette: hand = Grip::Cigarette; break;
    case Prop::Broom: case Prop::Mop: case Prop::Rake: case Prop::Squeegee:
        hand = other = Grip::Handle;
        break;
    case Prop::Hammer: hand = Grip::Handle; other = Grip::Flat; break;
    case Prop::TrafficWand: case Prop::DrumSticks: hand = other = Grip::Handle; break;
    case Prop::Violin: hand = Grip::Pinch; other = Grip::Handle; break; // the bow; the neck
    case Prop::Frisbee: hand = Grip::Pinch; break;
    case Prop::Football: hand = Grip::Spread; break;
    case Prop::ShoppingBag: case Prop::Suitcase: case Prop::Umbrella: hand = Grip::Handle; break;
    case Prop::Box: hand = other = Grip::Flat; break;
    case Prop::Paleta: case Prop::IceCream: hand = Grip::Pinch; break;
    case Prop::Elote: hand = Grip::Cup; break;
    case Prop::HotDog: case Prop::Magazine: hand = Grip::Cup; break;
    case Prop::Microphone: hand = Grip::Handle; break;
    case Prop::NewsCamera: hand = Grip::Handle; break;
    case Prop::StopPaddle: hand = Grip::Handle; break;
    default: break;
    }
    if (leftHanded) {
        g.left = hand;
        g.right = other;
    } else {
        g.right = hand;
        g.left = other;
    }
    return g;
}

GripPair gripsForWeapon(int weaponId)
{
    using combat::WeaponId;
    GripPair g;
    switch (WeaponId(weaponId)) {
    case WeaponId::Fists: g.left = g.right = Grip::Fist; break;
    case WeaponId::Knife: g.right = Grip::Handle; g.left = Grip::Open; break;
    case WeaponId::Bat: g.left = g.right = Grip::Handle; break;
    case WeaponId::Pistol: case WeaponId::Smg: g.right = Grip::Pistol; g.left = Grip::Handle; break; // the support hand wraps the grip
    case WeaponId::Rifle: case WeaponId::Shotgun: case WeaponId::HuntingRifle: g.right = Grip::Pistol; g.left = Grip::Rifle; break;
    case WeaponId::Bow: g.left = Grip::Handle; g.right = Grip::Pinch; break;
    case WeaponId::Grenade: case WeaponId::Sticky: g.right = Grip::Handle; g.left = Grip::Open; break; // a fist round it
    case WeaponId::Rocket: g.right = Grip::Pistol; g.left = Grip::Handle; break;
    default: break;
    }
    return g;
}

GripPair gripsFor(const Pedestrian& p)
{
    using S = Pedestrian::State;
    using M = fight::Stance::Mode;
    GripPair g;
    switch (p.state) {
    case S::Ragdoll: case S::Down: case S::Carried:
        return g; // limp
    case S::Cowering: case S::HandsUp:
        g.left = g.right = Grip::Spread;
        return g;
    case S::CallingPolice:
        g.right = Grip::PhoneEar;
        return g;
    default:
        break;
    }
    if (p.stance.mode != M::Off) {
        switch (p.stance.mode) {
        case M::Stand: case M::Ground: case M::Cheer:
            g = p.carried ? gripsForWeapon(p.carried) : GripPair{Grip::Fist, Grip::Fist};
            if (p.stance.mode == M::Stand && p.stance.guard < 0.3f && !p.carried)
                g = {Grip::Relaxed, Grip::Relaxed};
            return g;
        case M::Clinch: case M::Held: case M::Choke: case M::Struggle: return {Grip::Handle, Grip::Handle};
        case M::Argue: return {Grip::Relaxed, Grip::Point};
        case M::Film: return {Grip::Relaxed, Grip::Phone};
        case M::Dazed: return {Grip::Open, Grip::Open};
        default: break;
        }
    }
    if (p.carried)
        return gripsForWeapon(p.carried);
    if (p.state == S::Responding) {
        using A = Pedestrian::Action;
        switch (p.orders.action) {
        case A::AimPistol: return {Grip::Handle, Grip::Pistol};
        case A::PistolLow: return {Grip::Relaxed, Grip::Pistol};
        case A::Hose: case A::Carry: case A::Drag: return {Grip::Handle, Grip::Handle};
        case A::Notepad: return {Grip::Flat, Grip::Pinch};
        case A::Cuff: return {Grip::Open, Grip::Open};
        case A::Radio: return {Grip::Pinch, Grip::Relaxed};
        case A::Dice: return dice::gripsFor(p.dice);
        case A::Talk: return {Grip::Relaxed, Grip::Open};
        default: break;
        }
    }
    if (p.pointing > 0.4f)
        return {Grip::Relaxed, Grip::Point};
    const Prop held = PedestrianSystem::heldProp(p);
    if (held != Prop::None) {
        const bool activityProp = p.activity != Activity::None && held == activityInfo(p.activity).prop;
        g = gripsForProp(held, activityProp && mirrored(p.activity, uint32_t(p.seed)));
        if (p.activity == Activity::PhoneCall && held == Prop::Phone)
            (g.left == Grip::Phone ? g.left : g.right) = Grip::PhoneEar;
        // A bag in the other hand while they text or sip.
        if (activityProp && p.carry == Prop::ShoppingBag && PedestrianSystem::onFootCarry(p))
            (g.left == Grip::Relaxed ? g.left : g.right) = Grip::Handle;
        return g;
    }
    switch (p.activity) {
    case Activity::Wave: case Activity::Talk: case Activity::Argue: return {Grip::Relaxed, Grip::Open};
    case Activity::Exercise: case Activity::Stretch: return {Grip::Open, Grip::Open};
    case Activity::Dance: return {Grip::Spread, Grip::Point};
    case Activity::PhoneCall: return mirrored(p.activity, uint32_t(p.seed)) ? GripPair{Grip::PhoneEar, Grip::Relaxed} : GripPair{Grip::Relaxed, Grip::PhoneEar}; // a booth's receiver
    default: break;
    }
    // Running with nothing in them: a runner's loose half fists, not open hands.
    if (g.left == Grip::Relaxed && g.right == Grip::Relaxed && p.loco.speed > 2.4f)
        g = {Grip::Run, Grip::Run};
    return g;
}

} // namespace sandbox::motion
