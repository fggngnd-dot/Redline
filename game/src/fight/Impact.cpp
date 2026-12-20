#include "fight/Impact.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace sandbox::fight {

namespace {

// Contact time of a fist on a head: 2.9 kg at 9.1 m/s peaks at ~3,400 N (Walilko et al.), so ~7.7 ms.
constexpr float kContact = 0.0077f;
// Head rotation per newton for a straight punch to the face: 6,343 rad/s^2 at 3,427 N.
constexpr float kRotPerNewton = 1.85f;
// 50% concussion risk (Rowson et al.): the average chin.
constexpr float kChinRotation = 6400.0f;

std::array<MoveBody, kMoveCount> makeBodies()
{
    std::array<MoveBody, kMoveCount> b{};
    auto set = [&](MoveId id, float mass, float speed, float twist, float tell) -> MoveBody& {
        MoveBody& m = b[size_t(id)];
        m.mass = mass;
        m.speed = speed;
        m.twist = twist;
        m.tell = tell;
        return m;
    };
    using M = MoveId;
    // Punches. Mass x speed / contact hits the force-plate numbers: jab ~1,650 N, cross ~2,430 N, hooks ~2,550 N.
    set(M::Jab, 1.5f, 8.5f, 0.7f, 0.35f).straight = true;
    set(M::Cross, 2.2f, 8.5f, 1.0f, 0.5f).straight = true;
    set(M::LeadHook, 2.5f, 7.8f, 1.4f, 0.5f).looping = true;
    set(M::RearHook, 2.6f, 7.8f, 1.45f, 0.6f).looping = true;
    set(M::LeadUppercut, 2.3f, 7.5f, 1.3f, 0.45f).rising = true;
    set(M::RearUppercut, 2.5f, 7.6f, 1.35f, 0.55f).rising = true;
    set(M::Overhand, 2.8f, 8.0f, 1.25f, 0.75f).looping = true;
    {
        MoveBody& m = set(M::BodyHook, 2.5f, 7.6f, 1.0f, 0.5f);
        m.liver = true;
        m.looping = true;
    }
    set(M::ChainPunch, 0.9f, 7.5f, 0.6f, 0.2f).straight = true;
    set(M::SpinningBackfist, 2.0f, 10.0f, 1.5f, 0.8f).looping = true;
    set(M::SupermanPunch, 3.0f, 8.5f, 1.1f, 0.8f).straight = true;
    // Elbows, knees, the head.
    set(M::Elbow, 2.6f, 7.0f, 1.5f, 0.4f).looping = true;
    set(M::SpinningElbow, 3.0f, 8.0f, 1.6f, 0.8f).looping = true;
    {
        MoveBody& m = set(M::ClinchKnee, 4.0f, 6.5f, 1.2f, 0.4f);
        m.liver = true;
        m.rising = true;
        m.balanceHit = 5.0f;
    }
    set(M::FlyingKnee, 6.0f, 7.5f, 1.2f, 0.8f).rising = true;
    set(M::Headbutt, 4.5f, 3.5f, 0.8f, 0.5f).straight = true;
    // Kicks.
    {
        MoveBody& m = set(M::Teep, 5.0f, 5.5f, 0.6f, 0.55f);
        m.breath = true;
        m.straight = true;
        m.balanceHit = 30.0f;
    }
    {
        MoveBody& m = set(M::FrontKick, 5.0f, 6.5f, 0.8f, 0.55f);
        m.breath = true;
        m.straight = true;
        m.balanceHit = 22.0f;
    }
    {
        MoveBody& m = set(M::LowKick, 6.0f, 7.0f, 1.0f, 0.6f);
        m.looping = true;
        m.balanceHit = 6.0f;
    }
    {
        MoveBody& m = set(M::BodyKick, 6.0f, 8.0f, 1.2f, 0.65f);
        m.liver = true;
        m.looping = true;
        m.balanceHit = 8.0f;
    }
    set(M::HeadKick, 5.8f, 9.0f, 1.6f, 0.75f).looping = true;
    {
        MoveBody& m = set(M::SpinningBackKick, 7.0f, 7.5f, 0.8f, 0.8f);
        m.breath = true;
        m.liver = true;
        m.straight = true;
        m.balanceHit = 35.0f;
    }
    set(M::AxeKick, 4.5f, 8.0f, 1.0f, 0.85f);
    set(M::TornadoKick, 5.0f, 10.0f, 1.6f, 0.9f).looping = true;
    {
        MoveBody& m = set(M::GroinKick, 3.0f, 7.0f, 0.5f, 0.3f);
        m.breath = true; // (doubles them over)
        m.rising = true;
        m.balanceHit = 15.0f;
    }
    {
        MoveBody& m = set(M::FootSweep, 3.0f, 4.0f, 0.3f, 0.4f);
        m.balanceHit = 60.0f;
    }
    set(M::MeiaLua, 5.0f, 9.0f, 1.5f, 0.85f).looping = true;
    {
        MoveBody& m = set(M::Shove, 30.0f, 1.2f, 0.2f, 0.4f);
        m.straight = true;
        m.balanceHit = 40.0f;
    }
    // In the hand.
    set(M::BatSwing, 3.0f, 14.0f, 1.5f, 0.7f).looping = true;
    set(M::BatBackhand, 3.0f, 12.0f, 1.3f, 0.6f).looping = true;
    set(M::BatOverhead, 3.5f, 14.0f, 1.0f, 0.8f);
    set(M::KnifeSlash, 1.0f, 8.0f, 0.3f, 0.3f).looping = true;
    set(M::KnifeStab, 1.2f, 7.0f, 0.3f, 0.35f).straight = true;
    set(M::KnifeBackhand, 1.0f, 8.0f, 0.3f, 0.3f).looping = true;
    set(M::PistolWhip, 1.8f, 8.0f, 1.1f, 0.45f).looping = true;
    // Grappling (throws land the body, not a fist: force here only feeds the ratio).
    set(M::HipThrow, 70.0f, 0.35f, 0.5f, 0.6f).balanceHit = 100.0f;
    set(M::DoubleLeg, 70.0f, 0.3f, 0.3f, 0.7f).balanceHit = 100.0f;
    set(M::Suplex, 70.0f, 0.4f, 0.8f, 0.7f).balanceHit = 100.0f;
    set(M::Trip, 40.0f, 0.3f, 0.3f, 0.5f).balanceHit = 100.0f;
    set(M::GroundPunch, 2.2f, 7.0f, 1.2f, 0.4f).looping = true; // (the head has the ground behind it)
    set(M::Choke, 0.0f, 0.0f, 0.0f, 0.5f);
    set(M::Armbar, 0.0f, 0.0f, 0.0f, 0.5f);
    return b;
}

const std::array<MoveBody, kMoveCount>& bodies()
{
    static const std::array<MoveBody, kMoveCount> b = makeBodies();
    return b;
}

} // namespace

const MoveBody& moveBody(MoveId id) { return bodies()[size_t(id)]; }

// ------------------------------------------------------------------------------------------
// The body

float FightBody::guardQuality() const
{
    const float worstArm = std::max(arm[0], arm[1]);
    float q = std::clamp(1.0f - 0.5f * worstArm, 0.3f, 1.0f);
    if (balance < 35.0f)
        q *= 0.7f;
    if (rocked > 0.0f)
        q *= 0.5f;
    return q;
}

float FightBody::legs() const
{
    const float worst = std::max(leg[0], leg[1]);
    return std::clamp(1.0f - worst * 0.75f, 0.2f, 1.0f);
}

float FightBody::footwork() const
{
    float f = legs() * (1.0f - 0.3f * std::min(1.0f, body));
    if (liver > 0.6f)
        f *= 0.8f;
    if (rocked > 0.0f)
        f *= 0.6f;
    return f;
}

float FightBody::drive() const { return (0.55f + 0.45f * balance / 100.0f) * (0.6f + 0.4f * legs()); }

float FightBody::rockAt() const
{
    return kChinRotation * chin * (1.0f - 0.5f * std::min(1.0f, chinWear)) * (1.0f - 0.35f * std::min(1.0f, concussion)) *
           (0.85f + 0.15f * balance / 100.0f);
}

void FightBody::recover(float dt, bool feetSet)
{
    balance = std::min(100.0f, balance + (feetSet ? 30.0f : 12.0f) * dt * legs());
    rocked = std::max(0.0f, rocked - dt);
    liver = std::max(0.0f, liver - 0.02f * dt);
    body = std::max(0.0f, body - 0.005f * dt);
}

void FightBody::endFight()
{
    balance = 100.0f;
    chinWear = 0.0f;
    knockdowns = 0;
    liver *= 0.3f;
    rocked = 0.0f;
    foldIn = -1.0f;
}

void FightBody::heal(float hours)
{
    const float h = std::max(0.0f, hours);
    for (int i = 0; i < 2; ++i) {
        leg[i] = std::max(0.0f, leg[i] - 0.25f * h);
        arm[i] = std::max(0.0f, arm[i] - 0.25f * h);
    }
    body = std::max(0.0f, body - 0.2f * h);
    liver = 0.0f;
    concussion = std::max(0.0f, concussion - 0.04f * h);
    gas = std::min(100.0f, gas + 60.0f * h);
}

// ------------------------------------------------------------------------------------------
// The blow

float referenceForce(MoveId move)
{
    const MoveBody& b = moveBody(move);
    return b.mass * b.speed / kContact;
}

StrikeForce strikeForce(const StrikeIn& in)
{
    const MoveBody& b = moveBody(in.move);
    StrikeForce f;
    if (b.mass <= 0.0f)
        return f;
    const float technique = 0.85f + 0.3f * std::clamp(in.skill, 0.0f, 1.0f);       // 1.0 at average skill
    const float mass = b.mass * std::max(0.2f, in.power) * std::clamp(in.attackerDrive, 0.2f, 1.2f);
    // The fist arrives at its own speed plus some of how fast the bodies were closing (the step
    // or run behind it, or the other man walking into it). A small limb doesn't carry the whole
    // body's speed, so only part of it counts.
    const float closing = std::clamp(in.closing, -3.0f, 8.0f);
    const float speed = std::max(0.5f, b.speed * technique + closing * 0.6f);
    float newtons = mass * speed / kContact;
    if (in.finisher)
        newtons *= 1.15f;
    if (in.counter)
        newtons *= 1.25f;
    newtons *= std::clamp(in.clean, 0.0f, 1.0f);
    f.newtons = newtons;
    f.impulse = mass * speed;
    f.headRotation = newtons * kRotPerNewton * b.twist;
    const float ref = referenceForce(in.move);
    f.ratio = ref > 0.0f ? newtons / ref : 1.0f;
    return f;
}

BlowResult takeBlow(FightBody& b, const StrikeIn& in, const StrikeForce& f, const Landing& at, float now)
{
    BlowResult r;
    const MoveBody& mb = moveBody(in.move);
    const float blocked = std::clamp(at.blocked, 0.0f, 1.0f);
    const float through = 1.0f - blocked * b.guardQuality();
    const float eff = f.newtons * through;
    const MoveInfo& mi = moveInfo(in.move);
    const bool heavyLimb = mi.limb == Limb::LeadFoot || mi.limb == Limb::RearFoot || mi.limb == Limb::LeadKnee ||
                           mi.limb == Limb::RearKnee || mi.limb == Limb::Weapon;

    // A blow on the guard still costs: the arms ache, the feet slide.
    if (blocked > 0.0f) {
        r.balanceLoss += blocked * f.newtons / 120.0f;
        r.staminaLoss += blocked * f.newtons / 400.0f;
        if (heavyLimb)
            b.arm[std::clamp(at.blockingArm, 0, 1)] += blocked * f.newtons / 12000.0f;
    }

    switch (at.target) {
    case Target::Head: {
        float rot = f.headRotation * (1.0f - blocked * 0.85f * b.guardQuality());
        if (b.rocked > 0.0f)
            rot *= 1.3f; // already hurt: they go easier
        const float x = rot / std::max(1.0f, b.rockAt());
        if (x >= 3.0f) {
            r.head = HeadResult::Out;
            r.rockedFor = 6.0f;
        } else if (x >= 2.0f) {
            r.head = HeadResult::FlashKnockdown;
            r.rockedFor = 3.0f + 1.5f * (x - 2.0f);
            ++b.knockdowns;
            b.chinWear += 0.15f;
        } else if (x >= 1.0f) {
            r.head = HeadResult::Rocked;
            r.rockedFor = 1.0f + 1.5f * (x - 1.0f);
            b.chinWear += 0.08f;
        }
        if (r.head != HeadResult::Nothing) {
            b.rocked = std::max(b.rocked, r.rockedFor);
            b.concussion = std::min(1.0f, b.concussion + 0.04f * x);
        }
        r.balanceLoss += x * 25.0f;
        break;
    }
    case Target::Body: {
        b.body += eff / 9000.0f;
        if (mb.liver && at.liverSide) {
            b.liver += eff / 4000.0f;
            if (b.liver >= 1.0f && b.foldIn < 0.0f) {
                r.fold = true;
                b.foldIn = 0.5f + 0.6f * std::clamp(b.liver - 1.0f, 0.0f, 1.0f); // the delay: it takes a beat to hit
                b.liver = 0.3f;
            }
        }
        if (mb.breath) {
            r.winded = eff > 1500.0f;
            r.staminaLoss += eff / 120.0f;
        }
        r.balanceLoss += mb.balanceHit * through + eff / 400.0f;
        break;
    }
    case Target::Legs: {
        const int l = std::clamp(at.leg, 0, 1);
        b.leg[l] += eff / (at.checked ? 60000.0f : 16000.0f);
        if (b.leg[l] >= 1.0f) {
            r.legBuckles = true;
            b.leg[l] = 0.85f; // they get up, but on it
        }
        r.balanceLoss += (at.checked ? 0.0f : mb.balanceHit) + eff / 600.0f;
        break;
    }
    }

    b.balance -= r.balanceLoss;
    if (b.balance <= 0.0f) {
        r.stumble = true;
        b.balance = 35.0f;
    }
    b.gas = std::max(0.0f, b.gas - r.staminaLoss * 0.15f);
    if (blocked < 0.5f)
        b.lastHit = now;
    return r;
}

float whiffBalanceCost(MoveId move)
{
    const MoveInfo& mi = moveInfo(move);
    float c = mi.stamina * 0.8f;
    if (mi.spin)
        c += 18.0f;
    if (mi.jump)
        c += 22.0f;
    if (move == MoveId::Overhand || move == MoveId::HeadKick || move == MoveId::SupermanPunch)
        c += 12.0f;
    return c;
}

} // namespace sandbox::fight
